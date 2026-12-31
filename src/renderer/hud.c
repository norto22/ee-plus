/*
 * EE+ Renderer - the game's 2D drawing: where the panels of a match are, and the unit panel and the minimap kept free
 * of the 3D view.
 */
#include "device.h"
#include "build.h"
#include "data_packed.h"
#include <stddef.h>
#include <stdlib.h>

/* ------------------------------------------------------------------ the panels of a match */
/* Setup's interface tables (build_mod.py layout_hud) say where the panels are, as shares of the screen: read from the
   files the game itself reads, so this is right for every screen and interface size. A record begins with its name.
   The Art of Conquest has these tables only packed in Data\data.ssa, unless an install put loose ones beside it. */
typedef struct { BYTE *b; long n; } Table;
static Table table_open(const char *name)
{
    Table t = { NULL, 0 };
    char p[MAX_PATH];
    snprintf(p, sizeof p, "%s\\Data\\db\\%s", g_dir, name);
    FILE *f = fopen(p, "rb");
    if (!f) {
        if (ON_AOC) t.b = data_packed(g_dir, name, &t.n);
        return t;
    }
    if (!fseek(f, 0, SEEK_END) && (t.n = ftell(f)) > 0 && t.n < (16 << 20) && (t.b = malloc((size_t)t.n))) {
        rewind(f);
        if (fread(t.b, 1, (size_t)t.n, f) != (size_t)t.n) { free(t.b); t.b = NULL; }
    }
    fclose(f);
    return t;
}
/* n numbers of the record with this name, from this place in it */
static int table_floats(const Table *t, const char *name, int at, float *out, int n)
{
    size_t l = strlen(name) + 1, end = (size_t)at + (size_t)n * 4;
    for (long i = 0; t->b && i + (long)end <= t->n; i++) {
        if (t->b[i] != (BYTE)name[0] || memcmp(t->b + i, name, l)) continue;
        memcpy(out, t->b + i + at, (size_t)n * 4);
        for (int k = 0; k < n; k++) if (!(out[k] >= 0 && out[k] <= 1.0001f)) return 0;
        return 1;
    }
    return 0;
}
enum { BACK_BOX = 200, CONTROL_BOX = 632 };      /* back: top, bottom, left, right; control: left, right, bottom, top */
static HudLayout s_layout;
static int s_layout_read;
const HudLayout *hud_layout(void)
{
    if (s_layout_read) return s_layout_read > 0 ? &s_layout : NULL;
    s_layout_read = -1;
    Table back = table_open("dbuiback.dat"), ctrl = table_open("dbuicontrols.dat");
    float u[4], m[4], c[4], i[4], t[4], b[4], n[4];
    const struct { const Table *in; const char *name; int at; float *to; } boxes[] = {
        { &back, "SRM Unit Info Translucent BG", BACK_BOX, u }, { &back, "SRM Minimap Top Book End Left Edge", BACK_BOX, m }, { &ctrl, "SRMMiniMap*", CONTROL_BOX, c },
        { &ctrl, "SRMSB: Civ Unit Name*", CONTROL_BOX, i }, { &ctrl, "SRMTitle*", CONTROL_BOX, t }, { &ctrl, "SRMCiv Selector/Builder*", CONTROL_BOX, b },
        { &back, "SRM No-Unit-Info Background", BACK_BOX, n } };
    enum { BOXES = sizeof boxes / sizeof boxes[0] };
    size_t found = 0;
    while (found < BOXES && table_floats(boxes[found].in, boxes[found].name, boxes[found].at, boxes[found].to, 4)) found++;
    if (found == BOXES && c[1] > c[0]) {
        s_layout = (HudLayout){ .unit_top = u[0], .unit_bottom = u[1], .unit_right = u[3], .info_right = i[0],
                                .map_top = m[0], .map_left = m[2] + (m[3] - m[2]) * 0.523f,      /* the post's solid part, as in the original */
                                .map_x0 = c[0], .map_x1 = c[1],
                                .title_left = t[0], .title_right = t[1], .bar_bottom = t[2], .clock_left = b[1],
                                .idle_top = n[0], .idle_right = n[3] };
        s_layout_read = 1;
    }
    free(back.b); free(ctrl.b);
    ee_log("panels of a match: %s", s_layout_read > 0 ? "found" : "not found in the interface tables");
    return s_layout_read > 0 ? &s_layout : NULL;
}

static int screen_box(const Dev *d, const CVert *v, int nv, RECT *out)
{
    float b[6];
    screen_bounds(d, v[0].pos, sizeof *v, nv, 0, b);
    SetRect(out, (int)floorf(b[0] + 0.5f), (int)floorf(b[1] + 0.5f), (int)floorf(b[2] + 0.5f), (int)floorf(b[3] + 0.5f));
    return nv > 0;
}

static int px(float share, int size) { return (int)(share * (float)size + 0.5f); }
static RECT unit_panel(const HudLayout *l)
{
    RECT r = { 0, px(l->unit_top, G.rt_h), px(l->unit_right, G.rt_w), px(l->unit_bottom, G.rt_h) };
    return r;
}

/* The game keeps its 3D view off the unit panel and the minimap by clearing the depth to 0 under two fixed rectangles,
   and does not draw the unit panel again in every frame: what is outside of them was drawn over. Called for each such
   clear; the panel's real area is protected with it. */
int hud_protect_clear(const RECT *r, RECT *ext)
{
    const HudLayout *l = cfg.hud_protect ? hud_layout() : NULL;
    if (!l || r->bottom <= G.rt_h / 2 || r->right - r->left < 32) return 0;
    if (r->left <= 0 && r->right < G.rt_w / 2) *ext = unit_panel(l);
    else if (r->right >= G.rt_w && r->left > G.rt_w / 2) SetRect(ext, px(l->map_left, G.rt_w), px(l->map_top, G.rt_h), G.rt_w, r->bottom);
    else return 0;
    if (ext->bottom > r->bottom) ext->bottom = r->bottom;     /* the view ends there */
    return ext->right > ext->left && ext->bottom > ext->top;
}

/* Something is selected: the game lays the unit panel's ground, tile by tile from the upper left corner. Nothing is: it
   lays another bar in the lower left corner. It does either only when something changes, so what came last is kept. */
static int s_unit_up, s_top_up;
static RECT idle_bar(const HudLayout *l)
{
    RECT r = { 0, px(l->idle_top, G.rt_h), px(l->idle_right, G.rt_w), px(l->unit_bottom, G.rt_h) };
    return r;
}
static int begins(const RECT *tile, const RECT *place) { return abs(tile->left - place->left) <= 2 && abs(tile->top - place->top) <= 2; }
static int covers(const RECT *tile, const RECT *place)
{
    RECT o;
    return IntersectRect(&o, tile, place) && o.right - o.left > (place->right - place->left) / 2;
}
static void panel_note(const RECT *b)
{
    const HudLayout *l = hud_layout();
    if (!l) return;
    RECT unit = unit_panel(l), idle = idle_bar(l), bar = { px(l->title_left, G.rt_w), 0, px(l->title_right, G.rt_w), px(l->bar_bottom, G.rt_h) };
    if (begins(b, &unit)) s_unit_up = 1;
    else if (begins(b, &idle)) s_unit_up = 0;
    /* another page is laid over the whole match: neither is there any more */
    if (b->top < G.rt_h / 2 && covers(b, &unit)) s_unit_up = 0;
    /* (on a wide screen its tiles are narrower than the title: the one over the title's middle tells) */
    int middle = (bar.left + bar.right) / 2;
    if (b->top <= 2 && b->bottom > 2 * bar.bottom && b->left <= middle && b->right > middle) s_top_up = s_unit_up = 0;
}
/* A mission's film scenes lay nothing over the bars: the 3D view gets black strips above and below, so it starts well
   below the top bar, where it starts in play. */
static int film_scene(const HudLayout *l) { return rings_view_top() > (l->bar_bottom + 0.02f) * (float)G.rt_h; }
const RECT *hud_unit_panel(void)
{
    static RECT r;
    const HudLayout *l = s_unit_up ? hud_layout() : NULL;
    if (!l || film_scene(l)) return NULL;
    r = unit_panel(l);
    return &r;
}
int hud_top_bar(void)
{
    const HudLayout *l = s_top_up ? hud_layout() : NULL;
    return l && !film_scene(l);
}
void hud_note_title(void) { s_top_up = 1; }

/* The part of the screen where the ground is seen, as three columns: over the panel at the left, between the panels, over
   the minimap. The game does not paint its bars and panels in every frame, so a ring drawn on one would stay there. */
void hud_ground_parts(RECT view, RECT part[3])
{
    const HudLayout *l = hud_layout();
    for (int i = 0; i < 3; i++) SetRectEmpty(&part[i]);
    part[0] = view;
    if (!l) return;
    const RECT *up = hud_unit_panel();
    RECT left = up ? *up : idle_bar(l);
    int top = max(view.top, px(l->bar_bottom, G.rt_h)), map = px(l->map_left, G.rt_w);
    SetRect(&part[0], view.left, top, left.right, min(view.bottom, left.top));
    SetRect(&part[1], left.right, top, map, view.bottom);
    SetRect(&part[2], map, top, view.right, min(view.bottom, px(l->map_top, G.rt_h)));
}

static int over_the_screen(const Dev *d)
{
    const D3DVIEWPORT7 whole = { 0, 0, (DWORD)G.rt_w, (DWORD)G.rt_h, 0, 0 };
    return !memcmp(&d->vp, &whole, offsetof(D3DVIEWPORT7, dvMinZ)) && !d->rs[D3DRENDERSTATE_ZENABLE];
}
int hud_vertices(Dev *d, CVert *v, int nv)
{
    RECT b;
    if (!d->tex[0]) {
        int full = screen_box(d, v, nv, &b) && b.right - b.left >= (int)d->vp.dwWidth * 9 / 10 && b.bottom - b.top >= (int)d->vp.dwHeight * 9 / 10;
        if (!full) popup_solid(v, nv, &b);                                /* not the fades between the screens */
    } else if (over_the_screen(d) && screen_box(d, v, nv, &b)) panel_note(&b);
    return !(cfg.hud_skip_test && d->tex[0] && G.frames % 6 >= 2 && screen_box(d, v, nv, &b) && b.left <= 0 && b.right >= 500 &&
             b.top > 900 && b.bottom >= G.rt_h - 100 && b.top < G.rt_h - 120);
}
