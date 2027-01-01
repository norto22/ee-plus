/* The main menu, Single Player and Game Tools: each button presses the game's own, by mouse and keyboard, and the
   pages fit every screen. */
/* the wiki is page_wiki.c's; here only whether it is there and that its button asks for it */
#define wiki_ready fake_wiki_ready
#define wiki_open fake_wiki_open
#include "../../src/renderer/page_menu.c"
#include "page_fake.h"
#include "../../src/renderer/page_kit.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static Form elsewhere = { .id = 500 }, menu = { .id = 12 }, single = { .id = 6 }, tools = { .id = 9 };

static void visit(Form *f) { g_form = &elsewhere; page_frame(); g_form = f; page_frame(); }
static Ctl *ctl(Form *f, int id) { return f_control(f, id); }
/* every button on a page presses its own control: part id, control id */
static void presses(Form *f, const char *page, const int (*pair)[2], int n)
{
    for (int i = 0; i < n; i++) {
        visit(f);
        int before = ctl(f, pair[i][1])->fired;
        click(pair[i][0]);
        char line[128];
        snprintf(line, sizeof line, "%s: button %d presses the game's control %d", page, pair[i][0], pair[i][1]);
        CHECK(line, ctl(f, pair[i][1])->fired == before + 1);
    }
}

static int g_wiki, g_wiki_opened;
int fake_wiki_ready(void) { return g_wiki; }
void fake_wiki_open(int object) { (void)object; g_wiki_opened++; }

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    page_game = &fake;
    add(&menu, 350, L"Single Player"); add(&menu, 351, L"Multiplayer"); add(&menu, 352, L"Game Tools");
    add(&menu, 353, L"Game Settings"); add(&menu, 354, L"Exit Game"); add(&menu, 3356, L"(c) 2001 Sierra");
    add(&single, 358, L"Play Campaign"); add(&single, 359, L"Play Scenario"); add(&single, 360, L"Play Random Map");
    add(&single, 361, L"Play Saved Game"); add(&single, 362, L"Learning Scenarios"); add(&single, 363, L"Main Menu");
    add(&single, 3116, L"Player Name"); add(&single, 3117, L"");
    snprintf(single.c[7].text, 64, "Player 1");
    add(&tools, 232, L"Scenario Editor"); add(&tools, 233, L"Campaign Editor"); add(&tools, 388, L"Main Menu");
    add(&tools, 2982, L"Civilization Builder");

    static Form broken = { .id = 12 };
    add(&broken, 350, L"Single Player");
    g_form = &broken; page_frame();
    CHECK("a menu with missing controls stays the game's", !page_capture());

    static const int in_menu[][2] = { { 1, 350 }, { 2, 351 }, { 3, 352 }, { 4, 353 }, { 5, 354 } };
    presses(&menu, "main menu", in_menu, 5);
    visit(&menu);
    CHECK("main menu: the game's buttons are hidden, its notice stays", ctl(&menu, 350)->mode == 0 && ctl(&menu, 3356)->mode == 1);
    key(0xd0); key(0x1c);
    CHECK("main menu: arrow and Enter press Multiplayer", ctl(&menu, 351)->fired == 2);

    CHECK("main menu: no Wiki button without a wiki", !part_with(6));
    g_wiki = 1;
    g_form = &broken; page_frame(); visit(&menu);
    click(6);
    CHECK("main menu: with one, its button opens it", g_wiki_opened == 1);

    static const int in_single[][2] = { { 1, 360 }, { 2, 358 }, { 3, 359 }, { 14, 361 }, { 4, 362 }, { 5, 363 } };
    presses(&single, "Single Player", in_single, 6);
    visit(&single);
    key(0x01);
    CHECK("Single Player: Esc goes back", ctl(&single, 363)->fired == 2);
    visit(&single);
    key(0x1c);
    CHECK("Single Player: Enter at once sets up a random map", ctl(&single, 360)->fired == 2);
    visit(&single);
    key(0xcd); key(0x1c);
    CHECK("Single Player: arrow right and Enter choose Campaigns", ctl(&single, 358)->fired == 2);
    visit(&single);
    click(20);
    key(0x0e); key(0x1e);
    CHECK("Single Player: the name typed is the game's", !strcmp(ctl(&single, 3117)->text, "Player a"));

    static const int in_tools[][2] = { { 1, 2982 }, { 2, 232 }, { 3, 233 }, { 4, 388 } };
    presses(&tools, "Game Tools", in_tools, 4);
    visit(&tools);
    key(0x01);
    CHECK("Game Tools: Esc goes back", ctl(&tools, 388)->fired == 2);

    static Form closed = { .id = 12 };
    closed = menu;
    ctl(&closed, 351)->mode = 0;
    visit(&closed);
    int before = ctl(&closed, 351)->fired;
    click(2);
    CHECK("a button the game has hidden is greyed and does nothing", ctl(&closed, 351)->fired == before);

    /* saved games of the Continue column: the newest first, the choice handed on */
    CreateDirectoryA("build/tests/game", NULL);
    CreateDirectoryA("build/tests/game/Data", NULL);
    CreateDirectoryA("build/tests/game/Data/Saved Games", NULL);
    snprintf(g_dir, sizeof g_dir, "build/tests/game");
    static const char *const names[5] = { "Greek 3, before the siege before the walls came down", "Highlands", "Continental, Regicide", "Greek 2", "My island" };
    for (int i = 0; i < 5; i++) {
        char path[MAX_PATH];
        snprintf(path, sizeof path, "build/tests/game/Data/Saved Games/%s.ees", names[i]);
        FILE *f = fopen(path, "wb");
        if (f) fclose(f);
        HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        SYSTEMTIME t = { 2026, 12, 0, (WORD)(28 - i), 21, 14, 0, 0 };
        FILETIME ft;
        SystemTimeToFileTime(&t, &ft);
        SetFileTime(h, NULL, NULL, &ft);
        CloseHandle(h);
    }
    visit(&single);
    CHECK("the newest four saved games are listed", s_saves == 4 && strstr(s_save[0].file, "Greek 3") && strstr(s_save[3].file, "Greek 2"));
    click(11);
    CHECK("a saved game opens the game's load page with it chosen", ctl(&single, 361)->fired == 2 && !strcmp(page_wanted_save, "Highlands.ees"));

    Form *const forms[3] = { &menu, &single, &tools };
    static const char *const what[3] = { "mainmenu", "singleplayer", "gametools" };
    for (int s = 0; s < 4; s++) {
        g_w = SIZES[s][0]; g_h = SIZES[s][1];
        for (int i = 0; i < 3; i++) {
            visit(forms[i]);
            g_mx = g_my = 0; page_frame();
            layout_fine(what[i]);
            picture(what[i]);
        }
        visit(&menu);
        int parts = page_parts(g_part, 256), beside = 1;
        float art = page_shown_page()->w - PAGE_H * 4 / 3;                /* where the painting starts, at the right edge */
        for (int i = 0; i < parts; i++) beside &= g_part[i].r.x + g_part[i].r.w <= art;
        if (art >= 960) CHECK("on a wide screen the main menu stands beside the painting, which is whole", parts && beside && pk.painting.x == art && pk.painting.h == PAGE_H);
        else CHECK("on another the painting stays in its place", parts && !pk.painting.w);
    }
    return g_failed;
}
