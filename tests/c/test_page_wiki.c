/* The wiki's pages: the full page, the panel beside a match, search, links and F1 (page_wiki.c). */
#include "page_fake.h"
#include "../../src/renderer/page_wiki.c"

static int g_match, g_selected, g_loaded;
static WikiPage g_wiki[60];
static void link_to(int from, int list, int to, int percent)
{
    WikiPage *w = &g_wiki[from];
    w->link[list][w->links[list]].page = (short)to;
    w->link[list][w->links[list]++].percent = (short)percent;
}
/* pages 0-39 units, 40-49 buildings, 50-54 ages, 55-59 powers */
typedef struct { int to, kind; const wchar_t *name; } Kind;
static const Kind KIND[] = { { 40, WK_UNITS, L"Unit %d" }, { 50, WK_BUILDINGS, L"Building %d" }, { 55, WK_AGES, L"Age %d" }, { 60, WK_POWERS, L"Ships - Galleys, Transports %d" } };
static void values(WikiPage *w, int i)                      /* a unit or a building */
{
    w->first = i % 14;
    w->object = 100 + i;
    w->picture = i;
    w->seconds = 40;
    w->stats = 1;
    for (int k = 0; k < 5; k++) w->price[k] = 100 + k;
    for (int k = 0; k < WS_ARMOUR + 6; k++) w->stat[k] = 4.5f + (float)k;
    w->stat[WS_WEAPON] = 2;
}
static int load(WikiPage **out)
{
    static const wchar_t *const NAME[6] = { L"Clubman", L"Galley - Middle Ages", L"Battleship - Middle Ages", L"Helicopter Anti-Tank", L"Spearman", L"Machine Gun" };
    const Kind *kind = KIND;
    g_loaded++;
    for (int i = 0; i < 60; i++) {
        WikiPage *w = &g_wiki[i];
        while (i >= kind->to) kind++;
        w->kind = kind->kind;
        w->group = min(i / 5, 9);
        w->first = i - 50;
        w->last = 13;
        w->picture = -1;
        _snwprintf(w->name, 48, kind->name, i);
        if (i < 50) values(w, i);
    }
    for (int k = 0; k < 6; k++) { _snwprintf(g_wiki[k].name, 48, L"%ls", NAME[k]); link_to(0, WL_STRONG, k + 1, 200); link_to(0, WL_WEAK, k + 7, 300); }
    link_to(0, WL_MADE, 40, 0); link_to(0, WL_BEFORE, 4, 0); link_to(0, WL_AFTER, 5, 0);
    *out = g_wiki;
    return 60;
}
static int no_picture(int number, DWORD *out) { for (int i = 0; i < WIKI_PIC * WIKI_PIC; i++) out[i] = (DWORD)(number * 4000 + i); return 1; }
static int selected(void) { return g_selected; }
static int in_match(void) { return g_match; }
static const WikiGame game = { load, no_picture, selected, in_match };
static Form g_menu = { .id = 500 };

static void press_f1(void) { wiki_key(); page_frame(); page_frame(); }

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    page_game = &fake;
    wiki_game = &game;
    g_form = &g_menu;
    page_frame();
    CHECK("it is there", wiki_ready() && wiki_ready() && g_loaded == 1);
    wiki_open(0); page_frame(); page_frame();
    CHECK("the full page opens from the menu", !strcmp(page_open_name(), "Wiki"));
    for (int i = 0; i < 4; i++) {
        g_w = SIZES[i][0]; g_h = SIZES[i][1];
        page_frame(); page_redraw(); page_frame();
        layout_fine("the wiki");
        if (i % 2 == 0) picture("wiki");
    }
    g_w = 1920; g_h = 1080; page_frame(); page_redraw(); page_frame();
    CHECK("a link opens its page", wiki_at.page == 0 && click(ID_LINK + WL_BEFORE * WIKI_LINKS) && wiki_at.page == 4);
    CHECK("Previous leads back", click(ID_BEFORE) && wiki_at.page == 0);
    for (int k = 0; k < WK_KINDS; k++) { click(ID_KIND + k); page_frame(); layout_fine("a kind"); }
    key(0x1e);
    CHECK("typing finds, from anywhere on the page", !wcscmp(wiki_at.find, L"a") && wiki_at.rows > 0);
    layout_fine("found");
    key(0x30); key(0x30); key(0x30);
    CHECK("nothing found says so, and does no harm", wiki_at.rows == 0);
    layout_fine("nothing found");
    key(0x01); page_frame(); page_frame();
    if (page_capture()) { key(0x01); page_frame(); }
    CHECK("Esc closes it", !page_capture());

    g_match = 1; g_selected = 104;
    press_f1();
    CHECK("F1 in a match: what is selected", page_capture() && wiki_at.page == 4);
    g_selected = 100;
    press_f1();
    CHECK("F1 again closes it", !page_capture());
    for (int i = 0; i < 4; i++) {
        g_w = SIZES[i][0]; g_h = SIZES[i][1];
        press_f1();
        CHECK("open beside the match", page_capture() && wiki_at.page == 0);
        layout_fine("the panel");
        if (i % 2 == 0) picture("wiki_match");
        press_f1();
    }
    g_w = 1920; g_h = 1080;
    g_selected = 99999;
    press_f1();
    CHECK("an object without a page: the page seen last", page_capture() && wiki_at.page == 0);
    click(ID_FULL); page_frame(); page_frame();
    CHECK("the full page from the panel", page_capture() && part_with(ID_KIND) != NULL);
    click(ID_BACK); page_frame();
    CHECK("Back closes it", !page_capture());
    return g_failed;
}
