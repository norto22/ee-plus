/*
 * EE+ Renderer - what the game draws, for bug reports and for work on the renderer:
 *  - Ctrl+Shift+F12, or a file "eeplus_trace_now" next to the game: every draw and blit of a few frames in the log
 *  - Debug TraceCalls=2: one whole frame in the log, with its textures and targets as pictures
 * Nothing here changes the picture, and nothing here runs without one of the two.
 */
#include "device.h"
#include <stdlib.h>

/* ---- TraceCalls=2 frame dump */
static DWORD g_log_frame;
int dump_frame_active(void) { return cfg.debug >= 2 && g_log_frame && G.frames == g_log_frame; }
DWORD dump_frame_no(void) { return cfg.debug >= 2 ? g_log_frame : 0; }
void dump_bmp(const char *name, const DWORD *px, int w, int h, int pitch_px)
{
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s\\%s", g_dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    BITMAPFILEHEADER fh; BITMAPINFOHEADER ih;
    memset(&fh, 0, sizeof fh); memset(&ih, 0, sizeof ih);
    fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + (DWORD)w * h * 4;
    ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = -h; ih.biPlanes = 1; ih.biBitCount = 32;
    fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
    for (int y = 0; y < h; y++) fwrite(px + (size_t)y * pitch_px, 4, (size_t)w, f);
    fclose(f);
}
static void dump_surf(const char *name, Surf *t)
{
    if (!t || !t->mem || t->w > 1024) return;
    DWORD *px = malloc((size_t)t->w * t->h * 4);
    if (!px) return;
    for (int y = 0; y < t->h; y++) convert_row_to_bgra(t->fmt, t->mem + (size_t)y * t->pitch, px + (size_t)y * t->w, t->w, t->has_ckey ? t : NULL);
    dump_bmp(name, px, t->w, t->h, t->w);
    free(px);
}
/* kind 0 = BGRA8, 1 = R32F (scaled), 2 = RGBA8 snorm normal */
void dump_texture(ID3D11Texture2D *src, const char *name, int kind)
{
    if (!src) return;
    D3D11_TEXTURE2D_DESC td;
    ID3D11Texture2D_GetDesc(src, &td);
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.MiscFlags = 0;
    ID3D11Texture2D *st = NULL;
    if (FAILED(ID3D11Device_CreateTexture2D(G.dev, &td, NULL, &st))) return;
    ID3D11DeviceContext_CopyResource(G.ctx, (ID3D11Resource *)st, (ID3D11Resource *)src);
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ID3D11DeviceContext_Map(G.ctx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m))) {
        int w = (int)td.Width, h = (int)td.Height;
        DWORD *px = malloc((size_t)w * h * 4);
        float lo = 1e30f, hi = -1e30f;
        if (kind == 1)
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
                float v = fabsf(((float *)((BYTE *)m.pData + (size_t)y * m.RowPitch))[x]);
                if (v > 0 && v < 1e20f) { if (v < lo) lo = v; if (v > hi) hi = v; }
            }
        for (int y = 0; px && y < h; y++) {
            BYTE *row = (BYTE *)m.pData + (size_t)y * m.RowPitch;
            for (int x = 0; x < w; x++) {
                DWORD c;
                if (kind == 1) {
                    float v = ((float *)row)[x];
                    int g = v == 0 ? 0 : (int)(40 + 215 * (fabsf(v) - lo) / (hi > lo ? hi - lo : 1));
                    c = 0xff000000u | (v < 0 ? (DWORD)g << 16 | (DWORD)(g / 2) << 8 : (DWORD)g << 8 | (DWORD)(g / 2) << 16 | (DWORD)g);
                } else if (kind == 2) {
                    const signed char *n = (const signed char *)row + x * 4;
                    c = 0xff000000u | (DWORD)(n[0] + 128) << 16 | (DWORD)(n[1] + 128) << 8 | (DWORD)(n[2] + 128);
                } else c = ((DWORD *)row)[x];
                px[(size_t)y * w + x] = c;
            }
        }
        if (px) dump_bmp(name, px, w, h, w);
        if (kind == 1) ee_log("%s: range %.3f .. %.3f", name, lo, hi);
        free(px);
        ID3D11DeviceContext_Unmap(G.ctx, (ID3D11Resource *)st, 0);
    }
    ID3D11Texture2D_Release(st);
}

void dump_rt(const char *name)
{
    D3D11_TEXTURE2D_DESC td;
    ID3D11Texture2D_GetDesc(G.rt, &td);
    td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.MiscFlags = 0;
    ID3D11Texture2D *st = NULL;
    if (FAILED(ID3D11Device_CreateTexture2D(G.dev, &td, NULL, &st))) return;
    ID3D11DeviceContext_CopyResource(G.ctx, (ID3D11Resource *)st, (ID3D11Resource *)G.rt);
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ID3D11DeviceContext_Map(G.ctx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m))) {
        dump_bmp(name, m.pData, (int)td.Width, (int)td.Height, (int)(m.RowPitch / 4));
        ID3D11DeviceContext_Unmap(G.ctx, (ID3D11Resource *)st, 0);
    }
    ID3D11Texture2D_Release(st);
}

/* a texture as a picture, once: the see-through ones and the small ones */
static void dump_once(const Dev *d, Surf *tt)
{
    static int nd = 0;
    if (tt && nd < 64) {
        static Surf *dumped[64];
        int seen = 0;
        for (int k = 0; k < nd; k++) if (dumped[k] == tt) seen = 1;
        if (!seen && (!d->rs[D3DRENDERSTATE_ZWRITEENABLE] || tt->w <= 128)) {
            char nm[64]; snprintf(nm, sizeof nm, "dump_tex_%p.bmp", (void *)tt);
            dump_surf(nm, tt); dumped[nd++] = tt;
        }
    }
}

void screen_bounds(const Dev *d, const void *points, size_t stride, int nv, int skip_behind, float box[6])
{
    D3DMATRIX wv, wvp;
    mat_mul(&d->tr[0], &d->tr[1], &wv);
    mat_mul(&wv, &d->tr[2], &wvp);
    const float *m = &wvp._11;
    box[0] = box[1] = box[4] = 1e9f;
    box[2] = box[3] = box[5] = -1e9f;
    for (int i = 0; i < nv; i++) {
        const float *q = (const float *)((const BYTE *)points + (size_t)i * stride);
        float X = q[0] * m[0] + q[1] * m[4] + q[2] * m[8] + m[12], Y = q[0] * m[1] + q[1] * m[5] + q[2] * m[9] + m[13];
        float Z = q[0] * m[2] + q[1] * m[6] + q[2] * m[10] + m[14], W = q[0] * m[3] + q[1] * m[7] + q[2] * m[11] + m[15];
        if (skip_behind && W < 1e-6f) continue;
        if (fabsf(W) < 1e-12f) W = 1;
        const float p[3] = { d->vp.dwX + (X / W + 1) * 0.5f * d->vp.dwWidth, d->vp.dwY + (1 - Y / W) * 0.5f * d->vp.dwHeight, Z / W };
        static const int lo[3] = { 0, 1, 4 }, hi[3] = { 2, 3, 5 };
        for (int k = 0; k < 3; k++) {
            if (p[k] < box[lo[k]]) box[lo[k]] = p[k];
            if (p[k] > box[hi[k]]) box[hi[k]] = p[k];
        }
    }
}

/* ---- one line for each draw */
static void trace_flat(const Dev *d, const BYTE *v, int stride, int nv)             /* already in pixels */
{
    const float *p0 = (const float *)v;
    float x0 = p0[0], y0 = p0[1], x1 = p0[0], y1 = p0[1];
    for (int i = 1; i < nv; i++) {
        const float *q = (const float *)(v + (size_t)i * stride);
        x0 = fminf(q[0], x0); x1 = fmaxf(q[0], x1); y0 = fminf(q[1], y0); y1 = fmaxf(q[1], y1);
    }
    ee_log("[%lu] f%lu draw2d nv %d box %.0f,%.0f-%.0f,%.0f z %.3f ze %lu zw %lu zf %lu ab %lu tex %p vp %lu,%lu %lux%lu ms %d",
           GetCurrentThreadId(), G.frames, nv, x0, y0, x1, y1, p0[2], d->rs[D3DRENDERSTATE_ZENABLE],
           d->rs[D3DRENDERSTATE_ZWRITEENABLE], d->rs[D3DRENDERSTATE_ZFUNC], d->rs[D3DRENDERSTATE_ALPHABLENDENABLE],
           (void *)d->tex[0], d->vp.dwX, d->vp.dwY, d->vp.dwWidth, d->vp.dwHeight, msaa_active());
}

static void trace_ortho(const Dev *d, DWORD fvf, const BYTE *v, int stride, int nv, int ni)   /* 2D in the game's own projection */
{
    float b[6], u0 = 1e9f, v0 = 1e9f, u1 = -1e9f, v1 = -1e9f;
    Layout L;
    screen_bounds(d, v, (size_t)stride, nv, 0, b);
    fvf_layout(fvf, &L);
    for (int i = 0; L.ntex > 0 && i < nv; i++) {
        const float *tc = (const float *)(v + (size_t)i * stride + L.tex[0]);
        u0 = fminf(tc[0], u0); u1 = fmaxf(tc[0], u1); v0 = fminf(tc[1], v0); v1 = fmaxf(tc[1], v1);
    }
    DWORD col = L.dif >= 0 ? *(const DWORD *)(v + L.dif) : 0xffffffffu;
    const Surf *tt = d->tex[0];
    ee_log("[%lu] f%lu ortho nv %d ni %d box %.0f,%.0f-%.0f,%.0f z %.3f..%.3f col %08lx tex %p %dx%d ze %lu zw %lu zf %lu "
           "ab %lu %lu/%lu at %lu op %lu vp %lu,%lu %lux%lu ms %d",
           GetCurrentThreadId(), G.frames, nv, ni, b[0], b[1], b[2], b[3], b[4], b[5], col, (const void *)tt, tt ? tt->w : 0, tt ? tt->h : 0,
           d->rs[D3DRENDERSTATE_ZENABLE], d->rs[D3DRENDERSTATE_ZWRITEENABLE], d->rs[D3DRENDERSTATE_ZFUNC],
           d->rs[D3DRENDERSTATE_ALPHABLENDENABLE], d->rs[D3DRENDERSTATE_SRCBLEND], d->rs[D3DRENDERSTATE_DESTBLEND],
           d->rs[D3DRENDERSTATE_ALPHATESTENABLE], d->tss[0][D3DTSS_COLOROP], d->vp.dwX, d->vp.dwY, d->vp.dwWidth,
           d->vp.dwHeight, msaa_active());
    if (L.ntex > 0 && tt)
        ee_log("[%lu] f%lu   uv %.4f,%.4f-%.4f,%.4f texels %.1f,%.1f-%.1f,%.1f", GetCurrentThreadId(), G.frames, u0, v0, u1, v1,
               u0 * tt->w, v0 * tt->h, u1 * tt->w, v1 * tt->h);
}

void trace_draw(const Dev *d, DWORD fvf, const BYTE *v, int stride, int nv, int ni)
{
    static DWORD lastf;
    static int n, northo;
    if (lastf != G.frames) { lastf = G.frames; n = 0; northo = 0; }
    if ((fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW) { trace_flat(d, v, stride, nv); return; }
    if (d->tr[2]._34 == 0.0f) { northo++; trace_ortho(d, fvf, v, stride, nv, ni); return; }
    if (n++ >= 3 && !northo) return;             /* the first 3D draws, and any 3D drawn after the HUD began */
    float b[6];
    screen_bounds(d, v, (size_t)stride, nv, 1, b);
    ee_log("[%lu] f%lu draw fvf %03lx nv %d persp 1 tex %p ze %lu zw %lu zf %lu ab %lu box %.0f,%.0f-%.0f,%.0f after %d ortho",
           GetCurrentThreadId(), G.frames, fvf, nv, (void *)d->tex[0], d->rs[D3DRENDERSTATE_ZENABLE],
           d->rs[D3DRENDERSTATE_ZWRITEENABLE], d->rs[D3DRENDERSTATE_ZFUNC], d->rs[D3DRENDERSTATE_ALPHABLENDENABLE],
           b[0], b[1], b[2], b[3], northo);
}

/* ---- TraceCalls=2: everything about each draw of one frame */
static void dump_view(const Dev *d)
{
    static D3DMATRIX last_view;
    if (!memcmp(&last_view, &d->tr[1], sizeof last_view)) return;
    last_view = d->tr[1];
    const float *vw = &d->tr[1]._11, *pr = &d->tr[2]._11;
    ee_log("view %.4f %.4f %.4f %.4f / %.4f %.4f %.4f %.4f / %.4f %.4f %.4f %.4f / %.3f %.3f %.3f %.3f",
           vw[0], vw[1], vw[2], vw[3], vw[4], vw[5], vw[6], vw[7], vw[8], vw[9], vw[10], vw[11], vw[12], vw[13], vw[14], vw[15]);
    ee_log("proj %.3f %.3f %.3f %.3f / %.3f %.3f %.3f %.3f / %.3f %.3f %.3f %.3f / %.2f %.2f %.2f %.2f",
           pr[0], pr[1], pr[2], pr[3], pr[4], pr[5], pr[6], pr[7], pr[8], pr[9], pr[10], pr[11], pr[12], pr[13], pr[14], pr[15]);
}

static void dump_lights(const Dev *d)
{
    int nl = 0;
    for (int i = 0; i < MAX_LIGHTS; i++) if (d->light_on[i]) {
        const D3DLIGHT7 *l = &d->light[i];
        if (!nl) ee_log("   light %d type %d dif %.2f %.2f %.2f amb %.2f %.2f %.2f dir %.3f %.3f %.3f pos %.1f %.1f %.1f",
                        i, l->dltType, l->dcvDiffuse.r, l->dcvDiffuse.g, l->dcvDiffuse.b, l->dcvAmbient.r, l->dcvAmbient.g,
                        l->dcvAmbient.b, l->dvDirection.x, l->dvDirection.y, l->dvDirection.z, l->dvPosition.x, l->dvPosition.y, l->dvPosition.z);
        nl++;
    }
    ee_log("   %d lights, ambient %08lx, colorvertex %lu src %lu/%lu/%lu, mat dif %.2f %.2f %.2f %.2f amb %.2f %.2f %.2f emi %.2f %.2f %.2f",
           nl, d->rs[D3DRENDERSTATE_AMBIENT], d->rs[D3DRENDERSTATE_COLORVERTEX], d->rs[D3DRENDERSTATE_DIFFUSEMATERIALSOURCE],
           d->rs[D3DRENDERSTATE_AMBIENTMATERIALSOURCE], d->rs[D3DRENDERSTATE_EMISSIVEMATERIALSOURCE],
           d->mat.diffuse.r, d->mat.diffuse.g, d->mat.diffuse.b, d->mat.diffuse.a, d->mat.ambient.r, d->mat.ambient.g,
           d->mat.ambient.b, d->mat.emissive.r, d->mat.emissive.g, d->mat.emissive.b);
}

static int dump_now(void)                         /* is this draw one of the frame that is written down? */
{
    static int nlog;
    static DWORD checked;
    if (G.frames != checked && G.frames % 8 == 0) {   /* a file "eeplus_dump_now" next to the game dumps the next frame again */
        checked = G.frames;
        char p[MAX_PATH];
        snprintf(p, sizeof p, "%s\\" EEP_FILE_PREFIX "dump_now", g_dir);
        if (GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES) { DeleteFileA(p); g_log_frame = G.frames + 2; nlog = 0; ee_log("dump of frame %lu", g_log_frame); }
    }
    return dump_frame_active() && nlog < 900 ? ++nlog : 0;
}

void trace_dump(const Dev *d, D3DPRIMITIVETYPE pt, DWORD fvf, const Layout *L, const BYTE *v, int stride, int nv, int ni, int upright)
{
    if (!g_log_frame && d->tr[2]._34 != 0.0f && G.frames > 0) g_log_frame = G.frames + 60;   /* ~10 s into the match */
    int nlog = dump_now();
    if (!nlog) return;
    Surf *tt = d->tex[0];
    DWORD c0 = L->dif >= 0 ? *(const DWORD *)(v + L->dif) : 0;
    if ((fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW) {
        const float *p0 = (const float *)v;
        ee_log("#%d 2d pt %d nv %d ni %d v0 %.0f %.0f z %.3f ab %lu zen %lu zw %lu at %lu tex %p %dx%d col0 %08lx", nlog,
               pt, nv, ni, p0[0], p0[1], p0[2], d->rs[D3DRENDERSTATE_ALPHABLENDENABLE], d->rs[D3DRENDERSTATE_ZENABLE],
               d->rs[D3DRENDERSTATE_ZWRITEENABLE], d->rs[D3DRENDERSTATE_ALPHATESTENABLE], (void *)tt, tt ? tt->w : 0, tt ? tt->h : 0, c0);
        return;
    }
    dump_view(d);
    const float *w = &d->tr[0]._11;
    const float *p0 = (const float *)v;
    float X = p0[0], Y = p0[1], Z = p0[2];
    ee_log("#%d 3d pt %d fvf %03lx nv %d ni %d W[%.2f %.2f %.2f|%.2f %.2f %.2f|%.2f %.2f %.2f|%.1f %.1f %.1f] v0 %.1f %.1f %.1f "
           "lit %lu ab %lu %lu/%lu zw %lu at %lu/%lu cull %lu tex %p %dx%d op %lu/%lu col0 %08lx", nlog,
           pt, fvf, nv, ni, w[0], w[1], w[2], w[4], w[5], w[6], w[8], w[9], w[10], w[12], w[13], w[14],
           X, Y, Z, d->rs[D3DRENDERSTATE_LIGHTING], d->rs[D3DRENDERSTATE_ALPHABLENDENABLE], d->rs[D3DRENDERSTATE_SRCBLEND],
           d->rs[D3DRENDERSTATE_DESTBLEND], d->rs[D3DRENDERSTATE_ZWRITEENABLE], d->rs[D3DRENDERSTATE_ALPHATESTENABLE],
           d->rs[D3DRENDERSTATE_ALPHAREF], d->rs[D3DRENDERSTATE_CULLMODE], (void *)tt, tt ? tt->w : 0, tt ? tt->h : 0,
           d->tss[0][D3DTSS_COLOROP], d->tss[1][D3DTSS_COLOROP], c0);
    if (nv == 4 && !d->rs[D3DRENDERSTATE_ZWRITEENABLE]) {
        const float *a = (const float *)v, *b = (const float *)(v + stride), *c = (const float *)(v + 2 * stride),
                    *e = (const float *)(v + 3 * stride);
        ee_log("   quad %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f upright %d mat a %.2f",
               a[0], a[1], a[2], b[0], b[1], b[2], c[0], c[1], c[2], e[0], e[1], e[2], upright, d->mat.diffuse.a);
    }
    if (d->rs[D3DRENDERSTATE_LIGHTING]) dump_lights(d);
    dump_once(d, tt);
}
