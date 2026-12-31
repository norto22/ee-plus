/* EE+ Renderer - the minimap, larger and sharper than the game makes it. */
#include "d3d11_backend.h"
#include "build.h"

/* 3.9: the minimap. The game draws its map into a 128 x 128 texture and shows it about 410 pixels wide at
   2560 x 1440 (more at 4K): blurry. Its texture here is 4x as large, made with a Catmull-Rom filter (sharp
   edges, no blocks), with the colours a little stronger so the players' dots stand out from the land.
   Made again at most 8 times a second (the minimap changes slowly), on the graphics card (ps_minimap in
   shaders/ffp.hlsl) and only when its pixels are other ones. */
static int mm_dots(void)                                  /* [Renderer] MinimapDots=0: the dots smoothed like the rest */
{
    static int v = -1;
    if (v < 0) {
        char ini[MAX_PATH];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        v = GetPrivateProfileIntA("Renderer", "MinimapDots", 1, ini) != 0;
    }
    return v;
}
static ID3D11Texture2D *s_mm_tex[2];                      /* the game's own texels, 64 and 128 */
static ID3D11ShaderResourceView *s_mm_srv[2];
void minimap_release(void)
{
    for (int i = 0; i < 2; i++) { SAFE_RELEASE(s_mm_srv[i]); SAFE_RELEASE(s_mm_tex[i]); }
}
int minimap_upload(Surf *r)
{
    enum { D = 512 };
    const int S = r->w, k = S == 128;                     /* the map 128, the explored-area mask 64 */
    if (r->w != r->h || (S != 128 && S != 64) || !G.ps_minimap) return 0;
    double now = ee_now();
    if (r->tex && r->tex_w == D && now - r->mm_t < 125.0) return 1;   /* still dirty: made next time */
    if (!r->mem) return 0;
    static DWORD px[128 * 128];
    unsigned hash = 2166136261u;
    for (int y = 0; y < S; y++) convert_row_to_bgra(r->fmt, r->mem + (size_t)y * r->pitch, px + (size_t)y * S, S, r);
    for (int i = 0; i < S * S; i++) hash = (hash ^ px[i]) * 16777619u;
    {   /* [Debug] MinimapDump=1: the game's own picture, every 10 s, to eeplus_minimap_<size>.raw (BGRA) */
        static int dump = -1; static double last;
        if (dump < 0) { char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir); dump = GetPrivateProfileIntA("Debug", "MinimapDump", 0, ini); }
        if (dump && now - last > 10000.0) {
            char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\" EEP_FILE_PREFIX "minimap_%d.raw", g_dir, S);
            FILE *f = fopen(p, "wb");
            if (f) { fwrite(px, 4, (size_t)S * S, f); fclose(f); }
            last = now;
        }
    }
    r->mm_t = now;
    r->dirty = 0;
    if (r->tex && r->tex_w == D && r->mm_hash == hash) return 1;
    HRESULT hr = S_OK;
    if (!s_mm_srv[k]) {
        D3D11_TEXTURE2D_DESC td = { (UINT)S, (UINT)S, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0 };
        hr = ID3D11Device_CreateTexture2D(G.dev, &td, NULL, &s_mm_tex[k]);
        if (SUCCEEDED(hr)) hr = ID3D11Device_CreateShaderResourceView(G.dev, (ID3D11Resource *)s_mm_tex[k], NULL, &s_mm_srv[k]);
        if (FAILED(hr)) SAFE_RELEASE(s_mm_tex[k]);
    }
    if (SUCCEEDED(hr) && (!r->tex || r->tex_w != D)) {
        SAFE_RELEASE(r->srv);
        SAFE_RELEASE(r->tex);
        D3D11_TEXTURE2D_DESC td = { D, D, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT,
                                    D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0, 0 };
        hr = ID3D11Device_CreateTexture2D(G.dev, &td, NULL, &r->tex);
        if (SUCCEEDED(hr)) hr = ID3D11Device_CreateShaderResourceView(G.dev, (ID3D11Resource *)r->tex, NULL, &r->srv);
        r->tex_w = D; r->tex_h = D; r->tex_levels = 1;
    }
    ID3D11RenderTargetView *rtv = NULL;
    if (SUCCEEDED(hr)) hr = ID3D11Device_CreateRenderTargetView(G.dev, (ID3D11Resource *)r->tex, NULL, &rtv);
    if (FAILED(hr)) {                                      /* no room: as the game made it */
        ee_log("minimap %dx%d: no larger picture (%08lx)", S, S, hr);
        SAFE_RELEASE(r->srv); SAFE_RELEASE(r->tex);
        r->minimap = 0; r->dirty = 1;
        return 0;
    }
    ID3D11DeviceContext_UpdateSubresource(G.ctx, (ID3D11Resource *)s_mm_tex[k], 0, NULL, px, (UINT)S * 4, 0);
    minimap_draw(rtv, s_mm_srv[k], S, S == 64 && mm_dots());
    ID3D11RenderTargetView_Release(rtv);
    r->mm_hash = hash;
    return 1;
}

/* the game's code that makes its minimap (RTSMiniMap); AT() gives the running program's */
#define EE_MINIMAP     AT(0x5197dd)
#define EE_MINIMAP_END AT(0x519b42)
/* The Art of Conquest: is that function where it was found? (its start, and the start of the one after it) */
static int minimap_code_ok(void)
{
    return !ON_AOC || (*(const DWORD *)EE_MINIMAP == 0x83ec8b55 && *(const DWORD *)EE_MINIMAP_END == 0xe8f18b56);
}

/* is a function with this stack frame called from there? */
int minimap_is_games(void *frame)
{
    const DWORD *sp = frame;
    const BYTE *from, *to;
    if (!minimap_code_ok() || !ee_memory(sp, 4, &from, &to)) return 0;
    for (int i = 0; i < 1024 && (const BYTE *)(sp + i + 1) <= to; i++) if (sp[i] >= EE_MINIMAP && sp[i] < EE_MINIMAP_END) return 1;
    return 0;
}
