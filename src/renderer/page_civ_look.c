/* page_civ_look.c - a civilization that is only looked at, in a match; and the ring of points (civ.h). */
#include "civ.h"
#include <math.h>
#include <stdio.h>

/* points left as a ring that empties */
static void points_ring(Page *p, float x, float y, float size, float share)
{
    const Look *l = &p->look;
    RECT box = look_rect(l, (Place){ x, y, size, size });
    float mid_x = (x + size / 2) * l->s, mid_y = (y + size / 2) * l->s, outer = size / 2 * l->s, inner = outer * 0.74f;
    GdiFlush();
    for (int py = box.top; py < box.bottom; py++)
        for (int at = box.left; at < box.right; at++) {
            float dx = at + 0.5f - mid_x, dy = py + 0.5f - mid_y, far_out = hypotf(dx, dy);
            float cover = fminf(outer - far_out, far_out - inner) + 0.5f;
            if (cover <= 0) continue;
            float turn = atan2f(dx, -dy) / 6.2831853f;
            DWORD *px = &l->px[(size_t)py * l->w + at];
            *px = look_mix(*px, (turn < 0 ? turn + 1 : turn) < share ? LOOK_PARCHMENT : LOOK_FIELD, (int)(fminf(cover, 1) * 255));
        }
}
void civ_points(Page *p, Place r)
{
    int left = civ_number(CB_LEFT), all = left + civ_number(CB_SPENT);
    float size = min(r.w - 80, 290.0f);
    wchar_t t[48];
    Place in = page_pan(p, r, NULL);
    page_text(p, (Place){ in.x, in.y, in.w, 44 }, PT_HEADING, PF_CENTER, L"Points left");
    points_ring(p, r.x + (r.w - size) / 2, in.y + 74, size, all > 0 ? (float)left / all : 0);
    _snwprintf(t, 48, L"%d", left);
    page_text(p, (Place){ in.x, in.y + 74, in.w, size }, PT_TITLE, PF_CENTER, t);
    _snwprintf(t, 48, L"of %d", all);
    page_text(p, (Place){ in.x, in.y + 74 + size + 20, in.w, 36 }, PT_SOFT, PF_CENTER, t);
}
/* two columns that scroll together: the rows' first half and the second, parted at a category */
typedef struct { const Rows *rows; int split; } Pair;
static int middle(const Rows *r)
{
    int h = (r->n + 1) / 2;
    while (h < r->n && !r->r[h].heading) h++;
    return h;
}
static void pair_row(Page *p, int row, Place r, int chosen, void *ctx)
{
    const Pair *pair = ctx;
    float w = (r.w - 30) / 2;
    (void)chosen;
    look_fill(&p->look, (Place){ r.x, r.y, r.w, r.h + 1 }, LOOK_SUNK, 20);
    const int at[2] = { row < pair->split ? row : -1, pair->split + row < pair->rows->n ? pair->split + row : -1 };
    for (int i = 0; i < 2; i++) {
        if (at[i] < 0) continue;
        Place cell = { r.x + i * (w + 30), r.y, w, r.h };
        const Row *one = &pair->rows->r[at[i]];
        if (!one->heading) look_sunk(&p->look, cell, 0x2b2a23, 14);
        civ_draw(p, one, cell, PT_SMALL, 0);
    }
}
static void look_panel_of(Page *p, int id, Place r, const wchar_t *title, const Rows *rows)
{
    int none = -1;
    Pair pair = { rows, middle(rows) };
    Place in = page_pan(p, r, title);
    if (rows->n) page_list(p, id, in, (PageRows){ max(pair.split, rows->n - pair.split), ROW_H, pair_row, &pair }, &none);
    else page_text(p, (Place){ in.x, in.y, in.w, 40 }, PT_SMALL_SOFT, PF_LEFT, L"None.");
}
void civ_look(Page *p, const wchar_t *name, const Bonuses *chosen, const Bonuses *left)
{
    static const float weights[2] = { 1, 1 };
    static Rows mine, rest;
    wchar_t t[96];
    int back = page_shows(CB_BACK) ? CB_BACK : CB_ACCEPT;
    Place body = page_ground(p, *name ? name : L"Custom Civilization"), col[2];
    _snwprintf(t, 96, L"Points spent %d     Points left %d", civ_number(CB_SPENT), civ_number(CB_LEFT));
    page_text(p, (Place){ p->w - 48 - 640, 40, 640, 62 }, PT_INK, PF_RIGHT, t);
    page_columns(body, weights, 2, 30, col);
    civ_rows(chosen, -1, &mine);
    civ_rows(left, -1, &rest);
    look_panel_of(p, 30, col[0], L"Civilization Bonuses", &mine);
    look_panel_of(p, 31, col[1], L"Available Bonuses", &rest);
    if (page_oval(p, 32, page_foot(p, 1, 400), L"Back to the match", PB_DEFAULT) || page_escape(p)) page_press(back);
}
