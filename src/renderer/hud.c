/*
 * EE+ Renderer - the game's 2D drawing: its message boxes, tooltips and controls in the look of the HUD, the unit panel
 * kept free of the 3D view, and the rings under the selected units.
 */
#include "device.h"

/* v2.7.1: the engine's own message boxes and tooltips (quit / resign / restart questions, button
   hints) are drawn as flat parchment rectangles with grey bevelled buttons and black text. They
   get the in-game HUD's look instead: navy glass, cyan button outlines and light text. The
   parchment rectangles of the frame are remembered, so the text drawn on them later in the
   same frame can be lightened (text.c). */
#define MAX_PARCH 16
static RECT g_parch[MAX_PARCH];
static int g_nparch;

static int screen_box(const Dev *d, const CVert *v, int nv, RECT *out)
{
    float b[6];
    screen_bounds(d, v[0].pos, sizeof *v, nv, 0, b);
    SetRect(out, (int)floorf(b[0] + 0.5f), (int)floorf(b[1] + 0.5f), (int)floorf(b[2] + 0.5f), (int)floorf(b[3] + 0.5f));
    return nv > 0;
}

static int in_parch(const RECT *r)
{
    for (int i = 0; i < g_nparch; i++) {
        const RECT *p = &g_parch[i];
        if (r->left >= p->left - 2 && r->right <= p->right + 2 && r->top >= p->top - 2 && r->bottom <= p->bottom + 2) return 1;
    }
    return 0;
}

int ui_on_parchment(const RECT *r) { return cfg.dialog_skin && in_parch(r); }

/* v2.7.2: the engine's own controls outside the dialogs (lists, text fields, sliders, combo
   boxes, settings panels): black fills become navy, the grey bevels a cyan line with a dark
   inner line, and the pure-blue selection bar of a list a muted HUD blue */
#define MAX_FILLS 48
static RECT g_fill[MAX_FILLS];
static int g_nfill;
static struct { RECT r; DWORD col; int horiz, outer, valid; } g_lastline;

static int is_parchment(DWORD rgb)
{
    if (rgb == 0xe8d9ba || rgb == 0xe9e2d3) return 1;
    int R = (int)(rgb >> 16 & 0xff), G_ = (int)(rgb >> 8 & 0xff), B = (int)(rgb & 0xff);
    return R >= 0xd8 && R <= 0xf5 && G_ >= 0xc8 && G_ <= 0xec && B >= 0xa8 && B <= 0xdc && R >= G_ && G_ >= B;
}

static void set_col(CVert *v, int nv, DWORD c) { for (int i = 0; i < nv; i++) v[i].diff = c; }

static void control_skin(Dev *d, CVert *v, int nv, DWORD c, const RECT *r)
{
    DWORD rgb = c & 0xffffff, a = c >> 24;
    int w = r->right - r->left, h = r->bottom - r->top;
    if (rgb == 0 && a >= 0x40) {                                     /* panel / list / field fill */
        if (w >= (int)d->vp.dwWidth * 9 / 10 && h >= (int)d->vp.dwHeight * 9 / 10) return;   /* fades */
        if (a == 0x80 && g_nfill < MAX_FILLS) g_fill[g_nfill++] = *r;
        if (a >= 0xb0 && a < 0xe6) a = 0xe6;                          /* pop-up panels: navy shows through */
        set_col(v, nv, a << 24 | (a == 0x80 ? 0x0b1830u : 0x0a1424u));   /* more than black did */
        return;
    }
    if (c == 0xffffffffu && nv == 4 && w >= 120 && h >= 12 && h <= 64 && w >= 6 * h) {   /* white row highlight */
        set_col(v, nv, 0xff1f477eu);                                 /* (Civilization Builder lists) */
        return;
    }
    if (a == 0xff && (rgb == 0x596564 || rgb == 0xb0c2c1)) {         /* bevel: outer line cyan, inner dark */
        int horiz = h <= 1, vert = w <= 1, outer = 1;
        if ((horiz || vert) && g_lastline.valid && g_lastline.col == rgb && g_lastline.horiz == horiz && g_lastline.outer) {
            int off = horiz ? abs(r->top - g_lastline.r.top) : abs(r->left - g_lastline.r.left);
            if (off == 1) outer = 0;
        }
        g_lastline.r = *r; g_lastline.col = rgb; g_lastline.horiz = horiz; g_lastline.outer = outer; g_lastline.valid = 1;
        set_col(v, nv, outer ? 0xff4aa8b4u : 0xff0d1a30u);
        return;
    }
    if (c == 0xff0000ffu) {                                           /* list selection bar (still blue, so a */
        int sel = nv == 4 && w >= 120 && h <= 64 && w >= 4 * h;       /* player-colour bar caught by it reads */
        for (int i = 0; i < g_nfill && !sel; i++) {                  /* the same) */
            const RECT *f = &g_fill[i];
            sel = r->left >= f->left - 2 && r->right <= f->right + 2 && r->top >= f->top - 2 && r->bottom <= f->bottom + 2 &&
                  w * 10 >= (f->right - f->left) * 6;
        }
        if (sel) set_col(v, nv, 0xff1f477eu);
        return;
    }
    if (rgb == 0xffffff && a <= 0x40 && (w <= 40 || h <= 40))          /* scroll track */
        set_col(v, nv, a << 24 | 0x5dc8d2u);
}

static RECT g_outline;                 /* v2.7.2: a cyan line around a restyled tooltip / message box */
static int g_want_outline;

static void dialog_skin(Dev *d, CVert *v, int nv)
{
    DWORD c = v[0].diff;
    for (int i = 1; i < nv; i++) if (v[i].diff != c) return;
    DWORD rgb = c & 0xffffff, a = c >> 24;
    RECT r;
    if (is_parchment(rgb) && a >= 0xc0) {                            /* message box / tooltip parchment */
        if (!screen_box(d, v, nv, &r)) return;
        if (g_nparch < MAX_PARCH) g_parch[g_nparch++] = r;
        if (r.right - r.left >= 8 && r.bottom - r.top >= 8) { g_outline = r; g_want_outline = 1; }
        for (int i = 0; i < nv; i++) {                               /* navy glass, lighter at the top */
            RECT pr; screen_box(d, &v[i], 1, &pr);
            v[i].diff = pr.top <= r.top + 1 ? 0xff162640u : 0xff0a1424u;
        }
        return;
    }
    if (!screen_box(d, v, nv, &r)) return;
    if (!g_nparch || !in_parch(&r)) { control_skin(d, v, nv, c, &r); return; }
    if (rgb == 0xffffff && a < 0xff) {                               /* button face (brighter when pointed at) */
        float k = a <= 0x40 ? 0.0f : (a >= 0xc0 ? 1.0f : (a - 0x40) / 128.0f);
        DWORD R = (DWORD)(0x16 + (0x2c - 0x16) * k), G_ = (DWORD)(0x2a + (0x4e - 0x2a) * k), B = (DWORD)(0x46 + (0x74 - 0x46) * k);
        for (int i = 0; i < nv; i++) v[i].diff = 0xf0000000u | R << 16 | G_ << 8 | B;
    } else if (rgb == 0xb0c2c1) {                                    /* button bevel: light edge */
        for (int i = 0; i < nv; i++) v[i].diff = 0xff5dc8d2u;
    } else if (rgb == 0x596564) {                                    /* button bevel: dark edge */
        for (int i = 0; i < nv; i++) v[i].diff = 0xff3f97a2u;
    }
}

/* v2.7.3: the game keeps its 3D view off the HUD by clearing the depth to 0 under two fixed
   rectangles (the unit panel and the minimap, sized for the original HUD) and does not redraw
   the unit panel's background and stats in every frame: at high frame rates the 3D view drew
   over the part of the wider EE+ unit panel outside that rectangle (a box of map or black over
   the stats). Every HUD panel that covers most of such a rectangle and reaches the bottom of the
   view is remembered, and from the next frame on its area is protected as well. */
#define MAX_ZPROT 4
static struct { RECT r, ext, cand; int have, ncand; } g_zprot[MAX_ZPROT];
static RECT g_zframe[MAX_ZPROT];
static int g_nzframe;

static int zprot_slot(const RECT *r)
{
    for (int i = 0; i < MAX_ZPROT; i++) if (g_zprot[i].have && EqualRect(&g_zprot[i].r, r)) return i;
    for (int i = 0; i < MAX_ZPROT; i++)
        if (!g_zprot[i].have) { memset(&g_zprot[i], 0, sizeof g_zprot[i]); g_zprot[i].r = *r; g_zprot[i].have = 1; return i; }
    return -1;
}

/* called for each z=0 depth clear of the game; returns the extra area to protect (or empty) */
int hud_protect_clear(const RECT *r, RECT *ext)
{
    if (!cfg.hud_protect) return 0;
    if (g_nzframe < MAX_ZPROT) g_zframe[g_nzframe++] = *r;
    int k = zprot_slot(r);
    if (k < 0 || IsRectEmpty(&g_zprot[k].ext)) return 0;
    *ext = g_zprot[k].ext;
    return 1;
}

/* v2.7.3a: only the HUD's own panel background counts: drawn after the 3D view (full-screen
   viewport, no depth test), opaque, anchored to the same screen edge as the game's rectangle,
   covering at least three quarters of it, at most 1.6 times as wide, and seen in three frames in
   a row. (2.7.3 accepted any large picture over the rectangle and could freeze a piece of the map
   next to the minimap.) */
static void zprot_loose_check(Dev *d, const CVert *v, int nv)     /* debug: what 2.7.3 would have taken */
{
    static int nlog;
    RECT b;
    if (nlog >= 40 || !screen_box(d, v, nv, &b)) return;
    for (int i = 0; i < g_nzframe; i++) {
        const RECT *p = &g_zframe[i];
        int pw = p->right - p->left, ph = p->bottom - p->top;
        if (pw < 32 || ph < 32 || b.bottom < p->bottom - 8 || b.top < p->top - ph / 2 || b.top > p->bottom - 32) continue;
        if (b.right - b.left > pw * 22 / 10 + 8) continue;
        RECT o;
        if (!IntersectRect(&o, &b, p) || (LONGLONG)(o.right - o.left) * (o.bottom - o.top) * 4 < (LONGLONG)pw * ph) continue;
        int k = zprot_slot(p);
        RECT c = b;
        if (c.bottom > p->bottom) c.bottom = p->bottom;
        if (c.left < 0) c.left = 0;
        if (c.right > G.rt_w) c.right = G.rt_w;
        if (k >= 0 && !IsRectEmpty(&g_zprot[k].ext)) { RECT u; UnionRect(&u, &g_zprot[k].ext, &c); if (EqualRect(&u, &g_zprot[k].ext)) continue; }
        nlog++;
        ee_log("HUD protection (2.7.3 rule) would take %ld,%ld-%ld,%ld for %ld,%ld-%ld,%ld: col %08lx tex %dx%d vp %lu,%lu %lux%lu ze %lu",
               b.left, b.top, b.right, b.bottom, p->left, p->top, p->right, p->bottom, v[0].diff, d->tex[0] ? d->tex[0]->w : 0,
               d->tex[0] ? d->tex[0]->h : 0, d->vp.dwX, d->vp.dwY, d->vp.dwWidth, d->vp.dwHeight, d->rs[D3DRENDERSTATE_ZENABLE]);
    }
}

static int g_mi_want;                   /* 3.2: the unit panel's background is this draw: match info after it */
static RECT g_mi_rect;
static void zprot_note(Dev *d, const CVert *v, int nv)
{
    if (cfg.debug) zprot_loose_check(d, v, nv);
    if (d->vp.dwX || d->vp.dwY || (int)d->vp.dwWidth != G.rt_w || (int)d->vp.dwHeight != G.rt_h) return;
    if (d->rs[D3DRENDERSTATE_ZENABLE]) return;
    for (int i = 0; i < nv; i++) if (v[i].diff != 0xffffffffu) return;
    RECT b;
    if (!screen_box(d, v, nv, &b)) return;
    for (int i = 0; i < g_nzframe; i++) {
        const RECT *p = &g_zframe[i];
        int pw = p->right - p->left, ph = p->bottom - p->top;
        if (pw < 32 || ph < 32) continue;
        if (p->left <= 0) { if (b.left > 1) continue; }
        else if (p->right >= G.rt_w) { if (b.right < G.rt_w - 2) continue; }
        else continue;
        if (b.bottom < p->bottom || b.top < p->top - ph / 2 || b.top > p->top + ph / 4) continue;
        if (b.right - b.left > pw * 16 / 10 + 8) continue;
        RECT o;
        if (!IntersectRect(&o, &b, p)) continue;
        if ((LONGLONG)(o.right - o.left) * (o.bottom - o.top) * 4 < (LONGLONG)pw * ph * 3) continue;
        if (p->left <= 0 && b.top > G.rt_h / 2) { g_mi_want = 1; g_mi_rect = b; }
        int k = zprot_slot(p);
        if (k < 0) continue;
        RECT e = b;
        if (e.bottom > p->bottom) e.bottom = p->bottom;     /* the view ends there */
        if (e.left < 0) e.left = 0;
        if (e.right > G.rt_w) e.right = G.rt_w;
        if (!EqualRect(&e, &g_zprot[k].cand)) { g_zprot[k].cand = e; g_zprot[k].ncand = 1; continue; }
        if (++g_zprot[k].ncand < 3) continue;
        RECT u;
        if (IsRectEmpty(&g_zprot[k].ext)) u = e; else UnionRect(&u, &g_zprot[k].ext, &e);
        if (!EqualRect(&u, &g_zprot[k].ext)) {
            g_zprot[k].ext = u;
            ee_log("HUD protection: %ld,%ld-%ld,%ld grows to %ld,%ld-%ld,%ld (panel %ld,%ld-%ld,%ld, texture %dx%d)", p->left, p->top,
                   p->right, p->bottom, u.left, u.top, u.right, u.bottom, b.left, b.top, b.right, b.bottom,
                   d->tex[0] ? d->tex[0]->w : 0, d->tex[0] ? d->tex[0]->h : 0);
        }
    }
}

/* four 1-pixel bars on the inside edge of r, drawn as pre-transformed vertices */
static void draw_outline(Dev *d, const RECT *r)
{
    struct { float x, y, z, w; DWORD c; } q[24];
    float L = (float)r->left, T = (float)r->top, R = (float)r->right, B = (float)r->bottom;
    float bars[4][4] = { { L, T, R, T + 1 }, { L, B - 1, R, B }, { L, T + 1, L + 1, B - 1 }, { R - 1, T + 1, R, B - 1 } };
    for (int i = 0; i < 4; i++) {
        float x0 = bars[i][0], y0 = bars[i][1], x1 = bars[i][2], y1 = bars[i][3];
        float pts[6][2] = { { x0, y0 }, { x1, y0 }, { x0, y1 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
        for (int k = 0; k < 6; k++) { q[i * 6 + k].x = pts[k][0]; q[i * 6 + k].y = pts[k][1]; q[i * 6 + k].z = 0; q[i * 6 + k].w = 1; q[i * 6 + k].c = 0xff4aa8b4u; }
    }
    device_draw(d, D3DPT_TRIANGLELIST, D3DFVF_XYZRHW | D3DFVF_DIFFUSE, (const BYTE *)q, (int)sizeof q[0], 24, NULL, 0);
}

int hud_vertices(Dev *d, CVert *v, int nv)
{
    if (cfg.dialog_skin && !d->tex[0]) dialog_skin(d, v, nv);
    if (g_nzframe && d->tex[0]) zprot_note(d, v, nv);
    RECT b;
    return !(cfg.hud_skip_test && d->tex[0] && G.frames % 6 >= 2 && screen_box(d, v, nv, &b) && b.left <= 0 && b.right >= 500 &&
             b.top > 900 && b.bottom >= G.rt_h - 100 && b.top < G.rt_h - 120);
}

void hud_after_draw(Dev *d)
{
    if (g_want_outline) { g_want_outline = 0; draw_outline(d, &g_outline); }
    if (g_mi_want) { g_mi_want = 0; mi_draw_in_panel(&g_mi_rect); }
}

/* the areas above were found at the old size (there are only so many slots) */
void hud_new_size(void)
{
    memset(g_zprot, 0, sizeof g_zprot);
    g_nzframe = 0;
}

void hud_frame_end(void)
{
    g_nzframe = 0;
    g_nparch = 0;
    g_nfill = 0;
    g_lastline.valid = 0;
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
