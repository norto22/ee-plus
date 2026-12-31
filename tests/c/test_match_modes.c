/* A game mode belongs to the one match started with it (gamemodes.c included as it is). The game's memory is made up:
   this program's own memory lies at the game's addresses. */
#define CINTERFACE
#define COBJMACROS
#include <windows.h>
static double t_time = 1000;
static int t_in, t_role, t_x, t_y;
static double t_now(void) { return t_time; }
static BOOL t_cursor(POINT *p) { p->x = t_x; p->y = t_y; return TRUE; }
#define ee_now t_now_unused
#include "../../src/renderer/d3d11_backend.h"
#undef ee_now
#define ee_now t_now
#define net_role t_net_role
#define mi_in_match t_mi_in_match
#define GetCursorPos t_cursor
#define popup_place t_popup_place
#define ScreenToClient(w, p) ((void)(w), (void)(p), TRUE)
int t_net_role(void) { return t_role; }
int t_mi_in_match(void) { return t_in; }
static RECT t_popup;                         /* the game's own open list */
RECT t_popup_place(void) { return t_popup; }
#include "../../src/renderer/gamemodes.c"
#undef GetCursorPos
#undef ScreenToClient
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
static BYTE t_game[0x5c0000];                /* spans the addresses that are read: 0x8cfa80 .. 0x919fff and more */
static BYTE t_world[0x100], t_world2[0x100];

static int __attribute__((thiscall)) nothing(void *s, void *a, void *b) { return 0; }
static void frame(BYTE *w, int in, double ms)
{
    *(BYTE **)EE_WORLD = w;
    *(float *)(w + 0x94) = (float)ms;
    t_in = in; t_time += 50;
    modes_frame();
}
static void start(int mode)                  /* Start on the setup screen, then the first seconds of the match */
{
    t_role = 0;
    modes_opened(1);
    s_random = 1; s_choice = mode;
    my_start(NULL, NULL, NULL);
    frame(t_world, 0, 0);
    frame(t_world, 1, 1600);
    for (int i = 1; i < 30; i++) frame(t_world, 1, 1600 + i * 1000);
}
static const char *redir(void) { static char b[MAX_PATH]; return redirect("Data\\Random Map Scripts\\Common\\Common Initial Units.rmv", b, sizeof b); }

int main(void)
{
    char t[MAX_PATH], d[MAX_PATH], p[MAX_PATH];
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);         /* the log's lock, as in the game */
    if (&t_game[0] > (BYTE *)0x5c9000 || &t_game[sizeof t_game] < (BYTE *)0x942900) { printf("FAIL  the made-up game memory is at %p\n", (void *)t_game); return 1; }
    GetTempPathA(sizeof t, t);
    snprintf(g_dir, sizeof g_dir, "%seep_test_modes_%lu", t, GetCurrentProcessId());
    CreateDirectoryA(g_dir, NULL);
    snprintf(d, sizeof d, "%s\\" EEP_DIR, g_dir); CreateDirectoryA(d, NULL);
    strcat(d, "\\modes"); CreateDirectoryA(d, NULL);
    strcat(d, "\\Regicide"); CreateDirectoryA(d, NULL);
    snprintf(p, sizeof p, "%s\\Common Initial Units.rmv", d);
    fclose(fopen(p, "w"));
    s_ui = 1; o_start = nothing;

    start(3);
    CHECK("the mode is on in its match", g_mode == 3 && redir());
    modes_match_over();
    CHECK("the end of the match turns it off", g_mode == 0 && !redir());
    start(3);
    frame(t_world2, 0, 0);
    for (int i = 0; i < 400; i++) frame(t_world2, 0, 0);
    CHECK("back in the menus without statistics: off after a while", g_mode == 0);
    start(3);
    for (int i = 0; i < 800; i++) frame(t_world, 0, 30600);
    CHECK("a long pause keeps it", g_mode == 3);
    for (int i = 0; i < 20; i++) frame(t_world2, 0, 0);
    frame(t_world2, 1, 1600);
    CHECK("a restart keeps it", g_mode == 3 && s_life == L_MATCH);
    for (int i = 0; i < 20; i++) frame(t_world, 0, 0);
    frame(t_world, 1, 600000);
    CHECK("a saved game loaded from the match turns it off", g_mode == 0);
    start(3);
    frame(t_world, 1, 900000);
    CHECK("  also when its time only jumps on", g_mode == 0);

    /* 3.13.0: the Engineer is a rule of the match, also without a mode */
    start(0);
    CHECK("the Engineer is on in its match", eng_on() == eng_available() && s_life == (eng_on() ? L_MATCH : L_NONE));
    modes_match_over();
    CHECK("  and off at its end", !eng_on());
    modes_opened(2); s_random = 1;
    my_start(NULL, NULL, NULL);
    CHECK("  a hosted game is played without it", !eng_on());

    start(3);
    t_role = 1;
    CHECK("a network game: the map files are the game's own", !redir());
    frame(t_world, 1, 32000);
    CHECK("  and the mode is off", g_mode == 0);
    start(3);
    t_role = -1;
    CHECK("a role that is not known: the map files are the game's own", !redir());
    frame(t_world, 1, 32000);
    CHECK("  and the mode is off", g_mode == 0);
    t_role = -1;
    modes_opened(1); s_random = 1; s_choice = 3;
    my_start(NULL, NULL, NULL);
    CHECK("the watch failed: no mode can be started", g_mode == 0);
    t_role = 0;
    modes_opened(2); s_random = 1; s_choice = 3;
    my_start(NULL, NULL, NULL);
    CHECK("a hosted game starts without a mode", g_mode == 0);

    /* the list: Windows' pointer is over the third line, the game's own cursor is elsewhere */
    extern RECT g_game_dst;
    extern HWND g_panel_hwnd;
    modes_opened(1);
    g_panel_hwnd = (HWND)1; G.rt_w = 1000; G.rt_h = 1000; SetRect(&g_game_dst, 0, 0, 1000, 1000);
    SetRect(&s_lbl, 100, 50, 200, 70); s_lbl_t = t_time;
    SetRect(&s_field, 100, 100, 300, 120); SetRect(&s_list, 100, 120, 300, 260);
    s_k = 1; s_row_h = 30; s_open_list = 1; s_choice = 0;
    t_x = 150; t_y = 120 + 4 + 2 * 30 + 5;
    CHECK("the line under Windows' pointer is chosen", modes_click(5, 160) == 1 && s_choice == 2);

    /* the game's own list opens over the box */
    RECT box = { 100, 80, 300, 120 }, part[4];
    SetRect(&t_popup, 100, 20, 300, 110);
    t_x = t_y = 900; t_time += 1000;
    CHECK("a click on the game's open list is the game's", modes_click(150, 105) == 0 && !s_open_list);
    CHECK("the box leaves that list's place out", popup_beside(&box, &t_popup, part) == 1 && part[0].top == 110 && part[0].bottom == 120 && part[0].left == 100 && part[0].right == 300);
    SetRect(&t_popup, 150, 90, 200, 100);
    CHECK("  also in the middle of it", popup_beside(&box, &t_popup, part) == 4 && part[2].right == 150 && part[3].left == 200 && part[1].top == 100);
    SetRectEmpty(&t_popup);
    CHECK("no list: the whole box, and the click opens it", popup_beside(&box, &t_popup, part) == 1 && EqualRect(&part[0], &box) && modes_click(150, 105) == 1);

    DeleteFileA(p); RemoveDirectoryA(d);
    *strrchr(d, '\\') = 0; RemoveDirectoryA(d);
    *strrchr(d, '\\') = 0; RemoveDirectoryA(d);
    snprintf(p, sizeof p, "%s\\" EEP_LOG, g_dir); DeleteFileA(p);
    snprintf(p, sizeof p, "%s\\" EEP_INI, g_dir); DeleteFileA(p);
    RemoveDirectoryA(g_dir);
    return g_failed;
}
