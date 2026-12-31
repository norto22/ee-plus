/* net.c - EE+ 3.4: multiplayer helpers
 *
 * 1. Who is the host. The game's network plugin "TCP Protocol.dll" does all of the game's own
 *    connections. Its Winsock imports (listen, accept, connect, closesocket) are pointed here, so
 *    EE+ knows when this PC hosts a game (it listens; only NPIMPublish, the host's call,
 *    makes listening sockets) and when it plays as a client (it connected to a host). Nothing is
 *    changed in what the plugin does. The same works for any build of the plugin (NeoEE too).
 *
 * 2. The router. While this PC hosts, EE+ asks the router (UPnP Internet Gateway Device) to
 *    forward the game's ports to it: TCP and UDP 33334 and 33335 (the game) and 33336 (the room
 *    before the start on LAN and Direct Connect), the ones the host listens on.
 *    The mapping has a lease of one hour (none on routers that only know permanent rules) and is
 *    renewed while hosting, and removed when hosting or the game ends. The open ports are also
 *    kept in EEPlus\open_ports.txt: what a crash left open is removed at the next start. A short message on the screen says whether it
 *    worked, with the internet address players can join by IP; when the router is itself behind
 *    another router or the provider's network (CGNAT), it says so.
 *    [Network] AutoOpenPort=0 turns this off.
 *
 * 3. A message line at the top of the screen (toast) for these notices and for the host's game
 *    speed changes (matchinfo.c).
 */
#define CINTERFACE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include "d3d11_backend.h"
#include "game.h"
#include "limits.h"
#include "look.h"
#include <math.h>
#include <stdlib.h>
#include <ctype.h>

/* ------------------------------------------------------------------ the toast */
static CRITICAL_SECTION s_cs;
static INIT_ONCE s_cs_once = INIT_ONCE_STATIC_INIT;      /* two threads may arrive here together */
static BOOL CALLBACK make_lock(PINIT_ONCE o, PVOID a, PVOID *c) { (void)o; (void)a; (void)c; InitializeCriticalSection(&s_cs); return TRUE; }
static void lock(void) { InitOnceExecuteOnce(&s_cs_once, make_lock, NULL, NULL); EnterCriticalSection(&s_cs); }
static void unlock(void) { LeaveCriticalSection(&s_cs); }

static wchar_t s_toast[2][160];
static double s_toast_until;
static unsigned s_toast_id;
static HANDLE s_toast_ev;
static DWORD WINAPI toast_thread(void *arg);

/* the log goes into problem reports: an internet address in a text becomes x.x.x.x */
static void hide_addresses(char *t)
{
    for (char *p = t; *p; ) {
        unsigned a, b, c, d;
        int n = 0;
        if ((p > t && (isalnum((unsigned char)p[-1]) || p[-1] == '.')) || !isdigit((unsigned char)*p) ||
            sscanf(p, "%3u.%3u.%3u.%3u%n", &a, &b, &c, &d, &n) != 4 || n < 7) { p++; continue; }
        memcpy(p, "x.x.x.x", 7);
        memmove(p + 7, p + n, strlen(p + n) + 1);
        p += 7;
    }
}

void toast_show(const wchar_t *line1, const wchar_t *line2, double ms)
{
    lock();
    wcsncpy(s_toast[0], line1 ? line1 : L"", 159); s_toast[0][159] = 0;
    wcsncpy(s_toast[1], line2 ? line2 : L"", 159); s_toast[1][159] = 0;
    s_toast_until = ee_now() + ms;
    s_toast_id++;
    if (!s_toast_ev) {
        s_toast_ev = CreateEventA(NULL, FALSE, FALSE, NULL);
        HANDLE t = CreateThread(NULL, 0, toast_thread, NULL, 0, NULL);
        if (t) CloseHandle(t);
    }
    unlock();
    SetEvent(s_toast_ev);
    char a[200], b[200];
    WideCharToMultiByte(CP_UTF8, 0, s_toast[0], -1, a, sizeof a, NULL, NULL);
    WideCharToMultiByte(CP_UTF8, 0, s_toast[1], -1, b, sizeof b, NULL, NULL);
    hide_addresses(a); hide_addresses(b);
    ee_log("notice: %s%s%s", a, b[0] ? " / " : "", b);
}

/* The notice is a small window of its own above the game's window (a layered, click-through
   window that never takes the focus). The game's multiplayer room is drawn with plain Windows
   drawing over the game's picture, so a notice drawn into the picture would not be seen there. */
/* 3.9.9: sized to its text */
static DWORD *toast_pixels(float k, const wchar_t *l1, const wchar_t *l2, int *pw, int *ph, HDC dc, HBITMAP *pbm)
{
    int two = l2[0] != 0;
    HFONT f1 = look_font(20 * k, 1, 0), f2 = look_font(17 * k, 0, 0);
    SIZE s1 = { 0, 0 }, s2 = { 0, 0 };
    HGDIOBJ of = SelectObject(dc, f1);
    GetTextExtentPoint32W(dc, l1, (int)wcslen(l1), &s1);
    SelectObject(dc, f2);
    if (two) GetTextExtentPoint32W(dc, l2, (int)wcslen(l2), &s2);
    SelectObject(dc, of);
    int tw = (s1.cx > s2.cx ? s1.cx : s2.cx) + (int)(56 * k);
    if (tw < (int)(360 * k)) tw = (int)(360 * k);
    if (tw > (int)(1100 * k)) tw = (int)(1100 * k);
    tw &= ~1;
    int th = (int)((two ? 68 : 44) * k);
    BITMAPINFO bi;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = tw; bi.bmiHeader.biHeight = -th;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void *bits = NULL;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bm) { DeleteObject(f1); DeleteObject(f2); return NULL; }
    HGDIOBJ obm = SelectObject(dc, bm);
    Look l = { dc, bits, tw, th, k };
    float w = tw / k, h = th / k;
    UINT how = DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
    look_raised(&l, (Place){ 0, 0, w, h }, LOOK_DARK, 26);
    look_text(&l, (Ink){ f1, LOOK_LIGHT }, (Place){ 14, 6, w - 28, two ? 30 : h - 12 }, how, l1);
    if (two) look_text(&l, (Ink){ f2, LOOK_SOFT }, (Place){ 14, 35, w - 28, 26 }, how, l2);
    GdiFlush();
    DeleteObject(f1); DeleteObject(f2);
    SelectObject(dc, obm);                   /* the caller can only delete a bitmap that is in no DC */
    DWORD *px = bits;
    for (int i = 0; i < tw * th; i++) px[i] |= 0xff000000u;
    *pw = tw; *ph = th; *pbm = bm;
    return px;
}

static DWORD WINAPI toast_thread(void *arg)
{
    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = EEP_W(EEP_WINDOW_CLASS);
    RegisterClassExW(&wc);
    HWND w = NULL;
    unsigned shown = ~0u;
    int visible = 0;
    for (;;) {
        MsgWaitForMultipleObjects(1, &s_toast_ev, FALSE, 250, QS_ALLINPUT);
        MSG m;
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        HWND game = g_panel_hwnd, fg = GetForegroundWindow();
        DWORD fpid = 0;
        if (fg) GetWindowThreadProcessId(fg, &fpid);
        if (fg && fpid == GetCurrentProcessId() && fg != w) game = fg;     /* the multiplayer room is a window of its own */
        else if (fg != game) game = NULL;                                  /* another program is in front: no notice */
        lock();
        wchar_t l1[160], l2[160];
        wcscpy(l1, s_toast[0]); wcscpy(l2, s_toast[1]);
        unsigned id = s_toast_id;
        int want = ee_now() < s_toast_until;
        unlock();
        RECT cr;
        if (want && (!game || !IsWindowVisible(game) || IsIconic(game) || !GetClientRect(game, &cr))) want = 0;
        if (!want) {
            if (visible && w) { ShowWindow(w, SW_HIDE); visible = 0; }
            continue;
        }
        if (w && !IsWindow(w)) { w = NULL; visible = 0; }
        if (!w) {                            /* no owner: the room's window would take the notice with it when it closes */
            w = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                                EEP_W(EEP_WINDOW_CLASS), EEP_W(EEP_NAME), WS_POPUP, 0, 0, 10, 10, NULL, NULL, wc.hInstance, NULL);
            if (!w) continue;
        }
        if (id != shown || !visible) {
            shown = id;
            float k = (cr.bottom - cr.top) / 1440.0f;
            if (k < 0.5f) k = 0.5f;
            HDC sdc = GetDC(NULL), mdc = CreateCompatibleDC(sdc);
            HBITMAP bm = NULL;
            int tw, th;
            if (toast_pixels(k, l1, l2, &tw, &th, mdc, &bm)) {
                POINT org = { (cr.right - tw) / 2, (LONG)(70 * k) };
                ClientToScreen(game, &org);
                POINT src = { 0, 0 };
                SIZE sz = { tw, th };
                BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
                HGDIOBJ obm = SelectObject(mdc, bm);
                UpdateLayeredWindow(w, sdc, &org, &sz, mdc, &src, 0, &bf, ULW_ALPHA);
                SelectObject(mdc, obm);
                SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
                visible = 1;
                DeleteObject(bm);
            }
            DeleteDC(mdc); ReleaseDC(NULL, sdc);
        }
    }
    return 0;
}

void toast_release(void) { }
void toast_draw(int W, int H) { (void)W; (void)H; }

/* ------------------------------------------------------------------ the game's sockets */
/* Two parts of the game use the network:
 *   "TCP Protocol.dll" (Winsock 2): the game itself - the host listens on TCP 33334 / 33335 and
 *       UDP 33334, the clients connect to it;
 *   Empire Earth.exe (wsock32, the WON lobby code): the game room before the start - on a LAN or
 *       Direct Connect game the host runs the room on TCP / UDP 33336.
 * Both are watched; only the plugin's own connections make this PC a client (the lobby
 * connection of an internet lobby may stay open while playing single player). */
#define MAXS 512
enum { K_LISTEN = 1, K_ACCEPTED = 2, K_OUT = 3 };
typedef struct { SOCKET s; int kind; int port; int mod; } Sock;     /* mod: 0 the plugin, 1 the exe */
static Sock s_socks[MAXS];
static int s_nsock;
static int s_lost;                           /* a connection did not fit in the table: the role is not known */
static int (WINAPI *r_listen)(SOCKET, int);
static SOCKET (WINAPI *r_accept)(SOCKET, struct sockaddr *, int *);
static int (WINAPI *r_connect)(SOCKET, const struct sockaddr *, int);
static int (WINAPI *r_closesocket)(SOCKET);

static volatile LONG s_mode;                 /* 0 not known, 1 single player, 2 multiplayer host, 3 multiplayer client */
static volatile LONG s_mp;                   /* 3.9.4: a network game, see net_role */
static void add_sock(SOCKET s, int kind, int port, int mod)
{
    lock();
    int i;
    for (i = 0; i < s_nsock && s_socks[i].s != s; i++) ;
    if (i == s_nsock && s_nsock < MAXS) s_nsock++;
    if (i == MAXS) { if (!s_lost) ee_log("network: more than %d connections", MAXS); s_lost = 1; }
    if (i < MAXS) { s_socks[i].s = s; s_socks[i].kind = kind; s_socks[i].port = port; s_socks[i].mod = mod; }
    if (mod) s_mp = 1;                       /* 3.9.4: the game's lobby code: a network game */
    unlock();
}
static int is_listening(SOCKET s)
{
    int r = 0;
    lock();
    for (int i = 0; i < s_nsock; i++) if (s_socks[i].s == s && s_socks[i].kind == K_LISTEN) r = 1;
    unlock();
    return r;
}
static const char *mod_name(int mod) { return mod ? "lobby" : "game"; }

static void net_settle(int final);

static int do_listen(SOCKET s, int backlog, int mod)
{
    net_settle(!mod);                        /* before anybody can join: the larger limits and the number (below) */
    int r = r_listen(s, backlog);
    int err = WSAGetLastError();
    if (r == 0) {
        struct sockaddr_in a;
        int n = sizeof a;
        int port = !getsockname(s, (struct sockaddr *)&a, &n) && a.sin_family == AF_INET ? ntohs(a.sin_port) : 0;
        add_sock(s, K_LISTEN, port, mod);
        ee_log("network: the %s listens on TCP %d (a hosted or a single-player game)", mod_name(mod), port);
    }
    WSASetLastError(err);
    return r;
}
static SOCKET do_accept(SOCKET s, struct sockaddr *addr, int *len, int mod)
{
    SOCKET c = r_accept(s, addr, len);
    int err = WSAGetLastError();
    if (c != INVALID_SOCKET && is_listening(s)) {
        add_sock(c, K_ACCEPTED, 0, mod);
        static int said;
        if (said++ < 20) ee_log("network: the %s accepted a player", mod_name(mod));
    }
    WSASetLastError(err);
    return c;
}
static int do_connect(SOCKET s, const struct sockaddr *a, int len, int mod)
{
    net_settle(!mod);                        /* before the join request goes out */
    int r = r_connect(s, a, len);
    int err = WSAGetLastError();
    int type = 0, tl = sizeof type;
    if ((r == 0 || err == WSAEWOULDBLOCK) && !getsockopt(s, SOL_SOCKET, SO_TYPE, (char *)&type, &tl) && type == SOCK_STREAM &&
        a && a->sa_family == AF_INET) {
        const struct sockaddr_in *in = (const struct sockaddr_in *)a;
        add_sock(s, K_OUT, ntohs(in->sin_port), mod);
        if (mod && s_mode == 1) s_mode = 0;      /* 3.7: the online lobby: not single player any more */
        ee_log("network: the %s connects to another PC, port %d", mod_name(mod), ntohs(in->sin_port));   /* no address: the log is shared */
    }
    WSASetLastError(err);
    return r;
}
static int do_close(SOCKET s)
{
    lock();
    for (int i = 0; i < s_nsock; i++)
        if (s_socks[i].s == s) { s_socks[i] = s_socks[--s_nsock]; break; }

    unlock();
    return r_closesocket(s);
}
static int WINAPI p_listen(SOCKET s, int b) { return do_listen(s, b, 0); }
static int WINAPI x_listen(SOCKET s, int b) { return do_listen(s, b, 1); }
static SOCKET WINAPI p_accept(SOCKET s, struct sockaddr *a, int *l) { return do_accept(s, a, l, 0); }
static SOCKET WINAPI x_accept(SOCKET s, struct sockaddr *a, int *l) { return do_accept(s, a, l, 1); }
static int WINAPI p_connect(SOCKET s, const struct sockaddr *a, int l) { return do_connect(s, a, l, 0); }
static int WINAPI x_connect(SOCKET s, const struct sockaddr *a, int l) { return do_connect(s, a, l, 1); }
static int WINAPI h_closesocket(SOCKET s) { return do_close(s); }

/* 3.7: single player or multiplayer. A single-player game listens on the game's TCP port too (the game runs
   its own little server), which looked like hosting: the router port was opened and the "Hosting" notice
   came in single player. The game's own buttons tell the two apart: the Execute of its "activate single
   player / multiplayer server / client" events (vtable slot 1, thiscall, 2 arguments) is watched.
   These three entries have one owner, this file: gamemodes.c hears of them through modes_opened. They are
   watched from the start and also with [Modes] Enabled=0. */
typedef int (__attribute__((thiscall)) *act_fn)(void *, DWORD, DWORD);
static act_fn o_act[3];
static int s_mode_watched;
static double s_empty_since;
static void mode_seen(int m)
{
    static const char *const what[4] = { "", "single player", "multiplayer (host)", "multiplayer (join)" };
    if (m >= 2) net_settle(1);
    lock();
    int was = s_mode, net = 0;
    s_mode = m;
    s_empty_since = 0;
    /* right after a network game: its last connections are gone, so the 30 seconds of net_role need not pass */
    for (int i = 0; i < s_nsock; i++) if (s_socks[i].mod || s_socks[i].kind != K_LISTEN) net = 1;
    if (m == 1 && !net) s_mp = 0;
    unlock();
    if (was != m) ee_log("network: %s", what[m]);
    modes_opened(m);
}
static int __attribute__((thiscall)) act_sp(void *t, DWORD a, DWORD b) { mode_seen(1); return o_act[0](t, a, b); }
static int __attribute__((thiscall)) act_mps(void *t, DWORD a, DWORD b) { mode_seen(2); return o_act[1](t, a, b); }
static int __attribute__((thiscall)) act_mpc(void *t, DWORD a, DWORD b) { mode_seen(3); return o_act[2](t, a, b); }
/* the three table entries must hold the expected functions; then all three are taken, or none */
static int watch_modes(const DWORD slot[3], const DWORD fn[3])
{
    void *repl[3] = { (void *)act_sp, (void *)act_mps, (void *)act_mpc };
    DWORD old[3];
    for (int i = 0; i < 3; i++) if (*(DWORD *)(UINT_PTR)slot[i] != fn[i]) return 0;
    for (int i = 0; i < 3; i++) if (!VirtualProtect((void *)(UINT_PTR)slot[i], 4, PAGE_EXECUTE_READWRITE, &old[i])) return 0;
    for (int i = 0; i < 3; i++) {
        o_act[i] = (act_fn)(UINT_PTR)fn[i];
        *(void **)(UINT_PTR)slot[i] = repl[i];
    }
    for (int i = 2; i >= 0; i--) { DWORD o; VirtualProtect((void *)(UINT_PTR)slot[i], 4, old[i], &o); }
    return 1;
}
static int game_image(DWORD size)            /* the game's exe at its usual place, at least this big */
{
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    return nt->OptionalHeader.ImageBase == 0x400000 && nt->OptionalHeader.SizeOfImage >= size;
}
/* the running program's three entries and the functions they must hold; 0: not all of them are known here */
static int mode_places(DWORD slot[3], DWORD fn[3])
{
    static const DWORD SLOT[3] = { 0x8311bc, 0x824c48, 0x824c5c }, FN[3] = { 0x5cecd9, 0x5ce4bd, 0x5ceb65 };
    for (int i = 0; i < 3; i++) {
        slot[i] = AT(SLOT[i]); fn[i] = AT(FN[i]);
        if (!slot[i] || !fn[i] || !ee_readable((const void *)(UINT_PTR)slot[i], 4)) return 0;
    }
    return 1;
}
void net_watch_mode(void)
{
    static int done;
    if (done++) return;
    DWORD slot[3], fn[3];
    s_mode_watched = game_image(0x432000) && mode_places(slot, fn) && watch_modes(slot, fn);
    if (s_mode_watched) ee_log("network: single player, host and join are watched");
    else ee_log("network: single player, host and join are not watched (the game's table is not the expected one): "
                "features that change the game stay off");
}

/* -1 = not known, 0 = single player, 1 = this PC hosts, 2 = this PC is a client.
   3.9.4: a single-player game runs its own little server too (the game's network plugin listens on its TCP
   port), and the game's single-player / multiplayer buttons are not seen on every way into a game (Load,
   Random Map, the LAN room ...). What sets a network game apart is the game's lobby code: the LAN and
   Direct Connect room and the online lobby make their own connections (TCP 33336, the lobby server).
   s_mp is set by those and stays until the game has had no connection for 30 seconds (the match is over).
   0 is only said when it is certain: the game's single player button was seen, every connection of the game
   is watched, and none belongs to a network game. Whatever changes the game asks for 0; what only shows
   something treats -1 as "no network game". */
static int s_hooked_exe, s_hooked_plugin;    /* that module was there and has been looked at */
static int s_exe_seen, s_plugin_seen;        /* its listen, accept and connect are all watched */
int net_role(void)
{
    int listen = 0, joined = 0, out = 0, lobby = 0;
    lock();
    for (int i = 0; i < s_nsock; i++) {
        if (s_socks[i].mod) lobby++;
        if (s_socks[i].kind == K_LISTEN) listen++;
        else if (s_socks[i].kind == K_ACCEPTED && !s_socks[i].mod) joined++;
        else if (s_socks[i].kind == K_OUT && !s_socks[i].mod) out++;
    }
    if (lobby) s_mp = 1;
    if (s_nsock) s_empty_since = 0;          /* between the room and the match there may be a moment with none */
    else if (!s_empty_since) s_empty_since = ee_now();
    else if (ee_now() - s_empty_since > 30000.0) { s_mp = 0; s_lost = 0; if (s_mode != 1) s_mode = 0; }
    int mp = s_mp || s_mode == 2 || s_mode == 3;
    int sp = s_mode == 1 && !mp && !out && !s_lost && s_exe_seen && (s_plugin_seen || !s_hooked_plugin);
    unlock();
    if (joined) return 1;
    if (listen && mp) return 1;
    if (out && mp) return 2;
    return sp ? 0 : -1;
}
static int hosting_ports(int *ports, int max)
{
    int n = 0;
    lock();
    for (int i = 0; i < s_nsock && n < max; i++)
        if (s_socks[i].kind == K_LISTEN && s_socks[i].port > 0) {
            int dup = 0;
            for (int j = 0; j < n; j++) if (ports[j] == s_socks[i].port) dup = 1;
            if (!dup) ports[n++] = s_socks[i].port;
        }
    unlock();
    return n;
}

/* point every import slot of module m that holds the function "real" at "repl" (Winsock is often
   imported by ordinal, so the slots are found by the address they hold, not by name) */
static int patch_slots(HMODULE m, void *real, void *repl)
{
    BYTE *b = (BYTE *)m;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    int n = 0;
    if (!dir.VirtualAddress || !real) return 0;
    for (IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(b + dir.VirtualAddress); imp->Name; imp++)
        for (IMAGE_THUNK_DATA *t = (IMAGE_THUNK_DATA *)(b + imp->FirstThunk); t->u1.Function; t++)
            if ((void *)t->u1.Function == real) {
                DWORD old;
                VirtualProtect(&t->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
                t->u1.Function = (ULONG_PTR)repl;
                VirtualProtect(&t->u1.Function, sizeof(void *), old, &old);
                n++;
            }
    return n;
}
static int hook_module(HMODULE m, int mod, int *all)      /* all: listen, accept and connect were each found */
{
    HMODULE ws[2] = { GetModuleHandleA("ws2_32.dll"), GetModuleHandleA("wsock32.dll") };
    int k[4] = { 0 };
    for (int i = 0; i < 2; i++) {
        if (!ws[i]) continue;
        k[0] += patch_slots(m, (void *)GetProcAddress(ws[i], "listen"), mod ? (void *)x_listen : (void *)p_listen);
        k[1] += patch_slots(m, (void *)GetProcAddress(ws[i], "accept"), mod ? (void *)x_accept : (void *)p_accept);
        k[2] += patch_slots(m, (void *)GetProcAddress(ws[i], "connect"), mod ? (void *)x_connect : (void *)p_connect);
        k[3] += patch_slots(m, (void *)GetProcAddress(ws[i], "closesocket"), (void *)h_closesocket);
    }
    *all = k[0] && k[1] && k[2];
    if (!*all) ee_log("network: not every connection of the %s can be watched: features that change the game stay off", mod_name(mod));
    return k[0] + k[1] + k[2] + k[3];
}

/* 3.9.5: NeoEE's "RIP hosting". NeoEE's network plugin calls neoee.dll's punch_hole each time the game opens its
   port - also for a single-player game, which opens it for its own little server. punch_hole asks NeoEE's server
   whether the port is reachable from the internet and, when it is not, waits for the time-outs, tries UPnP and
   punches holes, all on the game's main thread: the game stood still for 10-20 seconds when a single-player game
   started. In single player (see net_role) the call is skipped; in a network game it runs as before.
   (The plugin finds punch_hole with GetProcAddress, so the entry in neoee.dll's export table is pointed here.)
   [Network] NeoEESinglePlayerCheck=1 lets it run in single player too. */
void net_quit(void);
typedef int (__cdecl *punch_fn)(void *);
static punch_fn o_punch;
/* What punch_hole does besides the check: it binds the game's socket (the plugin left that call to it). In single
   player that is done here, as the game itself did before NeoEE: to the port the game asked for, which is in the
   plugin's own stack frame (sockaddr_in at ebp-0x18: NeoEE's TCP Protocol.dll, its stub in section .neoee calls
   punch_hole with the socket; both are checked byte by byte first). */
static int bind_as_the_game(SOCKET s, DWORD stub_ebp)
{
    HMODULE tcp = GetModuleHandleA("TCP Protocol.dll");
    if (!tcp || !stub_ebp || IsBadReadPtr((void *)(UINT_PTR)stub_ebp, 4)) return 0;
    const BYTE *b = (const BYTE *)tcp;
    static const BYTE k1[4] = { 0x66, 0x89, 0x45, 0xea }, k2[8] = { 0x60, 0x9c, 0x89, 0xf0, 0x55, 0x89, 0xe5, 0x83 };
    if (IsBadReadPtr(b + 0x9000, 8) || memcmp(b + 0x22d4, k1, 4) || b[0x22eb] != 0xe9 || memcmp(b + 0x9000, k2, 8)) return 0;
    DWORD pebp = *(DWORD *)(UINT_PTR)stub_ebp;            /* the stub saved the plugin's ebp ("push ebp") */
    if (!pebp || IsBadReadPtr((void *)(UINT_PTR)(pebp - 0x18), 16)) return 0;
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = *(const WORD *)(UINT_PTR)(pebp - 0x16);
    if (bind(s, (struct sockaddr *)&sa, sizeof sa)) { ee_log("network: binding the single-player game's port %d failed (%d)", ntohs(sa.sin_port), WSAGetLastError()); return 0; }
    return 1;
}
__attribute__((optimize("no-omit-frame-pointer"), noinline)) static int __cdecl eep_punch(void *a)
{
    DWORD stub_ebp = *(DWORD *)__builtin_frame_address(0);  /* our caller's (the stub's) ebp */
    if (!s_mp && s_mode != 2 && s_mode != 3 && bind_as_the_game((SOCKET)(UINT_PTR)a, stub_ebp)) {
        ee_log("network: NeoEE's port check skipped (single player)");
        return 0;
    }
    ee_log("network: NeoEE's port check (a network game)");
    return o_punch(a);
}
/* NeoEE's plugin may load neoee.dll just for the call (LoadLibrary, GetProcAddress, call, FreeLibrary) through the
   game's own import of GetProcAddress: that import is watched too */
static FARPROC WINAPI eep_gpa(HMODULE m, LPCSTR n)
{
    FARPROC f = GetProcAddress(m, n);
    if (f && ((UINT_PTR)n >> 16) && !strcmp(n, "punch_hole") && (void *)f != (void *)eep_punch) { o_punch = (punch_fn)(void *)f; return (FARPROC)(void *)eep_punch; }
    return f;
}
static void hook_neoee(void)
{
    static int done, gpa_done;
    char ini[MAX_PATH];
    if (!gpa_done) {
        gpa_done = 1;
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        if (GetPrivateProfileIntA("Network", "NeoEESinglePlayerCheck", 0, ini)) { done = 1; return; }
        if (strstr(ee_regkey(), "\\Neo\\")) {
            void *real = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetProcAddress");
            int n = patch_slots(GetModuleHandleA(NULL), real, (void *)eep_gpa);
            ee_log("network: NeoEE's port check: the game's GetProcAddress watched (%d)", n);
        }
    }
    if (done) return;
    HMODULE m = GetModuleHandleA("neoee.dll");
    if (!m) return;
    done = 1;
    BYTE *b = (BYTE *)m;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dd.VirtualAddress) return;
    IMAGE_EXPORT_DIRECTORY *ed = (IMAGE_EXPORT_DIRECTORY *)(b + dd.VirtualAddress);
    DWORD *names = (DWORD *)(b + ed->AddressOfNames), *funcs = (DWORD *)(b + ed->AddressOfFunctions);
    WORD *ords = (WORD *)(b + ed->AddressOfNameOrdinals);
    for (DWORD i = 0; i < ed->NumberOfNames; i++) {
        if (strcmp((const char *)(b + names[i]), "punch_hole")) continue;
        DWORD *slot = &funcs[ords[i]], old;
        o_punch = (punch_fn)(void *)(b + *slot);
        if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old)) return;
        *slot = (DWORD)((UINT_PTR)(void *)eep_punch - (UINT_PTR)b);
        VirtualProtect(slot, 4, old, &old);
        ee_log("network: NeoEE's port check is skipped in single player");
        return;
    }
}

/* the game ends through its C library's exit (another build may call Windows' ExitProcess itself) */
static VOID (WINAPI *r_exit)(UINT);
static void (__cdecl *r_cexit)(int);
static void WINAPI h_exit(UINT code) { ee_exit_begins(1); net_quit(); r_exit(code); }
static void __cdecl h_cexit(int code) { ee_exit_begins(1); net_quit(); r_cexit(code); }
static void hook_exit(void)
{
    static int done;
    if (done++) return;
    HMODULE exe = GetModuleHandleA(NULL), k32 = GetModuleHandleA("kernel32.dll"), crt = GetModuleHandleA("msvcrt.dll");
    r_exit = (void *)GetProcAddress(k32, "ExitProcess");
    r_cexit = crt ? (void *)GetProcAddress(crt, "exit") : NULL;
    int n = patch_slots(exe, (void *)r_exit, (void *)h_exit) + patch_slots(exe, (void *)r_cexit, (void *)h_cexit);
    ee_log("network: the game's exit is %s (%d calls)", n ? "watched" : "not watched: ports left open are closed at the next start", n);
}
static void hook_network(void)
{
    net_watch_mode();                        /* 3.7 */
    hook_exit();
    hook_neoee();                            /* 3.9.5 */
    if (s_hooked_exe && s_hooked_plugin) return;
    HMODULE ws = GetModuleHandleA("ws2_32.dll");
    if (!ws) return;
    if (!r_listen) {
        r_listen = (void *)GetProcAddress(ws, "listen");
        r_accept = (void *)GetProcAddress(ws, "accept");
        r_connect = (void *)GetProcAddress(ws, "connect");
        r_closesocket = (void *)GetProcAddress(ws, "closesocket");
        if (!r_listen || !r_accept || !r_connect || !r_closesocket) { s_hooked_exe = s_hooked_plugin = 1; ee_log("network: Winsock functions not found"); return; }
    }
    if (!s_hooked_exe && GetModuleHandleA("wsock32.dll")) {
        s_hooked_exe = 1;
        ee_log("network: watching the game's lobby code (%d calls)", hook_module(GetModuleHandleA(NULL), 1, &s_exe_seen));
    }
    HMODULE m = GetModuleHandleA("TCP Protocol.dll");
    if (!s_hooked_plugin && m) {
        s_hooked_plugin = 1;
        ee_log("network: watching the game's network plugin (%d calls)", hook_module(m, 0, &s_plugin_seen));
    }
}

/* ------------------------------------------------------------------ UPnP: ask the router to forward the ports */
static int cfg_auto_port = -1;
static char cfg_gateway[256];            /* [Network] UPnPGateway: a device description URL (tests, unusual routers) */

typedef struct { char host[128]; int port; char path[384]; } Url;
static int parse_url(const char *u, Url *o)
{
    memset(o, 0, sizeof *o);
    for (const char *c = u; *c; c++) if ((unsigned char)*c <= ' ' || *c == 0x7f) return 0;    /* it goes into a request line */
    if (_strnicmp(u, "http://", 7)) return 0;
    u += 7;
    const char *e = u;
    while (*e && *e != '/' && *e != ':') e++;
    size_t hl = (size_t)(e - u);
    if (!hl || hl >= sizeof o->host) return 0;
    memcpy(o->host, u, hl);
    o->port = 80;
    if (*e == ':') { o->port = atoi(e + 1); while (*e && *e != '/') e++; }
    snprintf(o->path, sizeof o->path, "%s", *e ? e : "/");
    return o->port > 0 && o->port < 65536;
}

/* 1 when a socket is ready before the time is over */
static int wait_sock(SOCKET s, int writing, double end)
{
    double left = end - ee_now();
    if (left <= 0) return 0;
    fd_set f, e;
    FD_ZERO(&f); FD_SET(s, &f); FD_ZERO(&e); FD_SET(s, &e);
    struct timeval tv = { (long)(left / 1000), (long)(left * 1000) % 1000000 };
    return select(0, writing ? NULL : &f, writing ? &f : NULL, &e, &tv) > 0 && FD_ISSET(s, &f);
}
static int send_all(SOCKET s, const char *b, int n, double end)
{
    while (n > 0) {
        if (!wait_sock(s, 1, end)) return 0;
        int r = send(s, b, n, 0);
        if (r <= 0) return 0;
        b += r; n -= r;
    }
    return 1;
}
static volatile LONG s_quit;                 /* the game is closing: short waits only */
#define HTTP_MS 6000.0                       /* a whole exchange, however slowly the answer comes */
#define HTTP_QUIT_MS 1000.0

/* one HTTP exchange; returns the status code (0 = no answer); the body goes to out */
static int http(const Url *u, const char *method, const char *soap_action, const char *body, char *out, int outsz, char *local_ip)
{
    double end = ee_now() + (s_quit ? HTTP_QUIT_MS : HTTP_MS);
    struct addrinfo hints, *ai = NULL;
    out[0] = 0;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    char ps[16];
    snprintf(ps, sizeof ps, "%d", u->port);
    if (getaddrinfo(u->host, ps, &hints, &ai) || !ai) return 0;
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    if (s == INVALID_SOCKET) { freeaddrinfo(ai); return 0; }
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    int ok = connect(s, ai->ai_addr, (int)ai->ai_addrlen) == 0 || (WSAGetLastError() == WSAEWOULDBLOCK && wait_sock(s, 1, end));
    freeaddrinfo(ai);
    if (!ok) { closesocket(s); return 0; }
    if (local_ip) {
        struct sockaddr_in la;
        int n = sizeof la;
        if (!getsockname(s, (struct sockaddr *)&la, &n)) snprintf(local_ip, 16, "%s", inet_ntoa(la.sin_addr));
    }
    static char req[4096];
    int bl = body ? (int)strlen(body) : 0;
    int n = snprintf(req, sizeof req, "%s %s HTTP/1.1\r\nHost: %s:%d\r\nConnection: close\r\nUser-Agent: Windows UPnP/1.0 " EEP_SLUG "/3.4\r\n",
                     method, u->path, u->host, u->port);
    if (soap_action)
        n += snprintf(req + n, sizeof req - n, "Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"%s\"\r\nContent-Length: %d\r\n",
                      soap_action, bl);
    n += snprintf(req + n, sizeof req - n, "\r\n");
    int sent = send_all(s, req, n, end) && send_all(s, body, bl, end);
    int got = 0;
    while (sent && got < outsz - 1 && wait_sock(s, 0, end)) {
        int r = recv(s, out + got, outsz - 1 - got, 0);
        if (r <= 0) break;
        got += r;
    }
    out[got] = 0;
    closesocket(s);
    int code = 0;
    if (got > 12 && !_strnicmp(out, "HTTP/", 5)) code = atoi(strchr(out, ' ') ? strchr(out, ' ') + 1 : out);
    char *b = strstr(out, "\r\n\r\n");
    if (b) memmove(out, b + 4, strlen(b + 4) + 1);
    return code;
}

/* the text of the first <tag>...</tag> or <ns:tag>...</ns:tag> at or after p */
static const char *xml_tag(const char *p, const char *tag, char *val, int vs)
{
    size_t tl = strlen(tag);
    for (const char *q = p; (q = strstr(q, tag)); q += tl) {
        if (q[tl] != '>' || q == p) continue;
        const char *c = q - 1;
        if (*c == ':') { c--; while (c > p && (isalnum((unsigned char)*c) || *c == '_' || *c == '-')) c--; }
        if (*c != '<') continue;
        const char *v = q + tl + 1;
        const char *end = strstr(v, "</");
        if (!end) return NULL;
        int l = (int)(end - v);
        if (l >= vs) l = vs - 1;
        memcpy(val, v, (size_t)l);
        val[l] = 0;
        while (l > 0 && isspace((unsigned char)val[l - 1])) val[--l] = 0;
        int s0 = 0;
        while (isspace((unsigned char)val[s0])) s0++;
        if (s0) memmove(val, val + s0, strlen(val + s0) + 1);
        return end;
    }
    return NULL;
}

typedef struct { Url ctrl; char service[160]; char local_ip[16]; int ok; } Gateway;
static Gateway s_gw;

static int private_ip(const char *ip)
{
    unsigned a, b, c, d;
    if (sscanf(ip, "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return 1;
    return a == 10 || a == 127 || a == 0 || (a == 172 && b >= 16 && b < 32) || (a == 192 && b == 168) || (a == 100 && b >= 64 && b < 128) ||
           (a == 169 && b == 254);
}

/* the numeric address "host" is the address ip */
static int same_ip(const char *host, const char *ip)
{
    unsigned long a = inet_addr(host);
    return a != INADDR_NONE && a == inet_addr(ip);
}
/* the router's description. Everything in it - its own address, URLBase and controlURL - must name the device
   that answered the search (from); a description that points to another address is refused and nothing is sent
   there. from is NULL for [Network] UPnPGateway: then the address the user gave is the one. */
static int try_description(const char *location, const char *from, Gateway *g)
{
    static char body[65536];
    Url u;
    char ip[16] = { 0 }, given[128];
    memset(g, 0, sizeof *g);
    if (!parse_url(location, &u)) return 0;
    if (from) {
        if (!same_ip(u.host, from)) return 0;
        snprintf(ip, sizeof ip, "%s", from);
    } else {
        struct addrinfo hints, *ai = NULL;
        memset(&hints, 0, sizeof hints);
        hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(u.host, NULL, &hints, &ai) || !ai) return 0;
        snprintf(ip, sizeof ip, "%s", inet_ntoa(((struct sockaddr_in *)ai->ai_addr)->sin_addr));
        freeaddrinfo(ai);
    }
    snprintf(given, sizeof given, "%s", u.host);
    snprintf(u.host, sizeof u.host, "%s", ip);            /* from here on the number: a name could change */
#define OWN(h) (same_ip(h, ip) || (!from && !_stricmp(h, given)))
    if (http(&u, "GET", NULL, NULL, body, sizeof body, g->local_ip) != 200) return 0;
    char base[256] = { 0 };
    Url b;
    xml_tag(body, "URLBase", base, sizeof base);
    if (!base[0] || !parse_url(base, &b)) b = u;
    else if (!OWN(b.host)) { ee_log("network: router description refused (URLBase names another address)"); return 0; }
    static const char *want[2] = { "WANIPConnection", "WANPPPConnection" };
    for (int w = 0; w < 2; w++) {
        for (const char *p = body; (p = strstr(p, "<serviceType>")); p++) {
            char st[160], cu[256];
            if (!xml_tag(p, "serviceType", st, sizeof st) || !strstr(st, want[w]) || strpbrk(st, "\r\n\"<> ")) continue;
            const char *svc_end = strstr(p, "</service>");
            if (!xml_tag(p, "controlURL", cu, sizeof cu)) continue;
            const char *cpos = strstr(p, "<controlURL>");
            if (svc_end && cpos && cpos > svc_end) continue;
            char full[512];
            if (strstr(cu, "://")) snprintf(full, sizeof full, "%s", cu);
            else snprintf(full, sizeof full, "http://%s:%d%s%s", ip, b.port, cu[0] == '/' ? "" : "/", cu);
            if (!parse_url(full, &g->ctrl)) continue;
            if (!OWN(g->ctrl.host)) {
                ee_log("network: router description refused (controlURL names another address)");
                memset(&g->ctrl, 0, sizeof g->ctrl);
                return 0;
            }
            snprintf(g->ctrl.host, sizeof g->ctrl.host, "%s", ip);
            snprintf(g->service, sizeof g->service, "%s", st);
            g->ok = 1;
            return 1;
        }
    }
#undef OWN
    return 0;
}

/* the description's address in one answer to the search: the first LOCATION line, only when it names the device
   that sent the answer. r is changed. 1 = taken into loc */
static int reply_location(char *r, const char *from, char *loc, size_t n)
{
    for (char *p = r, *e; (e = strstr(p, "\r\n")) != NULL; p = e + 2) {
        *e = 0;
        if (_strnicmp(p, "LOCATION:", 9)) continue;
        char *v = p + 9;
        Url u;
        while (*v == ' ' || *v == '\t') v++;
        for (char *z = v + strlen(v); z > v && (z[-1] == ' ' || z[-1] == '\t'); ) *--z = 0;
        if (strlen(v) >= n || !parse_url(v, &u) || !same_ip(u.host, from)) return 0;
        strcpy(loc, v);
        return 1;
    }
    return 0;
}

#define MAXA 8
/* one search socket per network card that is up (a VPN or virtual card may be the default one) */
static int search_sockets(SOCKET *out, int max)
{
    INTERFACE_INFO ii[32];
    DWORD got = 0;
    int n = 0, ttl = 2;
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET) return 0;
    setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, (const char *)&ttl, sizeof ttl);
    out[n++] = s;                                          /* Windows' own choice comes first */
    if (WSAIoctl(s, SIO_GET_INTERFACE_LIST, NULL, 0, ii, sizeof ii, &got, NULL, NULL)) return n;
    for (DWORD i = 0; i < got / sizeof ii[0] && n < max; i++) {
        struct sockaddr_in a = ii[i].iiAddress.AddressIn;
        if (!(ii[i].iiFlags & IFF_UP) || (ii[i].iiFlags & IFF_LOOPBACK) || !a.sin_addr.s_addr) continue;
        if (!private_ip(inet_ntoa(a.sin_addr))) continue;
        a.sin_family = AF_INET; a.sin_port = 0;
        if ((s = socket(AF_INET, SOCK_DGRAM, 0)) == INVALID_SOCKET) break;
        if (bind(s, (struct sockaddr *)&a, sizeof a) ||
            setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&a.sin_addr, sizeof a.sin_addr)) { closesocket(s); continue; }
        setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, (const char *)&ttl, sizeof ttl);
        out[n++] = s;
    }
    return n;
}

#define MAXL 8
#define DISCOVER_MS 20000.0                  /* the whole search, with every description it reads */
static int discover(Gateway *g)
{
    if (cfg_gateway[0]) return try_description(cfg_gateway, NULL, g);
    double stop = ee_now() + DISCOVER_MS;
    SOCKET s[MAXA];
    int ns = search_sockets(s, MAXA);
    struct sockaddr_in to;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET; to.sin_port = htons(1900); to.sin_addr.s_addr = inet_addr("239.255.255.250");
    static const char *st[4] = { "urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:service:WANIPConnection:1",
                                 "urn:schemas-upnp-org:service:WANPPPConnection:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2" };
    char locs[MAXL][256], from[MAXL][16];
    int nl = 0;
    for (int round = 0; ns && round < 2 && !nl && !s_quit; round++) {
        for (int i = 0; i < 4; i++) {
            char m[512];
            int n = snprintf(m, sizeof m, "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: %s\r\n\r\n", st[i]);
            for (int k = 0; k < ns; k++) sendto(s[k], m, n, 0, (struct sockaddr *)&to, sizeof to);
        }
        double end = ee_now() + 2500.0;
        while (ee_now() < end && nl < MAXL && !s_quit) {
            fd_set fs;
            FD_ZERO(&fs);
            for (int k = 0; k < ns; k++) FD_SET(s[k], &fs);
            struct timeval tv = { 0, 200000 };
            if (select(0, &fs, NULL, NULL, &tv) <= 0) continue;
            for (int k = 0; k < ns && nl < MAXL; k++) {
                if (!FD_ISSET(s[k], &fs)) continue;
                char r[2048];
                struct sockaddr_in who;
                int wl = sizeof who;
                int n = recvfrom(s[k], r, sizeof r - 1, 0, (struct sockaddr *)&who, &wl);
                if (n <= 0) continue;
                r[n] = 0;
                snprintf(from[nl], sizeof from[nl], "%s", inet_ntoa(who.sin_addr));
                if (!reply_location(r, from[nl], locs[nl], sizeof locs[nl])) continue;
                int dup = 0;
                for (int j = 0; j < nl; j++) if (!strcmp(locs[j], locs[nl])) dup = 1;
                if (!dup) nl++;
            }
        }
    }
    for (int k = 0; k < ns; k++) closesocket(s[k]);
    for (int i = 0; i < nl && ee_now() < stop && !s_quit; i++) {
        char shown[256];
        snprintf(shown, sizeof shown, "%s", locs[i]); hide_addresses(shown);
        ee_log("network: router found at %s", shown);
        if (try_description(locs[i], from[i], g)) return 1;
    }
    return 0;
}

static int soap(const char *action, const char *args, char *out, int outsz)
{
    static char body[4096];
    snprintf(body, sizeof body,
             "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
             "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>\r\n",
             action, s_gw.service, args, action);
    char sa[256];
    snprintf(sa, sizeof sa, "%s#%s", s_gw.service, action);
    int code = http(&s_gw.ctrl, "POST", sa, body, out, outsz, NULL);
    if (code != 200) {
        char ec[16] = { 0 };
        xml_tag(out, "errorCode", ec, sizeof ec);
        return ec[0] ? -atoi(ec) : -(code ? code : 1);
    }
    return 1;
}

static int add_mapping(int port, const char *proto, int lease)
{
    char args[768], out[8192];
    snprintf(args, sizeof args,
             "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>%s</NewProtocol>"
             "<NewInternalPort>%d</NewInternalPort><NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled>"
             "<NewPortMappingDescription>" EEP_TITLE "</NewPortMappingDescription><NewLeaseDuration>%d</NewLeaseDuration>",
             port, proto, port, s_gw.local_ip, lease);
    return soap("AddPortMapping", args, out, sizeof out);
}
static int del_mapping(int port, const char *proto)       /* 1 = the router has no such rule any more */
{
    char args[256], out[4096];
    snprintf(args, sizeof args, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>%s</NewProtocol>", port, proto);
    int r = soap("DeletePortMapping", args, out, sizeof out);
    ee_log("network: router port %s %d %s (%d)", proto, port, r > 0 || r == -714 ? "closed" : "could not be closed", r);
    return r > 0 || r == -714;                            /* 714: no such entry */
}
/* the PC a port is forwarded to: 1 = ip has it, 0 = nobody, -1 = the router does not say */
static int mapping_client(int port, const char *proto, char *ip, int n)
{
    char args[256], out[8192];
    ip[0] = 0;
    snprintf(args, sizeof args, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>%s</NewProtocol>", port, proto);
    int r = soap("GetSpecificPortMappingEntry", args, out, sizeof out);
    if (r > 0 && xml_tag(out, "NewInternalClient", ip, n) && ip[0]) return 1;
    return r == -714 ? 0 : -1;
}

#define MAXP 8
static int s_lease = 3600, s_toasted, s_failed;
static double s_mapped_at;
static HANDLE s_wake, s_closed;

/* The open ports, one entry for each port and protocol. The list is written to a file before the router is asked,
   so whatever ends the game, the next start knows what may still be open (also when only TCP or only UDP was). */
#define MAXO 32
typedef struct { int port, live; char proto[4], ip[16], router[16]; } Open;    /* live: opened by this run */
static Open s_open[MAXO];
static volatile LONG s_nopen;
static void ports_file(char *p, size_t n, const char *end) { snprintf(p, n, "%s\\" EEP_DIR "\\open_ports.txt%s", g_dir, end); }
static void ports_save(void)
{
    char p[MAX_PATH], t[MAX_PATH];
    ports_file(p, sizeof p, ""); ports_file(t, sizeof t, ".new");
    if (!s_nopen) { DeleteFileA(p); return; }
    FILE *f = fopen(t, "w");
    int ok = f != NULL;
    for (int i = 0; i < s_nopen && ok; i++) ok = fprintf(f, "%s %d %s %s\n", s_open[i].proto, s_open[i].port, s_open[i].ip, s_open[i].router) > 0;
    if (f && fclose(f)) ok = 0;
    if (!ok || !MoveFileExA(t, p, MOVEFILE_REPLACE_EXISTING)) ee_log("network: the list of open ports could not be written");
}
static void ports_load(void)
{
    char p[MAX_PATH], line[128];
    ports_file(p, sizeof p, "");
    FILE *f = fopen(p, "r");
    if (!f) return;
    while (s_nopen < MAXO && fgets(line, sizeof line, f)) {
        Open o;
        memset(&o, 0, sizeof o);
        if (sscanf(line, "%3s %d %15s %15s", o.proto, &o.port, o.ip, o.router) != 4 || o.port < 1 || o.port > 65535 ||
            (strcmp(o.proto, "TCP") && strcmp(o.proto, "UDP"))) continue;
        s_open[s_nopen++] = o;
    }
    fclose(f);
}
static int port_index(int port, const char *proto)
{
    for (int i = 0; i < s_nopen; i++)
        if (s_open[i].port == port && !strcmp(s_open[i].proto, proto) && !strcmp(s_open[i].router, s_gw.ctrl.host)) return i;
    return -1;
}
static int port_live(int port, const char *proto)
{
    for (int i = 0; i < s_nopen; i++) if (s_open[i].live && s_open[i].port == port && !strcmp(s_open[i].proto, proto)) return 1;
    return 0;
}
static void port_drop(int i) { s_open[i] = s_open[--s_nopen]; }
/* one port and protocol; the router's answer */
static int port_open(int port, const char *proto)
{
    int i = port_index(port, proto);
    if (i < 0) {
        if (s_nopen >= MAXO) return -1;
        i = s_nopen++;
    }
    memset(&s_open[i], 0, sizeof s_open[i]);
    s_open[i].port = port;
    snprintf(s_open[i].proto, sizeof s_open[i].proto, "%s", proto);
    snprintf(s_open[i].ip, sizeof s_open[i].ip, "%s", s_gw.local_ip);
    snprintf(s_open[i].router, sizeof s_open[i].router, "%.15s", s_gw.ctrl.host);
    ports_save();
    int r = add_mapping(port, proto, s_lease);
    if (r == -725 && s_lease) { s_lease = 0; r = add_mapping(port, proto, 0); }   /* only permanent leases */
    if (r > 0) s_open[i].live = 1;
    else if (r < -1) { port_drop(i); ports_save(); }      /* refused; with no answer (-1) it may be open all the same */
    return r;
}
/* at the start: what an earlier run left open. Only a rule that still points to that run's PC address is removed */
static void remove_left_ports(void)
{
    ports_load();
    if (!s_nopen) return;
    ee_log("network: %ld router ports were left open by an earlier game", (long)s_nopen);
    if (!discover(&s_gw)) { ee_log("network: no router answered: they are tried again at the next start"); return; }
    for (int i = s_nopen - 1; i >= 0 && !s_quit; i--) {
        if (strcmp(s_open[i].router, s_gw.ctrl.host)) continue;     /* another network: when that router is back */
        char ip[64];
        int has = mapping_client(s_open[i].port, s_open[i].proto, ip, sizeof ip);
        if (has == 0 || (has == 1 && strcmp(ip, s_open[i].ip)) || del_mapping(s_open[i].port, s_open[i].proto)) port_drop(i);
    }
    ports_save();
    s_gw.ok = 0;
}

/* the ports to forward: every port the game listens on, and the game's own 33334 / 33335 from the
   start (the game opens them only when the match starts, after the room) */
static int wanted_ports(int *ports)
{
    int n = hosting_ports(ports, MAXP - 2);
    static const int game[2] = { 33334, 33335 };
    for (int g = 0; g < 2; g++) {
        int have = 0;
        for (int i = 0; i < n; i++) if (ports[i] == game[g]) have = 1;
        if (!have) ports[n++] = game[g];
    }
    return n;
}

static void open_ports(void)
{
    static const char *const pr[2] = { "TCP", "UDP" };
    int ports[MAXP], np = wanted_ports(ports), nt = 0;
    for (int i = 0; i < np; i++) nt += !port_live(ports[i], "TCP") || !port_live(ports[i], "UDP");
    if (!nt || s_failed) return;
    if (!s_gw.ok && !discover(&s_gw)) {
        s_failed = 1;
        toast_show(L"Hosting: no router answered, so its port could not be opened automatically.",
                   L"Players on the internet may not reach you. Forward TCP and UDP 33334-33336 to this PC (see the README).", 16000);
        return;
    }
    ee_log("network: router control %s:%d%s (%s)", s_gw.ctrl.host, s_gw.ctrl.port, s_gw.ctrl.path, s_gw.service);
    int fail = 0, err = 0;
    for (int i = 0; i < np && !s_quit; i++)
        for (int j = 0; j < 2 && !s_quit; j++) {
            if (port_live(ports[i], pr[j])) continue;
            int r = port_open(ports[i], pr[j]);
            if (r <= 0) { fail++; err = -r; }
            ee_log("network: router port %s %d to this PC: %s (%d)", pr[j], ports[i], r > 0 ? "open" : r == -1 ? "no answer" : "refused", r);
        }
    s_mapped_at = ee_now();
    if (s_toasted && !fail) return;                  /* more ports later (the match started): no second notice */
    s_toasted = 1;
    char out[4096], ext[64] = { 0 };
    if (soap("GetExternalIPAddress", "", out, sizeof out) > 0) xml_tag(out, "NewExternalIPAddress", ext, sizeof ext);
    wchar_t l1[160], l2[160];
    if (!fail) {
        _snwprintf(l1, 160, L"Hosting: your router now forwards the game's ports to this PC.");
        if (ext[0] && private_ip(ext))
            _snwprintf(l2, 160, L"But the router is behind another router or your provider's network (CGNAT): internet players may not reach you.");
        else if (ext[0]) _snwprintf(l2, 160, L"Players can also join with Direct Connect: %S", ext);
        else l2[0] = 0;
    } else {
        s_failed = 1;
        _snwprintf(l1, 160, L"Hosting: the router refused to open the game's ports (UPnP error %d).", err);
        _snwprintf(l2, 160, L"Players on the internet may not reach you. Forward TCP and UDP 33334-33336 to %S (see the README).", s_gw.local_ip);
    }
    toast_show(l1, l2, 14000);
}
static void close_ports(void)
{
    for (int i = s_nopen - 1; i >= 0; i--) {
        if (strcmp(s_open[i].router, s_gw.ctrl.host)) continue;
        if (del_mapping(s_open[i].port, s_open[i].proto)) port_drop(i);
        else s_open[i].live = 0;             /* stays in the file for the next start */
    }
    ports_save();
    s_toasted = 0; s_failed = 0; s_gw.ok = 0;
}
/* the lease runs out after an hour. 1 = every port has a new one; otherwise the router is looked for again (it may
   have restarted at another address of its own) and asked once more */
static int renew_ports(void)
{
    int bad = 0, err = 0;
    for (int go = 0; go < 2; go++) {
        bad = 0;
        for (int i = 0; i < s_nopen && !s_quit; i++) {
            if (!s_open[i].live) continue;
            int r = add_mapping(s_open[i].port, s_open[i].proto, s_lease);
            if (r <= 0) { bad++; err = r; }
        }
        Gateway g;
        if (!bad || go || s_quit || !discover(&g) || strcmp(g.ctrl.host, s_gw.ctrl.host)) break;
        s_gw = g;
    }
    if (!bad) ee_log("network: router lease renewed");
    else ee_log("network: %d router ports were not renewed (%d): tried again in 5 minutes", bad, err);
    return !bad;
}

/* decides whether to forward the ports: after a moment of hosting (not for a quick look at the
   host screen), until a while after hosting ended. Runs on its own thread, twice a second, because
   the game's room screens do not redraw all the time. */
static DWORD WINAPI upnp_thread(void *arg)
{
    WSADATA wd;
    WSAStartup(MAKEWORD(2, 2), &wd);
    int active = 0, last_role = -1, last_sig = 0;
    double host_since = 0, host_gone = 0;
    remove_left_ports();
    for (;;) {
        WaitForSingleObject(s_wake, 500);
        if (s_quit) {
            if (active) close_ports();
            SetEvent(s_closed);
            return 0;
        }
        double now = ee_now();
        {   /* test: a file "eeplus_toast_test" next to the game shows a notice */
            char p[MAX_PATH];
            snprintf(p, sizeof p, "%s\\" EEP_FILE_PREFIX "toast_test", g_dir);
            if (GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES) {
                DeleteFileA(p);
                toast_show(L"Hosting: your router now forwards the game's ports to this PC.", L"Players can also join with Direct Connect: 203.0.113.7", 30000);
            }
        }
        int role = net_role();
        if (role != last_role) {
            ee_log("network: %s", role == 1 ? "this PC hosts a game" : role == 2 ? "this PC plays in someone else's game" :
                   role == 0 ? "single player, no network game" : "not known if this is a network game");
            if (role == 1) host_since = now;
            if (last_role == 1) host_gone = now;
            last_role = role;
        }
        if (!cfg_auto_port) continue;
        int want = active;
        if (role == 1 && now - host_since > 1500.0) want = 1;
        if (role != 1 && now - host_gone > 8000.0) want = 0;
        int pp[MAXP], np = hosting_ports(pp, MAXP), sig = np;
        for (int i = 0; i < np; i++) sig = sig * 31 + pp[i];
        if (want && (!active || sig != last_sig)) { open_ports(); active = 1; last_sig = sig; }
        else if (!want && active) { close_ports(); active = 0; last_sig = 0; }
        if (want && s_nopen && s_lease && now - s_mapped_at > 40 * 60 * 1000.0)      /* renew the lease */
            s_mapped_at = ee_now() - (renew_ports() ? 0 : 35 * 60 * 1000.0);
    }
    return 0;
}
/* the game closes (hook_exit): the thread closes the ports, for 3 seconds at most. What is left after that
   is removed at the next start */
void net_quit(void)
{
    if (!s_wake || !s_nopen || InterlockedExchange(&s_quit, 1)) return;
    SetEvent(s_wake);
    WaitForSingleObject(s_closed, 3000);
}

/* ------------------------------------------------------------------ multiplayer: the game's data check */
/* When a player joins, the host compares a number made from the game's files (the game's program at
   startup, 0x5382ca -> 0x919868): the byte sums of Low-Level Engine.dll, TCP Protocol.dll, every
   Data\Db\*.dat, the AI scripts and models, plus the archives' time stamps. A different number
   means "To join this game you need version ...". The last part of the version in the main menu
   is this number too. EE+'s menu and HUD files (Data\Db\dbui*.dat) only change the screen,
   never the game, but they are different for every HUD and screen size - so EE+ players
   with different sizes, or without EE+, could not join each other. Their byte sums are
   taken out of the number again; rules files (dbtechtree.dat for the Engineer) still count, so
   players with different rules are still kept apart. Both games do it alike; the code is checked. */
static DWORD byte_sum(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static BYTE buf[65536];
    DWORD sum = 0;
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
        for (size_t i = 0; i < n; i++) sum += buf[i];
    fclose(f);
    return sum;
}
/* 3.9.3: 1 if file a is file b with only the keys of the buttons changed (dbButtons.dat: a count, then 224-byte
   records; the key is the last 4 bytes of each) */
static int hotkeys_only(const char *a, const char *b)
{
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    int ok = fa && fb, i = 0, c1, c2;
    long pos = 0;
    while (ok) {
        c1 = fgetc(fa); c2 = fgetc(fb);
        if (c1 == EOF || c2 == EOF) { ok = c1 == c2 && pos > 4; break; }
        if (c1 != c2 && (pos < 4 || (pos - 4) % 224 < 220)) ok = 0;
        pos++; (void)i;
    }
    if (fa) fclose(fa);
    if (fb) fclose(fb);
    return ok;
}
static DWORD cs_delta(int *nfiles, int *norig)            /* what EE+'s menu and HUD files add to the number */
{
    DWORD delta = 0;
    char pat[MAX_PATH], p[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    *nfiles = *norig = 0;
    snprintf(pat, sizeof pat, "%s\\Data\\Db\\dbui*.dat", g_dir);
    if ((h = FindFirstFileA(pat, &fd)) != INVALID_HANDLE_VALUE) {
        do {
            snprintf(p, sizeof p, "%s\\Data\\Db\\%s", g_dir, fd.cFileName);
            delta += byte_sum(p);
            ++*nfiles;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    /* NeoEE brings its own dbuicontrols.dat (NeoEE players' number counts it): the installer keeps it in
       EEPlus-backup, and the check counts it as NeoEE would without EE+. (The GOG game has no such
       files of its own: anything kept there came from another mod and is not counted.) */
    {   /* 3.9.3: the launcher's hotkeys (Data\Db\dbButtons.dat): a copy of the game's own (or of the file another mod
           had put there) with only the unit commands' keys changed - checked byte by byte, then counted as before */
        char act[MAX_PATH], cur[MAX_PATH], base[MAX_PATH];
        snprintf(act, sizeof act, "%s\\" EEP_DIR "\\hotkeys\\active.txt", g_dir);
        snprintf(cur, sizeof cur, "%s\\Data\\Db\\dbButtons.dat", g_dir);
        snprintf(base, sizeof base, "%s\\" EEP_DIR "\\hotkeys\\dbbuttons.base.dat", g_dir);
        int base_loose = GetFileAttributesA(base) != INVALID_FILE_ATTRIBUTES;
        if (!base_loose) snprintf(base, sizeof base, "%s\\" EEP_DIR "\\hotkeys\\dbbuttons.original.dat", g_dir);
        if (GetFileAttributesA(act) != INVALID_FILE_ATTRIBUTES && hotkeys_only(cur, base)) {
            delta += byte_sum(cur) - (base_loose ? byte_sum(base) : 0);
            ++*nfiles;
        }
    }
    snprintf(pat, sizeof pat, "%s\\" EEP_BACKUP_DIR "\\files\\Data\\db\\dbui*.dat", g_dir);
    if (strstr(ee_regkey(), "\\Neo\\") && (h = FindFirstFileA(pat, &fd)) != INVALID_HANDLE_VALUE) {
        do {
            snprintf(p, sizeof p, "%s\\" EEP_BACKUP_DIR "\\files\\Data\\db\\%s", g_dir, fd.cFileName);
            delta -= byte_sum(p);
            ++*norig;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    return delta;
}
/* where the game keeps the number and makes it (NULL: the running program's places; the tests put their own) */
static const BYTE *s_cs_code;
static volatile DWORD *s_cs_number;
static DWORD s_cs_image = 0x51a000;          /* the exe is at least this big */
static const BYTE *cs_code(void) { return s_cs_code ? s_cs_code : (const BYTE *)(UINT_PTR)AT(0x5382ca); }
static volatile DWORD *cs_number(void) { return s_cs_number ? s_cs_number : (volatile DWORD *)(UINT_PTR)AT(0x919868); }
static void cs_stub(void);
/* the call there is EE+'s own: one that somebody else put there makes the number in a way EE+ does not know */
static int cs_ours(const BYTE *code) { return code[0] == 0xe8 && (DWORD)(UINT_PTR)code + 5 + *(const DWORD *)(code + 1) == (DWORD)(UINT_PTR)cs_stub; }
static int cs_build_ok(void)
{
    const BYTE *code = cs_code();
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    if (!code || !cs_number()) return 0;
    if (nt->OptionalHeader.ImageBase != 0x400000 || nt->OptionalHeader.SizeOfImage < s_cs_image || !ee_readable(code, 5)) return 0;
    return cs_ours(code) || (code[0] == 0xa3 && *(const DWORD *)(code + 1) == AT(0x919868));
}
int net_can_mark(void) { return cs_build_ok(); }    /* the larger limits are only set when the number can be marked */
/* 3.5: the number is put right where the game makes it (the plugin is loaded before that), so everything that
   reads it - the version text, NeoEE's dreXmod - sees the corrected number. The stub replaces the game's
   "mov [0x919868], eax" (5 bytes) with a call. */
DWORD eep_cs_delta __asm__("eep_cs_delta");
DWORD eep_cs_place __asm__("eep_cs_place");           /* where the number goes */
volatile LONG eep_cs_hits __asm__("eep_cs_hits");
__attribute__((naked)) static void cs_stub(void)
{
    __asm__ volatile("subl eep_cs_delta, %eax\n\t"
                     "pushl %ecx\n\t"
                     "movl eep_cs_place, %ecx\n\t"
                     "movl %eax, (%ecx)\n\t"
                     "popl %ecx\n\t"
                     "lock incl eep_cs_hits\n\t"
                     "ret");
}
void net_early(void)
{
    static int done;
    if (done++ || !cs_build_ok() || *cs_code() != 0xa3) return;
    int n, m;
    eep_cs_delta = cs_delta(&n, &m);
    if (!eep_cs_delta) return;
    BYTE *at = (BYTE *)(UINT_PTR)cs_code();
    DWORD old;
    eep_cs_place = (DWORD)(UINT_PTR)cs_number();
    if (!VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    at[0] = 0xe8;
    *(DWORD *)(at + 1) = (DWORD)cs_stub - (DWORD)(at + 5);
    VirtualProtect(at, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 5);
    ee_log("multiplayer: %d menu and HUD files are left out of the data check%s (from the start)", n, m ? " (the game's own counted instead)" : "");
}
static DWORD s_cs_written, s_cs_plain;    /* plain: without the limits' marker */
/* what follows the number in the version text; NULL: it already shows the number wanted */
static const char *after_number(const char *cur, const char *major, const char *want)
{
    if (!cur || strncmp(cur, major, 6)) return "";
    const char *rest = cur + 6;
    while (*rest >= '0' && *rest <= '9') rest++;
    return !strncmp(cur, want, strlen(want)) && rest - cur == (long)strlen(want) ? NULL : rest;
}
static void cs_version_text(void)
{
    /* the version text ("v2.00.", The Art of Conquest "v1.00.", + the number's low 13 bits) goes with every join request and is the
       version in the main menu: made again from the corrected number. Anything after the number stays
       (NeoEE's dreXmod adds " (dreXmod 3.4)"). */
    typedef void *(__attribute__((thiscall)) *assign_fn)(void *, const char *);
    typedef const char *(__attribute__((thiscall)) *text_fn)(void *);
    HMODULE lle = GetModuleHandleA("Low-Level Engine.dll");
    assign_fn assign = lle ? (assign_fn)GetProcAddress(lle, "??4UWideString@@QAEAAV0@PBD@Z") : NULL;
    text_fn text = lle ? (text_fn)GetProcAddress(lle, "??BUWideString@@QBEPBDXZ") : NULL;
    char want[16], ver[96];
    const char *major = PICK("v2.00.", "v1.00.");
    void *string = (void *)(UINT_PTR)AT(0x913260);
    if (!string) return;
    snprintf(want, sizeof want, "%s%04lu", major, (unsigned long)(s_cs_written & 0x1fff));
    const char *rest = after_number(text ? text(string) : NULL, major, want);
    if (!rest) return;                                        /* already right */
    snprintf(ver, sizeof ver, "%s%.70s", want, rest);
    if (assign) assign(string, ver);
    ee_log("multiplayer: data check %lu, version %s (without " EEP_NAME "'s menu and HUD files%s)", (unsigned long)s_cs_written, ver,
           s_cs_written == s_cs_plain ? "" : ", marked for the larger limits");
}
/* The number is the game's own minus what the menu and HUD files add, plus what the larger limits add (limits.c).
   The marker is only put here, never in net_early: at the start it is not known yet whether the limits can be set. */
static int s_cs_state;
static DWORD s_cs_delta, s_cs_last;
static void checksum_fix(void)
{
    if (s_cs_state < 0) return;
    if (!s_cs_state) {
        if (!cs_build_ok()) {
            s_cs_state = -1;
            ee_log("multiplayer: data check left as it is (another game build)");
            return;
        }
        int n, m;
        s_cs_delta = eep_cs_hits ? eep_cs_delta : cs_delta(&n, &m);
        s_cs_state = 1;
        if (!eep_cs_hits) ee_log("multiplayer: %d menu and HUD files are left out of the data check%s", n, m ? " (the game's own counted instead)" : "");
    }
    DWORD v = *cs_number();
    if (!v) return;
    if (v != s_cs_written) s_cs_plain = eep_cs_hits ? v : v - s_cs_delta;     /* a number fresh from the game */
    DWORD number = limits_number(s_cs_plain);
    if (!s_cs_delta && !s_cs_written && number == v) return;  /* nothing of EE+ is in it */
    if (v != number) { *cs_number() = number; s_cs_last = 0; }
    s_cs_written = number;
    if (GetTickCount() - s_cs_last < 1000) return;             /* then every second: the text still right? */
    s_cs_last = GetTickCount();
    cs_version_text();
}
/* settles the larger limits (final: a network game is near, so they are not waited for any more) and puts the
   number right before anything compares it */
static void net_settle(int final)
{
    limits_settle(final);
    lock();
    checksum_fix();
    unlock();
}

/* ------------------------------------------------------------------ every frame */
void net_poll(void)
{
    ee_exit_frame();
    limits_tick();
    lock();
    checksum_fix();
    unlock();
    if (cfg_auto_port < 0) {
        char ini[MAX_PATH];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        cfg_auto_port = GetPrivateProfileIntA("Network", "AutoOpenPort", 1, ini);
        GetPrivateProfileStringA("Network", "UPnPGateway", "", cfg_gateway, sizeof cfg_gateway, ini);
    }
    hook_network();
    if (!s_wake && (s_hooked_exe || s_hooked_plugin)) {
        s_closed = CreateEventA(NULL, TRUE, FALSE, NULL);
        s_wake = CreateEventA(NULL, FALSE, FALSE, NULL);
        HANDLE t = CreateThread(NULL, 0, upnp_thread, NULL, 0, NULL);
        if (t) CloseHandle(t);
    }
}
