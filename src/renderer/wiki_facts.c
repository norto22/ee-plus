/* wiki_facts.c - a wiki page's words and numbers: ages, price, values (wiki_show.h). */
#include "wiki_show.h"
#include <stdio.h>

static void age_words(const WikiPage *w, wchar_t *out, int cap)
{
    wchar_t a[40], b[40];
    techtree_age_name(w->first + 1, a, 40);
    techtree_age_name(w->last + 1, b, 40);
    if (w->first == w->last) _snwprintf(out, cap - 1, L"%ls", a);
    else if (w->last == 13) _snwprintf(out, cap - 1, L"From the %ls", a);
    else _snwprintf(out, cap - 1, L"%ls to %ls", a, b);
    out[cap - 1] = 0;
}
static void price_words(const WikiPage *w, wchar_t *out, int cap)
{
    static const wchar_t *const WHAT[5] = { L"food", L"wood", L"gold", L"stone", L"iron" };
    int at = 0;
    out[0] = 0;
    for (int i = 0; i < 5; i++)
        if (w->price[i]) at += _snwprintf(out + at, cap - at, at ? L", %d %ls" : L"%d %ls", w->price[i], WHAT[i]);
    if (at && w->seconds) _snwprintf(out + at, cap - at, L"  (%d s)", w->seconds);
    out[cap - 1] = 0;
}
typedef struct { const wchar_t *name; wchar_t value[32]; } Figure;
static int add_figure(Figure *f, int n, const wchar_t *name, const wchar_t *form, float v)
{
    if (v == 0) return n;
    f[n].name = name;
    _snwprintf(f[n].value, 32, form, v);
    return n + 1;
}
/* what a player compares, as the data has it: nothing that is 0 */
static int figures(const WikiPage *w, Figure *f)
{
    static const wchar_t *const HOW[5] = { L"shock", L"arrow", L"pierce", L"gun", L"laser" };      /* the rest: many kinds */
    static const wchar_t *const ARMOUR[6] = { L"Shock armor", L"Arrow armor", L"Pierce armor", L"Gun armor", L"Laser armor", L"Missile armor" };
    const float *s = w->stat;
    int n = 0, how = (int)s[WS_WEAPON];
    if (!w->stats) return 0;
    n = add_figure(f, n, L"Hit points", L"%.0f", s[WS_HP]);
    if (s[WS_ATTACK] > 0) {
        f[n].name = L"Attack";
        _snwprintf(f[n++].value, 32, (unsigned)how < 5 ? L"%.0f (%ls)" : L"%.0f", s[WS_ATTACK], HOW[(unsigned)how < 5 ? how : 0]);
        if (s[WS_RANGE] >= 1) n = add_figure(f, n, L"Range", L"%g", s[WS_RANGE]);
        n = add_figure(f, n, L"Reload time", L"%g s", s[WS_RELOAD]);
    }
    n = add_figure(f, n, L"Speed", L"%g", s[WS_SPEED]);
    n = add_figure(f, n, L"Line of sight", L"%g", s[WS_SIGHT]);
    if (w->kind != WK_BUILDINGS && w->kind != WK_WONDERS) n = add_figure(f, n, L"Population", L"%.0f", s[WS_POP]);
    for (int i = 0; i < 6; i++) n = add_figure(f, n, ARMOUR[i], L"%g", s[WS_ARMOUR + i]);
    return n;
}
float wiki_figures(Page *p, Place r, const WikiPage *w, int columns)
{
    Figure f[16];
    int n = figures(w, f), rows = (n + columns - 1) / columns;
    float gap = 36, wide = (r.w - gap * (float)(columns - 1)) / (float)columns;
    for (int i = 0; i < n; i++) {
        Place c = { r.x + (float)(i / max(rows, 1)) * (wide + gap), r.y + (float)(i % max(rows, 1)) * 34, wide, 34 };
        page_text(p, (Place){ c.x, c.y, c.w * 0.6f, c.h }, PT_SMALL_INK, PF_LEFT, f[i].name);
        page_text(p, (Place){ c.x + c.w * 0.62f, c.y, c.w * 0.38f, c.h }, PT_SMALL_INK, PF_RIGHT, f[i].value);
        look_fill(&p->look, (Place){ c.x, c.y + c.h - 1, c.w, 1 }, LOOK_RULE, 0);
    }
    return (float)rows * 34;
}
void wiki_facts(Page *p, Place r, const WikiPage *w)
{
    wchar_t t[160];
    page_text(p, (Place){ r.x, r.y, r.w, 46 }, PT_HEADING_INK, PF_LEFT, w->name);
    float y = r.y + 50;
    if (*w->text) y += page_text(p, (Place){ r.x, y, r.w, 64 }, PT_SMALL_INK, PF_LEFT | PF_TOP | PF_WRAP, w->text) + 6;
    if (w->kind != WK_POWERS && w->kind != WK_AGES) {
        age_words(w, t, 160);
        page_text(p, (Place){ r.x, y, r.w, 34 }, PT_SMALL_INK, PF_LEFT, t);
        y += 36;
    }
    price_words(w, t, 160);
    if (*t) page_text(p, (Place){ r.x, y, r.w, max(r.y + r.h - y, 34) }, PT_SMALL_INK, PF_LEFT | PF_TOP | PF_WRAP, t);
}
