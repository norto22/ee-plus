/* wiki_list.c - which pages of the wiki are listed and which one is open (wiki_show.h). */
#include "wiki_show.h"
#include <string.h>

WikiAt wiki_at;

static const wchar_t *const GROUP[] = { L"Citizens", L"Infantry", L"Archers", L"Cavalry", L"Tanks and anti-tank", L"Siege and artillery",
                                        L"Religion", L"Ships", L"Aircraft", L"Cybers" };
/* the part of the list a page belongs to: its group, or the age it comes with; NONE: the kind has no parts */
static int part_of(const WikiPage *w)
{
    static const int BY_AGE = 1 << WK_BUILDINGS | 1 << WK_TECHS | 1 << WK_HEROES;
    if (w->kind == WK_UNITS) return w->group;
    return BY_AGE >> w->kind & 1 ? w->first : NONE;
}
static const wchar_t *part_name(const WikiPage *w, int part)
{
    static wchar_t age[15][40];    /* The Art of Conquest has the Space Age */
    if (w->kind == WK_UNITS) return GROUP[min(part, 9)];
    techtree_age_name(part + 1, age[part], 40);
    return age[part];
}
/* the rows of the list: what answers to the words wiki_typed, or a kind with its groups or ages between */
void wiki_rows(void)
{
    int before = NONE;
    wiki_at.rows = 0;
    wiki_at.list_row = NONE;
    if (*wiki_at.find) {
        short found[200];
        int n = wiki_search(wiki_page, wiki_n, wiki_at.find, found, 200);
        for (int i = 0; i < n; i++) wiki_at.row[wiki_at.rows++] = (Row){ found[i], NULL };
        return;
    }
    for (int i = 0; i < wiki_n; i++) {
        const WikiPage *w = &wiki_page[i];
        if (w->kind != wiki_at.kind) continue;
        int part = part_of(w);
        if (part != before && part >= 0) wiki_at.row[wiki_at.rows++] = (Row){ NONE, part_name(w, part) };
        before = part;
        wiki_at.row[wiki_at.rows++] = (Row){ (short)i, NULL };
    }
}
void wiki_to_row(void)
{
    wiki_at.list_row = NONE;
    for (int i = 0; i < wiki_at.rows; i++) if (wiki_at.row[i].page == wiki_at.page) wiki_at.list_row = i;
}
void wiki_show(int page)
{
    if (page < 0 || page >= wiki_n) return;
    wiki_at.page = page;
    if (!*wiki_at.find && wiki_page[page].kind != wiki_at.kind) { wiki_at.kind = wiki_page[page].kind; wiki_rows(); }
    wiki_to_row();
}
void wiki_go(int page)                                  /* by a link: Previous leads back */
{
    if (page == wiki_at.page) return;
    if (wiki_at.pasts == HISTORY) memmove(wiki_at.past, wiki_at.past + 1, sizeof wiki_at.past - sizeof *wiki_at.past), wiki_at.pasts--;
    wiki_at.past[wiki_at.pasts++] = wiki_at.page;
    wiki_show(page);
}
void wiki_first_row(void)
{
    for (int i = 0; i < wiki_at.rows; i++) if (wiki_at.row[i].page >= 0) { wiki_at.page = wiki_at.row[i].page; wiki_at.list_row = i; return; }
}
void wiki_typed(void)                                   /* the words in the search field have changed */
{
    if (!wcscmp(wiki_at.find, wiki_at.found_for)) return;
    wcscpy(wiki_at.found_for, wiki_at.find);
    wiki_rows();
    if (*wiki_at.find) wiki_first_row();
    else wiki_to_row();
}
