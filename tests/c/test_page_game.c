/* The match's menu, the question box and the Briefing on a made-up game: every button is the game's own, a
   question answered No changes nothing, and the card keeps the page under it in sight. */
#include "../../src/renderer/page_game.c"
#include "../../src/renderer/page_brief.c"
#include "../../src/renderer/page_loading.c"
#include "page_fake.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static Form menu = { .id = 28 }, ask = { .id = -1 }, brief = { .id = 19 }, other = { .id = 500 };
static int fired(Form *f, int id) { return ((Ctl *)f_control(f, id))->fired; }
static void visit(Form *f)
{
    g_form = &other; page_frame();
    for (int i = 0; i < f->n; i++) f->c[i].fired = 0;
    g_form = f; page_frame();
}
static DWORD pixel(float x, float y)
{
    int w, h;
    const DWORD *px = page_pixels(&w, &h);
    float s = page_shown_page()->look.s;
    return px[(int)(y * s) * w + (int)(x * s)];
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    page_game = &fake;
    static const struct { int id; const wchar_t *name; } in_menu[] = {
        { 2971, L"Return to Game" }, { 2972, L"Resign" }, { 2973, L"Pause Game" }, { 2974, L"Restart Game" }, { 2976, L"Play Saved Game" },
        { 2977, L"Play Scenario" }, { 2978, L"Save Game" }, { 2980, L"Game Settings" }, { 2981, L"Quit this Game" },
        { 2975, L"Previous Messages" }, { 2979, L"Game Briefing" } };
    for (int i = 0; i < 11; i++) add(&menu, in_menu[i].id, in_menu[i].name);
    menu.c[9].mode = menu.c[10].mode = 0;                 /* a random map: the game shows neither */
    add(&ask, 0, L"Do you wish to restart this game?"); add(&ask, 1, L"Yes"); add(&ask, 2, L"No");
    add(&brief, 449, L""); add(&brief, 550, L""); add(&brief, 551, L""); add(&brief, 552, L""); add(&brief, 553, L"");
    add(&brief, 554, L""); add(&brief, 555, L"");
    add(&brief, 563, L"The scenario's own words.\n\nAnd a second paragraph of them.");

    /* ids of the page's buttons: their place in the list of items, from 1 */
    static const struct { int button, control; } nine[9] = {
        { 1, 2971 }, { 2, 2973 }, { 3, 2978 }, { 4, 2976 }, { 5, 2977 }, { 8, 2980 }, { 9, 2974 }, { 10, 2972 }, { 11, 2981 } };
    visit(&menu);
    CHECK("the match's menu opens over the game", !strcmp(page_open_name(), "GameMenu"));
    g_parts = page_parts(g_part, 256);
    CHECK("it has nine buttons, those the game shows", g_parts == 9);
    int all = 1;
    for (int i = 0; i < 9; i++) {
        visit(&menu);
        click(nine[i].button);
        all &= fired(&menu, nine[i].control) == 1;
    }
    CHECK("each presses the game's own", all);
    visit(&menu); key(0x01);
    CHECK("Esc returns to the game", fired(&menu, 2971) == 1);

    visit(&menu);
    DWORD before = pixel(420, 540);
    for (int i = 0; i < ask.n; i++) ask.c[i].fired = 0;
    g_form = &ask; page_frame();
    CHECK("the game's question comes up as a card", !strcmp(page_open_name(), "Questions"));
    DWORD under = pixel(420, 540);
    CHECK("  with the menu still in sight under it, darkened", under >> 24 && (under & 0xffffff) < (before & 0xffffff));
    click(2);
    CHECK("No presses the game's No and nothing else", fired(&ask, 2) == 1 && !fired(&ask, 1) && !fired(&menu, 2974));
    visit(&ask); key(0x01);
    CHECK("Esc is No", fired(&ask, 2) == 1 && !fired(&ask, 1));
    visit(&ask); key(0x1c);
    CHECK("Enter is Yes", fired(&ask, 1) == 1 && !fired(&ask, 2));
    g_form = &other; page_frame();                       /* left first: the kit puts back what it hid */
    ask.c[2].mode = 0;
    visit(&ask);
    CHECK("a message with one answer has one button", part_with(1) != NULL && part_with(2) == NULL);
    key(0x01);
    CHECK("  and Esc takes it", fired(&ask, 1) == 1);
    g_form = &other; page_frame();
    ask.c[2].mode = 1;

    visit(&brief);
    CHECK("the Briefing page opens", !strcmp(page_open_name(), "Briefing"));
    click(2);
    CHECK("History presses the game's and stays", fired(&brief, 551) == 1 && !strcmp(page_open_name(), "Briefing"));
    visit(&brief); click(6);
    CHECK("Start Mission presses the game's Start", fired(&brief, 554) == 1);
    visit(&brief); click(7);
    CHECK("Back the game's Back", fired(&brief, 555) == 1);
    visit(&brief); key(0x01);
    CHECK("and so does Esc", fired(&brief, 555) == 1);
    visit(&brief); click(4);
    page_frame();
    CHECK("Map gives way to the game's screen, where it is drawn", fired(&brief, 449) == 1 && !page_capture());

    static Form loading = { .id = 23 };
    add(&loading, 801, L""); add(&loading, 802, L""); add(&loading, 803, L"Loading Game");
    wcscpy(page_loading_line, L"Random Map - Highlands, Small");
    visit(&loading);
    CHECK("the loading screen gets EE+'s card", !strcmp(page_open_name(), "Loading") && !page_misfits());
    CHECK("  and the game goes on drawing its own picture, bar and words",
          loading.c[0].mode && loading.c[1].mode && loading.c[2].mode && !page_loading_line[0]);
    add(&loading, 865, L"");
    visit(&loading);
    page_frame();
    CHECK("online, with its remove buttons, it stays the game's", !page_capture());

    static const int sizes[3][2] = { { 1280, 720 }, { 1920, 1080 }, { 3440, 1440 } };
    Form *const forms[3] = { &menu, &ask, &brief };
    static const char *const what[3] = { "gamemenu", "question", "briefing" };
    menu.c[9].mode = menu.c[10].mode = 1;                 /* all eleven, in a scenario */
    for (int s = 0; s < 3; s++) {
        g_w = sizes[s][0]; g_h = sizes[s][1];
        for (int i = 0; i < 3; i++) {
            visit(forms[i]);
            g_mx = g_my = 0; page_frame();
            layout_fine(what[i]);
            picture(what[i]);
        }
    }
    return g_failed;
}
