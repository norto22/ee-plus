/*
 * EE+ Renderer - the game's 2D drawing: where the panels of a match are, the unit panel and the minimap kept free of
 * the 3D view, and the rings under the selected units.
 */
#include "device.h"
#include <stdlib.h>

/* ------------------------------------------------------------------ the panels of a match */
/* Setup's interface tables (build_mod.py layout_hud) say where the panels are, as shares of the screen: read from the
   files the game itself reads, so this is right for every screen and interface size. A record begins with its name. */
typedef struct { BYTE *b; long n; } Table;
static Table table_open(const char *name)
{
    Table t = { NULL, 0 };
    char p[MAX_PATH];
    snprintf(p, sizeof p, "%s\\Data\\db\\%s", g_dir, name);
    FILE *f = fopen(p, "rb");
    if (!f) return t;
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
    float u[4], m[4], c[4], i[4], t[4], b[4];
    const struct { const Table *in; const char *name; int at; float *to; } boxes[] = {
        { &back, "SRM Unit Info Translucent BG", BACK_BOX, u }, { &back, "SRM Minimap Top Book End Left Edge", BACK_BOX, m }, { &ctrl, "SRMMiniMap*", CONTROL_BOX, c },
        { &ctrl, "SRMSB: Civ Unit Name*", CONTROL_BOX, i }, { &ctrl, "SRMTitle*", CONTROL_BOX, t }, { &ctrl, "SRMCiv Selector/Builder*", CONTROL_BOX, b } };
    size_t found = 0;
    while (found < 6 && table_floats(boxes[found].in, boxes[found].name, boxes[found].at, boxes[found].to, 4)) found++;
    if (found == 6 && c[1] > c[0]) {
        s_layout = (HudLayout){ .unit_top = u[0], .unit_bottom = u[1], .unit_right = u[3], .info_right = i[0],
                                .map_top = m[0], .map_left = m[2] + (m[3] - m[2]) * 0.523f,      /* the post's solid part, as in the original */
                                .map_x0 = c[0], .map_x1 = c[1],
                                .title_left = t[0], .title_right = t[1], .bar_bottom = t[2], .clock_left = b[1] };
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

/* the unit panel's ground is laid tile by tile: is this its last one? Then the match information goes on it. */
static int g_mi_want;
static RECT g_mi_rect;
static void unit_panel_note(Dev *d, const CVert *v, int nv)
{
    int whole_screen = !d->vp.dwX && !d->vp.dwY && (int)d->vp.dwWidth == G.rt_w && (int)d->vp.dwHeight == G.rt_h;
    if (!whole_screen || d->rs[D3DRENDERSTATE_ZENABLE]) return;
    const HudLayout *l = hud_layout();
    RECT b;
    if (!l || !screen_box(d, v, nv, &b)) return;
    RECT p = unit_panel(l);
    int inside = b.left >= -2 && b.top >= p.top - 2, last_tile = abs(b.right - p.right) <= 2 && abs(b.bottom - p.bottom) <= 2;
    if (!inside || !last_tile) return;
    g_mi_want = 1;
    g_mi_rect = p;
}

int hud_vertices(Dev *d, CVert *v, int nv)
{
    RECT b;
    if (!d->tex[0]) {
        int full = screen_box(d, v, nv, &b) && b.right - b.left >= (int)d->vp.dwWidth * 9 / 10 && b.bottom - b.top >= (int)d->vp.dwHeight * 9 / 10;
        if (!full) popup_solid(v, nv, &b);                                /* not the fades between the screens */
    } else unit_panel_note(d, v, nv);
    return !(cfg.hud_skip_test && d->tex[0] && G.frames % 6 >= 2 && screen_box(d, v, nv, &b) && b.left <= 0 && b.right >= 500 &&
             b.top > 900 && b.bottom >= G.rt_h - 100 && b.top < G.rt_h - 120);
}

void hud_after_draw(Dev *d)
{
    (void)d;
    if (g_mi_want) { g_mi_want = 0; mi_draw_in_panel(&g_mi_rect); }
}

/* ------------------------------------------------------------------ selection rings */
/* 3.9: selection rings. While the 3D view is drawn its view and projection are kept (from the ground's
   draws); at the game's first 2D draw after it (the health bars, then the HUD) a ring is drawn on the
   ground under each selected unit of this player, so the HUD still covers them. */
static D3DMATRIX g_sel_vp_m;
static DWORD g_sel_f = (DWORD)-1, g_sel_done = (DWORD)-1;      /* the frames that were seen and that have their rings */
static float g_sel_vx, g_sel_vy, g_sel_vw, g_sel_vh;
enum { SEG = 28 };                                          /* a circle's parts */
typedef struct { float x, y, z, w; DWORD c; } RingVert;

/* the circle on the ground around unit u, on the screen, and its middle c; C: the game's camera, world to the 3D view's space */
static int ring_points(const float *u, const float *C, float sp[SEG + 1][2], float *c)
{
    const float *m = &g_sel_vp_m._11;
    c[0] = c[1] = 0;
    for (int s2 = 0; s2 <= SEG; s2++) {             /* the circle on the ground, on the screen */
        float a = 6.2831853f * s2 / SEG;
        float wx = u[0] + u[3] * cosf(a) - C[9], wy = u[1] + u[3] * sinf(a) - C[10], wz = u[2] - C[11];
        float X = wx * C[0] + wy * C[1] + wz * C[2], Y = wx * C[3] + wy * C[4] + wz * C[5], Z = wx * C[6] + wy * C[7] + wz * C[8];
        float cx = X * m[0] + Y * m[4] + Z * m[8] + m[12], cy = X * m[1] + Y * m[5] + Z * m[9] + m[13];
        float cw = X * m[3] + Y * m[7] + Z * m[11] + m[15];
        if (cw < 1e-4f) return 0;
        sp[s2][0] = g_sel_vx + (cx / cw + 1) * 0.5f * g_sel_vw;
        sp[s2][1] = g_sel_vy + (1 - cy / cw) * 0.5f * g_sel_vh;
        if (s2 < SEG) { c[0] += sp[s2][0] / SEG; c[1] += sp[s2][1] / SEG; }
    }
    return 1;
}

/* a dark edge, then the light ring on it; the number of vertices */
static int ring_bands(const float *u, float sp[SEG + 1][2], const float *c, float k, RingVert *q)
{
    int nq = 0;
    for (int pass = 0; pass < 2; pass++) {
        float half = (pass ? 1.25f : 2.4f) * k, off = pass ? 0 : 0.6f * k;
        DWORD col = pass ? (u[4] > 0 ? 0xfaffd060u : 0xfa86f5b0u) : 0xa0000000u;
        float in[SEG + 1][2], out[SEG + 1][2];
        for (int s2 = 0; s2 <= SEG; s2++) {
            float dx = sp[s2][0] - c[0], dy = sp[s2][1] - c[1], l = sqrtf(dx * dx + dy * dy);
            if (l < 1e-3f) l = 1e-3f;
            dx /= l; dy /= l;
            in[s2][0] = sp[s2][0] - dx * half; in[s2][1] = sp[s2][1] - dy * half + off;
            out[s2][0] = sp[s2][0] + dx * half; out[s2][1] = sp[s2][1] + dy * half + off;
        }
        for (int s2 = 0; s2 < SEG; s2++) {
            float *P[6] = { in[s2], out[s2], in[s2 + 1], in[s2 + 1], out[s2], out[s2 + 1] };
            for (int t = 0; t < 6; t++) { q[nq].x = P[t][0]; q[nq].y = P[t][1]; q[nq].z = 0; q[nq].w = 1; q[nq].c = col; nq++; }
        }
    }
    return nq;
}

static void sel_rings(Dev *d)
{
    static float u[256][5];
    static RingVert q[256 * SEG * 6 * 2 / 4];
    int n = mi_selected_units(u, 256), nq = 0;
    float C[12], sp[SEG + 1][2], c[2];
    if (n <= 0 || !mi_camera(C)) return;
    float k = G.rt_h > 0 ? G.rt_h / 1440.0f : 1.0f;
    for (int i = 0; i < n && nq + SEG * 12 <= (int)(sizeof q / sizeof q[0]); i++)
        if (ring_points(u[i], C, sp, c)) nq += ring_bands(u[i], sp, c, k, q + nq);
    if (!nq) return;
    DWORD rs[256], tss[2][32];
    Surf *t0 = d->tex[0], *t1 = d->tex[1];
    memcpy(rs, d->rs, sizeof rs);
    memcpy(tss, d->tss, sizeof tss);
    d->rs[D3DRENDERSTATE_ZENABLE] = 0; d->rs[D3DRENDERSTATE_ZWRITEENABLE] = 0;
    d->rs[D3DRENDERSTATE_ALPHABLENDENABLE] = 1; d->rs[D3DRENDERSTATE_SRCBLEND] = D3DBLEND_SRCALPHA; d->rs[D3DRENDERSTATE_DESTBLEND] = D3DBLEND_INVSRCALPHA;
    d->rs[D3DRENDERSTATE_ALPHATESTENABLE] = 0; d->rs[D3DRENDERSTATE_FOGENABLE] = 0; d->rs[D3DRENDERSTATE_CULLMODE] = D3DCULL_NONE;
    d->rs[D3DRENDERSTATE_LIGHTING] = 0; d->rs[D3DRENDERSTATE_STENCILENABLE] = 0;
    d->tex[0] = d->tex[1] = NULL;
    d->tss[0][D3DTSS_COLOROP] = D3DTOP_SELECTARG1; d->tss[0][D3DTSS_COLORARG1] = D3DTA_DIFFUSE;
    d->tss[0][D3DTSS_ALPHAOP] = D3DTOP_SELECTARG1; d->tss[0][D3DTSS_ALPHAARG1] = D3DTA_DIFFUSE;
    d->tss[1][D3DTSS_COLOROP] = D3DTOP_DISABLE; d->tss[1][D3DTSS_ALPHAOP] = D3DTOP_DISABLE;
    d->vs_dirty = 1;
    device_draw(d, D3DPT_TRIANGLELIST, D3DFVF_XYZRHW | D3DFVF_DIFFUSE, (const BYTE *)q, (int)sizeof q[0], nq, NULL, 0);
    memcpy(d->rs, rs, sizeof rs);
    memcpy(d->tss, tss, sizeof tss);
    d->tex[0] = t0; d->tex[1] = t1;
    d->vs_dirty = 1;
}

void hud_note_view(const Dev *d)
{
    mat_mul(&d->tr[1], &d->tr[2], &g_sel_vp_m);
    g_sel_vx = (float)d->vp.dwX; g_sel_vy = (float)d->vp.dwY; g_sel_vw = (float)d->vp.dwWidth; g_sel_vh = (float)d->vp.dwHeight;
    g_sel_f = G.frames;
}

void hud_view_done(Dev *d)
{
    if (g_sel_f != G.frames || g_sel_done == G.frames) return;
    g_sel_done = G.frames;
    sel_rings(d);
}
