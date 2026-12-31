/* page_list.c - lists and long texts that scroll. */
#include "page_kit.h"

Scroll *pk_scroll_of(int id)
{
    for (int i = 0; i < 32; i++) if (pk.scroll[i].id == id) return &pk.scroll[i];
    for (int i = 0; i < 32; i++) if (!pk.scroll[i].id) { pk.scroll[i].id = id; return &pk.scroll[i]; }
    return &pk.scroll[31];
}
int pk_clamp(int v, int most) { return v > most ? (most > 0 ? most : 0) : v < 0 ? 0 : v; }
/* a thin bar at the right that says where in it the box is */
static void bar(const Look *l, Place r, int top, int shown, int all)
{
    if (all <= shown) return;
    look_fill(l, (Place){ r.x + r.w - 8, r.y, 8, r.h }, LOOK_SINK_LO, 0);
    look_fill(l, (Place){ r.x + r.w - 7, r.y + r.h * top / all, 6, r.h * shown / all }, LOOK_STONE, 0);
}
float page_list_x = -1;
/* the row an arrow, a page key, Home or End goes to */
static int key_row(int key, int at, int vis, int rows)
{
    int to = at;
    switch (key) {
    case 0xc8: to--; break;
    case 0xd0: to++; break;
    case 0xc9: to -= vis; break;
    case 0xd1: to += vis; break;
    case 0xc7: to = 0; break;
    case 0xcf: to = rows - 1; break;
    }
    return to;
}
/* the list's keys: 1 when another row was chosen; the chosen one is brought into sight */
static int list_keys(Scroll *s, int vis, int rows, int *chosen)
{
    int ret = 0, to = key_row(pk.listkey, *chosen, vis, rows);
    if (rows && to != *chosen) { *chosen = pk_clamp(to, rows - 1); ret = 1; }
    if (*chosen >= 0 && *chosen < s->top) s->top = *chosen;
    if (*chosen >= s->top + vis) s->top = *chosen - vis + 1;
    pk.listkey = 0;
    return ret;
}
/* Enter or a click on the list: 1 a row was chosen, 2 it was taken (Enter, a second click), 0 neither */
static int list_pick(const Scroll *s, const Part *list, int *chosen)
{
    int id = list->id, rows = list->row_count;
    float row_h = list->row_h;
    Place r = list->r;
    int ret = 0;
    if (pk.enter_row && pk.focus == id) { if (*chosen >= 0 && *chosen < rows) ret = 2; pk.enter_row = 0; }
    if (pk.act == id) {
        pk.act = 0;
        int row = s->top + (int)((pk.cy - r.y) / row_h);
        if (row >= 0 && row < rows) { *chosen = row; ret = pk.twice ? 2 : 1; }
    }
    return ret;
}
static void list_row(const Page *p, int id, int row, Place one, int on)
{
    if (on) { look_fill(&p->look, one, LOOK_PARCHMENT, 14); look_edges(&p->look, one, 2, LOOK_LINE, LOOK_SINK_HI); }
    else look_sunk(&p->look, one, pk.hover == id && pk.hover_row == row ? 0x4a483d : LOOK_SUNK, 14);
}
int page_list(Page *p, int id, Place r, PageRows of, int *chosen)
{
    int rows = of.n;
    float row_h = of.row_h;
    Scroll *s = pk_scroll_of(id);
    int vis = r.h / row_h < 1 ? 1 : (int)(r.h / row_h);
    page_list_x = pk.act == id ? pk.cx - r.x : -1;
    int ret = pk.listkey && pk.focus == id ? list_keys(s, vis, rows, chosen) : 0;
    s->top = pk_clamp(s->top, rows - vis);
    int picked = list_pick(s, &(Part){ .id = id, .r = r, .row_count = rows, .row_h = row_h }, chosen);
    if (picked) ret = picked;
    s->rows = rows; s->seen = vis;
    for (int i = 0; i < vis && s->top + i < rows; i++) {
        Place one = { r.x, r.y + i * row_h, r.w - (rows > vis ? 14 : 0), row_h - 6 };
        int on = s->top + i == *chosen;
        list_row(p, id, i, one, on);
        of.draw(p, s->top + i, one, on, of.ctx);
    }
    bar(&p->look, r, s->top, vis, rows);
    pk_ring(id, r);
    page_solid(p, r);
    Part *a = pk_part(id, K_LIST, r, 0);
    a->row_h = row_h; a->row_count = rows;
    if (ret) pk.again = 1;
    return ret;
}
/* how far a key moves a long text */
static int text_step(int key, int seen)
{
    switch (key) {
    case 0xc8: return -1;
    case 0xd0: return 1;
    case 0xc9: return -seen;
    case 0xd1: return seen;
    }
    return 0;
}
void page_scroll_text(Page *p, int id, Place r, int style, const wchar_t *text)
{
    const Look *l = &p->look;
    Scroll *s = pk_scroll_of(id);
    HFONT f = pk_font(pk_style[style].size, pk_style[style].bold);
    float line = pk_style[style].size * 1.3f, w = r.w - 18;
    float all = pk_measure(f, text, (int)(w * l->s)).cy / l->s;
    s->rows = (int)ceilf(all / line); s->seen = (int)(r.h / line);
    if (pk.focus == id && pk.listkey) {
        s->top += text_step(pk.listkey, s->seen);
        pk.listkey = 0;
    }
    s->top = pk_clamp(s->top, s->rows - s->seen);
    RECT box = look_rect(l, r);
    HRGN clip = CreateRectRgnIndirect(&box);
    SelectClipRgn(l->dc, clip);
    look_text(l, (Ink){ f, pk_style[style].colour }, (Place){ r.x, r.y - s->top * line, w, all + line }, DT_LEFT | DT_WORDBREAK, text);
    SelectClipRgn(l->dc, NULL);
    DeleteObject(clip);
    bar(l, r, s->top, s->seen, s->rows);
    pk_ring(id, r);
    Part *a = pk_part(id, K_TEXT, r, 0);
    a->row_count = s->rows; a->row_h = line;
}
