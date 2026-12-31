/* The Random Map page on a made-up setup screen: every choice reaches the game's own lists and ticks, EE+'s own
   reach EE+, Start and Back are the game's, and the online lobby is left to the game. */
/* EE+'s own modes and Engineer are stood in for here: the real ones are linked for the rest of the renderer */
#define modes_page_choice fake_modes_page_choice
#define modes_page_set fake_modes_page_set
#define eng_available fake_eng_available
#define eng_wanted fake_eng_wanted
#define eng_set_wanted fake_eng_set_wanted
#include "../../src/renderer/page_setup.c"
#include "../../src/renderer/page_setup_map.c"
#include "page_fake.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

#define OVERLAY_ID 20000
static struct { int chosen, ticked; } g_state[96];
static Form setup = { .id = 26 }, other = { .id = 500 };
static int g_mode_chosen, g_random, g_engineer;
int modes_page_choice(void) { return g_mode_chosen; }
void modes_page_set(int c, int random) { if (c >= 0) g_mode_chosen = c; g_random = random; }
int eng_available(void) { return 1; }
int eng_wanted(void) { return g_engineer; }
void eng_set_wanted(int on) { g_engineer = on; }

static int at_of(void *c) { return (int)((Ctl *)c - setup.c); }
static int t_rows(void *c, int combo) { (void)c; (void)combo; return 3; }
static void t_row(void *c, int combo, int i, wchar_t *out, int cap)
{
    (void)combo;
    if (((Ctl *)c)->id == MS_TYPE && i == 0) _snwprintf(out, cap, L"Random Map");
    else _snwprintf(out, cap, L"Choice %d", i);
}
static int t_chosen(void *c, int combo) { (void)combo; return g_state[at_of(c)].chosen; }
static void t_choose(void *c, int combo, int i) { (void)combo; g_state[at_of(c)].chosen = i; }
static void t_reread(void *c) { (void)c; }
static int t_ticked(void *c, int radio) { (void)radio; return g_state[at_of(c)].ticked; }
static void t_tick(void *c, int radio, int on) { (void)radio; g_state[at_of(c)].ticked = on; }
static int t_slider(void *c, int *lo, int *hi) { (void)c; *lo = *hi = 0; return 0; }
static void t_slide(void *c, int v) { (void)c; (void)v; }
static const CtlGame fake_ctl = { t_rows, t_row, t_chosen, t_choose, t_reread, t_ticked, t_tick, t_slider, t_slide };

#define STATE(id) g_state[at_of(f_control(&setup, id))]
static int fired(int id) { return ((Ctl *)f_control(&setup, id))->fired; }
static void visit(void)
{
    g_form = &other; page_frame();
    for (int i = 0; i < setup.n; i++) setup.c[i].fired = 0;
    g_form = &setup; page_frame();
}
static int computers_in_ini(void)
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    return GetPrivateProfileIntA("Computer", "Enabled", 1, ini);
}
static void slot_shown(int i, int on)
{
    ((Ctl *)f_control(&setup, MS_NAME + i))->mode = ((Ctl *)f_control(&setup, MS_TEAM + i))->mode = ((Ctl *)f_control(&setup, MS_CIT + i))->mode = on;
}
static void drop(int part, int row) { click(part); click(OVERLAY_ID + row); }

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    page_game = &fake;
    ctl_game = &fake_ctl;
    CreateDirectoryA("build/tests/setup", NULL);
    GetFullPathNameA("build/tests/setup", sizeof g_dir, g_dir, NULL);      /* the settings file's functions need the whole path */
    DeleteFileA("build/tests/setup/" EEP_INI);
    static const int ids[] = { MS_START, MS_CANCEL, MS_TYPE, MS_SIZE, MS_MAP, MS_RES, MS_BEGIN, MS_END, MS_UNITS, MS_WONDERS,
                               MS_VARIANT, MS_HARD, MS_SPEED };
    for (int i = 0; i < (int)(sizeof ids / sizeof ids[0]); i++) add(&setup, ids[i], L"");
    for (int i = 0; i < 16; i++) { add(&setup, MS_NAME + i, L""); add(&setup, MS_TEAM + i, L""); add(&setup, MS_CIT + i, L""); }
    for (int i = 8; i < 16; i++) slot_shown(i, 0);        /* the game hides the places a small map has not */
    for (int i = 0; i < CHECKS; i++) add(&setup, MS_CHECK + i, L"");

    visit();
    CHECK("the page opens on the setup screen", !strcmp(page_open_name(), "RandomMap"));
    CHECK("the game type is Random Map, so EE+'s modes apply", g_random == 1);
    STATE(MS_END).chosen = -1;
    visit();
    CHECK("no last age is chosen when the page opens", ctl_chosen(MS_END, 1) == -1 && !ctl_changed());
    STATE(MS_END).chosen = 2;
    CHECK("the game chooses one afterwards: the page sees it", ctl_changed());
    page_frame();
    CHECK("  and is built again with it, once", !ctl_changed());
    STATE(MS_END).chosen = 0;
    page_frame();
    drop(101, 2);
    CHECK("a player's place is chosen in the game's combo", STATE(MS_NAME + 1).chosen == 2);
    drop(121, 1); drop(141, 2);
    CHECK("  and team and citizens", STATE(MS_TEAM + 1).chosen == 1 && STATE(MS_CIT + 1).chosen == 2);
    drop(200, 1); drop(201, 2); drop(202, 1);
    CHECK("map, size and resources reach the game's", STATE(MS_MAP).chosen == 1 && STATE(MS_SIZE).chosen == 2 && STATE(MS_RES).chosen == 1);
    drop(211, 2); drop(212, 1);
    CHECK("the epochs too", STATE(MS_BEGIN).chosen == 2 && STATE(MS_END).chosen == 1);
    drop(210, 1);
    CHECK("another game type turns EE+'s modes off for it", STATE(MS_TYPE).chosen == 1 && g_random == 0);
    click(11);
    drop(214, 2); drop(216, 1);
    CHECK("difficulty and unit limit", STATE(MS_HARD).chosen == 2 && STATE(MS_UNITS).chosen == 1);
    click(231);
    CHECK("a tick reaches the game's box", STATE(MS_CHECK + 1).ticked == 1);
    click(12);
    drop(240, 2);
    CHECK("EE+'s game mode", g_mode_chosen == 2);
    click(242);
    CHECK("  the Engineer", g_engineer == 1);
    drop(241, 0);
    CHECK("  and the computer players, in the settings file",
          computers_in_ini() == 0);

    STATE(MS_TYPE).chosen = 1; g_random = -1;
    ((Ctl *)f_control(&setup, MS_TYPE))->mode = 0; visit();
    CHECK("a game type the game hides is Random Map, whatever its box says", g_random == 1);
    ((Ctl *)f_control(&setup, MS_TYPE))->mode = 1;

    static const int missing[] = { MS_BEGIN, MS_UNITS, MS_RES, MS_CIT + 3, MS_CHECK + 6 };
    int stands_in = 0;
    for (int i = 0; i < 5; i++) {
        Ctl *c = f_control(&setup, missing[i]);
        c->id = -c->id; visit(); stands_in += !strcmp(page_open_name(), "RandomMap"); c->id = -c->id;
    }
    CHECK("a choice the page works is missing: the game's own page shows", !stands_in);

    visit(); click(1);
    CHECK("Start Game presses the game's Start", fired(MS_START) == 1 && !fired(MS_CANCEL));
    visit(); click(2);
    CHECK("Back presses the game's Cancel", fired(MS_CANCEL) == 1 && !fired(MS_START));
    visit(); key(0x01);
    CHECK("and so does Esc", fired(MS_CANCEL) == 1);

    static const int sizes[3][2] = { { 1280, 720 }, { 1920, 1080 }, { 3440, 1440 } };
    static const char *const what[3] = { "rm_ages", "rm_rules", "rm_ee" };
    g_form = &other; page_frame();
    for (int i = 8; i < 16; i++) slot_shown(i, 1);        /* all sixteen places */
    for (int s = 0; s < 3; s++) {
        g_w = sizes[s][0]; g_h = sizes[s][1];
        visit();
        for (int i = 0; i < 3; i++) {
            click(10 + i);
            g_mx = g_my = 0; page_frame();
            layout_fine(what[i]);
            picture(what[i]);
        }
    }
    add(&setup, MS_CHAT, L"");
    visit();
    page_frame();
    CHECK("the online lobby keeps the game's screen", !page_capture());
    return g_failed;
}
