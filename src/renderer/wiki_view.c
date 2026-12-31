/* wiki_view.c - one page of the wiki on parchment, with its links to others (wiki_show.h). */
#include "wiki_show.h"
#include <stdio.h>

/* a name that leads to its page, with a percentage at the right when it has one */
static void link_row(Page *p, int id, Place r, const WikiLink *k, int *chosen)
{
    int hot = page_state(id) == LOOK_HOVER;
    float part = k->percent ? 0.8f : 1;
    if (hot) look_fill(&p->look, r, LOOK_TITLE, 0);
    look_fill(&p->look, (Place){ r.x, r.y + r.h - 1, r.w, 1 }, LOOK_RULE, 0);
    page_text(p, (Place){ r.x + 6, r.y, r.w * part - 8, r.h }, PT_SMALL_INK, PF_LEFT, wiki_page[k->page].name);
    if (k->percent) {
        wchar_t t[16];
        _snwprintf(t, 16, L"%d%%", k->percent);
        page_text(p, (Place){ r.x + r.w * part, r.y, r.w * (1 - part) - 6, r.h }, PT_SMALL_INK, PF_RIGHT, t);
    }
    if (page_area(p, id, r, 0)) *chosen = k->page;
}
/* where it is made, what it comes from and what it becomes beside each other; under them what it is strong and weak
   against, as many as there is room for (the strongest come first) */
static void link_rows(Page *p, Place r, const WikiPage *w, int *chosen)
{
    static const wchar_t *const WHAT[WL_LISTS] = { L"Made at", L"Comes from", L"Becomes", L"Strong against", L"Weak against" };
    static const float even[3] = { 1, 1, 1 };
    enum { ROW = 36, HEAD = 34 };
    Place c[3];
    int one = 0;
    page_columns((Place){ r.x, r.y, r.w, HEAD + ROW }, even, 3, 20, c);
    for (int l = WL_MADE; l <= WL_AFTER; l++) {
        if (!w->links[l]) continue;
        page_text(p, (Place){ c[one].x, r.y, c[one].w, HEAD }, PT_LABEL_INK, PF_LEFT, l == WL_BEFORE && w->kind == WK_BUILDINGS ? L"Was before" : WHAT[l]);
        link_row(p, ID_LINK + l * WIKI_LINKS, (Place){ c[one].x, r.y + HEAD, c[one].w, ROW }, &w->link[l][0], chosen);
        one++;
    }
    if (one) { r.y += HEAD + ROW + 12; r.h -= HEAD + ROW + 12; }
    page_columns(r, even, 2, 28, c);
    int room = (int)((r.h - HEAD) / ROW);
    for (int l = WL_STRONG; l <= WL_WEAK; l++) {
        Place in = c[l == WL_WEAK && w->links[WL_STRONG]];
        if (!w->links[l] || room < 1) continue;
        page_text(p, (Place){ in.x, in.y, in.w, HEAD }, PT_LABEL_INK, PF_LEFT, WHAT[l]);
        for (int i = 0; i < min(w->links[l], room); i++)
            link_row(p, ID_LINK + l * WIKI_LINKS + i, (Place){ in.x, in.y + HEAD + (float)(i * ROW), in.w, ROW }, &w->link[l][i], chosen);
    }
}
/* everything an age brings, or every bonus of a civilization's group */
static short s_brings[400];
/* cppcheck-suppress constParameterCallback */
static void bring_row(Page *p, int row, Place r, int chosen, void *ctx)
{
    (void)chosen;
    const WikiPage *b = &((const WikiPage *)ctx)[s_brings[row]];
    page_text(p, (Place){ r.x + 14, r.y, r.w * 0.62f, r.h }, PT_SMALL, PF_LEFT, b->name);
    page_text(p, (Place){ r.x + r.w * 0.66f, r.y, r.w * 0.34f - 18, r.h }, PT_SMALL_SOFT, PF_RIGHT, WIKI_KIND[b->kind]);
}
static void bonus_row(Page *p, int row, Place r, int chosen, void *ctx)
{
    (void)chosen;
    const WikiBonus *b = &((const WikiPage *)ctx)->bonus[row];
    wchar_t name[64], t[96];
    wiki_word(b->word, name, 64);
    _snwprintf(t, 95, L"%d%% %ls", b->percent, name);
    t[95] = 0;
    page_text(p, (Place){ r.x + 14, r.y, r.w * 0.7f, r.h }, PT_SMALL, PF_LEFT, t);
    _snwprintf(t, 95, b->points == 1 ? L"%d point" : L"%d points", b->points);
    page_text(p, (Place){ r.x + r.w * 0.72f, r.y, r.w * 0.28f - 18, r.h }, PT_SMALL, PF_RIGHT, t);
}
static void more_rows(Page *p, Place r, const WikiPage *w, int *chosen)
{
    int n = 0, pick = NONE;
    if (w->kind == WK_POWERS) {
        page_list(p, ID_MORE, r, (PageRows){ w->bonuses, 50, bonus_row, (void *)w }, &pick);
        return;
    }
    for (int i = 0; i < wiki_n && n < 400; i++)
        if (wiki_page[i].first == w->first && wiki_page[i].kind != WK_AGES && wiki_page[i].kind != WK_POWERS) s_brings[n++] = (short)i;
    if (page_list(p, ID_MORE, r, (PageRows){ n, 50, bring_row, wiki_page }, &pick) && pick >= 0) *chosen = s_brings[pick];
}
/* columns: how many names stand beside each other */
void wiki_page_of(Page *p, Place r, int columns)
{
    const WikiPage *w = &wiki_page[wiki_at.page];
    const float side = w->picture < 0 ? 100 : columns == 2 ? 150 : 190;
    int chosen = NONE;
    Place in = page_parch(p, r, NULL);
    float x = in.x;
    if (w->picture >= 0) { wiki_draw_picture(p, (Place){ in.x, in.y, side, side }, w); x += side + 22; }
    wiki_facts(p, (Place){ x, in.y, in.x + in.w - x, side }, w);
    float y = in.y + side + 16;
    y += wiki_figures(p, (Place){ in.x, y, in.w, 0 }, w, columns == 2 ? 2 : 3) + 14;
    link_rows(p, (Place){ in.x, y, in.w, in.y + in.h - y }, w, &chosen);
    if (w->kind == WK_AGES || w->kind == WK_POWERS) more_rows(p, (Place){ in.x, y, in.w, in.y + in.h - y }, w, &chosen);
    if (chosen != NONE) { wiki_go(chosen); page_redraw(); }
}
