/* page_game.c - a match's own menu (form 28) and the game's question box (the form with no number: "Delete
   selected file?", Restart, Quit, Resign, Overwrite) in EE+'s look. Every button is the game's own, with the
   game's words, and one the game has hidden is not there; one it has greyed by hiding stays out. */
#include "page.h"

enum { GM_RETURN = 2971, GM_RESIGN = 2972, GM_PAUSE = 2973, GM_RESTART = 2974, GM_MESSAGES = 2975, GM_LOAD = 2976,
       GM_SCENARIO = 2977, GM_SAVE = 2978, GM_BRIEFING = 2979, GM_SETTINGS = 2980, GM_QUIT = 2981 };
static const int gm_need[] = { GM_RETURN, GM_RESIGN, GM_PAUSE, GM_RESTART, GM_LOAD, GM_SCENARIO, GM_SAVE, GM_SETTINGS, GM_QUIT };

static const struct { int control; const wchar_t *ours; } item[] = {
    { GM_RETURN, L"Return to Game" }, { GM_PAUSE, L"Pause Game" }, { GM_SAVE, L"Save Game" }, { GM_LOAD, L"Play Saved Game" },
    { GM_SCENARIO, L"Play Scenario" }, { GM_BRIEFING, L"Game Briefing" }, { GM_MESSAGES, L"Previous Messages" },
    { GM_SETTINGS, L"Game Settings" }, { GM_RESTART, L"Restart Game" }, { GM_RESIGN, L"Resign" }, { GM_QUIT, L"Quit this Game" } };
#define ITEMS ((int)(sizeof item / sizeof item[0]))

/* two columns, on a panel wide enough to cover the game's own painted box behind it */
static void menu_build(Page *p)
{
    int shown = 0;
    for (int i = 0; i < ITEMS; i++) shown += page_shows(item[i].control) != 0;
    int rows = (shown + 1) / 2;
    float wide = p->w * 0.6f, button = wide / 2 - 60 > 540 ? 540 : wide / 2 - 60;
    Place in = page_silver(p, (Place){ (p->w - wide) / 2, 60, wide, 200.0f + rows * 74 });
    page_text(p, (Place){ in.x, in.y, in.w, 60 }, PT_TITLE, PF_CENTER, L"Game Menu");
    for (int i = 0, at = 0; i < ITEMS; i++) {
        if (!page_shows(item[i].control)) continue;
        const wchar_t *words = page_name(item[i].control);
        float x = p->w / 2 + (at < rows ? -button - 12 : 12);
        if (page_button(p, i + 1, (Place){ x, in.y + 90 + at % rows * 74.0f, button, 61 }, *words ? words : item[i].ours,
                        i ? 0 : PB_ON | PB_DEFAULT))
            page_press(item[i].control);
        at++;
    }
    if (page_escape(p)) page_press(GM_RETURN);
}
static PageDef menu_page = { .name = "GameMenu", .form = 28, .need = gm_need, .needs = 9, .flags = PAGE_OVER_GAME, .build = menu_build };
PAGE_REGISTER(menu_page)

/* ------------------------------------------------------------------ the question box */
enum { Q_TEXT = 0, Q_FIRST = 1, Q_SECOND = 2 };
static const int q_need[] = { Q_TEXT, Q_FIRST };

static void question_build(Page *p)
{
    static const wchar_t *const ours[2] = { L"Yes", L"No" };
    static wchar_t text[600];
    int two = page_shows(Q_SECOND) != 0;
    float wide = p->w * 0.44f > 840 ? p->w * 0.44f : 840;  /* it covers the game's own box, which grows with the screen */
    Place in = page_silver(p, (Place){ (p->w - wide) / 2, 320, wide, 440 });
    page_words(Q_TEXT, text, 600);
    page_text(p, (Place){ in.x, in.y, in.w, in.h - 120 }, PT_TEXT, PF_CENTER | PF_WRAP, text);
    int esc = page_escape(p);
    for (int i = 0; i < 1 + two; i++) {
        const wchar_t *words = page_name(Q_FIRST + i);
        float x = p->w / 2 + (two ? (i ? 10.0f : -310.0f) : -150.0f);
        if (page_oval(p, i + 1, (Place){ x, in.y + in.h - 76, 300, 70 }, *words ? words : ours[i], i ? 0 : PB_DEFAULT) ||
            (esc && i == two))                             /* Esc is the last answer */
            page_press(Q_FIRST + i);
    }
}
static PageDef question_page = { .name = "Questions", .form = -1, .need = q_need, .needs = 2,
                                 .flags = PAGE_OVER_GAME | PAGE_CARD, .build = question_build };
PAGE_REGISTER(question_page)
