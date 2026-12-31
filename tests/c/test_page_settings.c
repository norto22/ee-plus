/* The Settings page on a made-up game: every choice reaches the game's own tick boxes, round buttons, lists and
   sliders, EE+'s own change at once, OK keeps and Cancel takes back, Reset asks first. */
#include "../../src/renderer/page_settings.c"
#include "../../src/renderer/page_settings_rows.c"
#include "page_fake.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

#define ASK_ID 30000                                      /* the kit's ids of a question's answers and of a list's rows */
#define OVERLAY_ID 20000

/* what the game's controls hold, by their place among the form's */
static struct { int ticked, value, chosen; } g_state[64];
static Form menu = { .id = 5 }, other = { .id = 500 };
static int at_of(void *c) { return (int)((Ctl *)c - menu.c); }
static int t_rows(void *c, int combo) { (void)c; (void)combo; return 3; }
static void t_row(void *c, int combo, int i, wchar_t *out, int cap) { (void)c; (void)combo; _snwprintf(out, cap, L"Choice %d", i); }
static int t_chosen(void *c, int combo) { (void)combo; return g_state[at_of(c)].chosen; }
static void t_choose(void *c, int combo, int i) { (void)combo; g_state[at_of(c)].chosen = i; }
static void t_reread(void *c) { (void)c; }
static int t_ticked(void *c, int radio) { (void)radio; return g_state[at_of(c)].ticked; }
static void t_tick(void *c, int radio, int on) { (void)radio; g_state[at_of(c)].ticked = on; }
static int t_slider(void *c, int *lo, int *hi) { *lo = 0; *hi = 100; return g_state[at_of(c)].value; }
static void t_slide(void *c, int v) { g_state[at_of(c)].value = v; }
static const CtlGame fake_ctl = { t_rows, t_row, t_chosen, t_choose, t_reread, t_ticked, t_tick, t_slider, t_slide };

#define STATE(id) g_state[at_of(f_control(&menu, id))]
static int fired(int id) { return ((Ctl *)f_control(&menu, id))->fired; }
static int row_of(int kind, int control) { for (int r = 0; r < ROWS; r++) if (ps_row[r].kind == kind && ps_row[r].control == control) return r; return -1; }
static void visit(void)
{
    g_form = &other; page_frame();
    for (int i = 0; i < menu.n; i++) menu.c[i].fired = 0;
    g_form = &menu; page_frame();
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    page_game = &fake;
    ctl_game = &fake_ctl;
    CreateDirectoryA("build/tests/settings", NULL);
    snprintf(g_dir, sizeof g_dir, "build/tests/settings");
    FILE *ini = fopen("build/tests/settings/" EEP_INI, "w");
    if (ini) { fputs("[Renderer]\n", ini); fclose(ini); }
    static const int ids[] = { 151, 153, 155, 157, 158, 163, 164, 174, 176, 177, 178, 183, 187, 218, 222, 223, 225, 229, 444, 804,
                               3011, 3012, 3013, 3014, 3015, 3016, 3019, 3020, 3021, 3023, 3024, 3025, 3026, 3027, 3028, 3030, 3031, 3032,
                               3073, 3076, 3287, 3372 };
    for (int i = 0; i < (int)(sizeof ids / sizeof ids[0]); i++) menu.c[menu.n] = (Ctl){ .id = ids[i], .mode = 1, .event = 0x3f0 }, menu.n++;
    cfg.msaa = 4; cfg.ao = 1; cfg.fps_limit = 144;
    STATE(174).value = 50;

    visit();
    CHECK("the page opens on Game Settings", !strcmp(page_open_name(), "Settings"));
    click(ps_part_id(row_of(R_TICK, 157), 0));
    CHECK("a tick reaches the game's box", STATE(157).ticked == 1);
    click(ps_part_id(row_of(R_LIST, 155), 0)); click(OVERLAY_ID + 2);
    CHECK("a screen size chosen is chosen in the game's list", STATE(155).chosen == 2);
    click(ps_part_id(row_of(R_COMBO, 151), 0)); click(OVERLAY_ID + 1);
    CHECK("and a video card in its combo box", STATE(151).chosen == 1);
    click(ps_part_id(row_of(R_OWN, PO_FPS), 0));
    CHECK("an EE+ choice changes at once", cfg.fps_limit == 60);

    click(2);
    click(ps_part_id(row_of(R_RADIO, 3019), 2));
    CHECK("a detail button turns the game's round button on", STATE(3021).ticked == 1);
    click(ps_part_id(row_of(R_OWN, PO_AA), 3));
    CHECK("  anti-aliasing is EE+'s own", cfg.msaa == 8);
    click(4);
    click(ps_part_id(row_of(R_SLIDER, 174), 1));
    CHECK("+ moves the game's slider up", STATE(174).value == 60);
    click(ps_part_id(row_of(R_SLIDER, 174), 0)); click(ps_part_id(row_of(R_SLIDER, 174), 0));
    CHECK("  - down", STATE(174).value == 40);
    click(3);
    int fire = cfg.fire_light > 0;
    click(ps_part_id(row_of(R_SWITCH, 0), 0));
    CHECK("a living-world switch flips", (cfg.fire_light > 0) != fire);

    click(12);
    CHECK("Cancel presses the game's Cancel", fired(164) == 1 && !fired(163));
    CHECK("  and takes EE+'s changes back", cfg.fps_limit == 144 && cfg.msaa == 4);
    visit();
    click(ps_part_id(row_of(R_OWN, PO_FPS), 1));
    click(11);
    CHECK("OK presses the game's OK", fired(163) == 1 && !fired(164));
    CHECK("  and keeps EE+'s in the settings file", GetPrivateProfileIntA("Renderer", "FrameRateLimit", -1, "build/tests/settings/" EEP_INI) == 120);
    visit();
    key(0x01);
    CHECK("Esc is Cancel", fired(164) == 1);

    visit();
    click(10); click(ASK_ID + 1);
    CHECK("Reset defaults asks; No changes nothing", !fired(229) && cfg.fps_limit == 120);
    click(10); click(ASK_ID);
    CHECK("  Yes presses the game's and resets EE+'s", fired(229) == 1 && cfg.fps_limit == 0);

    static const int sizes[3][2] = { { 1280, 720 }, { 1920, 1080 }, { 3440, 1440 } };
    static const char *const what[TABS] = { "set_display", "set_graphics", "set_world", "set_audio", "set_interface" };
    for (int s = 0; s < 3; s++) {
        g_w = sizes[s][0]; g_h = sizes[s][1];
        visit();
        for (int i = 0; i < TABS; i++) {
            click(1 + i);
            g_mx = g_my = 0; page_frame();
            layout_fine(what[i]);
            picture(what[i]);
        }
    }
    return g_failed;
}
