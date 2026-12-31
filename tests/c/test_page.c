/* The page kit: when a page opens and steps aside, its parts by mouse and keyboard, lists, fields, lists that drop
   down and questions, on a made-up game. */
#include "../../src/renderer/page.c"
#include "../../src/renderer/page_forms.c"
#include "../../src/renderer/page_hide.c"
#include "../../src/renderer/page_engine.c"
#include "../../src/renderer/page_words.c"
#include "../../src/renderer/page_text.c"
#include "../../src/renderer/page_ground.c"
#include "../../src/renderer/page_parts.c"
#include "../../src/renderer/page_field.c"
#include "../../src/renderer/page_list.c"
#include "../../src/renderer/page_pointer.c"
#include "../../src/renderer/page_keys.c"
#include "../../src/renderer/page_arrows.c"
#include "../../src/renderer/page_window.c"
#include "page_fake.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static int pressed_b, pressed_off, ticks, escaped, asked = -2, ask_on, chosen = -1, activated, drop = 0;
static wchar_t typed[8];
static void row(Page *p, int i, Place r, int on, void *ctx)
{
    (void)ctx; (void)on;
    wchar_t t[32];
    _snwprintf(t, 32, L"row %d", i);
    page_text(p, (Place){ r.x + 10, r.y, r.w - 20, r.h }, PT_TEXT, PF_LEFT, t);
}
static void build(Page *p)
{
    static const wchar_t *const names[3] = { L"one", L"two", L"three" }, *const yesno[2] = { L"Yes", L"No" };
    page_ground(p, L"A test page");
    if (page_button(p, 1, (Place){ 100, 250, 300, 60 }, L"First", PB_DEFAULT)) page_press(11);
    if (page_button(p, 2, (Place){ 100, 330, 300, 60 }, L"Second", 0)) pressed_b++;
    if (page_button(p, 3, (Place){ 100, 410, 300, 60 }, L"Not to be had", PB_OFF)) pressed_off++;
    page_tick(p, 4, (Place){ 100, 490, 300, 40 }, L"Tick", &ticks);
    page_field(p, 5, (Place){ 100, 550, 300, 60 }, (PageTyped){ typed, 8, L"Type" });
    int r = page_list(p, 6, (Place){ 500, 250, 400, 300 }, (PageRows){ 20, 50, row, NULL }, &chosen);
    if (r == 2) activated++;
    page_drop(p, 7, (Place){ 1000, 250, 300, 50 }, (PageWords){ names, 3 }, &drop);
    if (page_button(p, 8, (Place){ 100, 640, 300, 60 }, L"Ask", 0)) ask_on = 1;
    if (page_button(p, 9, (Place){ 100, 720, 300, 60 }, L"No event", 0)) page_press(12);
    if (page_escape(p)) escaped++;
    if (ask_on) {
        asked = page_ask(p, 1, L"Delete the saved game?", yesno, 2);
        if (asked >= 0) { ask_on = 0; page_redraw(); }
    }
}
static int called_left, pictures;
static void called_build(Page *p)
{
    static const DWORD two[4] = { 0xff0000, 0xff0000, 0xff0000, 0xff0000 };
    page_silver(p, (Place){ p->w - 500, 0, 500, p->h });
    page_image(p, (Place){ p->w - 440, 100, 200, 200 }, (PagePicture){ two, 2, 2, 2 });
    pictures++;
    if (page_button(p, 1, (Place){ p->w - 440, 400, 300, 60 }, L"Close", 0) || page_escape(p)) { called_left++; page_leave(); }
}
static PageDef called = { .name = "Called", .flags = PAGE_OVER_GAME, .build = called_build };

static const int need[] = { 11, 12 };
static PageDef def = { .name = "Test", .form = 100, .need = need, .needs = 2, .build = build };

static void over_build(Page *p) { page_silver(p, (Place){ 100, 100, 400, 300 }); }
static const int over_need[] = { 11 };
static PageDef over = { .name = "Over", .form = 101, .need = over_need, .needs = 1, .flags = PAGE_OVER_GAME, .build = over_build };

/* a label of the game's: one line */
static void __attribute__((thiscall)) fake_label_draw(void *self) { (void)self; }
static unsigned __attribute__((thiscall)) fake_lines(void *self) { (void)self; return 1; }
static void *__attribute__((thiscall)) fake_line(void *self, unsigned i) { static char wide[16]; (void)self; (void)i; return wide; }
static const char *__attribute__((thiscall)) fake_narrow(void *self) { (void)self; return "The Roman Republic"; }

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    page_game = &fake;
    page_register(&def);
    page_register(&over);

    static Form bare = { .id = 100 }, full = { .id = 100 }, other = { .id = 500 };
    add(&bare, 11, L"a");
    add(&full, 11, L"a"); add(&full, 12, L"b");
    full.c[1].event = 0;

    g_form = &bare; page_frame();
    CHECK("a page whose control is missing does not open", !*page_open_name() && !page_capture());
    g_form = &other; page_frame();
    CHECK("another form keeps the game's own page", !page_capture());
    g_off = 1; g_form = &full; page_frame();
    CHECK("a page switched off does not open", !page_capture());
    g_off = 0; g_form = &other; page_frame(); g_form = &full; page_frame();
    CHECK("with all its controls the page opens", !strcmp(page_open_name(), "Test") && page_capture());

    CHECK("the first button can be clicked", click(1));
    CHECK("  it presses the game's own control, with its sound", full.c[0].fired == 1 && full.c[0].sounds == 1);
    click(1);
    CHECK("  a second click before the game has turned over does not press twice", full.c[0].fired == 1);
    Sleep(600); click(1);
    CHECK("  nor on a slow PC, where the game takes longer than half a second for it", full.c[0].fired == 1);
    Sleep(3000);
    click(1);
    CHECK("  nor after 3 s in which it drew only a few pictures", full.c[0].fired == 1);
    for (int i = 0; i < 8; i++) page_frame();
    click(1);
    CHECK("  a button that did nothing can be pressed again", full.c[0].fired == 2);
    click(2);
    CHECK("another button answers", pressed_b == 1);
    click(3);
    CHECK("a greyed button does nothing", pressed_off == 0);
    click(4);
    CHECK("a tick turns on", ticks == 1);

    pk.focus = 1; pk.keys = 0;
    key(0xd0);
    CHECK("arrow down goes to the button below", pk.focus == 2);
    key(0x1c);
    CHECK("Enter uses it", pressed_b == 2);
    key(0xd0);
    CHECK("arrows pass a greyed button", pk.focus == 4);
    key(0x39);
    CHECK("Space uses a tick", ticks == 0);
    key(0xc8);
    CHECK("arrow up goes back", pk.focus == 2);
    key(0x0f);
    CHECK("Tab goes on", pk.focus == 4);
    key(0x01);
    CHECK("Esc is told once", escaped == 1);
    key(0x0f);
    CHECK("the field has the keyboard", pk.focus == 5);
    key(0x1e); key(0x30); key(0x39); key(0x1e);
    CHECK("typing goes into the field", !wcscmp(typed, L"ab a"));
    key(0x0e);
    CHECK("Backspace takes the last letter", !wcscmp(typed, L"ab "));
    for (int i = 0; i < 20; i++) key(0x1e);
    CHECK("the field holds no more than it has room for", wcslen(typed) == 7);

    click(6);
    CHECK("a click in a list chooses the row under it", chosen == 3);
    pk.click_t = 0;
    point_at(6, 0.05f); page_click(); page_frame(); page_click(); page_frame();
    CHECK("a double click opens a row", chosen == 0 && activated == 1);
    key(0xcf);
    CHECK("End goes to the last row, in sight", chosen == 19 && pk_scroll_of(6)->top == 14);
    key(0xd0);
    CHECK("  and no further", chosen == 19 && pk_scroll_of(6)->top == 14);
    key(0xc7); key(0xc8);
    CHECK("Home goes to the first, and no further back", chosen == 0 && pk_scroll_of(6)->top == 0);
    point_at(6, 0.5f); page_wheel(1); page_frame();
    CHECK("the wheel does not scroll above the top", pk_scroll_of(6)->top == 0);
    page_wheel(-100); page_frame();
    CHECK("  nor below the end", pk_scroll_of(6)->top == 14);
    page_wheel(3); page_frame();
    CHECK("  and scrolls between", pk_scroll_of(6)->top == 11);

    click(7);
    CHECK("a drop-down list opens", pk.drop == 7);
    click(OVERLAY_ID + 2);
    CHECK("  a row chooses and closes it", drop == 2 && !pk.drop);
    click(7); key(0x01);
    CHECK("  Esc closes it, and is not the page's", !pk.drop && escaped == 1);
    pk.focus = 7; key(0x1c); key(0xc8); key(0x1c);
    CHECK("  by keyboard too", drop == 1 && !pk.drop);

    click(8);
    CHECK("a question comes up over the page", ask_on && part_with(ASK_ID) && part_with(ASK_ID + 1));
    int before = pressed_b;
    point_at(2, 0.5f); page_click(); page_frame();
    CHECK("  nothing behind it can be used", pressed_b == before && ask_on);
    CHECK("  the keyboard starts on the first answer", pk.focus == ASK_ID);
    key(0x01);
    CHECK("  Esc is the last answer", asked == 1 && !ask_on && escaped == 1);
    click(8); key(0x1c);
    CHECK("  Enter is the first", asked == 0 && !ask_on);
    click(8); click(ASK_ID + 1);
    CHECK("  and a click answers", asked == 1);

    click(9);
    page_frame();
    CHECK("a button that cannot be pressed leaves the game's page", !page_capture());
    page_frame();
    CHECK("  for this visit", !page_capture());
    g_form = &other; page_frame(); g_form = &full; page_frame();
    CHECK("  and the next visit tries again", page_capture());

    /* Steam: a form is shown a frame or more before its controls are in it */
    static Form late = { .id = 100 };
    g_form = &other; page_frame(); g_form = &late; page_frame();
    CHECK("a form still empty keeps the game's page", !page_capture());
    add(&late, 11, L"a"); page_frame();
    CHECK("  half full too", !page_capture());
    add(&late, 12, L"b"); page_frame();
    CHECK("  and the page opens when its controls are there", page_capture());

    /* a page that stands in for no form, over whatever is up */
    g_form = &other; page_frame(); g_form = &late; page_frame();
    pk.focus = 2; key(0x0f);
    int below_focus = pk.focus;
    page_call(&called); page_frame();
    CHECK("a called page comes up over the page", !strcmp(page_open_name(), "Called") && page_capture());
    int w, h;
    const DWORD *px = page_pixels(&w, &h);
    float sc = page_shown_page()->look.s;
    CHECK("  a picture is drawn scaled into its place", (px[(int)(200 * sc) * w + (int)((page_shown_page()->w - 340) * sc)] & 0xffffff) == 0xff0000);
    CHECK("  opaque", px[(int)(200 * sc) * w + (int)((page_shown_page()->w - 340) * sc)] >> 24 == 0xff);
    CHECK("  only what it draws covers the game", px[(int)(200 * sc) * w + 5] >> 24 == 0);
    key(0x01);
    CHECK("  leaving gives the page below back as it was", called_left == 1 && !strcmp(page_open_name(), "Test") && pk.focus == below_focus);
    g_form = &other; page_frame(); page_call(&called); page_frame();
    CHECK("  it comes up over a game's own page too", !strcmp(page_open_name(), "Called"));
    CHECK("  and hides nothing of the game's", other.n == 0 || other.c[0].mode == 1);
    g_form = &late; page_frame();
    CHECK("  a new form from the game closes it", !strcmp(page_open_name(), "Test"));
    g_form = NULL; page_frame(); page_call(&called); page_frame();
    CHECK("  and it needs no form", !strcmp(page_open_name(), "Called"));
    page_leave(); page_frame();
    CHECK("  left, nothing is left up", !page_capture());

    static const int screen[4][2] = { { 1024, 768 }, { 1920, 1080 }, { 3440, 1440 }, { 1280, 1024 } };
    int inside_art = 1;
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 9; k++) {
            int sw = screen[i][0], sh = screen[i][1], art = sh * 4 / 3 < sw ? sh * 4 / 3 : sw, at = (sw - art) / 2;
            RECT c = crop_of(sw, sh, 1.3f, (k % 3) * 0.5f, (k / 3) * 0.5f);
            inside_art &= c.left >= at + art * 8 / 100 && c.right <= at + art * 92 / 100 && c.top >= sh / 4 && c.bottom <= sh - sh / 10 &&
                          c.right > c.left && c.bottom > c.top;
        }
    CHECK("a card's picture comes from inside the painting at every shape of screen", inside_art);

    /* a class of the game's own reaches the engine's methods through a jump of its own */
    static void *imported = (void *)0x12345678;
    static BYTE jump[6] = { 0xff, 0x25 };
    static void *table[40], **object = table;
    void **slot = &imported;
    memcpy(jump + 2, &slot, 4);
    table[7] = jump;
    CHECK("a method the game's class takes from the engine is known through its jump", pk_is_of(&object, imported) && !pk_is_of(&object, (void *)0x1111));

    pk_ue.button_down = (void *)0x2222; pk_ue.button_up = (v_p)0x3333;
    table[34] = (void *)0x2222; table[35] = (void *)0x4444;
    CHECK("a button's own release is the entry after ButtonDown", own_release(&object) == (void *)0x4444);
    table[35] = (void *)0x3333;
    CHECK("  none when it keeps the engine's", !own_release(&object));
    pk_ue.button_down = NULL; pk_ue.button_up = NULL;

    /* The Art of Conquest has a label where an edit box's text is asked for */
    memset(table, 0, sizeof table);
    table[9] = (void *)fake_label_draw;
    pk_ue.button_up = (v_p)0x3333; pk_ue.button_draw = (void *)0x5555;
    pk_ue.label_draw = (void *)fake_label_draw; pk_ue.label_lines = fake_lines; pk_ue.label_line = fake_line; pk_ue.narrow = fake_narrow;
    char words[64];
    ge_get_text(&object, words, sizeof words);
    CHECK("a label's words are read as a label's, not with an edit box's functions", !strcmp(words, "The Roman Republic"));
    memset(&pk_ue, 0, sizeof pk_ue);

    static Form menu = { .id = 101 };
    add(&menu, 11, L"a"); add(&menu, 99, L"b");
    menu.c[1].mode = 0;
    g_form = &menu; page_frame();
    CHECK("over the game's picture the game's controls are hidden", page_capture() && menu.c[0].mode == 0);
    CHECK("  but still count as there", page_shows(11) && !page_shows(99));
    g_form = &other; page_frame(); g_form = &menu; page_frame();
    CHECK("  and again on the next visit", page_capture() && menu.c[0].mode == 0 && page_shows(11));
    pk.skip = g_form; page_frame();
    CHECK("  stepping aside gives them back as they were", !page_capture() && menu.c[0].mode == 1 && menu.c[1].mode == 0);

    /* a page whose picture never reaches the screen would leave it black */
    pk.skip = NULL; g_form = &other; page_frame(); g_form = &menu; page_frame();
    for (int i = 0; i < 70; i++) page_draw(640, 480);             /* no device: the frames go out without it */
    page_frame();
    CHECK("a page not yet a second up stays, however many frames went out", page_capture());
    pk.opened_at -= 2000;
    pk.drawn = 1; page_frame();
    CHECK("  one that was drawn stays", page_capture());
    pk.drawn = 0; page_frame(); page_frame();
    CHECK("  one that never was gives way to the game's own, with its controls back", !page_capture() && menu.c[0].mode == 1);
    return g_failed;
}
