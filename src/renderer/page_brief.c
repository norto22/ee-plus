/* page_brief.c - EE+'s Briefing page over a scenario's (form 19): its own texts on tabs, Start and Back. The map
   and the film are drawn by the game on that screen, so for them EE+'s page gives way to it. */
#include "page.h"

enum { SI_MAP = 449, SI_BRIEFING = 550, SI_HISTORY = 551, SI_HINTS = 552, SI_MOVIE = 553, SI_START = 554, SI_BACK = 555,
       SI_TEXT = 563 };
static const int need[] = { SI_BRIEFING, SI_HISTORY, SI_HINTS, SI_START, SI_BACK, SI_TEXT };
static int s_tab, s_new;
static wchar_t s_text[6000];

static void tabs(Page *p, Place r)
{
    static const struct { int control; const wchar_t *ours; int leaves; } tab[5] = {
        { SI_BRIEFING, L"Briefing", 0 }, { SI_HISTORY, L"History", 0 }, { SI_HINTS, L"Hints", 0 },
        { SI_MAP, L"Map", 1 }, { SI_MOVIE, L"Movie", 1 } };
    float x = r.x, w = (r.w - 4 * 12) / 5;
    for (int i = 0; i < 5; i++) {
        if (!page_shows(tab[i].control)) continue;
        if (page_button(p, 1 + i, (Place){ x, r.y, w, r.h }, tab[i].ours, i == s_tab ? PB_ON : 0) && page_press(tab[i].control)) {
            if (tab[i].leaves) page_give_way();
            else s_tab = i;
            page_redraw();
        }
        x += w + 12;
    }
}
static void build(Page *p)
{
    Place body = page_ground(p, L"Briefing"), col[2];
    static const float weights[2] = { 1.1f, 1 };
    page_columns(body, weights, 2, 19, col);
    tabs(p, (Place){ col[0].x, col[0].y, col[0].w, 60 });
    Place in = page_parch(p, (Place){ col[0].x, col[0].y + 76, col[0].w, col[0].h - 76 }, NULL);
    page_words(SI_TEXT, s_text, 6000);
    /* The Art of Conquest leaves the box empty until its first tab is pressed */
    if (s_new && !s_text[0]) page_press(SI_BRIEFING);
    s_new = 0;
    page_scroll_text(p, 8, in, PT_INK, s_text);
    page_picture(p, col[1], 1, 0.5f);
    if (page_oval(p, 6, page_foot(p, 1, 340), L"Start Mission", PB_DEFAULT)) page_press(SI_START);
    if (page_oval(p, 7, page_foot(p, 1, 240), L"Back", 0) || page_escape(p)) page_press(SI_BACK);
}
static void opened(void) { s_tab = 0; s_new = 1; }
static PageDef def = { .name = "Briefing", .form = 19, .need = need, .needs = 6, .build = build, .opened = opened };
PAGE_REGISTER(def)
