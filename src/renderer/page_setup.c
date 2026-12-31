/* page_setup.c - EE+'s Random Map page over the game's setup screen (form 26), single player: players on the left,
   the map in the middle, everything else on three tabs. Every choice is made in the game's own combo boxes and
   tick boxes; Start and Back are the game's own buttons. The same form is the online lobby: that one stays the
   game's. */
#include "page.h"
#include "page_ctl.h"
#include "page_setup_map.h"
#include "d3d11_backend.h"
#include "engineer.h"
#include <stdio.h>

enum { MS_CHAT = 2510, MS_START = 2511, MS_CANCEL = 2512, MS_NAME = 2531, MS_NAME_LABEL = 2547, MS_TEAM = 2563,
       MS_TEAM_LABEL = 2595, MS_CIT = 2629, MS_CIT_LABEL = 2645, MS_END = 2601, MS_TYPE = 2678, MS_SIZE = 2680, MS_MAP = 2682,
       MS_RES = 2684, MS_BEGIN = 2686, MS_UNITS = 2688, MS_WONDERS = 2690, MS_VARIANT = 2706, MS_HARD = 2708, MS_SPEED = 2710,
       MS_CHECK = 2715, MS_CHECK_WORDS = 2906 };
#define SLOTS 16
#define CHECKS 7
#define MOST 48                                           /* choices of one combo box */
enum { TAB_AGES, TAB_RULES, TAB_EE };
/* what the page works: a control the game only hides is there all the same, in both games */
static const int need[] = { MS_START, MS_CANCEL, MS_TYPE, MS_SIZE, MS_MAP, MS_RES, MS_BEGIN, MS_END, MS_UNITS, MS_WONDERS,
                            MS_VARIANT, MS_HARD, MS_SPEED };
#define NEEDS ((int)(sizeof need / sizeof need[0]))
static int s_tab;

/* ------------------------------------------------------------------ a combo box of the game's as our drop-down */
typedef struct { wchar_t text[MOST][40]; const wchar_t *name[MOST]; } Items;
static void combo(Page *p, int id, Place r, int control)
{
    static Items items[SLOTS * 3 + 16];                   /* kept: an open list reads them after build() */
    static int used;
    Items *s = &items[used++ % (SLOTS * 3 + 16)];
    int n = ctl_rows(control, 1), chosen = ctl_chosen(control, 1);
    if (n > MOST) n = MOST;
    for (int i = 0; i < n; i++) {
        ctl_row(control, 1, i, s->text[i], 40);
        s->name[i] = s->text[i];
    }
    if (page_drop(p, id, r, (PageWords){ s->name, n }, &chosen)) {
        ctl_choose(control, 1, chosen);
        page_redraw();
    }
}
/* what the game's combo box says now */
static void chosen_words(int control, wchar_t *out, int cap)
{
    out[0] = 0;
    int i = ctl_chosen(control, 1);
    if (i >= 0) ctl_row(control, 1, i, out, cap);
}
/* a choice where the game has one, or the words it shows instead */
static void either(Page *p, int id, Place r, int control, int words)
{
    if (page_shows(control)) combo(p, id, r, control);
    else if (words && page_shows(words)) page_text(p, r, PT_TEXT, PF_LEFT, page_name(words));
}

/* ------------------------------------------------------------------ players */
static void players(Page *p, Place col)
{
    Place in = page_pan(p, col, L"Players");
    float team = 140, cit = 150, name = in.w - team - cit - 16, y = in.y + 34;
    page_text(p, (Place){ in.x, in.y, name, 30 }, PT_SMALL_SOFT, PF_LEFT, L"Player");
    page_text(p, (Place){ in.x + name + 8, in.y, team, 30 }, PT_SMALL_SOFT, PF_LEFT, L"Team");
    page_text(p, (Place){ in.x + name + team + 16, in.y, cit, 30 }, PT_SMALL_SOFT, PF_LEFT, L"Citizens");
    float step = (in.y + in.h - y) / SLOTS;
    if (step > 50) step = 50;
    for (int i = 0; i < SLOTS; i++) {
        if (!page_shows(MS_NAME + i) && !page_shows(MS_NAME_LABEL + i)) continue;
        either(p, 100 + i, (Place){ in.x, y, name, step - 4 }, MS_NAME + i, MS_NAME_LABEL + i);
        either(p, 120 + i, (Place){ in.x + name + 8, y, team, step - 4 }, MS_TEAM + i, MS_TEAM_LABEL + i);
        either(p, 140 + i, (Place){ in.x + name + team + 16, y, cit, step - 4 }, MS_CIT + i, MS_CIT_LABEL + i);
        y += step;
    }
}

/* ------------------------------------------------------------------ the map */
static void the_map(Page *p, Place col)
{
    static wchar_t name[40];
    chosen_words(MS_MAP, name, 40);
    Place in = page_pan(p, col, *name ? name : L"Map");
    float side = in.w, most = in.h - 3 * 66 - 8;
    if (side > most) side = most;
    page_image(p, (Place){ in.x + (in.w - side) / 2, in.y, side, side }, (PagePicture){ map_painting(name), MAP_PX, MAP_PX, MAP_PX });
    static const struct { int control; const wchar_t *words; } under[3] = {
        { MS_MAP, L"Map" }, { MS_SIZE, L"Size" }, { MS_RES, L"Resources" } };
    for (int i = 0; i < 3; i++) {
        float y = in.y + in.h - (3 - i) * 66.0f;
        page_text(p, (Place){ in.x, y + 8, in.w * 0.34f, 52 }, PT_TEXT, PF_LEFT, under[i].words);
        either(p, 200 + i, (Place){ in.x + in.w * 0.36f, y + 8, in.w * 0.64f, 52 }, under[i].control, 0);
    }
}

/* ------------------------------------------------------------------ the settings */
static Place kv_row(Page *p, Place in, float *y, const wchar_t *words)
{
    page_text(p, (Place){ in.x, *y, in.w * 0.46f, 52 }, PT_TEXT, PF_LEFT, words);
    Place r = { in.x + in.w * 0.48f, *y, in.w * 0.52f, 52 };
    *y += 60;
    return r;
}
static void game_rows(Page *p, Place in, float *y, int tab)
{
    static const struct { int tab, control; const wchar_t *words; } row[] = {
        { TAB_AGES, MS_TYPE, L"Game type" }, { TAB_AGES, MS_BEGIN, L"Starting epoch" }, { TAB_AGES, MS_END, L"Ending epoch" },
        { TAB_RULES, MS_VARIANT, L"Game variant" }, { TAB_RULES, MS_HARD, L"Difficulty" }, { TAB_RULES, MS_SPEED, L"Game speed" },
        { TAB_RULES, MS_UNITS, L"Game unit limit" }, { TAB_RULES, MS_WONDERS, L"Wonders for victory" } };
    for (int i = 0; i < (int)(sizeof row / sizeof row[0]); i++)
        if (row[i].tab == tab && page_shows(row[i].control)) combo(p, 210 + i, kv_row(p, in, y, row[i].words), row[i].control);
}
static void game_ticks(Page *p, Place in, float y)
{
    static const wchar_t *const ours[CHECKS] = { L"Record the game", L"Reveal the map", L"Custom civilizations", L"Lock teams",
                                                 L"Lock speed", L"Cheat codes", L"Victory allowed" };
    for (int i = 0; i < CHECKS; i++) {
        if (!page_shows(MS_CHECK + i)) continue;
        const wchar_t *words = page_name(MS_CHECK_WORDS + i);
        int on = ctl_ticked(MS_CHECK + i, 0);
        if (page_tick(p, 230 + i, (Place){ in.x, y, in.w, 44 }, *words ? words : ours[i], &on)) {
            ctl_tick(MS_CHECK + i, 0, on);
            page_redraw();
        }
        y += 48;
    }
}
static void computers(Page *p, Place r)
{
    static const wchar_t *const names[2] = { L"The game's own", L"Stronger (EE+)" };
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    int on = GetPrivateProfileIntA("Computer", "Enabled", 1, ini) != 0;
    if (page_drop(p, 241, r, (PageWords){ names, 2 }, &on)) {
        WritePrivateProfileStringA("Computer", "Enabled", on ? "1" : "0", ini);
        page_redraw();
    }
}
static void our_rows(Page *p, Place in, float *y)
{
    static const wchar_t *const modes[4] = { L"Standard", L"Fast Start", L"Nomad", L"Regicide" };
    int mode = modes_page_choice();
    if (mode >= 0 && page_drop(p, 240, kv_row(p, in, y, L"Game mode"), (PageWords){ modes, 4 }, &mode)) {
        modes_page_set(mode, 1);
        page_redraw();
    }
    computers(p, kv_row(p, in, y, L"Computer players"));
    if (eng_available()) {
        int engineer = eng_wanted();
        if (page_tick(p, 242, (Place){ in.x, *y, in.w, 48 }, L"Engineer", &engineer)) {
            eng_set_wanted(engineer);
            page_redraw();
        }
        *y += 56;
    }
    page_text(p, (Place){ in.x, *y, in.w, 40 }, PT_SMALL_SOFT, PF_LEFT, L"Chosen for this match only.");
}
static void settings(Page *p, Place col)
{
    static const wchar_t *const tabs[3] = { L"Map & Ages", L"Rules", L"EE+" };
    Place in = page_pan(p, col, NULL);
    static const float weights[3] = { 1.7f, 1, 1 };
    Place tab[3];
    float y = in.y + 76;
    page_columns((Place){ in.x, in.y, in.w, 58 }, weights, 3, 10, tab);
    for (int i = 0; i < 3; i++)
        if (page_button(p, 10 + i, tab[i], tabs[i], i == s_tab ? PB_ON : 0)) {
            s_tab = i;
            page_redraw();
        }
    if (s_tab == TAB_EE) { our_rows(p, in, &y); return; }
    game_rows(p, in, &y, s_tab);
    if (s_tab == TAB_RULES) game_ticks(p, in, y + 6);
}

/* the game type on the screen is Random Map: only then do EE+'s modes apply to the match */
static int random_map(void)
{
    if (!page_shows(MS_TYPE)) return 1;                   /* Single Player: the game has no other type to offer */
    wchar_t type[40];
    chosen_words(MS_TYPE, type, 40);
    return !wcscmp(type, L"Random Map");
}
/* for the loading screen: what is about to be played */
static void say_loading(void)
{
    wchar_t map[40], size[40];
    chosen_words(MS_MAP, map, 40);
    chosen_words(MS_SIZE, size, 40);
    _snwprintf(page_loading_line, 127, L"Random Map - %ls, %ls", map, size);
    wchar_t first[40], last[40], units[40];
    chosen_words(MS_BEGIN, first, 40);
    chosen_words(MS_END, last, 40);
    chosen_words(MS_UNITS, units, 40);
    if (*first && *last && *units) _snwprintf(page_loading_facts, 159, L"%ls to %ls  \x00b7  Unit limit %ls", first, last, units);
}
static void build(Page *p)
{
    if (page_shows(MS_CHAT)) { page_give_way(); return; }         /* the online lobby is the game's */
    static const float weights[3] = { 1.15f, 0.9f, 1.15f };
    Place body = page_ground(p, L"Random Map"), col[3];
    page_columns(body, weights, 3, 19, col);
    modes_page_set(-1, random_map());
    players(p, col[0]);
    the_map(p, col[1]);
    settings(p, col[2]);
    if (page_oval(p, 1, page_foot(p, 1, 300), L"Start Game", PB_DEFAULT) && page_press(MS_START)) say_loading();
    if (page_oval(p, 2, page_foot(p, 1, 240), L"Back", 0) || page_escape(p)) page_press(MS_CANCEL);
}
static void opened(void) { s_tab = TAB_AGES; }
/* one that is missing, or a list that cannot be read, would leave a choice out without a word: the game's page then */
static int fits(void *form)
{
    if (!ctl_ready()) return 0;
    for (int i = 0; i < CHECKS; i++) if (!page_game->control(form, MS_CHECK + i)) return 0;
    for (int i = 0; i < SLOTS; i++)
        if (!page_game->control(form, MS_NAME + i) || !page_game->control(form, MS_TEAM + i) || !page_game->control(form, MS_CIT + i)) return 0;
    return 1;
}
static PageDef def = { .name = "RandomMap", .form = 26, .need = need, .needs = NEEDS, .build = build, .opened = opened, .fits = fits };
PAGE_REGISTER(def)
