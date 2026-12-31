/* EE+ 3.9.8: game modes (Fast Start, Nomad, Regicide).
   The game's random map scripts (Data\Random Map Scripts\*.rmv) place each player's starting units: every map
   includes "Common\Common Initial Units" or "Common\Tourney Common Initial Units". With a mode chosen, EE+
   gives the map generator the mode's own file instead (EEPlus\modes\<mode>\<that name>.rmv), so any map gets the
   mode's start. The files are read through fopen / CreateFileA of the game and its engine DLL. */
#include "canvas.h"
#include "game.h"
#include "engineer.h"     /* 3.13.0: the Engineer, a rule of one match */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int s_note_pending;                    /* 3.9.9: the mode's rule is still to be shown (once per match) */
static int s_used;                            /* the match's map read the mode's starting units */
int g_mode;                                   /* 0 Standard, 1 Fast Start, 2 Nomad, 3 Regicide (the match's mode) */
static const char *MODE_DIR[4] = { "", "FastStart", "Nomad", "Regicide" };

typedef FILE *(__cdecl *fopen_fn)(const char *, const char *);
typedef HANDLE(WINAPI *cfa_fn)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static fopen_fn real_fopen;
static cfa_fn real_CreateFileA;

/* The mode belongs to the one match started with it. */
enum { L_NONE, L_STARTED, L_MATCH, L_LEFT };   /* Start was pressed / its match runs / that match is gone from the
                                                  screen: a restart brings it back, anything else ends the mode */
static int s_life, s_test;                    /* s_test: [Debug] ModeTest, a mode without the setup screen */
static int allowed(void) { int r = net_role(); return r == 0 || (s_test && r < 0); }   /* single player, for certain */

/* the mode's copy of a starting-units script, or NULL */
static const char *redirect(const char *path, char *buf, size_t n)
{
    if (!path || g_mode <= 0 || g_mode > 3 || !allowed()) return NULL;
    const char *rms = strstr(path, "Random Map Scripts");
    if (!rms) { const char *l = path; (void)l; return NULL; }
    const char *base = strrchr(path, '\\');
    base = base ? base + 1 : path;
    if (_stricmp(base, "Common Initial Units.rmv") && _stricmp(base, "Tourney Common Initial Units.rmv")) return NULL;
    snprintf(buf, n, "%s\\" EEP_DIR "\\modes\\%s\\%s", g_dir, MODE_DIR[g_mode], base);
    if (GetFileAttributesA(buf) == INVALID_FILE_ATTRIBUTES) return NULL;
    s_used = 1;
    return buf;
}
static int dbg_all;
static void note(const char *what, const char *path, const char *to)
{
    static int n;
    if (path && (strstr(path, ".rmv") || (dbg_all && !strstr(path, ".sst") && !strstr(path, ".SST"))) && n < 3000) { n++; ee_log("modes: %s %s%s%s", what, path, to ? " -> " : "", to ? to : ""); }
}
static FILE *__cdecl my_fopen(const char *p, const char *m);
static void patch_generator(void)               /* the map generator plugin (Default.dll, "UseMapGenerator"): the game
                                                   loads it for each use, so it is watched each time it is loaded */
{
    static HMODULE last;
    HMODULE g = GetModuleHandleA("Default.dll");
    if (!g) return;
    int n = ee_patch_iat(g, "MSVCRT.dll", "fopen", (void *)my_fopen) + ee_patch_iat(g, "msvcrt.dll", "fopen", (void *)my_fopen);
    if (g != last && n) { last = g; ee_log("modes: map generator watched"); }
}
typedef HMODULE(WINAPI *llx_fn)(LPCSTR, HANDLE, DWORD);
static llx_fn real_LoadLibraryExA;
static HMODULE WINAPI my_LoadLibraryExA(LPCSTR name, HANDLE f, DWORD fl)
{
    HMODULE h = real_LoadLibraryExA(name, f, fl);
    if (dbg_all) ee_log("modes: LoadLibraryExA %s", name ? name : "?");
    if (h) patch_generator();
    return h;
}
typedef HMODULE(WINAPI *lla_fn)(LPCSTR);
static lla_fn real_LoadLibraryA;
static HMODULE WINAPI my_LoadLibraryA(LPCSTR name)
{
    HMODULE h = real_LoadLibraryA(name);
    if (dbg_all) ee_log("modes: LoadLibraryA %s", name ? name : "?");
    if (h && name) {
        const char *b = strrchr(name, '\\');
        b = b ? b + 1 : name;
        if (!_stricmp(b, "Default.dll") || !_stricmp(b, "Default")) patch_generator();
    }
    return h;
}
static FILE *__cdecl my_fopen(const char *p, const char *m)
{
    if (p && strstr(p, ".rmv")) patch_generator();
    char b[MAX_PATH];
    const char *r = redirect(p, b, sizeof b);
    note("fopen", p, r);
    return real_fopen(r ? r : p, m);
}
static HANDLE WINAPI my_CreateFileA(LPCSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)
{
    char b[MAX_PATH];
    const char *r = redirect(p, b, sizeof b);
    note("CreateFileA", p, r);
    return real_CreateFileA(r ? r : p, a, s, sa, c, f, t);
}

static void modes_ui_init(void);
void modes_init(void)
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    if (!GetPrivateProfileIntA("Modes", "Enabled", 1, ini)) return;
    HMODULE crt = GetModuleHandleA("msvcrt.dll"), k32 = GetModuleHandleA("kernel32.dll");
    real_fopen = (fopen_fn)GetProcAddress(crt, "fopen");
    real_CreateFileA = (cfa_fn)GetProcAddress(k32, "CreateFileA");
    HMODULE exe = GetModuleHandleA(NULL), lle = GetModuleHandleA("Low-Level Engine.dll");
    int n = ee_patch_iat(exe, "msvcrt.dll", "fopen", (void *)my_fopen) + ee_patch_iat(lle, "MSVCRT.dll", "fopen", (void *)my_fopen) +
            ee_patch_iat(exe, "kernel32.dll", "CreateFileA", (void *)my_CreateFileA) + ee_patch_iat(lle, "KERNEL32.dll", "CreateFileA", (void *)my_CreateFileA);
    real_LoadLibraryA = (lla_fn)GetProcAddress(k32, "LoadLibraryA");
    n += ee_patch_iat(exe, "kernel32.dll", "LoadLibraryA", (void *)my_LoadLibraryA) + ee_patch_iat(lle, "KERNEL32.dll", "LoadLibraryA", (void *)my_LoadLibraryA);
    real_LoadLibraryExA = (llx_fn)GetProcAddress(k32, "LoadLibraryExA");
    n += ee_patch_iat(lle, "KERNEL32.dll", "LoadLibraryExA", (void *)my_LoadLibraryExA);
    patch_generator();
    modes_ui_init();
    g_mode = GetPrivateProfileIntA("Debug", "ModeTest", 0, ini);         /* tests: a mode without the setup screen */
    s_test = g_mode > 0;
    dbg_all = GetPrivateProfileIntA("Debug", "ModesTrace", 0, ini);
    ee_log("modes: %d file functions watched, mode %d", n, g_mode);
}

/* ------------------------------------------------------------------ Regicide: a fallen king puts his player out */
/* Each player's king is the hero his starting units bring (the only hero in the first seconds of the match).
   When he is gone from his player's units (dead, or converted), that player resigns: the game's own resign
   (0x5d05cc, the in-game menu's Resign: an EEMResign message, ctor 0x5d125d, sent through the message
   dispatcher at 0x91984c, vtable +0x18, to everyone) - so in an online game every PC sees the same thing.
   This PC resigns for its own player; in single player also for the computer players. */
#include "army.h"
static struct { BYTE *unit; int state; } s_king[9];       /* state 0 none yet, 1 alive, 2 fallen (resigned) */
static double s_reg_start = -1, s_reg_last = -1;

/* AT() of each of n places; 0 when the running program's is not known */
static int places(const DWORD *ee, DWORD *at, int n)
{
    for (int i = 0; i < n; i++) if (!(at[i] = AT(ee[i]))) return 0;
    return 1;
}
static BYTE *player_obj(int p)
{
    if (!ee_readable((void *)(EE_PLAYERS + 4 * p), 4)) return NULL;
    BYTE *pl = *(BYTE **)(EE_PLAYERS + 4 * p);
    return ee_readable(pl, 0x454) ? pl : NULL;
}
/* the player's living hero; with want set, only that unit */
static BYTE *find_hero(BYTE *pl, BYTE *want)
{
    int guard = 0;
    for (BYTE *e = *(BYTE **)(pl + 0x450); e && guard < 20000; e = *(BYTE **)(e + 0x0c), guard++) {
        if (!ee_readable(e, 0x40)) break;
        BYTE *u = *(BYTE **)(e + 0x30), *t = *(BYTE **)(e + 0x2c);
        if (!u || *(int *)(e + 0x3c) <= 0 || !*(DWORD *)(e + 0x14) || !ee_readable(t + EE_TYPE_ID, 4)) continue;
        if (want) { if (u == want) return u; continue; }
        if (army_group(*(int *)(t + EE_TYPE_ID)) == 10) return u;
    }
    return NULL;
}
static int s_resign = -1, s_steps = -1;          /* what the two checks below found (-1: not looked yet) */
static int resign_ok(void)
{
    static const DWORD EE[5] = { 0x5d05cc, 0x5d05da, 0x5d05e3, 0x5d05e5, 0x5d125d };
    if (s_resign < 0) {
        DWORD at[5];                                      /* push 10; call new; ...; call 0x5d125d; mov ecx,[0x91984c] */
        int ok = places(EE, at, 5);
        const BYTE *c = ok ? (const BYTE *)(UINT_PTR)at[0] : NULL;
        ok = ok && c[0] == 0x6a && c[1] == 0x10 && c[2] == 0xe8;
        ok = ok && *(const BYTE *)(UINT_PTR)at[1] == 0xe8 && *(const BYTE *)(UINT_PTR)at[2] == 0x8b;
        ok = ok && *(const DWORD *)(UINT_PTR)at[3] == EE_DISPATCH && *(const BYTE *)(UINT_PTR)at[4] == 0x8b;
        if (!ok) ee_log("modes: the resign call is not in this game build (Regicide is off)");
        s_resign = ok;
    }
    return s_resign;
}
/* the steps of the resign handler this PC repeats for a computer player */
static int resign_steps_ok(void)
{
    static const DWORD EE[5] = { 0x4bb95d, 0x4bb950, 0x52e2b7, 0x55bcea, 0x918300 };
    if (s_steps < 0) {
        DWORD at[5];                                      /* push [esi+45c]; mov ecx,edi; push 0; call 0x52e2b7; push 2; mov ecx,esi; call 0x55bcea */
        int ok = places(EE, at, 5);
        const BYTE *c = ok ? (const BYTE *)(UINT_PTR)at[0] : NULL;
        ok = ok && c[0] == 0xff && c[1] == 0xb6 && *(const DWORD *)(c + 2) == 0x45c;
        ok = ok && c[0xa] == 0xe8 && c[0xf] == 0x6a && c[0x10] == 2;
        ok = ok && c[0x13] == 0xe8 && *(const BYTE *)(UINT_PTR)at[1] == 0x80;
        if (!ok) ee_log("modes: the resign steps are not in this game build");
        s_steps = ok;
    }
    return s_steps;
}
/* a computer player in single player: what the resign message does for its sender (0x4bb939..0x4bb970), done
   here for that player (the message itself always carries this PC's player) */
static void resign_computer(int p)
{
    BYTE *pl = player_obj(p);
    if (!resign_steps_ok() || !pl || !ee_readable(pl, 0x468) || pl[0x467]) return;
    typedef void (__attribute__((thiscall)) *a_fn)(void *, int, int);
    typedef void (__attribute__((thiscall)) *b_fn)(void *, int);
    ((a_fn)(UINT_PTR)AT(0x52e2b7))((void *)(UINT_PTR)EE_GAME, 0, *(int *)(pl + 0x45c));
    ((b_fn)(UINT_PTR)AT(0x55bcea))(pl, 2);
    ee_log("modes: Regicide: computer player %d is out (his king fell)", p);
}
static void resign(int p, int me)
{
    if (p != me) { resign_computer(p); return; }
    if (!resign_ok()) return;
    typedef void *(__cdecl *new_fn)(unsigned);
    typedef void (__attribute__((thiscall)) *ctor_fn)(void *);
    typedef void (__attribute__((thiscall)) *send_fn)(void *, void *, int);
    if (!AT(0x683718)) return;
    BYTE *m = ((new_fn)(UINT_PTR)AT(0x683718))(0x10);
    if (!m) return;
    ((ctor_fn)(UINT_PTR)AT(0x5d125d))(m);
    void *disp = *(void **)EE_DISPATCH;
    if (!ee_readable(disp, 4)) return;
    ((send_fn)(*(void ***)disp)[6])(disp, m, 0xff);
    ee_log("modes: Regicide: player %d resigns (his king fell)", p);
}

static void mode_off(const char *why)
{
    if (g_mode) ee_log("modes: mode %d is off (%s)", g_mode, why);
    g_mode = 0; s_life = L_NONE; s_test = 0; s_note_pending = 0;
    s_reg_start = -1; memset(s_king, 0, sizeof s_king);
    eng_end();
}
void modes_match_over(void) { if (s_life != L_STARTED) mode_off("the match is over"); }     /* graphs.c: the game's statistics opened */

/* the mode's match: found after Start, kept over a restart, over at anything else */
static BYTE *s_world;                                     /* the match's world and its last game time */
static double s_world_ms, s_start_ms = -1, s_left_t;
static int s_left_frames;
static double world_ms(BYTE **w)
{
    *w = *(BYTE **)EE_WORLD;
    return ee_readable(*w, 0xd4) ? *(float *)(*w + 0x94) : -1;
}
static void mode_life(int in)
{
    BYTE *w;
    double ms = world_ms(&w);
    if (s_life == L_MATCH) {
        if (w == s_world && ms >= s_world_ms - 2000.0 && ms < s_world_ms + 60000.0) { s_world_ms = ms; return; }
        s_life = L_LEFT; s_left_t = ee_now(); s_left_frames = 0; s_start_ms = -1;
    }
    if ((s_life == L_STARTED || s_life == L_LEFT) && in && ms >= 0 && ms != s_start_ms) {
        /* a match that does not begin at its start is a loaded game, not the one started with the mode */
        if (ms > PICK(10000.0, 60000.0)) { mode_off("another match"); return; }
        s_life = L_MATCH; s_world = w; s_world_ms = ms;
        eng_match();
        s_reg_start = -1;
        return;
    }
    if (s_life == L_LEFT && ++s_left_frames > 300 && ee_now() - s_left_t > 15000.0) mode_off("the match is over");
}

/* the match of a mode or of the Engineer: followed, and ended when this is no longer single player. 0: not on the screen */
static int special_match(int in)
{
    if (g_mode > 0 && !s_test && !allowed()) mode_off("not a single-player match");
    if (g_mode > 0 && s_test && net_role() > 0) mode_off("a network game");
    if (eng_on() && net_role() > 0) mode_off("a network game");
    if ((g_mode <= 0 && !eng_on()) || s_life == L_NONE) return in;
    mode_life(in);
    return s_life == L_MATCH ? in : 0;
}
static const wchar_t *MODE_NOTE[4][2] = { { L"", L"" }, { L"FAST START", L"Your town is already built." },
    { L"NOMAD", L"No Town Center: find a good place and build one." }, { L"REGICIDE", L"Protect your king. If he falls, you are out." } };
/* the rule, once, when the match begins. The Art of Conquest's maps of planets (and Mars) bring their own starting
   units, so no mode fits them: said, and the match is an ordinary one */
static void rule_note(void)
{
    s_note_pending = 0;
    if (ON_AOC && !s_used) {
        toast_show(L"This map has its own start", L"The mode you chose has no effect on it.", 10000);
        mode_off("the map has its own starting units");
        return;
    }
    toast_show(MODE_NOTE[g_mode][0], MODE_NOTE[g_mode][1], 10000);
}
void modes_frame(void)                                    /* every frame, on the game's thread (Flip) */
{
    int in = mi_in_match();
    cp_frame(in);    /* 3.10 */
    in = special_match(in);
    if (in && s_note_pending && g_mode > 0 && g_mode < 4) rule_note();
    if (g_mode != 3) return;
    if (!in) return;                                      /* also a long pause: the kings are kept */
    BYTE *w = *(BYTE **)EE_WORLD;
    if (!ee_readable(w, 0xd4)) return;
    double ms = *(float *)(w + 0x94);
    if (s_reg_start < 0 || ms < s_reg_last - 1000.0) { s_reg_start = ms; memset(s_king, 0, sizeof s_king); }
    if (ms - s_reg_last < 500.0 && ms >= s_reg_last) return;
    s_reg_last = ms;
    int me = *(int *)EE_ME, sp = net_role() == 0;
    static int test = -1;                                  /* [Debug] RegicideTest=n: player n's king "falls" at 20 s */
    if (test < 0) { char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir); test = GetPrivateProfileIntA("Debug", "RegicideTest", 0, ini); }
    for (int p = 1; p < 9; p++) {
        BYTE *pl = player_obj(p);
        if (!pl) continue;
        if (s_king[p].state == 0) {
            if (ms - s_reg_start > 15000.0 || ms > 20000.0) { s_king[p].state = 3; continue; }   /* no king: a loaded game */
            BYTE *k = find_hero(pl, NULL);
            if (k) { s_king[p].unit = k; s_king[p].state = 1; ee_log("modes: Regicide: player %d's king found", p); }
            continue;
        }
        if (s_king[p].state != 1) continue;
        int fell = !find_hero(pl, s_king[p].unit) || (test == p && ms > 20000.0);
        if (!fell) continue;
        s_king[p].state = 2;
        if (p == me) {
            toast_show(L"Your king has fallen", L"Regicide: you are out of this match", 8000);
            resign(p, me);
        } else {
            wchar_t l2[64];
            _snwprintf(l2, 64, L"Player %d is out of this match", p);
            toast_show(L"A king has fallen", l2, 6000);
            if (sp) resign(p, me);
        }
    }
}

/* ------------------------------------------------------------------ the Mode list on the game setup screen */
/* Drawn by EE+ under the game's own "Game Unit Limit" (found by its label as the game draws it), after
   the text of that DC session: over the screen, under the cursor. The host (or the single player) picks; the
   choice is kept in eeplus_renderer.ini [Modes] Choice and used when the game is started from this screen
   (Start: EEUIELEStart). 3.9.8: single player only - in a network game every PC makes the map itself, so all
   of them need the same mode; until the host can tell the others, the list says so and Standard is used. */
static const wchar_t *MODE_NAME[4] = { L"Standard", L"Fast Start", L"Nomad", L"Regicide" };
static const wchar_t *MODE_RULE[4][2] = {
    { L"", L"" },
    { L"Your town is already built: three houses", L"and a barracks next to your Capitol." },
    { L"No Capitol, no Town Center: your citizens", L"start spread out. Settle where you like." },
    { L"Every player starts with a king (a hero).", L"If your king falls, you are out." } };
static int s_choice = -1, s_open_list, s_ctx;          /* s_ctx: 0 closed, 1 single player, 2 host, 3 client */
static int s_random;                                      /* "Random Map" is the game type on the screen */
static DWORD s_lbl_frame;
static double s_lbl_t;                                   /* when the label was last drawn */
static RECT s_lbl, s_lbl_prev;                            /* "Game Unit Limit" and "Ending Age" labels (game pixels) */
static RECT s_field, s_list, s_rule;                      /* this frame's places (game pixels) */
static Shown s_field_pic, s_rule_pic;
static float s_k;                                         /* the screen's scale (pixels at 1440 rows) */
static unsigned s_field_hash, s_rule_hash;

static void ini_path(char *ini, size_t n) { snprintf(ini, n, "%s\\" EEP_INI, g_dir); }
static int choice(void)
{
    if (s_choice < 0) {
        char ini[MAX_PATH];
        ini_path(ini, sizeof ini);
        s_choice = GetPrivateProfileIntA("Modes", "Choice", 0, ini);
        if (s_choice < 0 || s_choice > 3) s_choice = 0;
    }
    return s_choice;
}
static void set_choice(int c)
{
    char ini[MAX_PATH], v[8];
    ini_path(ini, sizeof ini);
    s_choice = c;
    snprintf(v, sizeof v, "%d", c);
    WritePrivateProfileStringA("Modes", "Choice", v, ini);
}
static int usable(void) { return s_ctx == 1 && net_role() == 0; }            /* single player (see above) */
/* EE+ pages: the Random Map page (page_setup.c) shows the mode itself, and says whether the game type is Random Map
   (the game's own labels, which told this before, are not drawn under the page). c < 0: the choice stays. */
static int s_ui;                                          /* the setup screen is watched: [Modes] is on */
int modes_page_choice(void) { return s_ui ? choice() : -1; }
void modes_page_set(int c, int random)
{
    if (c >= 0 && c <= 3 && c != choice()) set_choice(c);
    s_random = random;
}

int modes_note_text(const char *s, int x, int y, int w, int h)
{
    if (!s_ctx) return 0;
    if (!strcmp(s, "Random Map")) { s_random = 1; return 0; }
    if (!strcmp(s, "Ending Age")) { SetRect(&s_lbl_prev, x, y, x + w, y + h); return 0; }
    if (strcmp(s, "Game Unit Limit")) return 0;
    SetRect(&s_lbl, x, y, x + w, y + h);
    s_lbl_frame = G.frames;
    s_lbl_t = ee_now();
    return 1;
}

static int s_hover = -1;

/* the label, the field and (open) the list, in one picture: label row, then the field, then the list; sizes, text and
   colours are those of the game's own lists beside it */
static int s_lab_h, s_txt_h, s_fld_h, s_row_h, s_fld_w;
#define LIST_BACK   0x000000
#define LIST_CHOSEN 0x0000ff
#define CELL        1.207f                                /* the height of a line of Tahoma for each pixel of its size */
static void paint_field(const Look *l)
{
    float s = l->s, k = s_k, w = s_fld_w / k, fy = s_lab_h / k, fh = s_fld_h / k, row = s_row_h / k;
    HFONT f = look_font(s_txt_h / CELL / k * s, 0, 0);
    UINT how = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS;
    int off = !usable();
    look_text(l, (Ink){ f, LOOK_LIGHT }, (Place){ 0, 0, w, s_txt_h / k }, how, L"Mode (" EEP_W(EEP_NAME_CAPS) L")");
    look_sunk(l, (Place){ 0, fy, w, fh }, LIST_BACK, 0);
    const wchar_t *cur = off ? (s_ctx == 1 ? MODE_NAME[0] : L"Single player only") : MODE_NAME[choice()];
    look_text(l, (Ink){ f, off ? LOOK_FAINT : 0xffffff }, (Place){ 2, fy, w - fh - 10, fh }, how, cur);
    look_button(l, (Place){ w - fh, fy, fh, fh }, off ? LOOK_OFF : LOOK_NORMAL);
    HBRUSH br = CreateSolidBrush(look_ref(LOOK_INK));
    HGDIOBJ ob = SelectObject(l->dc, br), op = SelectObject(l->dc, GetStockObject(NULL_PEN));
    float ax = (w - fh / 2) * s, ay = (fy + fh / 2) * s, a = fh * 0.24f * s;
    POINT p[3] = { { (LONG)(ax - a), (LONG)(ay - a * 0.6f) }, { (LONG)(ax + a), (LONG)(ay - a * 0.6f) }, { (LONG)ax, (LONG)(ay + a * 0.8f) } };
    Polygon(l->dc, p, 3);
    SelectObject(l->dc, ob); SelectObject(l->dc, op); DeleteObject(br);
    if (s_open_list) {
        float ly = fy + fh;
        look_fill(l, (Place){ 0, ly, w, 4 * row + 8 }, LIST_BACK, 0);
        look_edges(l, (Place){ 0, ly, w, 4 * row + 8 }, 2, LOOK_SINK_HI, LOOK_SINK_HI);
        for (int i = 0; i < 4; i++) {
            float y = ly + 4 + i * row;
            if (i == s_hover || (s_hover < 0 && i == choice())) look_fill(l, (Place){ 2, y, w - 4, row }, LIST_CHOSEN, 0);
            look_text(l, (Ink){ f, 0xffffff }, (Place){ 2, y, w - 4, row }, how, MODE_NAME[i]);
        }
    }
    DeleteObject(f);
}
enum { RULE_H = 220 };
static void paint_rule(const Look *l)
{
    float w = s_fld_w / s_k, h = RULE_H;
    int c = choice();
    HFONT fn = look_font(30 * l->s, 1, 1), fb = look_font(17 * l->s, 0, 0), fs = look_font(15 * l->s, 0, 0);
    look_raised(l, (Place){ 0, 0, w, h }, LOOK_DARK, 26);
    look_text(l, (Ink){ fn, LOOK_TITLE }, (Place){ 18, 12, w - 36, 42 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, MODE_NAME[c]);
    look_text(l, (Ink){ fb, LOOK_LIGHT }, (Place){ 18, 60, w - 36, 24 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, MODE_RULE[c][0]);
    look_text(l, (Ink){ fb, LOOK_LIGHT }, (Place){ 18, 84, w - 36, 24 }, DT_LEFT | DT_VCENTER | DT_SINGLELINE, MODE_RULE[c][1]);
    look_text(l, (Ink){ fs, LOOK_SOFT }, (Place){ 18, 124, w - 36, 80 }, DT_LEFT | DT_WORDBREAK, L"Works with any map and the other options on this screen. Computer players don't know the special rules.");
    DeleteObject(fn); DeleteObject(fb); DeleteObject(fs);
}

/* where everything goes this frame, from where the game drew its own label */
static void modes_places(void)
{
    s_k = G.rt_h / 1440.0f;
    int rowdy = s_lbl_prev.bottom > s_lbl_prev.top && s_lbl.top > s_lbl_prev.top ? s_lbl.top - s_lbl_prev.top : (int)(113 * s_k);
    s_txt_h = s_lbl.bottom - s_lbl.top; if (s_txt_h < 10) s_txt_h = (int)(28 * s_k);
    s_lab_h = (int)(20 * s_k + s_txt_h * 0.5f + 0.5f);    /* the game's label is in the middle of 36 lines, its field starts at the 38th */
    s_fld_h = s_txt_h + 4; s_row_h = s_txt_h;
    s_fld_w = (int)(393 * s_k + 0.5f);                    /* the menus are 4:3 on every screen */
    int x = s_lbl.left, y = s_lbl.top + rowdy + s_lab_h;
    SetRect(&s_field, x, y, x + s_fld_w, y + s_fld_h);
    SetRect(&s_list, x, y + s_fld_h, x + s_fld_w, y + s_fld_h + (s_open_list ? 4 * s_row_h + (int)(8 * s_k) : 0));
}
/* Windows' own pointer in the game's pixels */
static int windows_pointer(POINT *p)
{
    POINT q;
    int w = g_game_dst.right - g_game_dst.left, h = g_game_dst.bottom - g_game_dst.top;
    if (w <= 0 || h <= 0 || !g_panel_hwnd) return 0;
    if (!GetCursorPos(&q) || !ScreenToClient(g_panel_hwnd, &q)) return 0;
    p->x = (LONG)((q.x - g_game_dst.left) * (float)G.rt_w / w);
    p->y = (LONG)((q.y - g_game_dst.top) * (float)G.rt_h / h);
    return 1;
}
static int over_ours(POINT p)
{
    RECT list = popup_place();                              /* a click on the game's open list is the game's */
    return !PtInRect(&list, p) && (PtInRect(&s_field, p) || (s_open_list && PtInRect(&s_list, p)));
}
/* the row of the open list under the pointer, or -1 */
static int row_at(POINT p)
{
    int y = p.y - s_list.top - (int)(4 * s_k);
    if (!s_open_list || y < 0 || p.x < s_list.left || p.x >= s_list.right) return -1;
    return y / s_row_h < 4 ? y / s_row_h : -1;
}
/* the game's own lists open over the Mode box, but the box is drawn after them: it leaves their place out */
static void show(const Shown *pic, int x, int y, RECT *at)
{
    RECT part[4], list = popup_place();
    SetRect(at, x, y, x + pic->w, y + pic->h);
    if (!pic->srv) return;
    for (int i = popup_beside(at, &list, part) - 1; i >= 0; i--) {
        RECT src = part[i];
        OffsetRect(&src, -x, -y);
        quad_draw(pic->srv, &part[i], &src, pic->w, pic->h, QUAD_BLEND, G.rt_w, G.rt_h, NULL);
    }
}
/* 3.13.0: "Engineer", a tick box under the list (single player) */
static Shown s_tick_pic;
static RECT s_tick;
static unsigned s_tick_hash;
static void paint_tick(const Look *l)
{
    float k = s_k, h = s_fld_h / k, w = s_fld_w / k;
    HFONT f = look_font(s_txt_h / CELL / k * l->s, 0, 0);
    UINT how = DT_LEFT | DT_VCENTER | DT_SINGLELINE;
    look_sunk(l, (Place){ 0, 0, h, h }, LIST_BACK, 0);
    if (eng_wanted()) look_text(l, (Ink){ f, 0xffffff }, (Place){ 0, 0, h, h }, DT_CENTER | DT_VCENTER | DT_SINGLELINE, L"\x2714");
    look_text(l, (Ink){ f, LOOK_LIGHT }, (Place){ h + 10, 0, w - h - 10, h }, how, L"Engineer unit");
    DeleteObject(f);
}
static void draw_tick(void)
{
    SetRectEmpty(&s_tick);
    if (s_open_list || !usable() || !eng_available()) return;
    SIZE size = { s_fld_w, s_fld_h };
    unsigned hash = (unsigned)eng_wanted() ^ (unsigned)(size.cx * 7 + size.cy * 1009) << 1 ^ (unsigned)gamma_inverse(1, 200) << 20;
    if (!s_tick_pic.tex || hash != s_tick_hash) { canvas_over(size, s_k, paint_tick, 1, &s_tick_pic); s_tick_hash = hash; }
    show(&s_tick_pic, s_field.left, s_field.bottom + (int)(8 * s_k), &s_tick);
}
static void draw_rule(int y)                              /* what the chosen mode does, in the right-hand column */
{
    SIZE size = { s_fld_w, (int)(RULE_H * s_k) };
    unsigned hash = (unsigned)choice() * 13u ^ (unsigned)(size.cx * 7 + size.cy) ^ (unsigned)gamma_inverse(1, 200) << 20;
    if (!s_rule_pic.tex || hash != s_rule_hash) { canvas_over(size, s_k, paint_rule, 1, &s_rule_pic); s_rule_hash = hash; }
    show(&s_rule_pic, G.rt_w / 2 + (int)(513 * s_k), y, &s_rule);
}
void modes_draw(void)                                     /* text.c: the session that drew "Game Unit Limit" */
{
    static DWORD drawn, calls;
    if (!s_ctx || drawn == G.frames + 1) return;
    if (dbg_all && (++calls % 50) == 1) ee_log("modes: setup drawn %lu times (frame %lu)", calls, (unsigned long)G.frames);
    drawn = G.frames + 1;
    modes_places();
    POINT p = { g_cursor_x, g_cursor_y };
    if (s_open_list && !PtInRect(&s_list, p)) windows_pointer(&p);        /* the game's is not over the list: see modes_click */
    s_hover = row_at(p);
    int top = s_field.top - s_lab_h;
    SIZE size = { s_fld_w, s_lab_h + s_fld_h + (s_open_list ? 4 * s_row_h + (int)(10 * s_k) : 2) };
    unsigned hash = (unsigned)(choice() * 7 + s_open_list * 31 + (s_hover + 2) * 131 + usable() * 977 + s_ctx * 5) ^ (unsigned)(size.cx * 3 + size.cy * 1009) ^ (unsigned)gamma_inverse(1, 200) << 20;
    if (!s_field_pic.tex || hash != s_field_hash) { canvas_over(size, s_k, paint_field, 1, &s_field_pic); s_field_hash = hash; }
    ID3D11RenderTargetView *rtv = active_rtv();
    ID3D11DeviceContext_OMSetRenderTargets(G.ctx, 1, &rtv, NULL);
    RECT all;
    show(&s_field_pic, s_field.left, top, &all);
    SetRectEmpty(&s_rule);
    draw_tick();
    if (usable() && choice() > 0) draw_rule(top + (int)(44 * s_k));       /* under the Cheat Codes box */
    device_invalidate_rt();
}

/* the first clicks on this screen go to the log (they tell why a click was not taken) */
static void click_to_log(POINT p, int gx, int gy)
{
    static int n;
    if (!dbg_all && n >= 6) return;
    n++;
    ee_log("modes: click %ld,%ld (game cursor %d,%d), field %ld,%ld-%ld,%ld, list %s", p.x, p.y, gx, gy, s_field.left, s_field.top, s_field.right, s_field.bottom,
           s_open_list ? "open" : "closed");
}
static void click_list(POINT p)                           /* any click closes the open list, one on a row chooses it */
{
    int i = PtInRect(&s_list, p) ? row_at(p) : -1;
    if (i >= 0) { set_choice(i); ee_log("modes: %ls chosen", MODE_NAME[i]); }
    s_open_list = 0;
}
static int click_tick(POINT p)
{
    static double last;                                   /* one click can arrive by two input paths */
    if (!s_ctx || !PtInRect(&s_tick, p) || ee_now() - s_lbl_t > 4000.0) return 0;
    if (ee_now() - last >= 250.0) { last = ee_now(); eng_set_wanted(!eng_wanted()); ee_log("engineer: ticked %d", eng_wanted()); }
    return 1;
}
int modes_click(int gx, int gy)                           /* panel.c: a left click (game pixels), 1 = it was ours */
{
    static double last;                                   /* one click can arrive by two input paths */
    double now = ee_now();
    int seen = s_ctx && s_lbl.right > s_lbl.left;
    if (!seen) s_open_list = 0;
    if (!seen || now - s_lbl_t > 4000.0) return 0;       /* the setup screen is not drawn (any more) */
    POINT p = { gx, gy }, own;
    if (click_tick(p)) return 1;
    /* 3.9.9: also where Windows' own pointer is (NeoEE's dreXmod can draw the pointer itself, and the game's
       cursor position is then not seen) */
    if (!over_ours(p) && windows_pointer(&own) && over_ours(own)) p = own;
    click_to_log(p, gx, gy);
    if (!s_open_list && !over_ours(p)) return 0;
    if (now - last < 250.0) return 1;
    last = now;
    if (s_open_list) {
        click_list(p);
    } else {
        s_open_list = usable();
        ee_log("modes: the list %s", s_open_list ? "opens" : "is for single player");
    }
    return 1;
}

/* the game setup screen's events: opened as single player / host / client, closed by Start or Cancel */
typedef int(__attribute__((thiscall)) *ev_fn)(void *, void *, void *);
static ev_fn o_start, o_cancel;
static int s_ui;                                          /* the setup screen is watched: [Modes] is on */
/* net.c owns the single player / host / join events and tells of each: 1 single player, 2 host, 3 join */
void modes_opened(int ctx)
{
    if (!s_ui) return;
    mode_off("a game setup screen opened");
    s_ctx = ctx; s_open_list = 0; s_random = 0;
    cp_match_starts(0, 0);   /* the game's own values, if a match never ran */
}
static int __attribute__((thiscall)) my_start(void *s, void *a, void *b)
{
    BYTE *w;
    g_mode = usable() && s_random ? choice() : 0;
    s_test = 0;
    eng_start(usable() && s_ui && eng_wanted());     /* online the rules are the game's own */
    s_life = g_mode > 0 || eng_on() ? L_STARTED : L_NONE;
    s_start_ms = world_ms(&w);                            /* an earlier match's time may still stand there */
    s_note_pending = g_mode > 0;
    s_used = 0;
    cp_match_starts(usable() && s_random, g_mode);   /* 3.10: the computer players */
    ee_log("modes: the game starts (%s, %ls)", s_ctx == 1 ? "single player" : s_ctx == 2 ? "host" : "client", MODE_NAME[g_mode]);
    s_ctx = 0; s_open_list = 0;
    return o_start(s, a, b);
}
static int __attribute__((thiscall)) my_cancel(void *s, void *a, void *b) { s_ctx = 0; s_open_list = 0; return o_cancel(s, a, b); }
static int hook_ev(DWORD ee_at, DWORD ee_expect, void *repl, ev_fn *orig)
{
    DWORD old, at = AT(ee_at), expect = AT(ee_expect);
    if (!at || !expect) return 0;
    if (!ee_readable((void *)at, 4) || *(DWORD *)at != expect) return 0;
    if (!VirtualProtect((void *)at, 4, PAGE_READWRITE, &old)) return 0;
    *orig = *(ev_fn *)at;
    *(void **)at = repl;
    VirtualProtect((void *)at, 4, old, &old);
    return 1;
}
static void modes_ui_init(void)
{
    int n = hook_ev(0x830e00, 0x5c9b91, (void *)my_start, &o_start) + hook_ev(0x830e14, 0x5c9a0b, (void *)my_cancel, &o_cancel);
    s_ui = n == 2;
    ee_log("modes: setup screen watched (%d of 2)", n);
}
void modes_release(void)
{
    Shown *const pics[3] = { &s_field_pic, &s_rule_pic, &s_tick_pic };
    for (int i = 0; i < 3; i++) { SAFE_RELEASE(pics[i]->srv); SAFE_RELEASE(pics[i]->tex); }
    s_field_hash = s_rule_hash = s_tick_hash = 0;
}
