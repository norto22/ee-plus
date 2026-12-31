/* wiki_show.h - what the wiki's pages share: its pages and pictures (wiki_store.c), which of them are listed and open
   (wiki_list.c), and one page on parchment (wiki_facts.c, wiki_view.c). page_wiki.c is the full page and the panel. */
#ifndef EEPLUS_WIKI_SHOW_H
#define EEPLUS_WIKI_SHOW_H
#include "page.h"
#include "wiki_data.h"

#define NONE (-1)
#define HISTORY 32
#define ROW_H 58.0f
enum { ID_FIND = 1, ID_LIST, ID_BACK, ID_BEFORE, ID_FULL, ID_MORE, ID_KIND = 10, ID_LINK = 20 };   /* ID_LINK: 8 for each list */

typedef struct {
    int (*load)(WikiPage **out);                          /* the pages, with their words */
    int (*picture)(int number, DWORD *out);
    int (*selected)(void);                                /* the object ID of what is selected in the match, 0: nothing */
    int (*in_match)(void);
} WikiGame;

extern const WikiGame *wiki_game;
extern WikiPage *wiki_page;                               /* wiki_n of them, once wiki_ready has been asked */
extern int wiki_n;
void wiki_word(int id, wchar_t *out, int cap);            /* out of Language.dll */
void wiki_draw_picture(Page *p, Place r, const WikiPage *w);

typedef struct { short page; const wchar_t *heading; } Row;
/* the kind listed, the page open and its row, the pages before it, what is typed and what the rows are for, the rows */
typedef struct {
    int kind, page, list_row, past[HISTORY], pasts, rows;
    wchar_t find[48], found_for[48];
    Row row[1100];
} WikiAt;
extern WikiAt wiki_at;
void wiki_rows(void);                                     /* what answers to the words typed, or a kind with its parts */
void wiki_to_row(void);
void wiki_show(int page);
void wiki_go(int page);                                   /* by a link: Previous leads back */
void wiki_first_row(void);
void wiki_typed(void);                                    /* have the words in the search field changed? */

void wiki_facts(Page *p, Place r, const WikiPage *w);
float wiki_figures(Page *p, Place r, const WikiPage *w, int columns);     /* how high they are */
void wiki_page_of(Page *p, Place r, int columns);
#endif
