/* page_pointer.c - clicks, the wheel and what the pointer is over. */
#include "page_kit.h"

static int s_click_id, s_click_row;                       /* what was clicked last, for a double click */

static int inside(Place r, float x, float y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }
const Part *pk_part_at(float x, float y)
{
    int over = pk_overlay_up();
    for (int i = pk.nseen - 1; i >= 0; i--)
        if ((!over || pk.seen[i].overlay) && inside(pk.seen[i].r, x, y)) return &pk.seen[i];
    return NULL;
}
int page_capture(void) { return pk.def != NULL; }
static int to_units(float wx, float wy)
{
    if (!pk.cv_ok) return 0;
    pk.px = wx / pk.page.look.s;
    pk.py = wy / pk.page.look.s;
    return 1;
}
void page_click(void)
{
    float x, y;
    if (!pk.def || !page_game->pointer(&x, &y) || !to_units(x, y)) return;
    pk.keys = 0;
    const Part *a = pk_part_at(pk.px, pk.py);
    if (pk_tracing()) ee_log("pages: click at %.0f,%.0f on %d", x, y, a ? a->id : 0);
    if (pk.drop && (!a || !a->overlay)) { pk.drop = 0; pk_run(); return; }      /* any other click closes the list */
    if (!a || !pk_usable(a)) return;
    pk.cx = pk.px; pk.cy = pk.py;
    int row = a->row_h > 0 ? (int)((pk.py - a->r.y) / a->row_h) : 0;
    double now = ee_now();
    pk.twice = a->id == s_click_id && row == s_click_row && now - pk.click_t < 500.0;
    s_click_id = a->id; s_click_row = row; pk.click_t = now;
    pk.act = a->id;
    if (!a->overlay) pk.focus = a->id;
    pk_run();
}
void page_wheel(int notches)
{
    float x, y;
    if (!pk.def || !notches || !page_game->pointer(&x, &y) || !to_units(x, y)) return;
    const Part *a = pk_part_at(pk.px, pk.py);
    if (!a || (a->kind != K_LIST && a->kind != K_TEXT)) return;
    Scroll *s = pk_scroll_of(a->id);
    s->top = pk_clamp(s->top - notches, s->rows - s->seen);
    pk_run();
}
void pk_hover(void)
{
    float x, y;
    int id = 0, row = -1;
    if (!page_game->pointer(&x, &y) || !to_units(x, y)) return;
    static float lx, ly;
    if (fabsf(x - lx) > 2 || fabsf(y - ly) > 2) { if (pk.keys) pk.dirty = 1; pk.keys = 0; lx = x; ly = y; }
    const Part *a = pk_part_at(pk.px, pk.py);
    if (a && !pk.keys) { id = a->id; if (a->kind == K_LIST) row = (int)((pk.py - a->r.y) / a->row_h); }
    if (id != pk.hover || row != pk.hover_row) { pk.hover = id; pk.hover_row = row; pk.dirty = 1; }
}
