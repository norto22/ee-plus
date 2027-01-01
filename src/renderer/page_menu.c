/* page_menu.c - the main menu, Single Player and Game Tools (#111, #112, #118). Control ids from dbuicontrols.dat. */
#include "page.h"
#include "build.h"
#include "version.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAIN_SINGLE = 350, MAIN_MULTI = 351, MAIN_TOOLS = 352, MAIN_SETTINGS = 353, MAIN_EXIT = 354, MAIN_COPYRIGHT = 3356 };
/* what is written on a button: the game's own word, or ours where it has none */
static const wchar_t *word(int control, const wchar_t *ours)
{
    const wchar_t *n = page_name(control);
    return *n ? n : ours;
}
/* a button for one of the game's: greyed when the game has hidden its own, and pressing the game's */
typedef struct { const wchar_t *label; int control, flags; } Press;
static void game_button(Page *p, int id, Place r, Press b)
{
    if (!page_shows(b.control)) b.flags = (b.flags & ~PB_ON) | PB_OFF;
    if (!page_button(p, id, r, b.label, b.flags)) return;
    if (b.control == MAIN_EXIT) ee_exit_begins(0);        /* first: the press may not come back */
    page_press(b.control);
}
static void game_oval(Page *p, int id, Place r, int control, const wchar_t *ours)
{
    if (page_oval(p, id, r, word(control, ours), 0)) page_press(control);
}

/* ------------------------------------------------------------------ main menu (form 12) */
static const int main_need[] = { MAIN_SINGLE, MAIN_MULTI, MAIN_TOOLS, MAIN_SETTINGS, MAIN_EXIT };
static const int main_keep[] = { MAIN_COPYRIGHT };       /* the game goes on showing whose it is */
static char s_player[64];

/* the name the game has in its settings; Single Player keeps it up to date while it is up */
static void player_read(void)
{
    HKEY k;
    DWORD size = sizeof s_player - 1, type = 0;
    if (s_player[0] || RegOpenKeyExA(HKEY_CURRENT_USER, ee_regkey(), 0, KEY_READ, &k)) return;
    if (RegQueryValueExA(k, "Player Name", NULL, &type, (BYTE *)s_player, &size) || type != REG_SZ) s_player[0] = 0;
    RegCloseKey(k);
}
/* The main menu's painting is 4:3 in the middle of a wider screen, with a blur on both sides. On an ultrawide one it
   stands at the right edge instead, whole, and all the room beside it is one column of stone with the panel in it. */
static Place main_panel(Page *p, float h)
{
    float art = p->h * 4 / 3, side = p->w - art;
    if (side < 960) return (Place){ 77, 96, 576, h };
    Place column = { 0, 0, side, p->h };
    look_dark(&p->look, column);
    look_fill(&p->look, (Place){ side - 4, 0, 4, p->h }, LOOK_LINE, 0);
    page_solid(p, column);
    page_painting(p, (Place){ side, 0, art, p->h });
    return (Place){ (side - 640) / 2, (p->h - h) / 2, 640, h };
}
static void main_build(Page *p)
{
    static const struct { int control; const wchar_t *ours; } item[5] = {
        { MAIN_SINGLE, L"Single Player" }, { MAIN_MULTI, L"Multiplayer" }, { MAIN_TOOLS, L"Game Tools" },
        { MAIN_SETTINGS, L"Game Settings" }, { MAIN_EXIT, L"Exit Game" } };
    int wiki = wiki_ready() != 0, rows = 5 + wiki;
    Place in = page_silver(p, main_panel(p, (s_player[0] ? 640.0f : 590.0f) + wiki * 74));
    page_text(p, (Place){ in.x, in.y, in.w, 90 }, PT_TITLE, PF_LEFT, ON_AOC ? L"Art of Conquest" : L"Empire Earth");
    page_text(p, (Place){ in.x, in.y + 92, in.w, 30 }, PT_SMALL_SOFT, PF_LEFT, EEP_W(EEP_NAME) L" " EEP_W(EEP_VERSION));
    for (int i = 0; i < 5; i++) {
        int at = i + (wiki && item[i].control == MAIN_EXIT);      /* the wiki stands before Exit Game */
        game_button(p, i + 1, (Place){ in.x, in.y + 144 + at * 74, in.w, 61 }, (Press){ word(item[i].control, item[i].ours), item[i].control, i ? 0 : PB_ON | PB_DEFAULT });
    }
    if (wiki && page_button(p, 6, (Place){ in.x, in.y + 144 + 4 * 74, in.w, 61 }, L"Wiki", 0)) wiki_open(0);
    if (s_player[0]) {
        wchar_t line[96];
        _snwprintf(line, 95, L"Playing as %hs", s_player);
        line[95] = 0;
        page_text(p, (Place){ in.x, in.y + 144 + rows * 74 + 8, in.w, 34 }, PT_SMALL_SOFT, PF_LEFT | PF_CUT, line);
    }
}
static PageDef main_page = { .name = "MainMenu", .form = 12, .need = main_need, .needs = 5, .flags = PAGE_OVER_GAME,
                             .build = main_build, .opened = player_read, .keep = main_keep, .keeps = 1 };
PAGE_REGISTER(main_page)

/* ------------------------------------------------------------------ Single Player (form 6) */
enum { SP_CAMPAIGN = 358, SP_SCENARIO = 359, SP_RANDOM = 360, SP_LOAD = 361, SP_LEARNING = 362, SP_BACK = 363,
       SP_NAME = 3117 };
static const int sp_need[] = { SP_CAMPAIGN, SP_SCENARIO, SP_RANDOM, SP_LOAD, SP_LEARNING, SP_BACK, SP_NAME };
/* the newest saved games, by name and time only: what is in them is the Saved Games page's to read */
#define SAVES 4
static struct { char file[260]; wchar_t name[128], when[32]; FILETIME at; } s_save[SAVES];
static int s_saves;
static wchar_t s_name[64];

static void saves_read(void)
{
    char find[MAX_PATH];
    snprintf(find, sizeof find, "%s\\Data\\Saved Games\\*.ees", g_dir);
    WIN32_FIND_DATAA f;
    HANDLE h = FindFirstFileA(find, &f);
    s_saves = 0;
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        int at = 0;
        while (at < s_saves && CompareFileTime(&s_save[at].at, &f.ftLastWriteTime) >= 0) at++;
        if (at >= SAVES || f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (s_saves < SAVES) s_saves++;
        memmove(&s_save[at + 1], &s_save[at], (size_t)(s_saves - 1 - at) * sizeof s_save[0]);
        snprintf(s_save[at].file, sizeof s_save[at].file, "%s", f.cFileName);
        s_save[at].at = f.ftLastWriteTime;
    } while (FindNextFileA(h, &f));
    FindClose(h);
    for (int i = 0; i < s_saves; i++) {
        MultiByteToWideChar(CP_ACP, 0, s_save[i].file, -1, s_save[i].name, 128);
        s_save[i].name[127] = 0;
        wchar_t *dot = wcsrchr(s_save[i].name, L'.');
        if (dot) *dot = 0;
        FILETIME local;
        SYSTEMTIME t;
        FileTimeToLocalFileTime(&s_save[i].at, &local);
        FileTimeToSystemTime(&local, &t);
        static const wchar_t *const month[12] = { L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec" };
        _snwprintf(s_save[i].when, 32, L"%d %ls, %02d:%02d", t.wDay, month[(t.wMonth + 11) % 12], t.wHour, t.wMinute);
    }
}
static void name_read(void)
{
    char name[64];
    page_get_text(SP_NAME, name, sizeof name);
    if (!MultiByteToWideChar(CP_ACP, 0, name, -1, s_name, 64)) s_name[0] = 0;
    s_name[63] = 0;
    snprintf(s_player, sizeof s_player, "%s", name);
}
static void name_write(void)
{
    if (!WideCharToMultiByte(CP_ACP, 0, s_name, -1, s_player, sizeof s_player, NULL, NULL)) s_player[0] = 0;
    page_set_text(SP_NAME, s_player);
}
static void sp_opened(void)
{
    saves_read();
    name_read();
}
/* one saved game in the Continue column: its name over its time */
static void save_entry(Page *p, int id, Place r, int i, int big)
{
    int hover = page_state(id) == LOOK_HOVER;
    look_sunk(&p->look, r, hover ? 0x4a483d : LOOK_SUNK, 14);
    float line = big ? 34 : 29;
    page_text(p, (Place){ r.x + 14, r.y + 5, r.w - 28, line }, big ? PT_TEXT : PT_SMALL, PF_LEFT | PF_CUT, s_save[i].name);
    page_text(p, (Place){ r.x + 14, r.y + 5 + line, r.w - 28, r.h - line - 8 }, PT_SMALL_SOFT, PF_LEFT, s_save[i].when);
    if (page_area(p, id, r, 0)) {
        snprintf(page_wanted_save, sizeof page_wanted_save, "%s", s_save[i].file);
        page_press(SP_LOAD);
    }
}
/* a card: its name, what it is for, the part of the painting on it and its button */
typedef struct { const wchar_t *title, *what; float u, v; Press press; } Card;
static void card(Page *p, Place r, int id, const Card *c)
{
    Place in = page_pan(p, r, NULL);
    page_picture(p, (Place){ in.x, in.y, in.w, 300 }, c->u, c->v);
    page_text(p, (Place){ in.x, in.y + 318, in.w, 42 }, PT_HEADING, PF_LEFT, c->title);
    page_text(p, (Place){ in.x, in.y + 372, in.w, in.h - 372 - 80 }, PT_SMALL_SOFT, PF_LEFT | PF_TOP | PF_WRAP, c->what);
    game_button(p, id, (Place){ in.x, in.y + in.h - 61, in.w, 61 }, c->press);
}
static void sp_build(Page *p)
{
    if (campaigns_pass(p)) return;
    Place body = page_ground(p, word(0, L"Single Player")), col[4];
    static const float weights[4] = { 1, 1, 1, 1.15f };
    page_text(p, (Place){ p->w - 48 - 460 - 260, 40, 244, 62 }, PT_INK, PF_RIGHT, word(3116, L"Player Name"));
    if (page_field(p, 20, (Place){ p->w - 48 - 460, 40, 460, 62 }, (PageTyped){ s_name, 32, NULL })) name_write();
    page_columns(body, weights, 4, 19, col);
    static const Card cards[3] = {
        { L"Random Map", L"A new map every time, against the computer.", 0.5f, 0.5f, { L"Set up a match", SP_RANDOM, PB_ON | PB_DEFAULT } },
        { L"Campaigns", L"The campaigns, one scenario after the other.", 0, 1, { L"Choose", SP_CAMPAIGN, 0 } },
        { L"Scenarios", L"Single maps, yours too.", 1, 0, { L"Choose", SP_SCENARIO, 0 } } };
    for (int i = 0; i < 3; i++) card(p, col[i], i + 1, &cards[i]);
    Place in = page_pan(p, col[3], L"Continue");
    if (s_saves) save_entry(p, 10, (Place){ in.x, in.y, in.w, 82 }, 0, 1);
    else page_text(p, (Place){ in.x, in.y, in.w, 82 }, PT_SMALL_SOFT, PF_LEFT | PF_WRAP, L"No saved games yet.");
    if (s_saves > 1) page_text(p, (Place){ in.x, in.y + 96, in.w, 40 }, PT_HEADING, PF_LEFT, L"Saved games");
    for (int i = 1; i < s_saves; i++) save_entry(p, 10 + i, (Place){ in.x, in.y + 148 + (i - 1) * 74, in.w, 68 }, i, 0);
    game_button(p, 14, (Place){ in.x, in.y + in.h - 61, in.w, 61 }, (Press){ L"All saved games", SP_LOAD, 0 });
    /* the game's own name for this one; the plan's picture has no place for it, the old page has it */
    game_button(p, 4, page_foot(p, 0, 360), (Press){ word(SP_LEARNING, L"Learning Scenarios"), SP_LEARNING, 0 });
    game_oval(p, 5, page_foot(p, 1, 320), SP_BACK, L"Main Menu");
    if (page_escape(p)) page_press(SP_BACK);
}
static PageDef sp_page = { .name = "SinglePlayer", .form = 6, .need = sp_need, .needs = 7, .build = sp_build, .opened = sp_opened };
PAGE_REGISTER(sp_page)

/* ------------------------------------------------------------------ Game Tools (form 9) */
enum { GT_SCENARIO = 232, GT_CAMPAIGN = 233, GT_BACK = 388, GT_CIV = 2982 };
static const int gt_need[] = { GT_SCENARIO, GT_CAMPAIGN, GT_BACK, GT_CIV };
static void gt_build(Page *p)
{
    static const struct { int control; const wchar_t *ours, *what; } tile[3] = {
        { GT_CIV, L"Civilization Builder", L"Your own civilization, bonus by bonus." },
        { GT_SCENARIO, L"Scenario Editor", L"Maps and stories of your own." },
        { GT_CAMPAIGN, L"Campaign Editor", L"Scenarios joined to a campaign." } };
    static const float weights[3] = { 1, 1, 1 };
    Place body = page_ground(p, L"Game Tools"), col[3];
    page_columns(body, weights, 3, 19, col);
    for (int i = 0; i < 3; i++) {
        Card c = { word(tile[i].control, tile[i].ours), tile[i].what, i * 0.5f, 0.5f,
                   { L"Open", tile[i].control, i ? 0 : PB_ON | PB_DEFAULT } };
        card(p, col[i], i + 1, &c);
    }
    game_oval(p, 4, page_foot(p, 1, 320), GT_BACK, L"Main Menu");
    if (page_escape(p)) page_press(GT_BACK);
}
static PageDef gt_page = { .name = "GameTools", .form = 9, .need = gt_need, .needs = 4, .build = gt_build };
PAGE_REGISTER(gt_page)
