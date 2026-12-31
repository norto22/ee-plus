/* wiki_search.c - the wiki's pages that answer to the words typed (wiki_data.h). */
#include "wiki_data.h"
#include <string.h>
#include <wchar.h>

/* how well a text answers to a word: from its beginning, at the beginning of a word in it, inside one */
static int answers(const wchar_t *text, const wchar_t *w, int start, int begin, int within)
{
    size_t n = wcslen(w);
    int best = 0;
    if (!_wcsnicmp(text, w, n)) return start;
    for (const wchar_t *t = text; *t; t++) {
        if (_wcsnicmp(t, w, n)) continue;
        int fresh = t > text && !iswalnum(t[-1]);
        best = max(best, fresh ? begin : within);
    }
    return best;
}
static int score(const WikiPage *p, const wchar_t *w)
{
    int by_name = answers(p->name, w, 100, 80, 15), by_kind = answers(WIKI_KIND[p->kind], w, 40, 40, 0), by_text = answers(p->text, w, 30, 30, 5);
    return max(by_name, max(by_kind, by_text));
}
static int next_word(const wchar_t **at, wchar_t *out, size_t cap)
{
    const wchar_t *from = *at + wcsspn(*at, L" ");
    size_t n = wcscspn(from, L" ");
    *at = from + n;
    n = min(n, cap - 1);
    memcpy(out, from, n * sizeof *out);
    out[n] = 0;
    return n > 0;
}
/* into the list of what was found, the best first, in the order of the wiki among equals; returns how many there are */
static int put_in(short *found, int count, int max_found, const int *points, int i)
{
    int at = count;
    while (at > 0 && points[found[at - 1]] < points[i]) at--;
    if (at == max_found) return count;
    if (count < max_found) count++;
    memmove(found + at + 1, found + at, (size_t)(count - at - 1) * sizeof *found);
    found[at] = (short)i;
    return count;
}
int wiki_search(const WikiPage *page, int n, const wchar_t *typed, short *found, int max_found)
{
    int points[MOST_PAGES], count = 0, any = 0;
    wchar_t w[64];
    n = min(n, MOST_PAGES);
    for (int i = 0; i < n; i++) points[i] = 1;
    while (next_word(&typed, w, 64)) {
        any = 1;
        for (int i = 0; i < n; i++) {                                        /* every word typed must be answered to */
            int s = points[i] ? score(&page[i], w) : 0;
            points[i] = s ? points[i] + s : 0;
        }
    }
    for (int i = 0; any && i < n; i++) if (points[i]) count = put_in(found, count, max_found, points, i);
    return count;
}
int wiki_of_object(const WikiPage *page, int n, int object)
{
    for (int i = 0; i < n; i++) if (object && page[i].object == object) return i;
    return -1;
}
