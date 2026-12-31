/* page_arrows.c - where an arrow or Tab takes the keyboard. */
#include "page_kit.h"

/* how far b is from a in an arrow's direction, along it first, then across; negative: not that way */
static float arrow_score(const Part *a, const Part *b, float dx, float dy)
{
    float x = (b->r.x + b->r.w / 2) - (a->r.x + a->r.w / 2), y = (b->r.y + b->r.h / 2) - (a->r.y + a->r.h / 2);
    /* beside it, not only a little off its own line: up and down want a new line, left and right a new column */
    float lead = dx != 0 ? (dx > 0 ? b->r.x - (a->r.x + a->r.w) : a->r.x - (b->r.x + b->r.w))
                         : (dy > 0 ? b->r.y - (a->r.y + a->r.h) : a->r.y - (b->r.y + b->r.h));
    if (x * dx + y * dy <= 1 || lead < -2) return -1;
    float across = dx != 0 ? fmaxf(0, fmaxf(a->r.y - (b->r.y + b->r.h), b->r.y - (a->r.y + a->r.h)))
                           : fmaxf(0, fmaxf(a->r.x - (b->r.x + b->r.w), b->r.x - (a->r.x + a->r.w)));
    float v = lead + 3 * across + 0.1f * fabsf(dx != 0 ? y : x);
    return v < 0 ? 0 : v;
}
/* the keyboard can go there */
static int steps_to(const Part *b, int over) { return pk_usable(b) && (!over || b->overlay) && b->kind != K_TEXT; }
int pk_nearest(int from, float dx, float dy)
{
    const Part *a = pk_part_of(from);
    int over = pk_overlay_up(), best = 0;
    float score = 1e9f;
    if (!a) return 0;
    for (int i = 0; i < pk.nseen; i++) {
        const Part *b = &pk.seen[i];
        if (b->id == from || !steps_to(b, over)) continue;
        float v = arrow_score(a, b, dx, dy);
        if (v >= 0 && v < score) { score = v; best = b->id; }
    }
    return best;
}
void pk_next_part(int by)
{
    int over = pk_overlay_up(), at = -1;
    for (int i = 0; i < pk.nseen; i++) if (pk.seen[i].id == pk.focus) at = i;
    for (int k = 0; k < pk.nseen; k++) {
        at = (at + by + pk.nseen) % pk.nseen;
        const Part *b = &pk.seen[at];
        if (pk_usable(b) && (!over || b->overlay) && b->kind != K_TEXT) { pk.focus = b->id; return; }
    }
}
/* a list keeps up and down; a text at its end lets the keyboard go on */
static int scrolls(const Part *a, int dik)
{
    if (!a || (a->kind != K_LIST && a->kind != K_TEXT) || (dik != 0xc8 && dik != 0xd0)) return 0;
    const Scroll *s = pk_scroll_of(a->id);
    return a->kind == K_LIST || (dik == 0xc8 ? s->top > 0 : s->top < s->rows - s->seen);
}
void pk_arrow(int dik)
{
    float dx = dik == 0xcb ? -1.0f : dik == 0xcd ? 1.0f : 0, dy = dik == 0xc8 ? -1.0f : dik == 0xd0 ? 1.0f : 0;
    if (pk.drop) {                                         /* up and down in the open list */
        if (dy != 0) pk.drop_at = pk_clamp(pk.drop_at + (int)dy, pk.drop_n - 1);
        return;
    }
    if (scrolls(pk_part_of(pk.focus), dik)) { pk.listkey = dik; return; }
    int to = pk_nearest(pk.focus, dx, dy);
    if (to) pk.focus = to;
}
