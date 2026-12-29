/* The renderer on a real Direct3D 11 device and a real window (make shader-check runs it on a screen of its own): the card takes every shader of
   the build, and pictures come out as they should: smoothing and brightness, the minimap, water that fades out where it is black. */
#include "../../src/renderer/dd_main.c"
#include "check.h"

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

/* the pixels of a texture (4 bytes each), from the top left */
static DWORD *pixels(ID3D11Texture2D *t)
{
    static DWORD out[1024 * 1024];
    D3D11_TEXTURE2D_DESC d;
    ID3D11Texture2D *st = NULL;
    D3D11_MAPPED_SUBRESOURCE m;
    memset(out, 0x55, sizeof out);
    ID3D11Texture2D_GetDesc(t, &d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    if (FAILED(ID3D11Device_CreateTexture2D(G.dev, &d, NULL, &st))) return out;
    ID3D11DeviceContext_CopyResource(G.ctx, (ID3D11Resource *)st, (ID3D11Resource *)t);
    if (SUCCEEDED(ID3D11DeviceContext_Map(G.ctx, (ID3D11Resource *)st, 0, D3D11_MAP_READ, 0, &m))) {
        for (UINT y = 0; y < d.Height; y++) memcpy(out + y * d.Width, (BYTE *)m.pData + y * m.RowPitch, d.Width * 4);
        ID3D11DeviceContext_Unmap(G.ctx, (ID3D11Resource *)st, 0);
    }
    ID3D11Texture2D_Release(st);
    return out;
}
static ID3D11ShaderResourceView *picture(int w, int h, const DWORD *px, ID3D11Texture2D **t)
{
    D3D11_TEXTURE2D_DESC td = { (UINT)w, (UINT)h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, 0 };
    D3D11_SUBRESOURCE_DATA sd = { px, (UINT)w * 4, 0 };
    ID3D11ShaderResourceView *v = NULL;
    ID3D11Device_CreateTexture2D(G.dev, &td, px ? &sd : NULL, t);
    ID3D11Device_CreateShaderResourceView(G.dev, (ID3D11Resource *)*t, NULL, &v);
    return v;
}

static void shaders(void)
{
    static const char *const vs[] = { "vs_main", "vs_quad", "vs_text", "vs_smap", "vs_post" };
    static const char *const ps[] = { "ps_main", "ps_quad", "ps_minimap", "ps_text", "ps_text_ct", "ps_text_ac", "ps_text_ct_ac", "ps_smap", "ps_down", "ps_blur",
                                      "ps_soft", "ps_apply", "ps_ao", "ps_bright", "ps_final" };
    int bad = 0;
    for (size_t i = 0; i < sizeof vs / sizeof vs[0]; i++) { ID3D11VertexShader *s = shader_vs(vs[i]); bad += !s; SAFE_RELEASE(s); }
    for (size_t i = 0; i < sizeof ps / sizeof ps[0]; i++)
        for (int n = 1; n <= 8; n *= 2) { ID3D11PixelShader *s = shader_ps(ps[i], n); bad += !s; SAFE_RELEASE(s); }
    CHECK("the card takes every shader, for every anti-aliasing level", !bad);
}

static void quads(void)
{
    const DWORD two[2] = { 0xff000000u, 0xffffffffu };
    ID3D11Texture2D *t = NULL;
    ID3D11ShaderResourceView *v = picture(2, 1, two, &t);
    RECT all = { 0, 0, 256, 256 };
    ID3D11DeviceContext_OMSetRenderTargets(G.ctx, 1, &G.rtv, NULL);
    quad_draw(v, &all, NULL, 2, 1, 0, 256, 256, NULL);
    DWORD *p = pixels(G.rt);
    CHECK("the nearest pixel: black, then white", (p[126] & 255) == 0 && (p[129] & 255) == 255);
    ID3D11DeviceContext_OMSetRenderTargets(G.ctx, 1, &G.rtv, NULL);
    quad_draw(v, &all, NULL, 2, 1, QUAD_SMOOTH, 256, 256, NULL);
    p = pixels(G.rt);
    CHECK("smoothly: grey between them", abs((int)(p[128] & 255) - 128) < 4 && abs((int)(p[96] & 255) - 64) < 4);
    SAFE_RELEASE(v); SAFE_RELEASE(t);
    const DWORD grey = 0xff404040u;
    v = picture(1, 1, &grey, &t);
    for (int i = 0; i < 256; i++) g_ramp.red[i] = g_ramp.green[i] = g_ramp.blue[i] = (WORD)(i < 128 ? i * 514 : 65535);
    gamma_upload();
    int ok = 1;
    for (int smooth = 0; smooth < 2; smooth++) {
        ID3D11DeviceContext_OMSetRenderTargets(G.ctx, 1, &G.rtv, NULL);
        quad_draw(v, &all, NULL, 1, 1, QUAD_GAMMA | (smooth ? QUAD_SMOOTH : 0), 256, 256, NULL);
        ok &= abs((int)(pixels(G.rt)[1000] & 255) - 128) < 3;
    }
    CHECK("twice the brightness makes 64 into 128, smooth or not", ok);
    ID3D11DeviceContext_OMSetRenderTargets(G.ctx, 1, &G.rtv, NULL);
    quad_draw(v, &all, NULL, 1, 1, 0, 256, 256, NULL);
    CHECK("and only where it is asked for", (pixels(G.rt)[1000] & 255) == 64);
    for (int i = 0; i < 256; i++) g_ramp.red[i] = g_ramp.green[i] = g_ramp.blue[i] = (WORD)(i * 257);
    gamma_upload();
    SAFE_RELEASE(v); SAFE_RELEASE(t);
}

/* the minimap as 3.9.7 made it on the processor */
static void minimap_before(const DWORD *px, int S, DWORD *out)
{
    enum { D = 512 };
    const int K = D / S;
    static float src[128 * 128][4], tmp[128 * D][4];
    static DWORD dot[64 * 64];
    float w[8][4];
    memset(dot, 0, sizeof dot);
    for (int i = 0; i < S * S; i++) {
        DWORD c = px[i];
        if (S == 64) {
            int cr = (int)(c >> 16 & 255), cg = (int)(c >> 8 & 255), cb = (int)(c & 255), mx = max(cr, max(cg, cb)), mn = min(cr, min(cg, cb));
            dot[i] = c >> 24 >= 250 && (mx - mn >= 140 || mn >= 230) ? c | 0xff000000u : 0;
            if (dot[i]) c = 0;
        }
        float b = (float)(c & 255), g = (float)(c >> 8 & 255), r = (float)(c >> 16 & 255), l = 0.299f * r + 0.587f * g + 0.114f * b;
        src[i][0] = (l + (b - l) * 1.3f) * 1.06f; src[i][1] = (l + (g - l) * 1.3f) * 1.06f; src[i][2] = (l + (r - l) * 1.3f) * 1.06f; src[i][3] = (float)(c >> 24);
    }
    for (int p = 0; p < K; p++) {
        float t = (p + 0.5f) / K - 0.5f;
        if (t < 0) t += 1;
        float t2 = t * t, t3 = t2 * t;
        w[p][0] = -0.5f * t3 + t2 - 0.5f * t; w[p][1] = 1.5f * t3 - 2.5f * t2 + 1; w[p][2] = -1.5f * t3 + 2 * t2 + 0.5f * t; w[p][3] = 0.5f * t3 - 0.5f * t2;
    }
    for (int y = 0; y < S; y++)
        for (int x = 0; x < D; x++) {
            int p = x % K, x0 = x / K - ((p + 0.5f) / K < 0.5f);
            for (int c = 0; c < 4; c++) { float a = 0; for (int k = 0; k < 4; k++) a += w[p][k] * src[y * S + max(0, min(S - 1, x0 - 1 + k))][c]; tmp[y * D + x][c] = a; }
        }
    for (int y = 0; y < D; y++)
        for (int x = 0; x < D; x++) {
            int p = y % K, y0 = y / K - ((p + 0.5f) / K < 0.5f);
            DWORD v = 0;
            for (int c = 0; c < 4; c++) { float a = 0; for (int k = 0; k < 4; k++) a += w[p][k] * tmp[max(0, min(S - 1, y0 - 1 + k)) * D + x][c]; v |= (DWORD)(a < 0 ? 0 : a > 255 ? 255 : (int)(a + 0.5f)) << (8 * c); }
            out[y * D + x] = v;
        }
    for (int pass = 0; S == 64 && pass < 2; pass++)
        for (int i = 0; i < 64 * 64; i++) {
            if (!dot[i]) continue;
            int m = pass ? 1 : 3, x = i % 64 * K, y = i / 64 * K;
            for (int yy = max(0, y - m); yy < min(D, y + K + m); yy++)
                for (int xx = max(0, x - m); xx < min(D, x + K + m); xx++) out[yy * D + xx] = pass ? dot[i] : 0xe0000000u | (dot[i] >> 2 & 0x3f3f3f);
        }
}
static void minimap(void)
{
    static DWORD px[128 * 128], want[512 * 512];
    for (int S = 64; S <= 128; S *= 2) {
        unsigned r = 7;
        for (int i = 0; i < S * S; i++) {                 /* land, fog of all strengths, and dots (some side by side) */
            r = r * 1103515245u + 12345u;
            unsigned a = r >> 16 & 255;
            px[i] = (r >> 8 & 0x3f3f3f) | 0x202020 | (S == 64 ? a : 255) << 24;
            if (S == 64 && (r >> 24) < 24) px[i] = (r & 0x1000000) ? 0xffff2010u : 0xfff0f0ffu;
        }
        ID3D11Texture2D *t = NULL, *big = NULL;
        ID3D11ShaderResourceView *v = picture(S, S, px, &t), *bv = picture(512, 512, NULL, &big);
        ID3D11RenderTargetView *rtv = NULL;
        ID3D11Device_CreateRenderTargetView(G.dev, (ID3D11Resource *)big, NULL, &rtv);
        minimap_draw(rtv, v, S, S == 64);
        const DWORD *p = pixels(big);
        minimap_before(px, S, want);
        int worst = 0, wrong = 0;
        for (int i = 0; i < 512 * 512; i++)
            for (int c = 0; c < 32; c += 8) { int d = abs((int)(p[i] >> c & 255) - (int)(want[i] >> c & 255)); if (d > worst) worst = d; wrong += d > 2; }
        if (wrong) printf("(minimap %d: %d values differ, at most by %d)\n", S, wrong, worst);
        CHECK(S == 64 ? "the explored-area layer with its dots looks as before" : "the minimap looks as before", !wrong);
        SAFE_RELEASE(rtv); SAFE_RELEASE(bv); SAFE_RELEASE(big); SAFE_RELEASE(v); SAFE_RELEASE(t);
    }
}

static IDirectDrawSurface7 *surface(IDirectDraw7 *dd, DWORD caps, int size, DWORD colour)
{
    DDSURFACEDESC2 d;
    IDirectDrawSurface7 *s = NULL;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    d.dwFlags = DDSD_CAPS | (size ? DDSD_WIDTH | DDSD_HEIGHT : 0) | (caps & DDSCAPS_FLIP ? DDSD_BACKBUFFERCOUNT : 0);
    d.dwBackBufferCount = 1; d.dwWidth = d.dwHeight = (DWORD)size;
    d.ddsCaps.dwCaps = caps;
    IDirectDraw7_CreateSurface(dd, &d, &s, NULL);
    if (s && size) { RECT r = { 0, 0, size, size }; cpu_fill(surf_from(s), &r, colour); }
    return s;
}

typedef struct { float x, y, z; DWORD c; float u, v; } Vert;
static void rect(IDirect3DDevice7 *dev, float x0, float x1, float z, DWORD c)
{
    Vert v[6] = { { x0, -20, z, c, 0, 0 }, { x1, -20, z, c, 1, 0 }, { x0, 20, z, c, 0, 1 }, { x1, -20, z, c, 1, 0 }, { x1, 20, z, c, 1, 1 }, { x0, 20, z, c, 0, 1 } };
    IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLELIST, D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1, v, 6, 0);
}
/* the ground seen from above, with water over it: bright on the left, black on the right */
static void sea(IDirect3DDevice7 *dev, IDirectDrawSurface7 *ground, IDirectDrawSurface7 *water, int effects, DWORD out[2])
{
    cfg.water_amount = cfg.water_reflect = cfg.water_foam = effects ? 1.0f : 0.0f;
    IDirect3DDevice7_Clear(dev, 0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0, 1, 0);
    IDirect3DDevice7_BeginScene(dev);
    IDirect3DDevice7_SetTexture(dev, 0, ground);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_ZWRITEENABLE, TRUE);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_ALPHABLENDENABLE, FALSE);
    rect(dev, -20, 20, 0, 0xffffffff);
    struct { float p[3], n[3]; } unit[3] = { { { 9.4f, 9.4f, 1 }, { 0, 0, 1 } }, { { 9.6f, 9.4f, 1 }, { 0, 0, 1 } }, { { 9.4f, 9.6f, 1 }, { 0, 0, 1 } } };
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_LIGHTING, TRUE);              /* a unit in the corner: the renderer takes the camera from lit things */
    IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLELIST, D3DFVF_XYZ | D3DFVF_NORMAL, unit, 3, 0);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_LIGHTING, FALSE);
    IDirect3DDevice7_SetTexture(dev, 0, water);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_ZWRITEENABLE, FALSE);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_ALPHABLENDENABLE, TRUE);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_SRCBLEND, D3DBLEND_SRCALPHA);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_DESTBLEND, D3DBLEND_INVSRCALPHA);
    rect(dev, -20, 0, 0.3f, 0xffffffff);
    rect(dev, 0, 20, 0.3f, 0xff000000);
    IDirect3DDevice7_EndScene(dev);
    const DWORD *p = pixels(G.rt);
    for (int side = 0; side < 2; side++) {                /* the brightest colour of each half, and how much it varies */
        int hi = 0, lo = 255;
        for (int y = 40; y < 216; y++)
            for (int x = side ? 140 : 20; x < (side ? 236 : 116); x++)
                for (int c = 0; c < 24; c += 8) { int v = (int)(p[y * 256 + x] >> c & 255); if (c == 8) { if (v > hi) hi = v; if (v < lo) lo = v; } else if (side && v > hi) hi = v; }
        out[side] = (DWORD)hi << 8 | (DWORD)(hi - lo);
    }
    shadow_frame_end();
}
static void water(IDirectDraw7 *dd, IDirectDrawSurface7 *prim)
{
    IDirectDrawSurface7 *z = surface(dd, DDSCAPS_ZBUFFER, 0, 0), *ground = surface(dd, DDSCAPS_TEXTURE, 64, 0xff808080u), *blue = surface(dd, DDSCAPS_TEXTURE, 64, 0xff305890u);
    IDirectDrawSurface7_AddAttachedSurface(prim, z);
    IDirect3D7 *d3 = NULL;
    IDirect3DDevice7 *dev = NULL;
    IDirectDraw7_QueryInterface(dd, &IID_IDirect3D7, (void **)&d3);
    IDirect3D7_CreateDevice(d3, &IID_IDirect3DHALDevice, prim, &dev);
    D3DMATRIX view, proj;
    memset(&view, 0, sizeof view); memset(&proj, 0, sizeof proj);
    view._11 = view._22 = view._44 = 1; view._33 = -1; view._43 = 10;
    proj._11 = proj._22 = 1; proj._33 = 100 / 99.0f; proj._34 = 1; proj._43 = -100 / 99.0f;
    D3DVIEWPORT7 vp = { 0, 0, 256, 256, 0, 1 };
    IDirect3DDevice7_SetViewport(dev, &vp);
    IDirect3DDevice7_SetTransform(dev, D3DTRANSFORMSTATE_VIEW, &view);
    IDirect3DDevice7_SetTransform(dev, D3DTRANSFORMSTATE_PROJECTION, &proj);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_LIGHTING, FALSE);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_CULLMODE, D3DCULL_NONE);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_ZENABLE, TRUE);
    for (int n = 0; n <= 4; n += 4) {
        DWORD with[2], without[2];
        cfg.msaa = n;
        msaa_set_mode(256, 256);
        shadow_set_mode(256, 256);
        sea(dev, ground, blue, 0, without);
        sea(dev, ground, blue, 1, with);
        printf("(anti-aliasing %d: bright water %lu varies by %lu, without effects %lu; black water %lu, without %lu)\n", g_msaa, with[0] >> 8, with[0] & 255, without[0] & 255,
               with[1] >> 8, without[1] >> 8);
        CHECK(n ? "bright water has waves (anti-aliased)" : "bright water has waves", (with[0] & 255) > (without[0] & 255) + 8);
        CHECK(n ? "black water stays black (anti-aliased)" : "black water stays black", with[1] >> 8 <= (without[1] >> 8) + 3);
    }
}

static int calls_a, calls_b;
static LRESULT CALLBACK proc_a(HWND w, UINT m, WPARAM a, LPARAM b) { if (m == WM_APP) calls_a++; return DefWindowProcA(w, m, a, b); }
static LRESULT CALLBACK proc_b(HWND w, UINT m, WPARAM a, LPARAM b) { if (m == WM_APP) calls_b++; return DefWindowProcA(w, m, a, b); }
static HWND window(const char *name, WNDPROC p)
{
    WNDCLASSA c = { .lpfnWndProc = p, .hInstance = GetModuleHandleA(NULL), .lpszClassName = name };
    RegisterClassA(&c);
    return CreateWindowA(name, name, WS_POPUP, 0, 0, 256, 256, NULL, NULL, c.hInstance, NULL);
}
static void windows(IDirectDraw7 *dd, HWND a)
{
    HWND b = window("second", proc_b);
    IDirectDraw7_SetCooperativeLevel(dd, b, DDSCL_FULLSCREEN | DDSCL_EXCLUSIVE);
    IDirectDraw7_SetCooperativeLevel(dd, a, DDSCL_FULLSCREEN | DDSCL_EXCLUSIVE);
    SendMessageA(a, WM_APP, 0, 0);
    SendMessageA(b, WM_APP, 0, 0);
    CHECK("window A, then B, then A: each keeps its own window procedure", calls_a == 1 && calls_b == 1);
    DestroyWindow(b);
    CHECK("a closed window is forgotten", !IsWindow(b) && G.sub_hwnd == a);
}

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    cfg.shadows = cfg.ao = cfg.msaa = 0;
    cfg.epoch_look = cfg.bloom = cfg.haze = cfg.mist = cfg.cloud_shadows = cfg.wind = cfg.terrain_detail = 0;
    cfg.weather = 0; cfg.ground_weather = 0; cfg.sun_fixed = 1; cfg.sun_el = 45;
    HWND a = window("first", proc_a);
    IDirectDraw7 *dd = NULL;
    HRESULT hr = my_DirectDrawCreateEx(NULL, (void **)&dd, &IID_IDirectDraw7, NULL);
    CHECK("a Direct3D 11 device", hr == DD_OK && a);
    if (hr != DD_OK) return g_failed;
    printf("(drawn with: %s, feature level %x)\n", G.adapter, G.fl);
    IDirectDraw7_SetCooperativeLevel(dd, a, DDSCL_FULLSCREEN | DDSCL_EXCLUSIVE);
    IDirectDraw7_SetDisplayMode(dd, 256, 256, 32, 0, 0);
    IDirectDrawSurface7 *prim = surface(dd, DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_3DDEVICE, 0, 0);
    shaders();
    quads();
    minimap();
    water(dd, prim);
    windows(dd, a);
    IDirectDrawSurface7_Flip(prim, NULL, 0);
    CHECK("a picture is shown in the window", G.frames == 1 && G.sc);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), (UINT)g_failed);
    return g_failed;
}
