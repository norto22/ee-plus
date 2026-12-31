/* rings.c - EE+ Renderer: the rings under the selected units. */
#include "device.h"
#include <stddef.h>
#include <stdlib.h>

/* 3.9: selection rings. While the 3D view is drawn its view and projection are kept (from the ground's
   draws); at the game's first 2D draw after it (the health bars, then the HUD) a ring is drawn on the
   ground under each selected unit of this player, so the HUD still covers them. */
static D3DMATRIX g_sel_vp_m;
static float g_sel_vx, g_sel_vy, g_sel_vw, g_sel_vh;           /* the 3D view's place on the screen */
static DWORD g_sel_f = (DWORD)-1, g_sel_done = (DWORD)-1;      /* the frames that were seen and that have their rings */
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

/* a band along the circle, this much to each side of it and moved down by off */
static void band(float sp[SEG + 1][2], const float *c, float half, float off, float side[2][SEG + 1][2])
{
    for (int i = 0; i <= SEG; i++) {
        float dx = sp[i][0] - c[0], dy = sp[i][1] - c[1], l = max(sqrtf(dx * dx + dy * dy), 1e-3f);
        dx /= l; dy /= l;
        side[0][i][0] = sp[i][0] - dx * half; side[0][i][1] = sp[i][1] - dy * half + off;
        side[1][i][0] = sp[i][0] + dx * half; side[1][i][1] = sp[i][1] + dy * half + off;
    }
}
/* a dark edge, then the light ring on it; the number of vertices */
static int ring_bands(const float *u, float sp[SEG + 1][2], const float *c, float k, RingVert *q)
{
    int nq = 0;
    for (int pass = 0; pass < 2; pass++) {
        float half = (pass ? 1.25f : 2.4f) * k, off = pass ? 0 : 0.6f * k;
        DWORD col = pass ? (u[4] > 0 ? 0xfaffd060u : 0xfa86f5b0u) : 0xa0000000u;
        float side[2][SEG + 1][2], (*in)[2] = side[0], (*out)[2] = side[1];
        band(sp, c, half, off, side);
        for (int s2 = 0; s2 < SEG; s2++) {
            float *P[6] = { in[s2], out[s2], in[s2 + 1], in[s2 + 1], out[s2], out[s2 + 1] };
            for (int t = 0; t < 6; t++) { q[nq].x = P[t][0]; q[nq].y = P[t][1]; q[nq].z = 0; q[nq].w = 1; q[nq].c = col; nq++; }
        }
    }
    return nq;
}

/* the ground's three parts on the screen (hud.c) */
static void ground_parts(RECT part[3])
{
    hud_ground_parts((RECT){ (LONG)g_sel_vx, (LONG)g_sel_vy, (LONG)(g_sel_vx + g_sel_vw), (LONG)(g_sel_vy + g_sel_vh) }, part);
}
/* what is left of a polygon on one side of a line: x or y (axis) at most, or at least (side -1), this */
typedef struct { int axis; float at, side; } Edge;
static int cut(const RingVert *in, int n, RingVert *out, Edge e)
{
    int m = 0;
    for (int i = 0; i < n; i++) {
        const RingVert *a = &in[i], *b = &in[(i + 1) % n];
        float da = e.side * (e.at - (e.axis ? a->y : a->x)), db = e.side * (e.at - (e.axis ? b->y : b->x));
        if (da >= 0) out[m++] = *a;
        if ((da >= 0) == (db >= 0)) continue;
        float t = da / (da - db);
        out[m] = *a;
        out[m].x += (b->x - a->x) * t; out[m++].y += (b->y - a->y) * t;
    }
    return m;
}
/* the triangles' part inside r, into out (at most room vertices); their number */
static int clip_ring(const RingVert *in, int n, const RECT *r, RingVert *out, int room)
{
    int m = 0;
    if (IsRectEmpty(r)) return 0;
    for (int i = 0; i + 2 < n; i += 3) {
        RingVert a[8], b[8];
        int k = cut(in + i, 3, a, (Edge){ 0, (float)r->left, -1 });
        k = cut(a, k, b, (Edge){ 0, (float)r->right, 1 });
        k = cut(b, k, a, (Edge){ 1, (float)r->top, -1 });
        k = cut(a, k, b, (Edge){ 1, (float)r->bottom, 1 });
        for (int j = 1; j + 1 < k && m + 3 <= room; j++) { out[m++] = b[0]; out[m++] = b[j]; out[m++] = b[j + 1]; }
    }
    return m;
}

static void sel_rings(Dev *d)
{
    static float u[256][5];
    static RingVert q[256 * SEG * 6 * 2 / 4];
    int n = mi_selected_units(u, 256), nq = 0;
    float C[12], sp[SEG + 1][2], c[2];
    if (n <= 0 || !mi_camera(C)) return;
    float k = G.rt_h > 0 ? G.rt_h / 1440.0f : 1.0f;
    RECT part[3];
    RingVert one[SEG * 12];
    ground_parts(part);
    for (int i = 0; i < n; i++) {
        if (!ring_points(u[i], C, sp, c)) continue;
        int all = ring_bands(u[i], sp, c, k, one);
        for (int p = 0; p < 3; p++) nq += clip_ring(one, all, &part[p], q + nq, (int)(sizeof q / sizeof q[0]) - nq);
    }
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

float rings_view_top(void) { return g_sel_vy; }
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
