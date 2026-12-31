/* The renderer's network part with net.c included as it is: the reader of router answers, the search for a router
   and its ports against a made-up router on 127.0.0.1, and the single player / host / join watch. The search's
   answers come from here (recvfrom and select are replaced for its sockets), so no network is needed. */
#define CINTERFACE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>
static char t_reply[2048];                   /* the one answer to a search; "" = none */
static const char *t_from = "127.0.0.1";     /* who sends it */
static int is_udp(SOCKET s) { int t = 0, n = sizeof t; return !getsockopt(s, SOL_SOCKET, SO_TYPE, (char *)&t, &n) && t == SOCK_DGRAM; }
static int t_select(int n, fd_set *r, fd_set *w, fd_set *e, const struct timeval *tv)
{
    if (!r || !r->fd_count || !is_udp(r->fd_array[0])) return select(n, r, w, e, tv);
    if (t_reply[0]) { r->fd_count = 1; return 1; }
    Sleep(50);
    r->fd_count = 0;
    return 0;
}
static int t_recvfrom(SOCKET s, char *b, int n, int f, struct sockaddr *a, int *al)
{
    struct sockaddr_in *in = (struct sockaddr_in *)a;
    int l = (int)strlen(t_reply);
    if (l > n) l = n;
    memcpy(b, t_reply, l);
    t_reply[0] = 0;
    if (in) { memset(in, 0, sizeof *in); in->sin_family = AF_INET; in->sin_addr.s_addr = inet_addr(t_from); *al = sizeof *in; }
    return l;
}
static int t_recv(SOCKET s, char *b, int n, int f) { return is_udp(s) ? t_recvfrom(s, b, n, f, NULL, NULL) : recv(s, b, n, f); }
#define select t_select
#define recvfrom t_recvfrom
#define recv t_recv
#include "../../src/renderer/net.c"
#undef select
#undef recvfrom
#undef recv
#include "../../src/renderer/limits.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
#include "limits_fake.h"

/* ---- the made-up router: it listens on every 127.x address */
enum { R_OK, R_404, R_SLOW, R_SILENT };
static struct {
    int port, how, gets, posts, other;       /* other: connections made to another address than 127.0.0.1 */
    char desc[2048], refuse[4], client[32];  /* refuse: the protocol it says no to; client: who has the ports ("" = no such entry) */
    int nadd, ndel; char add[32][16], del[32][16];
} R;
static void field(const char *b, const char *tag, char *v, int n) { v[0] = 0; xml_tag(b, tag, v, n); }
static DWORD WINAPI router_one(LPVOID p)
{
    SOCKET c = (SOCKET)(UINT_PTR)p;
    char b[8192];
    int n = 0, r;
    struct sockaddr_in me;
    int ml = sizeof me;
    getsockname(c, (struct sockaddr *)&me, &ml);
    if (me.sin_addr.s_addr != inet_addr("127.0.0.1")) R.other++;
    for (;;) {                                /* the head, then the body it announces */
        if ((r = recv(c, b + n, sizeof b - 1 - n, 0)) <= 0) break;
        n += r; b[n] = 0;
        char *h = strstr(b, "\r\n\r\n"), *cl = strstr(b, "Content-Length: ");
        if (h && (!cl || b + n >= h + 4 + atoi(cl + 16))) break;
    }
    b[n > 0 ? n : 0] = 0;
    char out[4096] = "", body[3000] = "", port[8], proto[8], key[16];
    int code = 200;
    if (!strncmp(b, "GET", 3)) { R.gets++; snprintf(body, sizeof body, "%s", R.desc); if (R.how == R_404) code = 404; }
    else if (n > 0) {
        R.posts++;
        field(b, "NewExternalPort", port, sizeof port); field(b, "NewProtocol", proto, sizeof proto);
        snprintf(key, sizeof key, "%s %s", proto, port);
        int err = 0;
        if (strstr(b, "#AddPortMapping")) { if (!strcmp(proto, R.refuse)) err = 718; else strcpy(R.add[R.nadd++ % 32], key); }
        else if (strstr(b, "#DeletePortMapping")) strcpy(R.del[R.ndel++ % 32], key);
        else if (strstr(b, "#GetSpecificPortMappingEntry")) {
            if (R.client[0]) snprintf(body, sizeof body, "<x><NewInternalClient>%s</NewInternalClient></x>", R.client); else err = 714;
        }
        if (err) { code = 500; snprintf(body, sizeof body, "<x><errorCode>%d</errorCode></x>", err); }
    }
    snprintf(out, sizeof out, "HTTP/1.1 %d X\r\nContent-Length: %d\r\n\r\n%s", code, (int)strlen(body), body);
    if (R.how == R_SILENT) Sleep(15000);
    else if (R.how == R_SLOW) for (int i = 0; i < 40 && out[i] && send(c, out + i, 1, 0) == 1; i++) Sleep(500);
    else send(c, out, (int)strlen(out), 0);
    closesocket(c);
    return 0;
}
static DWORD WINAPI router(LPVOID p)
{
    SOCKET c;
    while ((c = accept((SOCKET)(UINT_PTR)p, NULL, NULL)) != INVALID_SOCKET) CloseHandle(CreateThread(NULL, 0, router_one, (void *)(UINT_PTR)c, 0, NULL));
    return 0;
}
static void router_start(void)
{
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    int n = sizeof a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    bind(s, (struct sockaddr *)&a, sizeof a);
    listen(s, 20);
    getsockname(s, (struct sockaddr *)&a, &n);
    R.port = ntohs(a.sin_port);
    CloseHandle(CreateThread(NULL, 0, router, (void *)(UINT_PTR)s, 0, NULL));
}
static void router_reset(int how, const char *base, const char *control)
{
    int port = R.port;
    memset(&R, 0, sizeof R);
    R.port = port; R.how = how;
    snprintf(R.desc, sizeof R.desc, "<root>%s<service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>"
             "<controlURL>%s</controlURL></service></root>", base, control);
}
static int count(char k[32][16], int n, const char *what) { int c = 0; for (int i = 0; i < n && i < 32; i++) c += !strcmp(k[i], what); return c; }

/* ---- the search */
static double t_took;
static int search(const char *fmt, Gateway *g)
{
    snprintf(t_reply, sizeof t_reply, fmt, R.port, R.port, R.port);
    double t = ee_now();
    int r = discover(g);
    t_took = ee_now() - t;
    return r;
}
#define LOC "HTTP/1.1 200 OK\r\nLOCATION: http://127.0.0.1:%d/desc.xml\r\nST: x\r\n\r\n"
static void test_search(void)
{
    Gateway g;
    char many[2048] = "HTTP/1.1 200 OK\r\n", url[128];
    router_reset(R_OK, "", "/ctl");
    CHECK("an ordinary router's answer works", search(LOC, &g) && g.ok && !strcmp(g.ctrl.host, "127.0.0.1") && g.ctrl.port == R.port && !strcmp(g.ctrl.path, "/ctl"));
    router_reset(R_404, "", "/ctl");
    for (int i = 0; i < 12; i++) snprintf(many + strlen(many), sizeof many - strlen(many), "LOCATION: http://127.0.0.1:%d/%d.xml\r\n", R.port, i);
    CHECK("an answer with 12 addresses: no router", !search(many, &g));
    CHECK("  and at most one of them was asked", R.gets <= 1);
    router_reset(R_OK, "", "/ctl");
    CHECK("an answer that names another device is refused", !search("HTTP/1.1 200 OK\r\nLOCATION: http://127.0.0.2:%d/desc.xml\r\n\r\n", &g));
    CHECK("  and that device is not asked", R.gets == 0 && R.other == 0);
    router_reset(R_SLOW, "", "/ctl");
    CHECK("an answer sent a byte at a time: no router", !search(LOC, &g));
    CHECK("  and the search ends within its limit", t_took < 2500 + HTTP_MS + 1500);
    router_reset(R_SILENT, "", "/ctl");
    CHECK("no answer at all: no router", !search(LOC, &g));
    CHECK("  and the search ends within its limit", t_took < 2500 + HTTP_MS + 1500);

    snprintf(url, sizeof url, "<URLBase>http://127.0.0.1:%d/</URLBase>", R.port);
    router_reset(R_OK, url, "ctl");
    CHECK("URLBase with the router's own address works", search(LOC, &g) && !strcmp(g.ctrl.path, "/ctl"));
    snprintf(url, sizeof url, "<URLBase>http://127.0.0.2:%d/</URLBase>", R.port);
    router_reset(R_OK, url, "/ctl");
    CHECK("URLBase with another address is refused", !search(LOC, &g) && !g.ok && !g.ctrl.host[0]);
    CHECK("  and nothing is sent there", R.other == 0 && R.posts == 0);
    snprintf(url, sizeof url, "http://127.0.0.2:%d/ctl", R.port);
    router_reset(R_OK, "", url);
    CHECK("controlURL with another address is refused", !search(LOC, &g) && !g.ok && !g.ctrl.host[0]);
    CHECK("  and nothing is sent there", R.other == 0 && R.posts == 0);
    snprintf(url, sizeof url, "http://127.0.0.1:%d/ctl", R.port);
    router_reset(R_OK, "", url);
    CHECK("controlURL with the router's own address works", search(LOC, &g) && g.ok);

    Url dead = { "127.0.0.1", 1, "/" };
    char out[64] = "<errorCode>718</errorCode>";
    CHECK("a call without an answer leaves no old text", http(&dead, "GET", NULL, NULL, out, sizeof out, NULL) == 0 && !out[0]);
    SOCKET s[MAXA];
    int n = search_sockets(s, MAXA);
    CHECK("the search has a socket", n >= 1 && n <= MAXA);
    for (int i = 0; i < n; i++) closesocket(s[i]);
}

/* ---- the ports and their file */
static int file_has(const char *what)
{
    char p[MAX_PATH], b[2048];
    ports_file(p, sizeof p, "");
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    size_t n = fread(b, 1, sizeof b - 1, f);
    fclose(f);
    b[n] = 0;
    return strstr(b, what) != NULL;
}
static void game_dies(void) { memset(s_open, 0, sizeof s_open); s_nopen = 0; memset(&s_gw, 0, sizeof s_gw); s_failed = s_toasted = 0; }
static void leave_open(const char *refuse)
{
    router_reset(R_OK, "", "/ctl");
    strcpy(R.refuse, refuse);
    game_dies();
    open_ports();
    game_dies();
    strcpy(R.client, "127.0.0.1");
    R.nadd = R.ndel = 0;
}
static void test_ports(void)
{
    char t[MAX_PATH], p[MAX_PATH];
    GetTempPathA(sizeof t, t);
    snprintf(g_dir, sizeof g_dir, "%seep_test_net_%lu", t, GetCurrentProcessId());
    CreateDirectoryA(g_dir, NULL);
    snprintf(p, sizeof p, "%s\\" EEP_DIR, g_dir);
    CreateDirectoryA(p, NULL);
    snprintf(cfg_gateway, sizeof cfg_gateway, "http://127.0.0.1:%d/desc.xml", R.port);

    leave_open("");
    CHECK("open ports are in the file", file_has("TCP 33334") && file_has("UDP 33334") && file_has("TCP 33335") && file_has("UDP 33335"));
    remove_left_ports();
    CHECK("the next start removes them", R.ndel == 4 && count(R.del, 4, "TCP 33334") && count(R.del, 4, "UDP 33335"));
    CHECK("  and the file is gone", !file_has(""));
    leave_open("UDP");
    CHECK("only TCP was opened: only TCP is in the file", file_has("TCP 33334") && !file_has("UDP"));
    remove_left_ports();
    CHECK("  and it is removed at the next start", R.ndel == 2 && count(R.del, 2, "TCP 33334") && count(R.del, 2, "TCP 33335") && !file_has(""));
    leave_open("TCP");
    CHECK("only UDP was opened: only UDP is in the file", file_has("UDP 33334") && !file_has("TCP"));
    remove_left_ports();
    CHECK("  and it is removed at the next start", R.ndel == 2 && count(R.del, 2, "UDP 33334") && count(R.del, 2, "UDP 33335") && !file_has(""));
    leave_open("");
    strcpy(R.client, "192.168.7.7");
    remove_left_ports();
    CHECK("a port that another PC has now is not touched", R.ndel == 0 && !file_has(""));
    leave_open("");
    snprintf(cfg_gateway, sizeof cfg_gateway, "http://127.0.0.1:1/desc.xml");
    remove_left_ports();
    CHECK("no router: the ports stay in the file", file_has("TCP 33334") && file_has("UDP 33335"));
    snprintf(cfg_gateway, sizeof cfg_gateway, "http://127.0.0.1:%d/desc.xml", R.port);
    game_dies();
    remove_left_ports();

    router_reset(R_OK, "", "/ctl");
    game_dies();
    open_ports();
    CHECK("the lease is renewed", renew_ports() == 1);
    strcpy(R.refuse, "UDP");
    CHECK("a refused renewal is noticed", renew_ports() == 0);
    R.ndel = 0;
    close_ports();
    CHECK("the end of hosting closes the ports", R.ndel == 4 && !s_nopen && !file_has(""));

    /* the game is closed while it hosts */
    router_reset(R_OK, "", "/ctl");
    game_dies();
    cfg_auto_port = 1; s_mode = 2;
    add_sock(7, K_LISTEN, 33334, 0);
    s_closed = CreateEventA(NULL, TRUE, FALSE, NULL);
    s_wake = CreateEventA(NULL, FALSE, FALSE, NULL);
    CloseHandle(CreateThread(NULL, 0, upnp_thread, NULL, 0, NULL));
    for (int i = 0; i < 100 && R.nadd < 4; i++) Sleep(100);
    CHECK("hosting opens the ports", R.nadd == 4);
    Sleep(500);
    double q = ee_now();
    net_quit();
    CHECK("closing the game while hosting closes them, within 3 seconds", R.ndel == 4 && !file_has("") && ee_now() - q < 3500);
    cfg_gateway[0] = 0;
    RemoveDirectoryA(p);
    snprintf(p, sizeof p, "%s\\" EEP_LOG, g_dir);
    DeleteFileA(p);
    RemoveDirectoryA(g_dir);
}

/* ---- single player, host, join */
static int t_called;
static int __attribute__((thiscall)) f_sp(void *t, DWORD a, DWORD b) { t_called = 1; return 10 + (int)a; }
static int __attribute__((thiscall)) f_host(void *t, DWORD a, DWORD b) { t_called = 2; return 20 + (int)a; }
static int __attribute__((thiscall)) f_join(void *t, DWORD a, DWORD b) { t_called = 3; return 30 + (int)a; }
static void test_roles(void)
{
    static void *table[3];
    table[0] = f_sp; table[1] = f_host; table[2] = f_join;
    DWORD slot[3], fn[3], other[3];
    for (int i = 0; i < 3; i++) { slot[i] = (DWORD)(UINT_PTR)&table[i]; other[i] = fn[i] = (DWORD)(UINT_PTR)table[i]; }
    act_fn *call = (act_fn *)table;
    s_exe_seen = 1;
    CHECK("before anything is seen the role is not known", net_role() == -1);
    other[1]++;
    CHECK("another build's table is left alone", !watch_modes(slot, other) && table[0] == (void *)f_sp && table[2] == (void *)f_join);
    CHECK("the expected table is watched", watch_modes(slot, fn) && table[0] != (void *)f_sp);
    CHECK("single player: the game's own function runs", call[0](NULL, 1, 2) == 11 && t_called == 1);
    CHECK("  and the role is single player", net_role() == 0);
    add_sock(1, K_LISTEN, 33334, 0);
    CHECK("  also with the game's own little server", net_role() == 0);
    CHECK("host: the game's own function runs", call[1](NULL, 1, 2) == 21 && t_called == 2);
    CHECK("  and the role is host", net_role() == 1);
    s_nsock = 0;
    CHECK("join: the game's own function runs", call[2](NULL, 1, 2) == 31 && t_called == 3);
    add_sock(2, K_OUT, 33334, 0);
    CHECK("  and the role is client", net_role() == 2);
    s_nsock = 0;
    call[0](NULL, 0, 0);
    CHECK("single player again right after a network game", net_role() == 0);
    add_sock(3, K_OUT, 15000, 1);
    CHECK("a lobby connection: not certain to be single player", net_role() == -1);
    s_nsock = 0;
    call[0](NULL, 0, 0);
    s_exe_seen = 0;
    CHECK("connections that cannot be watched: not known", net_role() == -1);
    s_exe_seen = 1; s_hooked_plugin = 1;
    CHECK("  nor those of the game's network plugin: not known", net_role() == -1);
    s_plugin_seen = 1;
    CHECK("both are watched: single player", net_role() == 0);
    for (int i = 0; i <= MAXS; i++) add_sock(1000 + i, K_LISTEN, 0, 0);
    CHECK("more connections than the table holds: not known", net_role() == -1);
    s_nsock = 0; s_lost = 0;
}

/* ---- the data check number with the larger limits */
static BYTE t_cs_code[8] = { 0xa3, 0x68, 0x98, 0x91, 0x00 };
static DWORD t_number;
static void cs_fresh(void) { s_cs_state = 0; s_cs_written = s_cs_plain = s_cs_delta = s_cs_last = 0; eep_cs_hits = 0; eep_cs_delta = 0; }
static DWORD max_now(void) { return rec(26)[5]; }
static void test_data_check(void)
{
    char p[MAX_PATH], db[MAX_PATH];
    s_cs_code = t_cs_code; s_cs_number = &t_number; s_cs_image = 0;
    test_folder();
    fake_game(0); cs_fresh(); t_number = 1000000;
    net_settle(0);
    CHECK("switch off: the data check number is today's", t_number == 1000000);
    fake_game(1); cs_fresh(); t_number = 1000000;
    checksum_fix();
    CHECK("not settled: no marker", t_number == 1000000);
    limits_settle(0); checksum_fix(); checksum_fix();
    CHECK("both limits set: the number is marked once, also without menu files", t_number == 1000000 + LIMITS_MARK);
    t_number = 2000000; checksum_fix();
    CHECK("  also when the game makes its number again", t_number == 2000000 + LIMITS_MARK);
    fake_game(1); cs_fresh(); eep_cs_hits = 1; eep_cs_delta = 10; t_number = 999990;
    limits_settle(0); checksum_fix(); checksum_fix();
    CHECK("put right at the start: the marker comes on top", t_number == 999990 + LIMITS_MARK);
    snprintf(db, sizeof db, "%s\\Data", g_dir); CreateDirectoryA(db, NULL);
    snprintf(db, sizeof db, "%s\\Data\\Db", g_dir); CreateDirectoryA(db, NULL);
    snprintf(p, sizeof p, "%s\\dbui_t.dat", db);
    FILE *f = fopen(p, "wb"); fputc(10, f); fclose(f);
    fake_game(1); cs_fresh(); t_number = 1000000;
    limits_settle(0); checksum_fix(); checksum_fix();
    CHECK("with menu files: they are taken out and the marker added", t_number == 1000000 - 10 + LIMITS_MARK);
    DeleteFileA(p);
    RemoveDirectoryA(db);
    snprintf(db, sizeof db, "%s\\Data", g_dir); RemoveDirectoryA(db);

    fake_game(1); cs_fresh(); t_number = 1000000;
    mode_seen(1);
    CHECK("single player does not force it", limits_number(5) == 5);
    mode_seen(2);
    CHECK("hosting settles the limits and the number first", max_now() == 2000 && t_number == 1000000 + LIMITS_MARK);
    fake_game(1); cs_fresh(); t_number = 1000000; t_begin = t_end = 0;
    mode_seen(3);
    CHECK("joining without the table: no effect and no marker", t_number == 1000000 && limits_settle(0) == LIM_NONE);
    fake_game(1); cs_fresh(); t_number = 1000000; t_stuck = &rec(22)[4]; t_once = &rec(26)[5];
    mode_seen(2);
    CHECK("half set: the number matches nobody", t_number >= 0xe0000000u);
    test_folder_gone();
    g_dir[0] = 0;
}

int main(void)
{
    Url u;
    char v[32], tiny[4];
    WSADATA wd;
    WSAStartup(MAKEWORD(2, 2), &wd);
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);         /* the log's lock, as in the game */
    setvbuf(stdout, NULL, _IONBF, 0);
    CHECK("host, port and path", parse_url("http://192.168.1.1:49000/root.xml", &u) && !strcmp(u.host, "192.168.1.1") && u.port == 49000 && !strcmp(u.path, "/root.xml"));
    CHECK("no port is 80, no path is /", parse_url("http://router", &u) && u.port == 80 && !strcmp(u.path, "/"));
    CHECK("https is refused", !parse_url("https://router/", &u));
    CHECK("no host is refused", !parse_url("http:///x", &u));
    CHECK("port 0 is refused", !parse_url("http://router:0/", &u));
    CHECK("a line break is refused", !parse_url("http://router/a\r\nX: y", &u));
    char lng[400] = "http://";
    memset(lng + 7, 'a', 300); lng[307] = 0;
    CHECK("a host that is too long is refused", !parse_url(lng, &u));

    const char *reply = "<s:Body><u:R><NewExternalIPAddress> 203.0.113.7 </NewExternalIPAddress></u:R></s:Body>";
    CHECK("the address is read, without the spaces", xml_tag(reply, "NewExternalIPAddress", v, sizeof v) && !strcmp(v, "203.0.113.7"));
    CHECK("a tag with a namespace is read", xml_tag("<a><s:Code>718</s:Code></a>", "Code", v, sizeof v) && !strcmp(v, "718"));
    CHECK("a missing tag gives nothing", !xml_tag(reply, "errorCode", v, sizeof v));
    CHECK("a tag that never closes gives nothing", !xml_tag("<a><Code>718", "Code", v, sizeof v));
    CHECK("a long value is cut to the space there is", xml_tag(reply, "NewExternalIPAddress", tiny, sizeof tiny) && strlen(tiny) < sizeof tiny);
    CHECK("home addresses are private", private_ip("192.168.0.2") && private_ip("10.1.2.3") && private_ip("172.16.0.1"));
    CHECK("a public address is not", !private_ip("203.0.113.7"));
    char line[64] = "join with 203.0.113.7, v3.10.0 or 10.0.0.12";
    hide_addresses(line);
    CHECK("addresses are hidden in the log", !strcmp(line, "join with x.x.x.x, v3.10.0 or x.x.x.x"));

    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bm = NULL;
    int w, h;
    CHECK("the notice's picture is in no device context any more", toast_pixels(1, L"one", L"two", &w, &h, dc, &bm) && bm && GetCurrentObject(dc, OBJ_BITMAP) != bm);
    DeleteObject(bm); DeleteDC(dc);

    test_roles();
    router_start();
    test_search();
    test_ports();
    test_data_check();
    return g_failed;
}
