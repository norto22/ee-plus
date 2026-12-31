/* wiki_data.c - reading and searching the wiki's pages (wiki_data.h) */
#include "wiki_data.h"
#include "build.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define CELLS 17
const wchar_t *const WIKI_KIND[WK_KINDS] = { L"Units", L"Buildings", L"Technologies", L"Ages", L"Civilization bonuses", L"Heroes", L"Wonders" };

/* ------------------------------------------------------------------ reading */
/* number n of a cell and the mark behind it: how many there are then, -1 when it is not as it must be */
static int next_number(const char **cell, int each, double *out, int n)
{
    char *end;
    out[n] = strtod(*cell, &end);
    if (end == *cell || out[n] < -1 || out[n] > 1e6) return -1;
    char mark = ((n + 1) % each) ? ':' : ',';
    int last = !*end && mark == ',';                      /* the last number ends a group */
    *cell = last ? end : end + 1;
    return last || *end == mark ? n + 1 : -1;
}
/* the numbers of a cell, "a:b:c,d:e:f": how many groups, -1 when it is not like that or there are more than fit */
static int numbers(const char *cell, int each, int max, double *out)
{
    int n = 0;
    if (!*cell) return 0;
    do n = n < max * each ? next_number(&cell, each, out, n) : -1;
    while (n > 0 && (*cell || cell[-1] == ','));
    return n < 0 ? -1 : n / each;
}
static int links(const char *cell, int each, int pages, WikiPage *p, int list)
{
    double v[2 * WIKI_LINKS];
    int n = numbers(cell, each, WIKI_LINKS, v);
    for (int i = 0; i < n; i++) {
        if ((unsigned)(int)v[i * each] >= (unsigned)pages) return 0;
        p->link[list][i] = (WikiLink){ (short)v[i * each], each == 2 ? (short)min(v[i * 2 + 1], 9999) : 0 };
    }
    p->links[list] = n;
    return n >= 0;
}
/* the cells with one number each; 0 when one is missing or out of range */
static int single_figures(char **cell, WikiPage *p)
{
    double v[1];
    int *const single[8] = { &p->kind, &p->group, &p->first, &p->last, &p->object, &p->word, &p->text_word, &p->picture };
    for (int i = 0; i < 8; i++) {
        if (numbers(cell[i], 1, 1, v) != 1) return 0;
        *single[i] = (int)v[0];
    }
    if (numbers(cell[9], 1, 1, v) != 1) return 0;
    p->seconds = (int)v[0];
    unsigned last = PICK(13, 14);                         /* The Art of Conquest has one age more */
    int ages = (unsigned)p->first <= last && (unsigned)p->last <= last;
    return ages && (unsigned)p->kind < WK_KINDS;
}
static int figures(char **cell, WikiPage *p)
{
    double v[3 * WIKI_BONUSES];
    if (!single_figures(cell, p) || numbers(cell[8], 1, 5, v) != 5) return 0;
    for (int i = 0; i < 5; i++) p->price[i] = (int)v[i];
    p->stats = numbers(cell[10], 1, WS_STATS, v);
    if (p->stats % WS_STATS) return 0;                    /* none, or all of them */
    for (int i = 0; i < p->stats; i++) p->stat[i] = (float)v[i];
    p->bonuses = numbers(cell[16], 3, WIKI_BONUSES, v);
    for (int i = 0; i < p->bonuses; i++) p->bonus[i] = (WikiBonus){ (int)v[i * 3], (int)v[i * 3 + 1], (int)v[i * 3 + 2] };
    return p->bonuses >= 0;
}
/* one line; it is cut into its cells where it stands */
static int page_line(char *line, int pages, WikiPage *p)
{
    char *cell[CELLS];
    for (int i = 0; i < CELLS; i++) {
        cell[i] = line;
        char *tab = strchr(line, '\t');
        if (!tab != (i == CELLS - 1)) return 0;
        if (tab) { *tab = 0; line = tab + 1; }
    }
    if (!figures(cell, p)) return 0;
    for (int i = 0; i < WL_LISTS; i++)
        if (!links(cell[11 + i], i >= WL_STRONG ? 2 : 1, pages, p, i)) return 0;
    return 1;
}
int wiki_parse(const char *text, WikiPage **out)
{
    int n = 0, at = 0, done = 0;
    *out = NULL;
    if (sscanf(text, "EEWIKI 1 %d\n%n", &n, &at) != 1 || !at || (unsigned)(n - 1) >= MOST_PAGES) return 0;
    WikiPage *page = calloc((size_t)n, sizeof *page);
    char *copy = _strdup(text + at), *line = copy;
    for (char *end; page && copy && done < n && (end = strchr(line, '\n')); line = end + 1, done++) {
        *end = 0;
        if (!page_line(line, n, &page[done])) break;
    }
    free(copy);
    if (done != n) { free(page); return 0; }
    *out = page;
    return n;
}
