/* The open lists of the game's menus: solid, and nothing of EE+ on top of them. */
#include "device.h"
#include "look.h"

/* The lists of the menus are black boxes, and an open one is larger than every closed one. */
static RECT s_place;
static DWORD s_frame;                                     /* the frame it was drawn in */
RECT popup_place(void)
{
    RECT none = { 0, 0, 0, 0 };
    return G.frames - s_frame <= 1 ? s_place : none;
}
static LONG area(const RECT *r) { return (r->right - r->left) * (r->bottom - r->top); }
static void note(const RECT *at)
{
    RECT r = *at;
    InflateRect(&r, 2, 2);                                  /* its border is drawn around it */
    if (s_frame == G.frames && area(&r) <= area(&s_place)) return;
    s_place = r;
    s_frame = G.frames;
}
/* an open list, and every other panel that pops up over a screen: where the game leaves them a little see-through
   they become solid */
void popup_solid(CVert *v, int nv, const RECT *at)
{
    DWORD c = v[0].diff, a = c >> 24;
    if ((c & 0xffffff) || a < 0xb0) return;
    for (int i = 1; i < nv; i++) if (v[i].diff != c) return;
    note(at);
    for (int i = 0; i < nv && a < 0xff; i++) v[i].diff = 0xff000000u | LOOK_LIST;
}

/* what is left of r beside the game's open list: above, below, left and right of it; the number of parts */
int popup_beside(const RECT *r, const RECT *list, RECT part[4])
{
    RECT o;
    if (!IntersectRect(&o, r, list)) { part[0] = *r; return 1; }
    const RECT all[4] = { { r->left, r->top, r->right, o.top }, { r->left, o.bottom, r->right, r->bottom },
                          { r->left, o.top, o.left, o.bottom }, { o.right, o.top, r->right, o.bottom } };
    int n = 0;
    for (int i = 0; i < 4; i++) if (!IsRectEmpty(&all[i])) part[n++] = all[i];
    return n;
}
