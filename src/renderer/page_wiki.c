/* page_wiki.c - the wiki (3.13): every unit, building, technology, age, hero, wonder and civilization bonus, from the
   game's own data (wiki_data.h). A full page from the main menu; in a match F1 opens a panel beside the map on what is
   selected, and the match goes on. [Pages] Wiki=0 turns it off. */
#include "wiki_show.h"
#include <string.h>

/* ------------------------------------------------------------------ the full page */
/* cppcheck-suppress constParameterCallback */
static void list_row(Page *p, int row, Place r, int chosen, void *ctx)
{
    const Row *one = &((const Row *)ctx)[row];
    if (one->heading) {
        look_fill(&p->look, (Place){ r.x, r.y, r.w, r.h + 1 }, LOOK_SUNK, 20);
        page_text(p, (Place){ r.x + 2, r.y, r.w - 4, r.h }, PT_HEADING, PF_LEFT, one->heading);
        return;
    }
    const WikiPage *w = &wiki_page[one->page];
    float left = w->picture < 0 ? 14 : r.h + 8;
    if (w->picture >= 0) wiki_draw_picture(p, (Place){ r.x + 4, r.y + 4, r.h - 8, r.h - 8 }, w);
    page_text(p, (Place){ r.x + left, r.y, r.w - left - 8, r.h }, chosen ? PT_SMALL_INK : PT_SMALL, PF_LEFT, w->name);
}
static int found_list(Page *p, Place in)                   /* 1: a page was chosen for good, not passed with the arrows */
{
    int pick = wiki_at.list_row;
    if (!wiki_at.rows) {
        page_text(p, (Place){ in.x, in.y, in.w, 90 }, PT_SMALL_SOFT, PF_LEFT | PF_TOP | PF_WRAP, L"Nothing found. Try the beginning of a name, or a kind like \"ships\".");
        return 0;
    }
    int used = page_list(p, ID_LIST, in, (PageRows){ wiki_at.rows, ROW_H, list_row, wiki_at.row }, &pick);
    if (!used || pick < 0 || wiki_at.row[pick].page < 0) return 0;
    wiki_at.page = wiki_at.row[pick].page;
    wiki_at.list_row = pick;
    wiki_at.pasts = 0;
    return used == 2 || page_list_x >= 0;
}
static void previous(Page *p, Place r)
{
    if (page_button(p, ID_BEFORE, r, L"Previous", wiki_at.pasts ? 0 : PB_OFF) && wiki_at.pasts) { wiki_show(wiki_at.past[--wiki_at.pasts]); page_redraw(); }
}
static void full_build(Page *p)
{
    static const float weights[3] = { 0.62f, 0.95f, 1.75f };
    Place body = page_ground(p, L"Wiki"), col[3];
    page_field(p, ID_FIND, (Place){ p->w - 48 - 560, 40, 560, 62 }, (PageTyped){ wiki_at.find, 48, L"Type to find" });
    wiki_typed();
    page_columns(body, weights, 3, 19, col);
    Place in = page_pan(p, col[0], NULL);
    for (int i = 0; i < WK_KINDS; i++)
        if (page_button(p, ID_KIND + i, (Place){ in.x, in.y + (float)i * 72, in.w, 61 }, WIKI_KIND[i], i == wiki_at.kind && !*wiki_at.find ? PB_ON : 0)) {
            wiki_at.kind = i;
            wiki_at.find[0] = wiki_at.found_for[0] = 0;
            wiki_at.pasts = 0;
            wiki_rows();
            wiki_first_row();
            page_redraw();
        }
    found_list(p, page_pan(p, col[1], *wiki_at.find ? L"Found" : NULL));
    wiki_page_of(p, col[2], 3);
    previous(p, page_foot(p, 0, 240));
    if (page_oval(p, ID_BACK, page_foot(p, 1, 255), L"Back", PB_DEFAULT) || page_escape(p)) page_leave();
}
static void opened(void) { wiki_at.pasts = 0; }
static PageDef full_page = { .name = "Wiki", .build = full_build, .opened = opened };

/* ------------------------------------------------------------------ beside a match */
static void side_build(Page *p)
{
    const float wide = 720;
    Place r = { p->w - wide - 24, 60, wide, p->h - 84 };
    Place in = page_silver(p, r);
    page_text(p, (Place){ in.x, in.y - 6, in.w - 200, 68 }, PT_TITLE, PF_LEFT, L"Wiki");
    int leave = page_button(p, ID_BACK, (Place){ in.x + in.w - 160, in.y, 160, 54 }, L"Close", 0);
    page_field(p, ID_FIND, (Place){ in.x, in.y + 68, in.w, 54 }, (PageTyped){ wiki_at.find, 48, L"Type to find" });
    wiki_typed();
    Place main = { in.x, in.y + 134, in.w, in.h - 134 - 66 };
    if (*wiki_at.find) {
        if (found_list(p, main)) {
            wiki_at.find[0] = wiki_at.found_for[0] = 0;
            wiki_at.kind = wiki_page[wiki_at.page].kind;
            wiki_rows();
            page_redraw();
        }
    } else {
        wiki_page_of(p, main, 2);
    }
    Place foot[2];
    page_columns((Place){ in.x, in.y + in.h - 54, in.w, 54 }, (const float[2]){ 1, 1.6f }, 2, 12, foot);
    previous(p, foot[0]);
    if (page_button(p, ID_FULL, foot[1], L"Open the full page", 0)) { page_leave(); page_call(&full_page); }
    else if (leave || page_escape(p)) page_leave();
}
static PageDef side_page = { .name = "Wiki", .flags = PAGE_OVER_GAME, .build = side_build, .opened = opened };

void wiki_open(int object)
{
    if (!wiki_ready()) return;
    int at = wiki_of_object(wiki_page, wiki_n, object);
    wiki_at.find[0] = wiki_at.found_for[0] = 0;
    if (!wiki_at.rows || at >= 0) wiki_at.page = at >= 0 ? at : wiki_at.page;
    wiki_at.kind = wiki_page[wiki_at.page].kind;
    wiki_rows();
    wiki_to_row();
    page_call(wiki_game->in_match() ? &side_page : &full_page);
}
/* F1 */
int wiki_key(void)
{
    if (!wiki_ready()) return 0;
    const char *up = page_open_name();
    if (!strcmp(up, "Wiki")) page_leave();
    else if (*up && wiki_game->in_match()) return 0;          /* another page is up in the match */
    else wiki_open(wiki_game->in_match() ? wiki_game->selected() : 0);
    return 1;
}
