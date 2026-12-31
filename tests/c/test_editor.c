/* The Scenario Editor on the whole screen, on a made-up game (its four files included as they are; this
   program's own memory lies at the game's addresses). */
#include "../../src/renderer/editor.c"
#include "../../src/renderer/editor_draw.c"
#include "../../src/renderer/editor_form.c"
#include "../../src/renderer/editor_place.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
static BYTE t_game[0x5c0000];

static int rect_is(ERect r, float l, float t, float right, float b) { return r.l == l && r.t == t && r.r == right && r.b == b; }
static ERect rect(float l, float t, float r, float b) { return (ERect){ b, l, r, t }; }

static int size_is(int w, int h, int want_w, int want_h)
{
    int ow = 0, oh = 0;
    return editor_size(w, h, &ow, &oh) && ow == want_w && oh == want_h;
}
static void the_size(void)
{
    int w, h;
    CHECK("1920x1080: the editor is 1600x900", size_is(1920, 1080, 1600, 900));
    CHECK("2560x1440 and 3840x2160: 1920x1080", size_is(2560, 1440, 1920, 1080) && size_is(3840, 2160, 1920, 1080));
    CHECK("3440x1440: 2580x1080, the same shape", size_is(3440, 1440, 2580, 1080));
    CHECK("other screens: a listed size that fits", size_is(1280, 720, 1280, 720) && size_is(1024, 768, 1024, 768) && size_is(1920, 1200, 1680, 1050));
    CHECK("a smaller screen: the game's own editor", !editor_size(800, 600, &w, &h) && !editor_size(0, 0, &w, &h));
}
static void the_places(void)
{
    const int w = 1440, h = 810;                     /* 640 wider and 210 lines higher than the game's */
    CHECK("a tool of the panel goes to the bottom, on its own side", rect_is(editor_place(1, rect(25, 448, 100, 470), w, h), 25, 658, 100, 680));
    CHECK("the minimap goes to the bottom right", rect_is(editor_place(0, rect(662, 454, 795, 587), w, h), 1302, 664, 1435, 797));
    CHECK("what is at the top left stays", rect_is(editor_place(6, rect(0, 30, 139, 49), w, h), 0, 30, 139, 49));
    CHECK("  the list of units runs down to the tools", rect_is(editor_place(6, rect(0, 125, 211, 437), w, h), 0, 125, 211, 647));
    CHECK("the surface the map is painted on grows with the map", rect_is(editor_place(2, rect(0, 0, 799, 437), w, h), 0, 0, 1439, 647));
    CHECK("the triggers move down as one block", rect_is(editor_place(9, rect(4, 342, 832, 362), w, h), 4, 552, 832, 572));
    CHECK("a whole page sits in the middle", rect_is(editor_place(4, rect(0, 0, 100, 20), w, h), 320, 105, 420, 125) &&
          rect_is(editor_place(7, rect(20, 2, 779, 535), w, h), 340, 107, 1099, 640));
    float map[4] = { 438, 0, 800, 0 }, column[4] = { 438, 225, 800, 0 }, own[4] = { 600, 0, 900, 0 };
    editor_view(map, w, h); editor_view(column, w, h); editor_view(own, w, h);
    CHECK("the 3D view: down to the tools and across the screen", map[0] == 648 && map[1] == 0 && map[2] == 1440 && map[3] == 0);
    CHECK("  and beside the triggers' column", column[0] == 648 && column[1] == 225 && column[2] == 1440);
    CHECK("  another viewport: left alone", own[0] == 600 && own[2] == 900);
    float triggers[4] = { 279, 0, 800, 0 };
    editor_view(triggers, w, h);
    CHECK("  down to the triggers' ground, no line left between", triggers[0] == 490 && triggers[2] == 1440);
}

/* a made-up form with three controls: a button of the map panel, the minimap, one the game never placed */
static BYTE t_form[0x2c0], t_control[3][0xb0], *t_list[3];
static int t_moves;
static void __fastcall t_set_rect(void *c, void *edx, const ERect *r) { memcpy((BYTE *)c + 0x18, r, sizeof *r); t_moves++; }
static void *t_vt[32];
static ERect at(int i) { ERect r; memcpy(&r, t_control[i] + 0x18, sizeof r); return r; }
static void put(int i, ERect r) { memcpy(t_control[i] + 0x18, &r, sizeof r); }

static void the_form(void)
{
    static void *groups[GROUPS];
    t_vt[28] = (void *)t_set_rect;
    *(DWORD *)t_form = FORM_VT;
    *(ERect *)(t_form + 0x1f0) = rect(0, 438, 799, 599);
    *(void ***)(t_form + 0xf4) = groups;
    *(BYTE ***)(t_form + 0xf8) = t_list;
    *(int *)(t_form + 0x170) = 3;
    for (int i = 0; i < 3; i++) { t_list[i] = t_control[i]; *(void ***)t_control[i] = t_vt; }
    put(0, rect(25, 448, 100, 470));
    put(1, rect(662, 454, 795, 587));
    put(2, rect(0, 0, 3440, 1440));
    g_editor.w = 1440; g_editor.h = 810;
    editor_fit_form(t_form);
    CHECK("the panel's ground runs along the whole bottom", rect_is(*(ERect *)(t_form + 0x1f0), 0, 648, 1439, 809));
    CHECK("the controls go to their places", rect_is(at(0), 25, 658, 100, 680) && rect_is(at(1), 1302, 664, 1435, 797));
    CHECK("  one that was never in the 800x600 form is left alone", rect_is(at(2), 0, 0, 3440, 1440));
    t_moves = 0;
    editor_fit_form(t_form);
    CHECK("  the next drawing moves nothing", t_moves == 0);
    put(0, rect(30, 500, 130, 520));
    editor_fit_form(t_form);
    CHECK("  one the game moved again goes down again", rect_is(at(0), 30, 710, 130, 730));
}

/* a tab of a page and the triggers' tool: what SetRectangle does not move */
static void what_else_moves(void)
{
    static BYTE tool[0x28], tab[0xb0];
    static BYTE *panels[7];
    ERect text = rect(3, 3, 146, 21), before = rect(0, 0, 149, 23), after = rect(320, 105, 469, 128);
    *(DWORD *)tab = TAB_VT;
    memcpy(tab + 0xa0, &text, sizeof text);
    move_caption(tab, &before, &after);
    memcpy(&text, tab + 0xa0, sizeof text);
    CHECK("a tab's caption goes with its button", rect_is(text, 323, 108, 466, 126));
    *(DWORD *)(MODES + 32 * TRIGGERS) = 4;
    *(DWORD *)tool = TRIGGER_VT;
    *(ERect *)(tool + 0x18) = rect(0, 280, 799, 438);
    panels[4] = tool;
    *(BYTE ***)(t_form + 0x20c) = panels;
    fit_triggers(t_form);
    CHECK("the triggers' ground goes down, across the screen", rect_is(*(ERect *)(tool + 0x18), 0, 490, 1439, 648));
    fit_triggers(t_form);
    CHECK("  once", rect_is(*(ERect *)(tool + 0x18), 0, 490, 1439, 648));
}

/* a radio button, as the triggers' tabs: moving it drags its caption beside the mark, which is undone */
static BYTE t_radio[0x110], t_caption[0x28];
static void __fastcall t_radio_rect(void *c, void *edx, const ERect *r)
{
    ERect beside = rect(r->l + 22, r->t + 2, r->r, r->b);
    memcpy((BYTE *)c + 0x18, r, sizeof *r);
    memcpy(t_caption + 0x18, &beside, sizeof beside);
}
static void __fastcall t_caption_place(void *c, void *edx, const float *at)
{
    ERect r = rect(at[0], at[1], at[0] + 53, at[1] + 15);
    memcpy((BYTE *)c + 0x18, &r, sizeof r);
}
static void a_tab_caption(void)
{
    static BYTE thunk[6] = { 0xff, 0x25 };
    static void *radio_vt[32], *caption_vt[32];
    const DWORD import = RADIO_PLACE;
    memcpy(thunk + 2, &import, sizeof import);
    radio_vt[27] = thunk;
    radio_vt[28] = (void *)t_radio_rect;
    caption_vt[27] = (void *)t_caption_place;
    *(void ***)t_radio = radio_vt;
    *(void ***)t_caption = caption_vt;
    *(BYTE **)(t_radio + 0x10c) = t_caption;
    ERect from = rect(4, 290, 61, 309), to = rect(4, 770, 61, 789), at = rect(6, 292, 59, 307), now;
    memcpy(t_caption + 0x18, &at, sizeof at);
    move_control(t_radio, &from, &to);
    memcpy(&now, t_caption + 0x18, sizeof now);
    CHECK("a tab's own caption keeps its place in the tab", now.l == 6 && now.t == 772);
}

static int t_lays;
static ERect t_first, t_last;
static long __fastcall t_ground(BYTE *form, void *edx, void *bm, const ERect *part, const ERect *tile, const ERect *whole)
{
    if (!t_lays++) t_first = *whole;
    t_last = *whole;
    return 0;
}
static void a_whole_page(void)
{
    static BYTE back[0x24], tile_one[4];
    static void *tiles[12];
    for (int i = 0; i < 12; i++) tiles[i] = tile_one;
    *(void ***)(back + 0x18) = tiles;
    *(int *)(back + 0x1c) = 4;
    *(int *)(back + 0x20) = 3;
    *(BYTE **)(t_form + 0x248) = back;
    *(void **)(t_form + 0x22c) = tile_one;
    *(void **)DRAW_IMPORT = (void *)t_ground;
    ERect all = rect(0, 0, 1440, 810);
    draw_page(t_form, &all);
    CHECK("a whole page: the ground over the screen, then the game's 12 pictures", t_lays == 16 && rect_is(t_first, 0, -5, 1440, 251));
    CHECK("  in the middle, each at its own size", rect_is(t_last, 320 + 768, 105 + 512, 320 + 1024, 105 + 768));
}

static int t_mode_w, t_mode_h, t_mode_show;
static void __fastcall t_mode(void *app, void *edx, int w, int h, int again, int show) { t_mode_w = w; t_mode_h = h; t_mode_show = show; }

static void made_up_game(void)
{
    static BYTE low[NNUMBERS][8];                    /* the places below this program's memory are moved into it */
    for (int i = 0; i < NNUMBERS; i++)
        if (NUMBERS[i].at < 0x580000) NUMBERS[i].at = (DWORD)low[i] + 2;
    for (int i = 0; i < NNUMBERS; i++) {
        memcpy((void *)(NUMBERS[i].at - 2), NUMBERS[i].before, 2);
        *(DWORD *)NUMBERS[i].at = number_was(i);
    }
    BYTE *set = (BYTE *)SET_MODE;
    set[0] = 0xe9;                                   /* jmp to the test's own */
    *(DWORD *)(set + 1) = (DWORD)t_mode - (SET_MODE + 5);
    *(int *)GAME_W = 1920;
    *(int *)GAME_H = 1080;
}
static int test_caller(DWORD from) { return 1; }
static void the_change_of_screen(void)
{
    const long long flags = 1 | (7LL << 32);      /* again 1, show 7 */
    made_up_game();
    CHECK("the editor is known by who asks: its two calls, not the menu's", for_the_editor(0x65fd72) && for_the_editor(0x6601f6) &&
          !for_the_editor(0x65f30f));
    from_editor = test_caller;
    s_on = 1;
    on_mode(NULL, NULL, 800, 600, flags);
    CHECK("the editor's 800x600 becomes the screen's shape", t_mode_w == 1600 && t_mode_h == 900 && t_mode_show == 7 && g_editor.up);
    CHECK("  and the numbers in the code with it", *(DWORD *)NUMBERS[0].at == 1600 && *(DWORD *)NUMBERS[1].at == 900 &&
          **(float **)NUMBERS[4].at == 1.0f / 1600 && *(float *)NUMBERS[3].at == 737);
    on_mode(NULL, NULL, 1024, 768, flags);
    int as_before = 1;
    for (int i = 0; i < NNUMBERS; i++) as_before &= number_there(i);
    CHECK("the menu: the game's own screen and numbers again", t_mode_w == 1024 && t_mode_h == 768 && !g_editor.up && as_before);
    s_on = 0;
    on_mode(NULL, NULL, 800, 600, flags);
    CHECK("switched off: 800x600 stays", t_mode_w == 800 && t_mode_h == 600 && !g_editor.up);
}
/* The Art of Conquest's editor is the same on a screen of 1024x768, the tools from line 606 */
static void in_the_art_of_conquest(void)
{
    int w, h;
    build_test(BUILD_AOC);
    CHECK("The Art of Conquest: never a screen smaller than its editor", !editor_size(1024, 600, &w, &h) && size_is(1920, 1080, 1600, 900));
    CHECK("  its minimap goes to the bottom right", rect_is(editor_place(0, rect(886, 622, 1019, 755), 2580, 1080), 2442, 934, 2575, 1067));
    float map[4] = { 606, 0, 1024, 0 };
    editor_view(map, 2580, 1080);
    CHECK("  and its 3D view runs down to the tools", map[0] == 918 && map[2] == 2580);
    build_test(BUILD_EE);
}
static void another_build(void)
{
    made_up_game();
    CHECK("code that is not the game's: nothing is patched", !as_expected());
}

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);         /* the log's lock, as in the game */
    the_size();
    the_places();
    in_the_art_of_conquest();
    the_form();
    a_tab_caption();
    if (&t_game[0] > (BYTE *)0x580000 || &t_game[sizeof t_game] < (BYTE *)0x919900) { printf("FAIL  the made-up game memory is at %p\n", (void *)t_game); return 1; }
    DWORD old;
    VirtualProtect(t_game, sizeof t_game, PAGE_EXECUTE_READWRITE, &old);
    what_else_moves();
    a_whole_page();
    another_build();
    the_change_of_screen();
    return g_failed;
}
