/*
 * EE+ Renderer stage 2 - Direct3D 7 on Direct3D 11: IDirect3D7, IDirect3DDevice7, vertex buffers
 * and the fixed-function pipeline as shaders.
 */
#include "device.h"
#include <stddef.h>
#include "shaders.h"                     /* made by the build: every shader, for every anti-aliasing level */

/* ================================================================== shaders */
/* the sources are in shaders/; they are compiled by the build, never on the player's PC */
const void *shader_bytes(const char *name, int samples, SIZE_T *size)
{
    if (samples < 1) samples = 1;
    for (size_t i = 0; i < sizeof shader_code / sizeof shader_code[0]; i++)
        if (!strcmp(shader_code[i].name, name) && (!shader_code[i].samples || shader_code[i].samples == samples)) {
            *size = shader_code[i].size;
            return shader_code[i].code;
        }
    ee_log("shader %s is not in this build (%d samples)", name, samples);
    return NULL;
}
ID3D11VertexShader *shader_vs(const char *name)
{
    SIZE_T n;
    const void *code = shader_bytes(name, 1, &n);
    ID3D11VertexShader *s = NULL;
    HRESULT hr = code ? ID3D11Device_CreateVertexShader(G.dev, code, n, NULL, &s) : E_FAIL;
    if (SUCCEEDED(hr)) return s;
    ee_log("shader %s refused by the graphics card (%08lx)", name, hr);
    return NULL;
}
ID3D11PixelShader *shader_ps(const char *name, int samples)
{
    SIZE_T n;
    const void *code = shader_bytes(name, samples, &n);
    ID3D11PixelShader *s = NULL;
    HRESULT hr = code ? ID3D11Device_CreatePixelShader(G.dev, code, n, NULL, &s) : E_FAIL;
    if (SUCCEEDED(hr)) return s;
    ee_log("shader %s refused by the graphics card (%d samples, %08lx)", name, samples, hr);
    return NULL;
}
static ID3D11InputLayout *layout_for(const char *vs, const D3D11_INPUT_ELEMENT_DESC *el, UINT count)
{
    SIZE_T n;
    const void *code = shader_bytes(vs, 1, &n);
    ID3D11InputLayout *l = NULL;
    if (code) ID3D11Device_CreateInputLayout(G.dev, el, count, code, n, &l);
    return l;
}

static ID3D11VertexShader *g_vs_text;
static ID3D11PixelShader *g_ps_text, *g_ps_text_ct, *g_ps_text_ac, *g_ps_text_ct_ac;
static ID3D11Texture2D *g_text_bg;
static ID3D11ShaderResourceView *g_text_bg_srv;
static int g_text_bg_w, g_text_bg_h;
static ID3D11InputLayout *g_il_text;
static ID3D11BlendState *g_bs_text_ct;

typedef struct { float dif[4], spc[4], amb[4], pos[4], dir[4], att[4], spot[4]; } CLight;
typedef struct {
    float wvp[16], wv[16], nm[16], tm0[16], tm1[16];
    float vp[4], hp[4], mdif[4], mamb[4], mspc[4], memi[4], gamb[4], fogp[4], misc[4];
    int f0[4], f1[4], f2[4], tc0[4], tc1[4];
    CLight L[8];
} VSC;
typedef struct { int c0[4], a0[4], c1[4], a1[4]; float tf[4], fogc[4], fogt[4], at[4]; int pf[4]; float xm[4]; float pl[4]; float pu[4]; float wn[4], sv[4], sf[4]; } PSC;

#define RING_VB_BYTES (32u << 20)
#define RING_IB_BYTES (8u << 20)

static ID3D11Buffer *make_cb(UINT size)
{
    D3D11_BUFFER_DESC bd = { size, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
    ID3D11Buffer *b = NULL;
    ID3D11Device_CreateBuffer(G.dev, &bd, NULL, &b);
    return b;
}

static int g_vsc_ok, g_psc_ok;          /* the constant buffers hold g_vsc / g_psc */
static ID3D11PixelShader *g_ps_soft;    /* 3.3: soft smoke and fire, for the sample count of now */

int device_shaders_init(void)
{
    g_vsc_ok = g_psc_ok = 0;
    G.vs = shader_vs("vs_main"); G.ps = shader_ps("ps_main", 1);
    G.vs_quad = shader_vs("vs_quad"); G.ps_quad = shader_ps("ps_quad", 1);
    G.ps_minimap = shader_ps("ps_minimap", 1);                  /* (without it the minimap is shown as the game made it) */
    const D3D11_INPUT_ELEMENT_DESC el[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(CVert, pos), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(CVert, nrm), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(CVert, diff), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 1, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(CVert, spec), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(CVert, tex[0]), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(CVert, tex[1]), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 2, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(CVert, tex[2]), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 3, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(CVert, tex[3]), D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    G.il = layout_for("vs_main", el, 8);
    if (!G.vs || !G.ps || !G.vs_quad || !G.ps_quad || !G.il) return 0;
    /* stage 4: text shaders (optional - text falls back to the GDI pixel path without them) */
    const D3D11_INPUT_ELEMENT_DESC te[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    g_vs_text = shader_vs("vs_text"); g_ps_text = shader_ps("ps_text", 1);
    g_il_text = layout_for("vs_text", te, 3);
    g_ps_text_ct = shader_ps("ps_text_ct", 1);
    g_ps_text_ac = shader_ps("ps_text_ac", 1); g_ps_text_ct_ac = shader_ps("ps_text_ct_ac", 1);
    if (!g_vs_text || !g_ps_text || !g_il_text) {
        ee_log("text shaders unavailable: original text path");
        SAFE_RELEASE(g_vs_text);
        cfg.text_mode = 0;
    } else {
        D3D11_BLEND_DESC tb;
        memset(&tb, 0, sizeof tb);
        tb.RenderTarget[0].BlendEnable = TRUE;
        tb.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC1_COLOR;
        tb.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC1_COLOR;
        tb.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        tb.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        tb.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
        tb.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        tb.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
        if (!g_ps_text_ct || FAILED(ID3D11Device_CreateBlendState(G.dev, &tb, &g_bs_text_ct))) {
            if (cfg.text_mode == 2) { ee_log("ClearType text needs dual-source blending: using smooth text"); cfg.text_mode = 1; }
        }
    }
    G.vcb = make_cb(sizeof(VSC));
    G.pcb = make_cb(sizeof(PSC));
    G.qcb = make_cb(sizeof(QC));
    D3D11_BUFFER_DESC vb = { RING_VB_BYTES, D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 };
    D3D11_BUFFER_DESC ib = { RING_IB_BYTES, D3D11_USAGE_DYNAMIC, D3D11_BIND_INDEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 };
    ID3D11Device_CreateBuffer(G.dev, &vb, NULL, &G.ring_vb);
    ID3D11Device_CreateBuffer(G.dev, &ib, NULL, &G.ring_ib);
    D3D11_SAMPLER_DESC sd;
    memset(&sd, 0, sizeof sd);
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    ID3D11Device_CreateSamplerState(G.dev, &sd, &G.smp_linear);
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    ID3D11Device_CreateSamplerState(G.dev, &sd, &G.smp_point);
    D3D11_BLEND_DESC bd;
    memset(&bd, 0, sizeof bd);
    bd.RenderTarget[0].SrcBlend = bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlend = bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    bd.RenderTarget[0].BlendOp = bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ID3D11Device_CreateBlendState(G.dev, &bd, &G.bs_opaque);
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    ID3D11Device_CreateBlendState(G.dev, &bd, &G.bs_alpha);
    D3D11_DEPTH_STENCIL_DESC dsd;
    memset(&dsd, 0, sizeof dsd);
    dsd.DepthFunc = D3D11_COMPARISON_ALWAYS;
    ID3D11Device_CreateDepthStencilState(G.dev, &dsd, &G.dss_off);
    D3D11_RASTERIZER_DESC rd;
    memset(&rd, 0, sizeof rd);
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    ID3D11Device_CreateRasterizerState(G.dev, &rd, &G.rs_plain);
    return G.vcb && G.pcb && G.qcb && G.ring_vb && G.ring_ib && G.smp_linear && G.bs_opaque && G.dss_off && G.rs_plain;
}

/* ================================================================== state object caches */
typedef struct { DWORD key[4]; void *obj; } CacheEnt;
typedef struct { CacheEnt e[256]; int n; } Cache;
static Cache c_blend, c_depth, c_rast, c_samp;

static void *cache_find(Cache *c, const DWORD *k)
{
    for (int i = 0; i < c->n; i++)
        if (!memcmp(c->e[i].key, k, sizeof c->e[i].key)) return c->e[i].obj;
    return NULL;
}
static void cache_put(Cache *c, const DWORD *k, void *o)
{
    if (c->n == 256) {                        /* full: drop everything, objects stay alive until replaced */
        for (int i = 0; i < c->n; i++) IUnknown_Release((IUnknown *)c->e[i].obj);
        c->n = 0;
    }
    memcpy(c->e[c->n].key, k, sizeof c->e[c->n].key);
    c->e[c->n].obj = o;
    c->n++;
}

static void cache_drop(Cache *c)
{
    for (int i = 0; i < c->n; i++) IUnknown_Release((IUnknown *)c->e[i].obj);
    c->n = 0;
}

static ID3D11DepthStencilState *dss_zclear[2];
static ID3D11BlendState *bs_nocolor;
void device_release(void)
{
    SAFE_RELEASE(G.vs); SAFE_RELEASE(G.ps); SAFE_RELEASE(G.vs_quad); SAFE_RELEASE(G.ps_quad); SAFE_RELEASE(G.ps_minimap); SAFE_RELEASE(G.il);
    SAFE_RELEASE(g_ps_soft);
    SAFE_RELEASE(g_vs_text); SAFE_RELEASE(g_ps_text); SAFE_RELEASE(g_ps_text_ct); SAFE_RELEASE(g_ps_text_ac); SAFE_RELEASE(g_ps_text_ct_ac);
    SAFE_RELEASE(g_il_text); SAFE_RELEASE(g_bs_text_ct); SAFE_RELEASE(g_text_bg_srv); SAFE_RELEASE(g_text_bg);
    SAFE_RELEASE(G.vcb); SAFE_RELEASE(G.pcb); SAFE_RELEASE(G.qcb); SAFE_RELEASE(G.ring_vb); SAFE_RELEASE(G.ring_ib);
    SAFE_RELEASE(G.smp_linear); SAFE_RELEASE(G.smp_point); SAFE_RELEASE(G.bs_opaque); SAFE_RELEASE(G.bs_alpha);
    SAFE_RELEASE(G.dss_off); SAFE_RELEASE(G.rs_plain);
    SAFE_RELEASE(dss_zclear[0]); SAFE_RELEASE(dss_zclear[1]); SAFE_RELEASE(bs_nocolor);
    cache_drop(&c_blend); cache_drop(&c_depth); cache_drop(&c_rast); cache_drop(&c_samp);
    g_vsc_ok = g_psc_ok = 0;
    G.ring_vb_pos = RING_VB_BYTES; G.ring_ib_pos = RING_IB_BYTES;       /* the new rings start with a fresh map */
    device_invalidate_rt();
}

/* ================================================================== device */

static Dev *g_dev;           /* the live device (for invalidation after present / blits) */
int g_nodepth;
static int g_rebind = 1;

void device_invalidate_rt(void)
{
    g_rebind = 1;
}

static Dev *dev_from(IDirect3DDevice7 *p) { return (Dev *)p; }


static inline float fbits(DWORD v) { float f; memcpy(&f, &v, 4); return f; }

static void normal_matrix(const D3DMATRIX *wv, float *out16)
{
    /* inverse transpose of the upper 3x3 */
    float a = wv->_11, b = wv->_12, c = wv->_13, d = wv->_21, e = wv->_22, f = wv->_23, g = wv->_31, h = wv->_32, i = wv->_33;
    float A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
    float D = -(b * i - c * h), E = a * i - c * g, F = -(a * h - b * g);
    float Gx = b * f - c * e, H = -(a * f - c * d), I = a * e - b * d;
    float det = a * A + b * B + c * C;
    float s = fabsf(det) > 1e-20f ? 1.0f / det : 1.0f;
    float m[16] = { A * s, B * s, C * s, 0, D * s, E * s, F * s, 0, Gx * s, H * s, I * s, 0, 0, 0, 0, 1 };
    memcpy(out16, m, sizeof m);
}

static void color4(DWORD c, float *o)
{
    o[0] = ((c >> 16) & 255) / 255.f; o[1] = ((c >> 8) & 255) / 255.f; o[2] = (c & 255) / 255.f; o[3] = (c >> 24) / 255.f;
}

static void set_defaults(Dev *d)
{
    memset(d->rs, 0, sizeof d->rs);
    d->rs[D3DRENDERSTATE_ZENABLE] = d->rt && d->rt->zbuf ? D3DZB_TRUE : D3DZB_FALSE;
    d->rs[D3DRENDERSTATE_FILLMODE] = D3DFILL_SOLID;
    d->rs[D3DRENDERSTATE_SHADEMODE] = D3DSHADE_GOURAUD;
    d->rs[D3DRENDERSTATE_ZWRITEENABLE] = TRUE;
    d->rs[D3DRENDERSTATE_SRCBLEND] = D3DBLEND_ONE;
    d->rs[D3DRENDERSTATE_DESTBLEND] = D3DBLEND_ZERO;
    d->rs[D3DRENDERSTATE_CULLMODE] = D3DCULL_CCW;
    d->rs[D3DRENDERSTATE_ZFUNC] = D3DCMP_LESSEQUAL;
    d->rs[D3DRENDERSTATE_ALPHAFUNC] = D3DCMP_ALWAYS;
    d->rs[D3DRENDERSTATE_FOGEND] = 0x3f800000;
    d->rs[D3DRENDERSTATE_FOGDENSITY] = 0x3f800000;
    d->rs[D3DRENDERSTATE_STENCILFAIL] = d->rs[D3DRENDERSTATE_STENCILZFAIL] = d->rs[D3DRENDERSTATE_STENCILPASS] = D3DSTENCILOP_KEEP;
    d->rs[D3DRENDERSTATE_STENCILFUNC] = D3DCMP_ALWAYS;
    d->rs[D3DRENDERSTATE_STENCILMASK] = d->rs[D3DRENDERSTATE_STENCILWRITEMASK] = 0xffffffffu;
    d->rs[D3DRENDERSTATE_TEXTUREFACTOR] = 0xffffffffu;
    d->rs[D3DRENDERSTATE_CLIPPING] = TRUE;
    d->rs[D3DRENDERSTATE_LIGHTING] = TRUE;
    d->rs[D3DRENDERSTATE_COLORVERTEX] = TRUE;
    d->rs[D3DRENDERSTATE_LOCALVIEWER] = TRUE;
    d->rs[D3DRENDERSTATE_DIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1;
    d->rs[D3DRENDERSTATE_SPECULARMATERIALSOURCE] = D3DMCS_COLOR2;
    d->rs[D3DRENDERSTATE_DITHERENABLE] = TRUE;
    d->rs[D3DRENDERSTATE_TEXTUREPERSPECTIVE] = TRUE;
    for (int s = 0; s < 8; s++) {
        DWORD *t = d->tss[s];
        memset(t, 0, sizeof d->tss[s]);
        t[D3DTSS_COLOROP] = s ? D3DTOP_DISABLE : D3DTOP_MODULATE;
        t[D3DTSS_COLORARG1] = D3DTA_TEXTURE;
        t[D3DTSS_COLORARG2] = D3DTA_CURRENT;
        t[D3DTSS_ALPHAOP] = s ? D3DTOP_DISABLE : D3DTOP_SELECTARG1;
        t[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
        t[D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
        t[D3DTSS_TEXCOORDINDEX] = (DWORD)s;
        t[D3DTSS_ADDRESS] = t[D3DTSS_ADDRESSU] = t[D3DTSS_ADDRESSV] = D3DTADDRESS_WRAP;
        t[D3DTSS_MAGFILTER] = D3DTFG_POINT;
        t[D3DTSS_MINFILTER] = D3DTFN_POINT;
        t[D3DTSS_MIPFILTER] = D3DTFP_NONE;
        t[D3DTSS_MAXANISOTROPY] = 1;
    }
    for (int i = 0; i < 24; i++) identity(&d->tr[i]);
    memset(&d->mat, 0, sizeof d->mat);
    d->vp.dwX = d->vp.dwY = 0;
    d->vp.dwWidth = (DWORD)G.rt_w; d->vp.dwHeight = (DWORD)G.rt_h;
    d->vp.dvMinZ = 0; d->vp.dvMaxZ = 1;
    d->vs_dirty = 1;
}

/* ---- D3D11 state from the D3D7 render states */
static D3D11_BLEND blend_of(DWORD b, int alpha)
{
    switch (b) {
    case D3DBLEND_ZERO: return D3D11_BLEND_ZERO;
    case D3DBLEND_ONE: return D3D11_BLEND_ONE;
    case D3DBLEND_SRCCOLOR: return alpha ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_SRC_COLOR;
    case D3DBLEND_INVSRCCOLOR: return alpha ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_INV_SRC_COLOR;
    case D3DBLEND_SRCALPHA: return D3D11_BLEND_SRC_ALPHA;
    case D3DBLEND_INVSRCALPHA: return D3D11_BLEND_INV_SRC_ALPHA;
    case D3DBLEND_DESTALPHA: return D3D11_BLEND_DEST_ALPHA;
    case D3DBLEND_INVDESTALPHA: return D3D11_BLEND_INV_DEST_ALPHA;
    case D3DBLEND_DESTCOLOR: return alpha ? D3D11_BLEND_DEST_ALPHA : D3D11_BLEND_DEST_COLOR;
    case D3DBLEND_INVDESTCOLOR: return alpha ? D3D11_BLEND_INV_DEST_ALPHA : D3D11_BLEND_INV_DEST_COLOR;
    case D3DBLEND_SRCALPHASAT: return alpha ? D3D11_BLEND_ONE : D3D11_BLEND_SRC_ALPHA_SAT;
    default: return D3D11_BLEND_ONE;
    }
}

/* lz: a depth-writing 3D draw (writes depth + normal targets); cov: a 3D overlay drawn without
   depth (icons, effects, selection marks) - it only raises the coverage in the normal target's alpha */
static void *get_blend(Dev *d, int lz, int cov, int a2c, int water)
{
    DWORD en = d->rs[D3DRENDERSTATE_ALPHABLENDENABLE] ? 1 : 0;
    DWORD src = d->rs[D3DRENDERSTATE_SRCBLEND], dst = d->rs[D3DRENDERSTATE_DESTBLEND];
    if (src == D3DBLEND_BOTHSRCALPHA) { src = D3DBLEND_SRCALPHA; dst = D3DBLEND_INVSRCALPHA; }
    else if (src == D3DBLEND_BOTHINVSRCALPHA) { src = D3DBLEND_INVSRCALPHA; dst = D3DBLEND_SRCALPHA; }
    DWORD key[4] = { en, en ? src : 0, en ? dst : 0, (DWORD)lz | (G.lz_rtv ? 2u : 0u) | (cov ? 4u : 0u) | (a2c ? 8u : 0u) |
                     (water ? 16u : 0u) | (G.lw_rtv ? 32u : 0u) };
    void *o = cache_find(&c_blend, key);
    if (o) return o;
    D3D11_BLEND_DESC bd;
    memset(&bd, 0, sizeof bd);
    D3D11_RENDER_TARGET_BLEND_DESC *t = &bd.RenderTarget[0];
    bd.AlphaToCoverageEnable = a2c ? TRUE : FALSE;
    t->BlendEnable = en;
    t->SrcBlend = blend_of(src, 0); t->DestBlend = blend_of(dst, 0);
    t->SrcBlendAlpha = blend_of(src, 1); t->DestBlendAlpha = blend_of(dst, 1);
    t->BlendOp = t->BlendOpAlpha = D3D11_BLEND_OP_ADD;
    t->RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    if (G.lz_rtv) {                           /* stage 3: target 1 takes the linear depth of depth-writing 3D draws */
        D3D11_RENDER_TARGET_BLEND_DESC *z = &bd.RenderTarget[1];
        bd.IndependentBlendEnable = TRUE;
        z->BlendEnable = FALSE;
        z->SrcBlend = z->SrcBlendAlpha = D3D11_BLEND_ONE;
        z->DestBlend = z->DestBlendAlpha = D3D11_BLEND_ZERO;
        z->BlendOp = z->BlendOpAlpha = D3D11_BLEND_OP_ADD;
        z->RenderTargetWriteMask = lz ? D3D11_COLOR_WRITE_ENABLE_RED : 0;
        D3D11_RENDER_TARGET_BLEND_DESC *n = &bd.RenderTarget[2];   /* target 2: surface normal + overlay coverage */
        *n = *z;
        n->RenderTargetWriteMask = lz ? D3D11_COLOR_WRITE_ENABLE_ALL : 0;
        if (cov && !lz) {
            n->BlendEnable = TRUE;
            n->SrcBlendAlpha = n->DestBlendAlpha = D3D11_BLEND_ONE;
            n->BlendOpAlpha = D3D11_BLEND_OP_MAX;
            n->RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALPHA;
        }
        D3D11_RENDER_TARGET_BLEND_DESC *w = &bd.RenderTarget[3];  /* stage 6: target 3, the water surface's depth */
        *w = *z;
        w->RenderTargetWriteMask = water ? D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN : 0;
    }
    ID3D11BlendState *s = NULL;
    if (FAILED(ID3D11Device_CreateBlendState(G.dev, &bd, &s))) return G.bs_opaque;
    cache_put(&c_blend, key, s);
    return s;
}

static void *get_depth(Dev *d)
{
    int has_z = d->rt && d->rt->zbuf;
    DWORD ze = has_z && d->rs[D3DRENDERSTATE_ZENABLE] ? 1 : 0;
    if (g_nodepth) ze = 0;
    DWORD se = has_z && d->rs[D3DRENDERSTATE_STENCILENABLE] ? 1 : 0;
    DWORD key[4] = { ze | (d->rs[D3DRENDERSTATE_ZWRITEENABLE] ? 2 : 0) | (d->rs[D3DRENDERSTATE_ZFUNC] << 2) | (se << 8),
                     se ? (d->rs[D3DRENDERSTATE_STENCILFAIL] | d->rs[D3DRENDERSTATE_STENCILZFAIL] << 4 |
                           d->rs[D3DRENDERSTATE_STENCILPASS] << 8 | d->rs[D3DRENDERSTATE_STENCILFUNC] << 12) : 0,
                     se ? d->rs[D3DRENDERSTATE_STENCILMASK] & 0xff : 0, se ? d->rs[D3DRENDERSTATE_STENCILWRITEMASK] & 0xff : 0 };
    void *o = cache_find(&c_depth, key);
    if (o) return o;
    D3D11_DEPTH_STENCIL_DESC ds;
    memset(&ds, 0, sizeof ds);
    ds.DepthEnable = ze;
    ds.DepthWriteMask = ze && d->rs[D3DRENDERSTATE_ZWRITEENABLE] ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    DWORD zf = d->rs[D3DRENDERSTATE_ZFUNC];
    ds.DepthFunc = zf >= 1 && zf <= 8 ? (D3D11_COMPARISON_FUNC)zf : D3D11_COMPARISON_LESS_EQUAL;
    ds.StencilEnable = se;
    ds.StencilReadMask = (UINT8)(d->rs[D3DRENDERSTATE_STENCILMASK] & 0xff);
    ds.StencilWriteMask = (UINT8)(d->rs[D3DRENDERSTATE_STENCILWRITEMASK] & 0xff);
    D3D11_DEPTH_STENCILOP_DESC op;
    #define SOP(v) ((v) >= 1 && (v) <= 8 ? (D3D11_STENCIL_OP)(v) : D3D11_STENCIL_OP_KEEP)
    op.StencilFailOp = SOP(d->rs[D3DRENDERSTATE_STENCILFAIL]);
    op.StencilDepthFailOp = SOP(d->rs[D3DRENDERSTATE_STENCILZFAIL]);
    op.StencilPassOp = SOP(d->rs[D3DRENDERSTATE_STENCILPASS]);
    DWORD sf = d->rs[D3DRENDERSTATE_STENCILFUNC];
    op.StencilFunc = sf >= 1 && sf <= 8 ? (D3D11_COMPARISON_FUNC)sf : D3D11_COMPARISON_ALWAYS;
    ds.FrontFace = ds.BackFace = op;
    ID3D11DepthStencilState *s = NULL;
    if (FAILED(ID3D11Device_CreateDepthStencilState(G.dev, &ds, &s))) return G.dss_off;
    cache_put(&c_depth, key, s);
    return s;
}

static void *get_rast(Dev *d)
{
    DWORD cull = d->rs[D3DRENDERSTATE_CULLMODE], fill = d->rs[D3DRENDERSTATE_FILLMODE], zb = d->rs[D3DRENDERSTATE_ZBIAS];
    DWORD key[4] = { cull, fill, zb, 0 };
    void *o = cache_find(&c_rast, key);
    if (o) return o;
    D3D11_RASTERIZER_DESC rd;
    memset(&rd, 0, sizeof rd);
    rd.FillMode = fill == D3DFILL_WIREFRAME || fill == D3DFILL_POINT ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
    rd.CullMode = cull == D3DCULL_CW ? D3D11_CULL_FRONT : cull == D3DCULL_CCW ? D3D11_CULL_BACK : D3D11_CULL_NONE;
    rd.DepthBias = -(INT)zb * 2048;
    rd.SlopeScaledDepthBias = -(float)zb * 0.5f;
    rd.DepthClipEnable = TRUE;
    ID3D11RasterizerState *s = NULL;
    if (FAILED(ID3D11Device_CreateRasterizerState(G.dev, &rd, &s))) return G.rs_plain;
    cache_put(&c_rast, key, s);
    return s;
}

static void *get_sampler(Dev *d, int st)
{
    DWORD *t = d->tss[st];
    DWORD mag = t[D3DTSS_MAGFILTER], min = t[D3DTSS_MINFILTER], mip = t[D3DTSS_MIPFILTER];
    int aniso = 0;
    if (cfg.anisotropy > 1 && (min == D3DTFN_LINEAR || min == D3DTFN_ANISOTROPIC)) aniso = cfg.anisotropy;
    else if (min == D3DTFN_ANISOTROPIC || mag == D3DTFG_ANISOTROPIC) aniso = t[D3DTSS_MAXANISOTROPY] > 1 ? (int)t[D3DTSS_MAXANISOTROPY] : 2;
    if (cfg.trilinear && mip == D3DTFP_POINT) mip = D3DTFP_LINEAR;
    float bias = fbits(t[D3DTSS_MIPMAPLODBIAS]) + (mip != D3DTFP_NONE ? cfg.lod_bias : 0.0f);
    DWORD bb;
    memcpy(&bb, &bias, 4);
    DWORD key[4] = { mag | min << 4 | mip << 8 | (DWORD)aniso << 12 | t[D3DTSS_MAXMIPLEVEL] << 20,
                     t[D3DTSS_ADDRESSU] | t[D3DTSS_ADDRESSV] << 4, bb, t[D3DTSS_BORDERCOLOR] };
    void *o = cache_find(&c_samp, key);
    if (o) return o;
    D3D11_SAMPLER_DESC sd;
    memset(&sd, 0, sizeof sd);
    int lmin = min != D3DTFN_POINT, lmag = mag != D3DTFG_POINT, lmip = mip == D3DTFP_LINEAR;
    sd.Filter = aniso > 1 ? D3D11_FILTER_ANISOTROPIC : (D3D11_FILTER)((lmin << 4) | (lmag << 2) | lmip);
    sd.MaxAnisotropy = aniso > 1 ? (UINT)(aniso > 16 ? 16 : aniso) : 1;
    #define ADR(v) ((v) >= 1 && (v) <= 4 ? (D3D11_TEXTURE_ADDRESS_MODE)(v) : D3D11_TEXTURE_ADDRESS_WRAP)
    sd.AddressU = ADR(t[D3DTSS_ADDRESSU]);
    sd.AddressV = ADR(t[D3DTSS_ADDRESSV]);
    sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.MipLODBias = bias;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    color4(t[D3DTSS_BORDERCOLOR], sd.BorderColor);
    sd.MinLOD = (float)t[D3DTSS_MAXMIPLEVEL];
    sd.MaxLOD = mip == D3DTFP_NONE ? sd.MinLOD : D3D11_FLOAT32_MAX;
    ID3D11SamplerState *s = NULL;
    if (FAILED(ID3D11Device_CreateSamplerState(G.dev, &sd, &s))) return G.smp_linear;
    cache_put(&c_samp, key, s);
    return s;
}

/* ---- constant buffers */
static int fvf_has(DWORD fvf, DWORD bit) { return (fvf & bit) != 0; }

/* upload a block of shader constants unless the buffer holds the same ones already */
static void constants_put(ID3D11Buffer *b, void *have, int *ok, const void *want, size_t n)
{
    if (*ok && !memcmp(have, want, n)) return;
    ID3D11DeviceContext_UpdateSubresource(G.ctx, (ID3D11Resource *)b, 0, NULL, want, 0, 0);
    memcpy(have, want, n);
    *ok = 1;
}

/* the render states update_vs reads: only these make it run again */
static int vs_reads_state(DWORD s)
{
    switch (s) {
    case D3DRENDERSTATE_AMBIENT: case D3DRENDERSTATE_FOGENABLE: case D3DRENDERSTATE_FOGTABLEMODE: case D3DRENDERSTATE_FOGVERTEXMODE:
    case D3DRENDERSTATE_FOGSTART: case D3DRENDERSTATE_FOGEND: case D3DRENDERSTATE_FOGDENSITY: case D3DRENDERSTATE_LIGHTING:
    case D3DRENDERSTATE_SPECULARENABLE: case D3DRENDERSTATE_COLORVERTEX: case D3DRENDERSTATE_DIFFUSEMATERIALSOURCE:
    case D3DRENDERSTATE_AMBIENTMATERIALSOURCE: case D3DRENDERSTATE_SPECULARMATERIALSOURCE: case D3DRENDERSTATE_EMISSIVEMATERIALSOURCE:
    case D3DRENDERSTATE_LOCALVIEWER: case D3DRENDERSTATE_NORMALIZENORMALS: case D3DRENDERSTATE_RANGEFOGENABLE:
        return 1;
    default: return 0;
    }
}

static void update_vs(Dev *d, DWORD fvf)
{
    VSC c;
    memset(&c, 0, sizeof c);
    int rhw = (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW;
    D3DMATRIX wv, wvp;
    mat_mul(&d->tr[0], &d->tr[1], &wv);
    mat_mul(&wv, &d->tr[2], &wvp);
    memcpy(c.wvp, &wvp._11, 64);
    memcpy(c.wv, &wv._11, 64);
    normal_matrix(&wv, c.nm);
    memcpy(c.tm0, &d->tr[16]._11, 64);
    memcpy(c.tm1, &d->tr[17]._11, 64);
    c.vp[0] = (float)d->vp.dwX; c.vp[1] = (float)d->vp.dwY;
    c.vp[2] = d->vp.dwWidth ? (float)d->vp.dwWidth : 1.0f; c.vp[3] = d->vp.dwHeight ? (float)d->vp.dwHeight : 1.0f;
    c.hp[0] = 1.0f / c.vp[2]; c.hp[1] = -1.0f / c.vp[3];
    memcpy(c.mdif, &d->mat.diffuse, 16);
    memcpy(c.mamb, &d->mat.ambient, 16);
    memcpy(c.mspc, &d->mat.specular, 16);
    memcpy(c.memi, &d->mat.emissive, 16);
    color4(d->rs[D3DRENDERSTATE_AMBIENT], c.gamb);
    if (cfg.ambient != 1.0f) for (int k = 0; k < 3; k++) c.gamb[k] *= cfg.ambient;
    int fog = d->rs[D3DRENDERSTATE_FOGENABLE] && !d->rs[D3DRENDERSTATE_FOGTABLEMODE];
    c.fogp[0] = fbits(d->rs[D3DRENDERSTATE_FOGSTART]);
    c.fogp[1] = fbits(d->rs[D3DRENDERSTATE_FOGEND]);
    c.fogp[2] = fbits(d->rs[D3DRENDERSTATE_FOGDENSITY]);
    c.fogp[3] = fog ? (float)d->rs[D3DRENDERSTATE_FOGVERTEXMODE] : 0.0f;
    c.misc[0] = d->mat.power > 0 ? d->mat.power : 1.0f;
    int lighting = !rhw && d->rs[D3DRENDERSTATE_LIGHTING];
    int spec = d->rs[D3DRENDERSTATE_SPECULARENABLE] != 0;
    c.f0[0] = rhw; c.f0[1] = lighting; c.f0[3] = spec;
    int cv = d->rs[D3DRENDERSTATE_COLORVERTEX] != 0;
    int hd = fvf_has(fvf, D3DFVF_DIFFUSE), hs = fvf_has(fvf, D3DFVF_SPECULAR);
    DWORD srcs[4] = { d->rs[D3DRENDERSTATE_DIFFUSEMATERIALSOURCE], d->rs[D3DRENDERSTATE_AMBIENTMATERIALSOURCE],
                      d->rs[D3DRENDERSTATE_SPECULARMATERIALSOURCE], d->rs[D3DRENDERSTATE_EMISSIVEMATERIALSOURCE] };
    for (int k = 0; k < 4; k++) {
        DWORD s = cv ? srcs[k] : D3DMCS_MATERIAL;
        if ((s == D3DMCS_COLOR1 && !hd) || (s == D3DMCS_COLOR2 && !hs)) s = D3DMCS_MATERIAL;
        c.f1[k] = (int)s;
    }
    c.f2[0] = d->rs[D3DRENDERSTATE_LOCALVIEWER] != 0;
    c.f2[1] = d->rs[D3DRENDERSTATE_NORMALIZENORMALS] != 0;
    c.f2[2] = d->rs[D3DRENDERSTATE_RANGEFOGENABLE] != 0;
    for (int st = 0; st < 2; st++) {
        int *tc = st ? c.tc1 : c.tc0;
        DWORD tci = d->tss[st][D3DTSS_TEXCOORDINDEX], ttf = d->tss[st][D3DTSS_TEXTURETRANSFORMFLAGS];
        tc[0] = (int)(tci & 3);
        tc[1] = (int)((tci >> 16) & 3);
        tc[2] = (int)(ttf & 0xff);
        tc[3] = (ttf & D3DTTFF_PROJECTED) != 0;
    }
    int n = 0;
    if (lighting) {
        const D3DMATRIX *V = &d->tr[1];
        for (int i = 0; i < MAX_LIGHTS && n < 8; i++) {
            if (!d->light_on[i]) continue;
            const D3DLIGHT7 *l = &d->light[i];
            CLight *o = &c.L[n++];
            float sun = l->dltType == D3DLIGHT_DIRECTIONAL ? cfg.sun : 1.0f;
            o->dif[0] = l->dcvDiffuse.r * sun; o->dif[1] = l->dcvDiffuse.g * sun; o->dif[2] = l->dcvDiffuse.b * sun; o->dif[3] = l->dcvDiffuse.a;
            if (cfg.specular && l->dltType == D3DLIGHT_DIRECTIONAL) {
                o->spc[0] = o->dif[0] * 0.6f; o->spc[1] = o->dif[1] * 0.6f; o->spc[2] = o->dif[2] * 0.6f;
            } else { o->spc[0] = l->dcvSpecular.r; o->spc[1] = l->dcvSpecular.g; o->spc[2] = l->dcvSpecular.b; }
            o->amb[0] = l->dcvAmbient.r; o->amb[1] = l->dcvAmbient.g; o->amb[2] = l->dcvAmbient.b;
            float px = l->dvPosition.x, py = l->dvPosition.y, pz = l->dvPosition.z;
            o->pos[0] = px * V->_11 + py * V->_21 + pz * V->_31 + V->_41;
            o->pos[1] = px * V->_12 + py * V->_22 + pz * V->_32 + V->_42;
            o->pos[2] = px * V->_13 + py * V->_23 + pz * V->_33 + V->_43;
            o->pos[3] = l->dltType == D3DLIGHT_PARALLELPOINT ? 3.0f : (float)l->dltType;
            float dx = l->dvDirection.x, dy = l->dvDirection.y, dz = l->dvDirection.z;
            if (l->dltType == D3DLIGHT_PARALLELPOINT) { dx = -px; dy = -py; dz = -pz; }
            float vx = dx * V->_11 + dy * V->_21 + dz * V->_31, vy = dx * V->_12 + dy * V->_22 + dz * V->_32,
                  vz = dx * V->_13 + dy * V->_23 + dz * V->_33;
            float len = sqrtf(vx * vx + vy * vy + vz * vz);
            if (len > 1e-12f) { vx /= len; vy /= len; vz /= len; }
            o->dir[0] = vx; o->dir[1] = vy; o->dir[2] = vz; o->dir[3] = l->dvRange > 0 ? l->dvRange : 1e30f;
            o->att[0] = l->dvAttenuation0; o->att[1] = l->dvAttenuation1; o->att[2] = l->dvAttenuation2;
            o->att[3] = l->dvFalloff;
            if (o->att[0] == 0 && o->att[1] == 0 && o->att[2] == 0) o->att[0] = 1;
            o->spot[0] = cosf(l->dvTheta * 0.5f); o->spot[1] = cosf(l->dvPhi * 0.5f);
        }
        if (cfg.specular) c.f0[3] = 1;
    }
    c.f0[2] = n;
    static VSC have;
    constants_put(G.vcb, &have, &g_vsc_ok, &c, sizeof c);
    d->vs_dirty = 0;
    d->last_fvf = fvf;                       /* the layout decides which material sources are valid */
}

static int tex_ok(Dev *d, int st)
{
    Surf *t = d->tex[st];
    return t && t->root->srv;
}

/* 3.3 */
enum { FX_TREE = 1, FX_TERRAIN = 2, FX_SOFT = 4 };
static int g_draw_upright;              /* this draw's first triangle stands up (it is no ground decal) */

static void update_ps(Dev *d, int cov, int a2c, int fx)
{
    PSC c;
    memset(&c, 0, sizeof c);
    for (int st = 0; st < 2; st++) {
        DWORD *t = d->tss[st];
        int *cc = st ? c.c1 : c.c0, *aa = st ? c.a1 : c.a0;
        cc[0] = (int)t[D3DTSS_COLOROP]; cc[1] = (int)t[D3DTSS_COLORARG1]; cc[2] = (int)t[D3DTSS_COLORARG2];
        aa[0] = (int)t[D3DTSS_ALPHAOP]; aa[1] = (int)t[D3DTSS_ALPHAARG1]; aa[2] = (int)t[D3DTSS_ALPHAARG2];
    }
    color4(d->rs[D3DRENDERSTATE_TEXTUREFACTOR], c.tf);
    if (d->rs[D3DRENDERSTATE_FOGENABLE]) {
        color4(d->rs[D3DRENDERSTATE_FOGCOLOR], c.fogc);
        DWORD tm = d->rs[D3DRENDERSTATE_FOGTABLEMODE];
        c.fogc[3] = tm ? 2.0f : 1.0f;
        c.fogt[0] = fbits(d->rs[D3DRENDERSTATE_FOGSTART]);
        c.fogt[1] = fbits(d->rs[D3DRENDERSTATE_FOGEND]);
        c.fogt[2] = fbits(d->rs[D3DRENDERSTATE_FOGDENSITY]);
        c.fogt[3] = (float)tm;
        if (tm && (d->tr[2]._34 == 0.0f)) {        /* orthographic: table fog uses z (0..1) */
            c.fogt[0] = c.fogt[0]; c.fogt[1] = c.fogt[1];
        }
    }
    c.at[0] = (float)(d->rs[D3DRENDERSTATE_ALPHAREF] & 0xff);
    c.at[1] = (float)d->rs[D3DRENDERSTATE_ALPHAFUNC];
    c.at[2] = d->rs[D3DRENDERSTATE_ALPHATESTENABLE] ? 1.0f : 0.0f;
    c.at[3] = d->rs[D3DRENDERSTATE_COLORKEYENABLE] && d->tex[0] && d->tex[0]->root->has_ckey ? 1.0f : 0.0f;
    c.pf[0] = d->rs[D3DRENDERSTATE_SPECULARENABLE] != 0 || cfg.specular;
    c.pf[1] = tex_ok(d, 0);
    c.pf[2] = tex_ok(d, 1);
    c.pf[3] = cov;
    c.xm[0] = d->alpha_mul > 0 ? d->alpha_mul : 1.0f;
    c.xm[1] = a2c ? 1.0f : 0.0f;
    if (cfg.pixel_light && !g_world_off && d->rs[D3DRENDERSTATE_LIGHTING] && d->tr[2]._34 != 0.0f) {     /* stage 6 */
        c.pl[0] = 1;
        c.pl[1] = cfg.highlights;
        c.pl[2] = 0.18f * (cfg.highlights > 0 ? 1.0f : 0.5f);
        const D3DMATRIX *V = &d->tr[1];            /* world up (z) in view space */
        float ux = V->_31, uy = V->_32, uz = V->_33, ul = sqrtf(ux * ux + uy * uy + uz * uz);
        if (ul > 1e-6f) { c.pu[0] = ux / ul; c.pu[1] = uy / ul; c.pu[2] = uz / ul; }
    }
    if (fx) {
        const D3DMATRIX *V = &d->tr[1];
        float ux = V->_31, uy = V->_32, uz = V->_33, ul = sqrtf(ux * ux + uy * uy + uz * uz);
        if (ul > 1e-6f) { c.pu[0] = ux / ul; c.pu[1] = uy / ul; c.pu[2] = uz / ul; }
    }
    if (fx & FX_TREE) {
        c.wn[0] = (float)fmod(ee_now() / 1000.0, 2000.0);
        c.wn[1] = 0.010f * cfg.wind * (1.0f + 2.0f * post_rain());
        c.wn[2] = d->tr[0]._41 * 0.37f + d->tr[0]._42 * 0.53f;
        c.wn[3] = 1;
    }
    if (fx & FX_TERRAIN) {
        if (!shadow_sun_view(c.sv)) { c.sv[0] = -0.41f; c.sv[1] = 0.52f; c.sv[2] = -0.75f; }
        c.sv[3] = cfg.terrain_detail;
    }
    if (fx & FX_SOFT) {
        c.sf[0] = 1; c.sf[1] = 0.45f;
        c.sf[2] = d->rs[D3DRENDERSTATE_SRCBLEND] == D3DBLEND_ONE ? 1.0f : 0.0f;
    }
    static PSC have;
    constants_put(G.pcb, &have, &g_psc_ok, &c, sizeof c);
}

/* 3.3: the render targets of a 3D draw. A soft sprite reads the linear depth target, so that one is
   left out while such sprites are drawn. */
static void set_targets(Dev *d, int soft)
{
    ID3D11DeviceContext *x = G.ctx;
    int zb = d->rt && d->rt->zbuf;
    ID3D11ShaderResourceView *none = NULL;
    if (!soft) ID3D11DeviceContext_PSSetShaderResources(x, 3, 1, &none);
    int ms = g_msaa && msaa_active();
    ID3D11RenderTargetView *rts[4] = { ms ? G.ms_rtv : G.rtv, soft ? NULL : G.lz_rtv, G.ln_rtv, G.lw_rtv };
    int n = (!g_msaa || ms) && G.lz_rtv ? (G.lw_rtv ? 4 : 3) : 1;
    ID3D11DeviceContext_OMSetRenderTargets(x, (UINT)n, rts, zb ? (ms ? G.ms_dsv : G.dsv) : NULL);
    if (soft) ID3D11DeviceContext_PSSetShaderResources(x, 3, 1, &G.lz_srv);
}

static void bind_all(Dev *d)
{
    ID3D11DeviceContext *x = G.ctx;
    ID3D11DeviceContext_IASetInputLayout(x, G.il);
    ID3D11DeviceContext_VSSetShader(x, G.vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(x, G.ps, NULL, 0);
    d->cur_soft = 0;
    ID3D11Buffer *cbs[2] = { G.vcb, G.pcb };
    ID3D11DeviceContext_VSSetConstantBuffers(x, 0, 2, cbs);
    ID3D11DeviceContext_PSSetConstantBuffers(x, 0, 2, cbs);
    set_targets(d, 0);                        /* stage 5: 3D sections draw multisampled, the rest normally */
    UINT stride = sizeof(CVert), off = 0;
    ID3D11DeviceContext_IASetVertexBuffers(x, 0, 1, &G.ring_vb, &stride, &off);
    ID3D11DeviceContext_IASetIndexBuffer(x, G.ring_ib, DXGI_FORMAT_R16_UINT, 0);
    d->cur_blend = d->cur_depth = d->cur_rast = d->cur_samp[0] = d->cur_samp[1] = NULL;
    d->cur_stencil_ref = 0xffffffffu;
    memset(&d->cur_vp, 0, sizeof d->cur_vp);
    d->vs_dirty = 1;
    g_rebind = 0;
}

static void prepare(Dev *d, DWORD fvf)
{
    for (int st = 0; st < 2; st++) if (d->tex[st]) surf_upload(d->tex[st]);    /* first: the minimap's is drawn, which changes targets */
    if (g_rebind) bind_all(d);
    int rhw = (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW;
    D3D11_VIEWPORT v = { (float)d->vp.dwX, (float)d->vp.dwY, (float)d->vp.dwWidth, (float)d->vp.dwHeight,
                         rhw ? 0.0f : d->vp.dvMinZ, rhw ? 1.0f : d->vp.dvMaxZ };
    if (memcmp(&v, &d->cur_vp, sizeof v)) { ID3D11DeviceContext_RSSetViewports(G.ctx, 1, &v); d->cur_vp = v; }
    int lz = G.lz_rtv && !rhw && d->tr[2]._34 != 0.0f && d->rt && d->rt->zbuf && d->rs[D3DRENDERSTATE_ZENABLE] &&
             d->rs[D3DRENDERSTATE_ZWRITEENABLE] && !g_nodepth && (!g_msaa || msaa_active());
    /* coverage of a 3D overlay: 1 = its alpha, 2 = its brightness (additive glow), 3 = opaque */
    int cov = 0;
    if (G.ln_rtv && !rhw && !lz && d->tr[2]._34 != 0.0f && d->alpha_mul <= 0 && (!g_msaa || msaa_active())) {   /* a blob shadow is no overlay */
        DWORD sb = d->rs[D3DRENDERSTATE_SRCBLEND], db = d->rs[D3DRENDERSTATE_DESTBLEND];
        if (!d->rs[D3DRENDERSTATE_ALPHABLENDENABLE]) cov = 3;
        else if (db == D3DBLEND_ONE) cov = 2;
        else if (sb == D3DBLEND_SRCALPHA || db == D3DBLEND_INVSRCALPHA || sb == D3DBLEND_BOTHSRCALPHA) cov = 1;
    }
    /* stage 5: cut-out leaves (high alpha-test reference) get alpha to coverage while multisampling */
    int a2c = 0;
    if (cfg.a2c && msaa_active() && !rhw && d->rs[D3DRENDERSTATE_ALPHATESTENABLE] && (d->rs[D3DRENDERSTATE_ALPHAREF] & 255) >= 160) {
        DWORD f = d->rs[D3DRENDERSTATE_ALPHAFUNC];
        a2c = f == D3DCMP_GREATER || f == D3DCMP_GREATEREQUAL;
    }
    /* stage 6: the game's water layer (unlit, see-through, no depth writes, a blue texture) */
    int water = G.lw_rtv && !g_world_off && !rhw && d->tr[2]._34 != 0.0f && !lz && !d->rs[D3DRENDERSTATE_LIGHTING] &&
                d->rs[D3DRENDERSTATE_ALPHABLENDENABLE] && (!g_msaa || msaa_active()) && d->tex[0] &&
                post_is_water(d->tex[0]);
    /* 3.3: what this draw is, for the new effects (all of them part of the world look) */
    int fx = 0;
    int persp3 = !rhw && d->tr[2]._34 != 0.0f && (!g_msaa || msaa_active());
    if (persp3 && post_enabled() && !g_world_off) {
        int lit = d->rs[D3DRENDERSTATE_LIGHTING] != 0;
        if (cfg.wind > 0 && lz && lit && d->rs[D3DRENDERSTATE_ALPHATESTENABLE] && (d->rs[D3DRENDERSTATE_ALPHAREF] & 255) >= 200 &&
            d->rs[D3DRENDERSTATE_CULLMODE] == D3DCULL_NONE) fx |= FX_TREE;
        if (cfg.terrain_detail > 0 && !lit && !water && d->tex[0] && d->tex[0]->w >= 256 && is_identity(&d->tr[0])) fx |= FX_TERRAIN;
        if (cfg.soft_particles && G.lz_srv && !lz && !water && (cov == 1 || cov == 2) && d->rs[D3DRENDERSTATE_ZENABLE] && d->tex[0] &&
            d->tex[0]->w <= 256 && g_draw_upright && g_ps_soft) fx |= FX_SOFT;
    }
    int soft = (fx & FX_SOFT) != 0;
    if (soft != d->cur_soft) {
        set_targets(d, soft);
        ID3D11DeviceContext_PSSetShader(G.ctx, soft ? g_ps_soft : G.ps, NULL, 0);
        d->cur_soft = soft;
    }
    void *b = get_blend(d, lz, cov, a2c, water), *z = get_depth(d), *r = get_rast(d);
    if (b != d->cur_blend) { float f[4] = { 0 }; ID3D11DeviceContext_OMSetBlendState(G.ctx, b, f, 0xffffffffu); d->cur_blend = b; }
    UINT ref = d->rs[D3DRENDERSTATE_STENCILREF] & 0xff;
    if (z != d->cur_depth || ref != d->cur_stencil_ref) {
        ID3D11DeviceContext_OMSetDepthStencilState(G.ctx, z, ref); d->cur_depth = z; d->cur_stencil_ref = ref;
    }
    if (r != d->cur_rast) { ID3D11DeviceContext_RSSetState(G.ctx, r); d->cur_rast = r; }
    ID3D11ShaderResourceView *srv[2] = { NULL, NULL };
    for (int st = 0; st < 2; st++) {
        if (d->tex[st]) srv[st] = d->tex[st]->root->srv;
        void *s = get_sampler(d, st);
        if (s != d->cur_samp[st]) { ID3D11DeviceContext_PSSetSamplers(G.ctx, (UINT)st, 1, (ID3D11SamplerState **)&s); d->cur_samp[st] = s; }
    }
    ID3D11DeviceContext_PSSetShaderResources(G.ctx, 0, 2, srv);
    if (d->vs_dirty || d->last_fvf != fvf) update_vs(d, fvf);
    update_ps(d, cov, a2c, fx);
}

/* ---- vertex conversion */

void fvf_layout(DWORD fvf, Layout *L)
{
    memset(L, 0, sizeof *L);
    int o = 0;
    switch (fvf & D3DFVF_POSITION_MASK) {
    case D3DFVF_XYZ: L->posn = 3; o = 12; break;
    case D3DFVF_XYZRHW: L->posn = 4; o = 16; break;
    case D3DFVF_XYZB1: L->posn = 3; o = 16; break;
    case D3DFVF_XYZB2: L->posn = 3; o = 20; break;
    case D3DFVF_XYZB3: L->posn = 3; o = 24; break;
    case D3DFVF_XYZB4: L->posn = 3; o = 28; break;
    case D3DFVF_XYZB5: L->posn = 3; o = 32; break;
    default: L->posn = 0;
    }
    L->nrm = -1; L->dif = -1; L->spc = -1;
    if (fvf & D3DFVF_NORMAL) { L->nrm = o; o += 12; }
    if (fvf & D3DFVF_RESERVED1) o += 4;
    if (fvf & D3DFVF_DIFFUSE) { L->dif = o; o += 4; }
    if (fvf & D3DFVF_SPECULAR) { L->spc = o; o += 4; }
    L->ntex = (int)((fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT);
    for (int t = 0; t < L->ntex && t < 8; t++) {
        int f = (int)((fvf >> (16 + 2 * t)) & 3);
        int n = f == 0 ? 2 : f == 1 ? 3 : f == 2 ? 4 : 1;
        L->tex[t] = o; L->tsz[t] = n;
        o += n * 4;
    }
    L->stride = o;
}

static void convert_verts(const Layout *L, const BYTE *src, int stride, int n, CVert *dst)
{
    for (int i = 0; i < n; i++, src += stride, dst++) {
        const float *p = (const float *)src;
        dst->pos[0] = p[0]; dst->pos[1] = p[1]; dst->pos[2] = p[2];
        dst->pos[3] = L->posn == 4 ? p[3] : 1.0f;
        if (L->nrm >= 0) memcpy(dst->nrm, src + L->nrm, 12);
        else dst->nrm[0] = dst->nrm[1] = dst->nrm[2] = 0;
        dst->diff = L->dif >= 0 ? *(const DWORD *)(src + L->dif) : 0xffffffffu;
        dst->spec = L->spc >= 0 ? *(const DWORD *)(src + L->spc) : 0xff000000u;
        for (int t = 0; t < 4; t++) {
            if (t < L->ntex) {
                const float *tc = (const float *)(src + L->tex[t]);
                dst->tex[t][0] = tc[0];
                dst->tex[t][1] = L->tsz[t] > 1 ? tc[1] : 0.0f;
            } else dst->tex[t][0] = dst->tex[t][1] = 0;
        }
    }
}

static D3D11_PRIMITIVE_TOPOLOGY topo(D3DPRIMITIVETYPE t)
{
    switch (t) {
    case D3DPT_POINTLIST: return D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
    case D3DPT_LINELIST: return D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
    case D3DPT_LINESTRIP: return D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
    case D3DPT_TRIANGLESTRIP: return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
    default: return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    }
}

unsigned g_ring_gen;
static int ring_map(ID3D11Buffer *buf, UINT *pos, UINT cap, UINT bytes, UINT align, void **out)
{
    D3D11_MAPPED_SUBRESOURCE m;
    UINT p = (*pos + align - 1) / align * align;
    D3D11_MAP how = D3D11_MAP_WRITE_NO_OVERWRITE;
    if (p + bytes > cap) { p = 0; how = D3D11_MAP_WRITE_DISCARD; g_ring_gen++; }
    if (FAILED(ID3D11DeviceContext_Map(G.ctx, (ID3D11Resource *)buf, 0, how, 0, &m))) return -1;
    *out = (BYTE *)m.pData + p;
    *pos = p + bytes;
    return (int)p;
}

/* after Present: both rings restart, so a frame's vertices stay valid until its shadow pass */
void device_frame_end(void)
{
    hud_frame_end();
    G.ring_vb_pos = RING_VB_BYTES;
    G.ring_ib_pos = RING_IB_BYTES;
    shadow_frame_end();
    g_ring_gen++;
}

/* 3.3: sprites without depth writes (smoke, fire, flashes): effect puffs are lit single quades; see-through models (a
   building being placed, a fading body) are lit meshes */
static int is_effect(const Dev *d, int nv)
{
    return post_enabled() && !g_world_off && !d->rs[D3DRENDERSTATE_ZWRITEENABLE] && d->rs[D3DRENDERSTATE_ALPHABLENDENABLE] &&
           (!d->rs[D3DRENDERSTATE_LIGHTING] || nv <= 4) && d->tex[0] && d->tex[0]->w <= 256 && nv >= 3 && d->alpha_mul <= 0 &&
           (cfg.soft_particles || cfg.fire_light > 0);
}

static void to_world(const Dev *d, const BYTE *v, float out[3])
{
    const float *q = (const float *)v, *W = &d->tr[0]._11;
    for (int a = 0; a < 3; a++) out[a] = q[0] * W[a] + q[1] * W[4 + a] + q[2] * W[8 + a] + W[12 + a];
}

/* does its first triangle stand up (it is no ground decal)? */
static int stands_up(const Dev *d, const BYTE *v, int stride, int nv, const WORD *idx, int ni)
{
    float wp[3][3];
    for (int k = 0; k < 3; k++) {
        int i = idx && ni >= 3 ? idx[k] : k;
        to_world(d, v + (size_t)(i < nv ? i : 0) * stride, wp[k]);
    }
    float e1[3] = { wp[1][0] - wp[0][0], wp[1][1] - wp[0][1], wp[1][2] - wp[0][2] };
    float e2[3] = { wp[2][0] - wp[0][0], wp[2][1] - wp[0][1], wp[2][2] - wp[0][2] };
    float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
    float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    return nl > 1e-12f && fabsf(n[2]) / nl < 0.8f;            /* the world's up is z */
}

/* flames (a warm texture) light their surroundings: post.c */
static void note_fire(const Dev *d, const Layout *L, const BYTE *v, int stride, int nv)
{
    int additive = d->rs[D3DRENDERSTATE_DESTBLEND] == D3DBLEND_ONE;
    if (cfg.fire_light <= 0 || d->tex[0]->w > 128 || (!additive && !g_draw_upright)) return;
    surf_upload(d->tex[0]);
    const Surf *r = d->tex[0]->root;
    const float *a = r->avg;
    if (!r->avg_ok || a[0] <= 0.08f || a[0] < a[1] || a[0] <= a[2] * 1.5f + 0.03f) return;
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, c[3];
    int step = nv > 64 ? nv / 64 : 1;
    for (int k = 0; k < nv; k += step) {
        float w[3];
        to_world(d, v + (size_t)k * stride, w);
        for (int ax = 0; ax < 3; ax++) { if (w[ax] < lo[ax]) lo[ax] = w[ax]; if (w[ax] > hi[ax]) hi[ax] = w[ax]; }
    }
    for (int ax = 0; ax < 3; ax++) c[ax] = (lo[ax] + hi[ax]) * 0.5f;
    float rad = 0.5f * sqrtf((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) + (hi[2] - lo[2]) * (hi[2] - lo[2]));
    DWORD col = L->dif >= 0 ? *(const DWORD *)(v + L->dif) : 0xffffffffu;
    if (d->rs[D3DRENDERSTATE_LIGHTING]) {
        float ma = d->mat.diffuse.a > d->mat.emissive.a ? d->mat.diffuse.a : d->mat.emissive.a;
        if (ma <= 0) ma = 1;
        col = (DWORD)(fminf(ma, 1.0f) * 255.0f) << 24 | 0xffffff;
    }
    float al = additive ? ((col >> 16 & 255) + (col >> 8 & 255) + (col & 255)) / 765.0f : (col >> 24) / 255.0f;
    if (rad < 12.0f) post_note_fire(c, rad, a, al);
}

/* a draw begins: the 3D view may be starting, or complete */
static void follow_view(Dev *d, int persp)
{
    if (persp) {
        if (is_identity(&d->tr[0]) && !d->rs[D3DRENDERSTATE_LIGHTING] && d->rs[D3DRENDERSTATE_ZWRITEENABLE] && d->vp.dwWidth) hud_note_view(d);
        if (g_msaa && !msaa_active()) msaa_begin();
        return;
    }
    /* stage 3: the game has switched to its 2D projection - the 3D view is complete (the
       multisampled section goes on: 2D health bars and the water still test against its depth) */
    if (shadow_pending()) shadow_flush_3d();
    hud_view_done(d);
}

/* the game's round blob shadows: with real shadows they stay only as faint contact shading; 0 = this one is not drawn */
static int blob_shadow(Dev *d)
{
    if (!cfg.shadows || cfg.blob_alpha >= 1.0f || !G.lz_rtv || g_shadow_bypass == 1 || g_shadow_bypass == 3 ||
        d->rs[D3DRENDERSTATE_ZWRITEENABLE] || !d->tex[0]) return 1;
    surf_upload(d->tex[0]);
    if (!d->tex[0]->root->blob) return 1;
    if (cfg.blob_alpha <= 0.0f) return 0;
    d->alpha_mul = cfg.blob_alpha;
    return 1;
}

/* the draw's indices, a fan's as triangles, into the ring: their place, or -1 */
static int put_indices(const WORD *idx, int count, int fan, int nidx)
{
    void *ip;
    int io = ring_map(G.ring_ib, &G.ring_ib_pos, RING_IB_BYTES, (UINT)nidx * 2, 4, &ip);
    if (io < 0) return -1;
    WORD *o = ip;
    if (fan) {
        for (int k = 1; k + 1 < count; k++) {
            *o++ = idx ? idx[0] : 0;
            *o++ = idx ? idx[k] : (WORD)k;
            *o++ = idx ? idx[k + 1] : (WORD)(k + 1);
        }
    } else memcpy(o, idx, (size_t)count * 2);
    ID3D11DeviceContext_Unmap(G.ctx, (ID3D11Resource *)G.ring_ib, 0);
    return io;
}

/* below this alpha a pixel of the draw is not there */
static float cutout(const Dev *d, const Surf *t)
{
    float aref = 0;
    if (d->rs[D3DRENDERSTATE_ALPHATESTENABLE]) {
        DWORD f = d->rs[D3DRENDERSTATE_ALPHAFUNC], r = d->rs[D3DRENDERSTATE_ALPHAREF] & 255;
        if (f == D3DCMP_GREATER || f == D3DCMP_GREATEREQUAL)
            aref = ((float)r + (f == D3DCMP_GREATER ? 1.0f : 0.0f) - 0.5f) / 255.0f;
    }
    return t && t->has_ckey && aref < 0.004f ? 0.004f : aref;
}

static void note_sun(const Dev *d)
{
    if (cfg.sun_fixed) { shadow_sun((const float[3]){ 0, 0, -1 }, &d->tr[1]); return; }
    for (int i = 0; i < 8; i++)
        if (d->light_on[i] && d->light[i].dltType == D3DLIGHT_DIRECTIONAL) {
            float dir[3] = { d->light[i].dvDirection.x, d->light[i].dvDirection.y, d->light[i].dvDirection.z };
            shadow_sun(dir, &d->tr[1]);
            return;
        }
}

void device_draw(Dev *d, D3DPRIMITIVETYPE pt, DWORD fvf, const BYTE *v, int stride, int nv, const WORD *idx, int ni)
{
    if (nv <= 0 || !v || !G.rtv) return;
    int is_rhw = (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW, persp = !is_rhw && d->tr[2]._34 != 0.0f;
    if (trace_blits_now()) trace_draw(d, fvf, v, stride, nv, ni);
    follow_view(d, persp);
    d->alpha_mul = 0;
    if (persp && !blob_shadow(d)) return;
    Layout L;
    fvf_layout(fvf, &L);
    if (!L.posn) { UNIMPL("draw without position"); return; }
    if (!stride) stride = L.stride;
    g_draw_upright = 0;
    if (persp && is_effect(d, nv)) {
        g_draw_upright = stands_up(d, v, stride, nv, idx, ni);
        note_fire(d, &L, v, stride, nv);
    }
    if ((UINT)nv * sizeof(CVert) > RING_VB_BYTES) { UNIMPL("draw larger than the vertex ring"); return; }
    void *vp;
    int vo = ring_map(G.ring_vb, &G.ring_vb_pos, RING_VB_BYTES, (UINT)nv * sizeof(CVert), sizeof(CVert), &vp);
    if (vo < 0) return;
    convert_verts(&L, v, stride, nv, (CVert *)vp);
    int wanted = persp || is_rhw || hud_vertices(d, vp, nv);
    ID3D11DeviceContext_Unmap(G.ctx, (ID3D11Resource *)G.ring_vb, 0);
    if (!wanted) return;
    int base = vo / (int)sizeof(CVert), fan = pt == D3DPT_TRIANGLEFAN, count = idx ? ni : nv;
    int nidx = fan ? (count >= 3 ? (count - 2) * 3 : 0) : (idx ? ni : 0);
    int io = nidx ? put_indices(idx, count, fan, nidx) : -1;
    if (nidx && io < 0) return;
    prepare(d, fvf);
    if (cfg.debug >= 2) trace_dump(d, pt, fvf, &L, v, stride, nv, ni, g_draw_upright);
    ID3D11DeviceContext_IASetPrimitiveTopology(G.ctx, topo(pt));
    if (nidx) ID3D11DeviceContext_DrawIndexed(G.ctx, (UINT)nidx, (UINT)(io / 2), base);
    else if (!fan) ID3D11DeviceContext_Draw(G.ctx, (UINT)nv, (UINT)base);
    hud_after_draw(d);
    d->alpha_mul = 0;
    if (!persp || !G.lz_rtv) return;             /* stage 3: record receivers, casters and the sun */
    int lit = d->rs[D3DRENDERSTATE_LIGHTING] != 0;
    if (d->rt && d->rt->zbuf && d->rs[D3DRENDERSTATE_ZENABLE] && d->rs[D3DRENDERSTATE_ZWRITEENABLE]) {
        D3DMATRIX wv;
        mat_mul(&d->tr[0], &d->tr[1], &wv);
        if (!lit && is_identity(&d->tr[0])) { shadow_receiver(v, stride, nv, &wv, &d->tr[2], &d->vp); post_note_ground(d->tex[0], nv); }
        else if (cfg.shadows && pt >= D3DPT_TRIANGLELIST && pt <= D3DPT_TRIANGLEFAN && (nidx || !fan)) {
            Surf *t = d->tex[0] ? d->tex[0]->root : NULL;
            shadow_caster(v, stride, &wv, &d->tr[2], base, nv, io, nidx, topo(pt), t ? t->srv : NULL, cutout(d, t));
        }
    }
    if (lit) note_sun(d);
}

/* a new resolution, sample count or device */
void device_set_mode(void)
{
    static int w, h;
    if (w != G.rt_w || h != G.rt_h) { w = G.rt_w; h = G.rt_h; hud_new_size(); }
    SAFE_RELEASE(g_ps_soft);
    g_ps_soft = shader_ps("ps_soft", g_msaa);                    /* also when it is off now: the settings panel can turn it on */
    device_invalidate_rt();
}

static void draw(Dev *d, D3DPRIMITIVETYPE pt, DWORD fvf, const BYTE *v, int stride, int nv, const WORD *idx, int ni)
{
    /* the Direct3D 11 context is not thread-safe and the game's cursor thread blits while the
       main thread draws: every use of the context runs under the backend lock */
    LOCK();
    TM_BEGIN;
    device_draw(d, pt, fvf, v, stride, nv, idx, ni);
    TM_END(0);
    UNLOCK();
}

/* ---- full-screen / rectangle quads (present, blits, partial clears) */
static void quad_with(ID3D11PixelShader *ps, ID3D11ShaderResourceView *srv, const RECT *dst, const RECT *src, int sw, int sh, int flags,
                      int dst_w, int dst_h, const float *color)
{
    if (!G.qcb) return;                          /* a new device that is not ready yet */
    QC q;
    memset(&q, 0, sizeof q);
    q.dst[0] = dst->left * 2.0f / dst_w - 1; q.dst[1] = 1 - dst->top * 2.0f / dst_h;
    q.dst[2] = dst->right * 2.0f / dst_w - 1; q.dst[3] = 1 - dst->bottom * 2.0f / dst_h;
    if (src) { q.src[0] = (float)src->left / sw; q.src[1] = (float)src->top / sh; q.src[2] = (float)src->right / sw; q.src[3] = (float)src->bottom / sh; }
    else { q.src[0] = q.src[1] = 0; q.src[2] = q.src[3] = 1; }
    if (color) memcpy(q.col, color, 16);
    q.mode[0] = srv ? 1 : 0;
    q.mode[1] = (flags & QUAD_GAMMA) && G.gamma_on;
    q.mode[2] = (flags & QUAD_BLEND) != 0;
    ID3D11DeviceContext *x = G.ctx;
    ID3D11DeviceContext_UpdateSubresource(x, (ID3D11Resource *)G.qcb, 0, NULL, &q, 0, 0);
    ID3D11DeviceContext_IASetInputLayout(x, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(x, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11DeviceContext_VSSetShader(x, G.vs_quad, NULL, 0);
    ID3D11DeviceContext_PSSetShader(x, ps, NULL, 0);
    ID3D11Buffer *cbs[3] = { G.vcb, G.pcb, G.qcb };
    ID3D11DeviceContext_VSSetConstantBuffers(x, 0, 3, cbs);
    ID3D11DeviceContext_PSSetConstantBuffers(x, 0, 3, cbs);
    ID3D11ShaderResourceView *v[3] = { srv, NULL, G.gamma_srv };
    ID3D11DeviceContext_PSSetShaderResources(x, 0, 3, v);
    ID3D11SamplerState *s[2] = { (flags & QUAD_SMOOTH) ? G.smp_linear : G.smp_point, G.smp_point };
    ID3D11DeviceContext_PSSetSamplers(x, 0, 2, s);
    float f[4] = { 0 };
    ID3D11DeviceContext_OMSetBlendState(x, (flags & QUAD_BLEND) && G.bs_alpha ? G.bs_alpha : G.bs_opaque, f, 0xffffffffu);
    ID3D11DeviceContext_OMSetDepthStencilState(x, G.dss_off, 0);
    ID3D11DeviceContext_RSSetState(x, G.rs_plain);
    D3D11_VIEWPORT vp = { 0, 0, (float)dst_w, (float)dst_h, 0, 1 };
    ID3D11DeviceContext_RSSetViewports(x, 1, &vp);
    ID3D11DeviceContext_Draw(x, 4, 0);
    g_rebind = 1;
}
void quad_draw(ID3D11ShaderResourceView *srv, const RECT *dst, const RECT *src, int sw, int sh, int flags,
               int dst_w, int dst_h, const float *color)
{
    quad_with(G.ps_quad, srv, dst, src, sw, sh, flags, dst_w, dst_h, color);
}

/* the minimap's size x size texels, drawn larger into a 512 x 512 target (ffp.hlsl, ps_minimap) */
void minimap_draw(ID3D11RenderTargetView *rtv, ID3D11ShaderResourceView *srv, int size, int dots)
{
    const RECT all = { 0, 0, 512, 512 };
    const float par[4] = { (float)size, dots ? 1.0f : 0.0f, 0, 0 };
    ID3D11ShaderResourceView *none = NULL;
    ID3D11DeviceContext_PSSetShaderResources(G.ctx, 0, 1, &none);          /* the target may still be bound as a texture */
    ID3D11DeviceContext_OMSetRenderTargets(G.ctx, 1, &rtv, NULL);
    quad_with(G.ps_minimap, srv, &all, NULL, 1, 1, 0, 512, 512, par);
    ID3D11DeviceContext_OMSetRenderTargets(G.ctx, 0, NULL, NULL);
    device_invalidate_rt();
}

/* stage 4: the text quads of one DC session, sampled from the coverage atlas */
/* v2.7.2: a copy of the picture under the text, so dark text that lands on a dark panel can be
   drawn light (the Civilization Builder lists, the restyled dialogs) */
static int text_bg_copy(void)
{
    static unsigned failed;
    if (!G.rt || failed == g_target_gen) return 0;
    if (g_text_bg && (g_text_bg_w != G.rt_w || g_text_bg_h != G.rt_h)) { SAFE_RELEASE(g_text_bg_srv); SAFE_RELEASE(g_text_bg); }
    if (!g_text_bg) {
        D3D11_TEXTURE2D_DESC td = { (UINT)G.rt_w, (UINT)G.rt_h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT,
                                    D3D11_BIND_SHADER_RESOURCE, 0, 0 };
        if (FAILED(ID3D11Device_CreateTexture2D(G.dev, &td, NULL, &g_text_bg))) { g_text_bg = NULL; failed = g_target_gen; return 0; }
        if (FAILED(ID3D11Device_CreateShaderResourceView(G.dev, (ID3D11Resource *)g_text_bg, NULL, &g_text_bg_srv))) {
            SAFE_RELEASE(g_text_bg); failed = g_target_gen; return 0;
        }
        g_text_bg_w = G.rt_w; g_text_bg_h = G.rt_h;
    }
    ID3D11DeviceContext_CopyResource(G.ctx, (ID3D11Resource *)g_text_bg, (ID3D11Resource *)G.rt);
    return 1;
}

void text_draw_batch(ID3D11Buffer *vb, UINT n, ID3D11ShaderResourceView *srv, int dark)
{
    if (!g_vs_text || !n || !G.rtv) return;
    QC q;
    memset(&q, 0, sizeof q);
    q.src[0] = 2.0f / G.rt_w;
    q.src[1] = -2.0f / G.rt_h;
    ID3D11DeviceContext *x = G.ctx;
    ID3D11DeviceContext_UpdateSubresource(x, (ID3D11Resource *)G.qcb, 0, NULL, &q, 0, 0);
    ID3D11DeviceContext_OMSetRenderTargets(x, 1, &G.rtv, NULL);
    UINT stride = 20, off = 0;
    ID3D11DeviceContext_IASetInputLayout(x, g_il_text);
    ID3D11DeviceContext_IASetPrimitiveTopology(x, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_IASetVertexBuffers(x, 0, 1, &vb, &stride, &off);
    int ct = cfg.text_mode == 2 && g_ps_text_ct && g_bs_text_ct;
    ID3D11DeviceContext_VSSetShader(x, g_vs_text, NULL, 0);
    int ac = dark && cfg.text_light && (ct ? g_ps_text_ct_ac != NULL : g_ps_text_ac != NULL) && text_bg_copy();
    ID3D11DeviceContext_PSSetShader(x, ct ? (ac ? g_ps_text_ct_ac : g_ps_text_ct) : (ac ? g_ps_text_ac : g_ps_text), NULL, 0);
    if (ac) ID3D11DeviceContext_PSSetShaderResources(x, 3, 1, &g_text_bg_srv);
    ID3D11Buffer *cbs[3] = { G.vcb, G.pcb, G.qcb };
    ID3D11DeviceContext_VSSetConstantBuffers(x, 0, 3, cbs);
    ID3D11DeviceContext_PSSetConstantBuffers(x, 0, 3, cbs);
    ID3D11DeviceContext_PSSetShaderResources(x, 0, 1, &srv);
    ID3D11DeviceContext_PSSetSamplers(x, 0, 1, &G.smp_point);
    float f[4] = { 0 };
    ID3D11DeviceContext_OMSetBlendState(x, ct ? g_bs_text_ct : G.bs_alpha, f, 0xffffffffu);
    ID3D11DeviceContext_OMSetDepthStencilState(x, G.dss_off, 0);
    ID3D11DeviceContext_RSSetState(x, G.rs_plain);
    D3D11_VIEWPORT vp = { 0, 0, (float)G.rt_w, (float)G.rt_h, 0, 1 };
    ID3D11DeviceContext_RSSetViewports(x, 1, &vp);
    ID3D11DeviceContext_Draw(x, n, 0);
    ID3D11ShaderResourceView *none = NULL;
    ID3D11DeviceContext_PSSetShaderResources(x, 0, 1, &none);
    if (ac) ID3D11DeviceContext_PSSetShaderResources(x, 3, 1, &none);
    /* the ring vertex buffer must be bound again for the next 3D draw */
    UINT s2 = sizeof(CVert);
    ID3D11DeviceContext_IASetVertexBuffers(x, 0, 1, &G.ring_vb, &s2, &off);
    g_rebind = 1;
}

/* clear depth (and stencil) inside a rectangle: the game protects its HUD from the 3D view by
   clearing the depth under the minimap to 0, so partial depth clears must stay partial */
static void depth_rect_clear(ID3D11DepthStencilView *dsv, const RECT *r, float z, int stencil_too, UINT8 sv)
{
    if (!dsv) return;
    if (!bs_nocolor) {
        D3D11_BLEND_DESC bd;
        memset(&bd, 0, sizeof bd);
        bd.RenderTarget[0].SrcBlend = bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bd.RenderTarget[0].DestBlend = bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
        bd.RenderTarget[0].BlendOp = bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = 0;
        ID3D11Device_CreateBlendState(G.dev, &bd, &bs_nocolor);
        for (int k = 0; k < 2; k++) {
            D3D11_DEPTH_STENCIL_DESC ds;
            memset(&ds, 0, sizeof ds);
            ds.DepthEnable = TRUE;
            ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
            ds.DepthFunc = D3D11_COMPARISON_ALWAYS;
            ds.StencilEnable = k;
            ds.StencilReadMask = ds.StencilWriteMask = 0xff;
            D3D11_DEPTH_STENCILOP_DESC op = { D3D11_STENCIL_OP_REPLACE, D3D11_STENCIL_OP_REPLACE, D3D11_STENCIL_OP_REPLACE, D3D11_COMPARISON_ALWAYS };
            ds.FrontFace = ds.BackFace = op;
            ID3D11Device_CreateDepthStencilState(G.dev, &ds, &dss_zclear[k]);
        }
    }
    QC q;
    memset(&q, 0, sizeof q);
    q.dst[0] = r->left * 2.0f / G.rt_w - 1; q.dst[1] = 1 - r->top * 2.0f / G.rt_h;
    q.dst[2] = r->right * 2.0f / G.rt_w - 1; q.dst[3] = 1 - r->bottom * 2.0f / G.rt_h;
    q.src[0] = z < 0 ? 0 : (z > 1 ? 1 : z);
    q.mode[3] = 1;
    ID3D11DeviceContext *x = G.ctx;
    ID3D11DeviceContext_UpdateSubresource(x, (ID3D11Resource *)G.qcb, 0, NULL, &q, 0, 0);
    ID3D11DeviceContext_OMSetRenderTargets(x, 0, NULL, dsv);
    ID3D11DeviceContext_IASetInputLayout(x, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(x, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11DeviceContext_VSSetShader(x, G.vs_quad, NULL, 0);
    ID3D11DeviceContext_PSSetShader(x, G.ps_quad, NULL, 0);
    ID3D11Buffer *cbs[3] = { G.vcb, G.pcb, G.qcb };
    ID3D11DeviceContext_VSSetConstantBuffers(x, 0, 3, cbs);
    ID3D11DeviceContext_PSSetConstantBuffers(x, 0, 3, cbs);
    float f[4] = { 0 };
    ID3D11DeviceContext_OMSetBlendState(x, bs_nocolor, f, 0xffffffffu);
    ID3D11DeviceContext_OMSetDepthStencilState(x, dss_zclear[stencil_too ? 1 : 0], sv);
    ID3D11DeviceContext_RSSetState(x, G.rs_plain);
    D3D11_VIEWPORT vp = { 0, 0, (float)G.rt_w, (float)G.rt_h, 0, 1 };
    ID3D11DeviceContext_RSSetViewports(x, 1, &vp);
    ID3D11DeviceContext_Draw(x, 4, 0);
    g_rebind = 1;
}

/* ================================================================== IDirect3DDevice7 */
static HRESULT WINAPI v_QueryInterface(IDirect3DDevice7 *This, REFIID iid, void **out)
{
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDirect3DDevice7)) {
        *out = This; IDirect3DDevice7_AddRef(This); return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI v_AddRef(IDirect3DDevice7 *This) { return (ULONG)InterlockedIncrement(&dev_from(This)->ref); }
/* a state block holds a reference on its textures */
static void sb_texture(SBlock *b, int st, Surf *t)
{
    if (t) IDirectDrawSurface7_AddRef((IDirectDrawSurface7 *)t);
    if (b->tex[st]) IDirectDrawSurface7_Release((IDirectDrawSurface7 *)b->tex[st]);
    b->tex[st] = t;
}
static void sb_free(SBlock *b)
{
    for (int st = 0; b && st < 8; st++) sb_texture(b, st, NULL);
    free(b);
}
static ULONG WINAPI v_Release(IDirect3DDevice7 *This)
{
    Dev *d = dev_from(This);
    LONG n = InterlockedDecrement(&d->ref);
    if (n == 0) {
        LOCK();
        if (g_dev == d) g_dev = NULL;
        for (int i = 0; i < 8; i++) if (d->tex[i]) IDirectDrawSurface7_Release((IDirectDrawSurface7 *)d->tex[i]);
        if (d->rt) IDirectDrawSurface7_Release((IDirectDrawSurface7 *)d->rt);
        for (int i = 0; i < MAX_SB; i++) sb_free(d->sb[i]);
        sb_free(d->rec);
        UNLOCK();
        free(d);
    }
    return (ULONG)(n < 0 ? 0 : n);
}

static void fill_caps(D3DDEVICEDESC7 *c, const GUID *g)
{
    memset(c, 0, sizeof *c);
    c->dwDevCaps = D3DDEVCAPS_FLOATTLVERTEX | D3DDEVCAPS_EXECUTESYSTEMMEMORY | D3DDEVCAPS_TLVERTEXSYSTEMMEMORY |
                   D3DDEVCAPS_TEXTUREVIDEOMEMORY | D3DDEVCAPS_DRAWPRIMTLVERTEX | D3DDEVCAPS_CANRENDERAFTERFLIP |
                   D3DDEVCAPS_DRAWPRIMITIVES2 | D3DDEVCAPS_DRAWPRIMITIVES2EX | D3DDEVCAPS_HWRASTERIZATION |
                   D3DDEVCAPS_TEXTURESYSTEMMEMORY | D3DDEVCAPS_CANBLTSYSTONONLOCAL | D3DDEVCAPS_HWTRANSFORMANDLIGHT;
    D3DPRIMCAPS p;
    memset(&p, 0, sizeof p);
    p.dwSize = sizeof p;
    p.dwMiscCaps = D3DPMISCCAPS_CULLCCW | D3DPMISCCAPS_CULLCW | D3DPMISCCAPS_CULLNONE | D3DPMISCCAPS_MASKZ;
    p.dwRasterCaps = D3DPRASTERCAPS_DITHER | D3DPRASTERCAPS_ZTEST | D3DPRASTERCAPS_FOGVERTEX | D3DPRASTERCAPS_FOGTABLE |
                     D3DPRASTERCAPS_MIPMAPLODBIAS | D3DPRASTERCAPS_ZBIAS | D3DPRASTERCAPS_FOGRANGE |
                     D3DPRASTERCAPS_ANISOTROPY | D3DPRASTERCAPS_WFOG | D3DPRASTERCAPS_ZFOG | D3DPRASTERCAPS_SUBPIXEL;
    p.dwZCmpCaps = p.dwAlphaCmpCaps = 0xff;
    p.dwSrcBlendCaps = p.dwDestBlendCaps = 0x1fff;
    p.dwShadeCaps = D3DPSHADECAPS_COLORGOURAUDRGB | D3DPSHADECAPS_SPECULARGOURAUDRGB | D3DPSHADECAPS_ALPHAGOURAUDBLEND |
                    D3DPSHADECAPS_FOGGOURAUD | D3DPSHADECAPS_COLORFLATRGB;
    p.dwTextureCaps = D3DPTEXTURECAPS_PERSPECTIVE | D3DPTEXTURECAPS_ALPHA | D3DPTEXTURECAPS_TRANSPARENCY |
                      D3DPTEXTURECAPS_BORDER | D3DPTEXTURECAPS_PROJECTED;
    p.dwTextureFilterCaps = D3DPTFILTERCAPS_NEAREST | D3DPTFILTERCAPS_LINEAR | D3DPTFILTERCAPS_MIPNEAREST |
                            D3DPTFILTERCAPS_MIPLINEAR | D3DPTFILTERCAPS_LINEARMIPNEAREST | D3DPTFILTERCAPS_LINEARMIPLINEAR |
                            D3DPTFILTERCAPS_MINFPOINT | D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MINFANISOTROPIC |
                            D3DPTFILTERCAPS_MIPFPOINT | D3DPTFILTERCAPS_MIPFLINEAR | D3DPTFILTERCAPS_MAGFPOINT |
                            D3DPTFILTERCAPS_MAGFLINEAR | D3DPTFILTERCAPS_MAGFANISOTROPIC;
    p.dwTextureBlendCaps = D3DPTBLENDCAPS_DECAL | D3DPTBLENDCAPS_MODULATE | D3DPTBLENDCAPS_DECALALPHA |
                           D3DPTBLENDCAPS_MODULATEALPHA | D3DPTBLENDCAPS_COPY | D3DPTBLENDCAPS_ADD;
    p.dwTextureAddressCaps = D3DPTADDRESSCAPS_WRAP | D3DPTADDRESSCAPS_MIRROR | D3DPTADDRESSCAPS_CLAMP |
                             D3DPTADDRESSCAPS_BORDER | D3DPTADDRESSCAPS_INDEPENDENTUV;
    c->dpcLineCaps = c->dpcTriCaps = p;
    c->dwDeviceRenderBitDepth = DDBD_16 | DDBD_32;
    c->dwDeviceZBufferBitDepth = DDBD_16 | DDBD_24 | DDBD_32;
    c->dwMinTextureWidth = c->dwMinTextureHeight = 1;
    c->dwMaxTextureWidth = c->dwMaxTextureHeight = 8192;
    c->dwMaxTextureRepeat = 8192;
    c->dwMaxTextureAspectRatio = 8192;
    c->dwMaxAnisotropy = 16;
    c->dvGuardBandLeft = c->dvGuardBandTop = -16384.0f;
    c->dvGuardBandRight = c->dvGuardBandBottom = 16384.0f;
    c->dwStencilCaps = 0xff;
    c->dwFVFCaps = 8 | D3DFVFCAPS_DONOTSTRIPELEMENTS;
    c->dwTextureOpCaps = D3DTEXOPCAPS_DISABLE | D3DTEXOPCAPS_SELECTARG1 | D3DTEXOPCAPS_SELECTARG2 | D3DTEXOPCAPS_MODULATE |
                         D3DTEXOPCAPS_MODULATE2X | D3DTEXOPCAPS_MODULATE4X | D3DTEXOPCAPS_ADD | D3DTEXOPCAPS_ADDSIGNED |
                         D3DTEXOPCAPS_ADDSIGNED2X | D3DTEXOPCAPS_SUBTRACT | D3DTEXOPCAPS_ADDSMOOTH |
                         D3DTEXOPCAPS_BLENDDIFFUSEALPHA | D3DTEXOPCAPS_BLENDTEXTUREALPHA | D3DTEXOPCAPS_BLENDFACTORALPHA |
                         D3DTEXOPCAPS_BLENDTEXTUREALPHAPM | D3DTEXOPCAPS_BLENDCURRENTALPHA |
                         D3DTEXOPCAPS_MODULATEALPHA_ADDCOLOR | D3DTEXOPCAPS_MODULATECOLOR_ADDALPHA |
                         D3DTEXOPCAPS_MODULATEINVALPHA_ADDCOLOR | D3DTEXOPCAPS_MODULATEINVCOLOR_ADDALPHA |
                         D3DTEXOPCAPS_DOTPRODUCT3;
    c->wMaxTextureBlendStages = 2;
    c->wMaxSimultaneousTextures = 2;
    c->dwMaxActiveLights = 8;
    c->dvMaxVertexW = 1e10f;
    c->deviceGUID = *g;
    c->wMaxUserClipPlanes = 0;
    c->wMaxVertexBlendMatrices = 0;
    c->dwVertexProcessingCaps = D3DVTXPCAPS_TEXGEN | D3DVTXPCAPS_MATERIALSOURCE7 | D3DVTXPCAPS_VERTEXFOG |
                                D3DVTXPCAPS_DIRECTIONALLIGHTS | D3DVTXPCAPS_POSITIONALLIGHTS | D3DVTXPCAPS_LOCALVIEWER;
}

static HRESULT WINAPI v_GetCaps(IDirect3DDevice7 *This, LPD3DDEVICEDESC7 c)
{
    (void)This;
    if (!c) return DDERR_INVALIDPARAMS;
    fill_caps(c, &IID_IDirect3DTnLHalDevice);
    return D3D_OK;
}

static const int tex_fmts32[] = { FMT_A8R8G8B8, FMT_X8R8G8B8 };
static const int tex_fmts_all[] = { FMT_A8R8G8B8, FMT_X8R8G8B8, FMT_R5G6B5, FMT_X1R5G5B5, FMT_A1R5G5B5, FMT_A4R4G4B4 };

static HRESULT WINAPI v_EnumTextureFormats(IDirect3DDevice7 *This, LPD3DENUMPIXELFORMATSCALLBACK cb, LPVOID ctx)
{
    (void)This;
    TRACE("Device::EnumTextureFormats");
    if (!cb) return DDERR_INVALIDPARAMS;
    const int *list = cfg.force32 ? tex_fmts32 : tex_fmts_all;
    int n = cfg.force32 ? 2 : 6;
    for (int i = 0; i < n; i++) {
        DDPIXELFORMAT pf;
        pf_from_fmt(list[i], &pf);
        if (cb(&pf, ctx) == D3DENUMRET_CANCEL) break;
    }
    return D3D_OK;
}

static HRESULT WINAPI v_BeginScene(IDirect3DDevice7 *This) { if (dump_frame_active()) ee_log("BeginScene"); if (trace_blits_now()) ee_log("[%lu] f%lu BeginScene", GetCurrentThreadId(), G.frames); dev_from(This)->in_scene = 1; return D3D_OK; }
static HRESULT WINAPI v_EndScene(IDirect3DDevice7 *This)
{
    if (dump_frame_active()) ee_log("EndScene");
    LOCK();
    shadow_flush();
    UNLOCK();
    dev_from(This)->in_scene = 0;
    return D3D_OK;
}

static HRESULT WINAPI v_GetDirect3D(IDirect3DDevice7 *This, LPDIRECT3D7 *out)
{
    Dev *d = dev_from(This);
    if (!out) return DDERR_INVALIDPARAMS;
    *out = (LPDIRECT3D7)&d->dd->d3dVtbl;
    IDirectDraw7_AddRef((IDirectDraw7 *)d->dd);
    return D3D_OK;
}

static HRESULT WINAPI v_SetRenderTarget(IDirect3DDevice7 *This, IDirectDrawSurface7 *s, DWORD f)
{
    Dev *d = dev_from(This);
    Surf *t = surf_from(s);
    (void)f;
    if (!t) return DDERR_INVALIDPARAMS;
    if (t->kind == SK_PRIMARY && t->next) t = t->next;
    if (t->kind != SK_BACK) { UNIMPL("SetRenderTarget to an off-screen surface"); return D3D_OK; }
    LOCK();
    IDirectDrawSurface7_AddRef((IDirectDrawSurface7 *)t);
    if (d->rt) IDirectDrawSurface7_Release((IDirectDrawSurface7 *)d->rt);
    d->rt = t;
    g_rebind = 1;
    UNLOCK();
    return D3D_OK;
}

static HRESULT WINAPI v_GetRenderTarget(IDirect3DDevice7 *This, IDirectDrawSurface7 **out)
{
    Dev *d = dev_from(This);
    if (!out) return DDERR_INVALIDPARAMS;
    *out = (IDirectDrawSurface7 *)d->rt;
    if (d->rt) IDirectDrawSurface7_AddRef(*out);
    return D3D_OK;
}

static HRESULT WINAPI v_Clear(IDirect3DDevice7 *This, DWORD n, LPD3DRECT rects, DWORD flags, D3DCOLOR color, D3DVALUE z, DWORD stencil)
{
    Dev *d = dev_from(This);
    TRACE("Device::Clear");
    if (dump_frame_active()) ee_log("Clear n %lu flags %lx color %08lx z %.2f rect0 %ld,%ld-%ld,%ld", n, flags, color, z,
                                    n && rects ? rects[0].x1 : 0, n && rects ? rects[0].y1 : 0, n && rects ? rects[0].x2 : 0, n && rects ? rects[0].y2 : 0);
    if (cfg.debug >= 2) {
        static char seen[40][160];
        static int ns;
        char sig[160];
        snprintf(sig, sizeof sig, "Clear n %lu flags %lx color %08lx z %.2f stencil %lu vp %lu,%lu %lux%lu rect0 %ld,%ld-%ld,%ld", n, flags, color, z, stencil,
                 d->vp.dwX, d->vp.dwY, d->vp.dwWidth, d->vp.dwHeight, n && rects ? rects[0].x1 : -1, n && rects ? rects[0].y1 : -1,
                 n && rects ? rects[0].x2 : -1, n && rects ? rects[0].y2 : -1);
        int known = 0;
        for (int i = 0; i < ns; i++) known |= !strcmp(seen[i], sig);
        if (!known && ns < 40) { strcpy(seen[ns++], sig); ee_log("%s", sig); }
    }
    if (trace_blits_now())
        ee_log("[%lu] f%lu Clear n %lu flags %lx color %08lx z %.2f vp %lu,%lu %lux%lu rect0 %ld,%ld-%ld,%ld rect1 %ld,%ld-%ld,%ld",
               GetCurrentThreadId(), G.frames, n, flags, color, z, d->vp.dwX, d->vp.dwY, d->vp.dwWidth, d->vp.dwHeight,
               n && rects ? rects[0].x1 : -1, n && rects ? rects[0].y1 : -1, n && rects ? rects[0].x2 : -1, n && rects ? rects[0].y2 : -1,
               n > 1 && rects ? rects[1].x1 : -1, n > 1 && rects ? rects[1].y1 : -1, n > 1 && rects ? rects[1].x2 : -1, n > 1 && rects ? rects[1].y2 : -1);
    LOCK();
    RECT vpr = { (LONG)d->vp.dwX, (LONG)d->vp.dwY, (LONG)(d->vp.dwX + d->vp.dwWidth), (LONG)(d->vp.dwY + d->vp.dwHeight) };
    int full = vpr.left <= 0 && vpr.top <= 0 && vpr.right >= G.rt_w && vpr.bottom >= G.rt_h;
    float col[4];
    color4(color, col);
    float c2[4] = { col[0], col[1], col[2], 1.0f };
    UINT dsf = ((flags & D3DCLEAR_ZBUFFER) ? D3D11_CLEAR_DEPTH : 0) | ((flags & D3DCLEAR_STENCIL) ? D3D11_CLEAR_STENCIL : 0);
    if ((flags & D3DCLEAR_ZBUFFER) && shadow_pending()) shadow_flush_3d();
    ID3D11RenderTargetView *crtv = active_rtv();
    if (!crtv) flags &= ~(DWORD)D3DCLEAR_TARGET;           /* the targets did not fit in video memory */
    if (!G.dsv) dsf = 0;
    if ((!n || !rects) && full) {
        if (flags & D3DCLEAR_TARGET) ID3D11DeviceContext_ClearRenderTargetView(G.ctx, crtv, c2);
        if (dsf) ID3D11DeviceContext_ClearDepthStencilView(G.ctx, G.dsv, dsf, z, (UINT8)stencil);
        if (dsf && G.ms_dsv) ID3D11DeviceContext_ClearDepthStencilView(G.ctx, G.ms_dsv, dsf, z, (UINT8)stencil);
        if (flags & D3DCLEAR_ZBUFFER) shadow_lz_clear(NULL);
    } else {
        int cnt = (n && rects) ? (int)n : 1;
        RECT full = { 0, 0, G.rt_w, G.rt_h };
        for (int i = 0; i < cnt; i++) {
            RECT r = vpr;
            if (n && rects) { RECT q = { rects[i].x1, rects[i].y1, rects[i].x2, rects[i].y2 }; IntersectRect(&r, &q, &vpr); }
            IntersectRect(&r, &r, &full);
            if (r.right <= r.left || r.bottom <= r.top) continue;
            if (flags & D3DCLEAR_TARGET) {
                ID3D11DeviceContext_OMSetRenderTargets(G.ctx, 1, &crtv, NULL);
                quad_draw(NULL, &r, NULL, 1, 1, 0, G.rt_w, G.rt_h, c2);
            }
            if (dsf) {
                if (r.left == 0 && r.top == 0 && r.right == G.rt_w && r.bottom == G.rt_h) {
                    ID3D11DeviceContext_ClearDepthStencilView(G.ctx, G.dsv, dsf, z, (UINT8)stencil);
                    if (G.ms_dsv) ID3D11DeviceContext_ClearDepthStencilView(G.ctx, G.ms_dsv, dsf, z, (UINT8)stencil);
                } else {
                    depth_rect_clear(G.dsv, &r, z, (flags & D3DCLEAR_STENCIL) != 0, (UINT8)stencil);
                    if (G.ms_dsv) depth_rect_clear(G.ms_dsv, &r, z, (flags & D3DCLEAR_STENCIL) != 0, (UINT8)stencil);
                    RECT e;
                    if ((flags & D3DCLEAR_ZBUFFER) && z <= 0.0f && hud_protect_clear(&r, &e) && IntersectRect(&e, &e, &vpr)) {
                        depth_rect_clear(G.dsv, &e, z, 0, 0);       /* the rest of the EE+ panel (hud.c) */
                        if (G.ms_dsv) depth_rect_clear(G.ms_dsv, &e, z, 0, 0);
                        shadow_lz_clear(&e);
                    }
                }
                if (flags & D3DCLEAR_ZBUFFER) shadow_lz_clear(&r);
            }
        }
        g_rebind = 1;
    }
    UNLOCK();
    return D3D_OK;
}

static int tr_index(D3DTRANSFORMSTATETYPE t)
{
    if (t == D3DTRANSFORMSTATE_WORLD) return 0;
    if (t == D3DTRANSFORMSTATE_VIEW) return 1;
    if (t == D3DTRANSFORMSTATE_PROJECTION) return 2;
    if (t >= D3DTRANSFORMSTATE_TEXTURE0 && t <= D3DTRANSFORMSTATE_TEXTURE7) return 16 + (t - D3DTRANSFORMSTATE_TEXTURE0);
    if ((int)t == 256) return 0;                           /* D3DTRANSFORMSTATE_WORLD (DX7 alias) */
    return -1;
}

static HRESULT WINAPI v_SetTransform(IDirect3DDevice7 *This, D3DTRANSFORMSTATETYPE t, LPD3DMATRIX m)
{
    Dev *d = dev_from(This);
    int i = tr_index(t);
    if (i < 0 || !m) return DDERR_INVALIDPARAMS;
    LOCK();
    if (d->recording && d->rec) { d->rec->tr_mask[i] = 1; d->rec->tr[i] = *m; }
    else { d->tr[i] = *m; d->vs_dirty = 1; }
    UNLOCK();
    return D3D_OK;
}

static HRESULT WINAPI v_GetTransform(IDirect3DDevice7 *This, D3DTRANSFORMSTATETYPE t, LPD3DMATRIX m)
{
    Dev *d = dev_from(This);
    int i = tr_index(t);
    if (i < 0 || !m) return DDERR_INVALIDPARAMS;
    *m = d->tr[i];
    return D3D_OK;
}

static HRESULT WINAPI v_MultiplyTransform(IDirect3DDevice7 *This, D3DTRANSFORMSTATETYPE t, LPD3DMATRIX m)
{
    Dev *d = dev_from(This);
    int i = tr_index(t);
    if (i < 0 || !m) return DDERR_INVALIDPARAMS;
    LOCK();
    mat_mul(m, &d->tr[i], &d->tr[i]);
    d->vs_dirty = 1;
    UNLOCK();
    return D3D_OK;
}

static HRESULT WINAPI v_SetViewport(IDirect3DDevice7 *This, LPD3DVIEWPORT7 v)
{
    Dev *d = dev_from(This);
    if (!v) return DDERR_INVALIDPARAMS;
    LOCK();
    if (d->recording && d->rec) { d->rec->vp_set = 1; d->rec->vp = *v; }
    else { d->vp = *v; d->vs_dirty = 1; }
    UNLOCK();
    return D3D_OK;
}
static HRESULT WINAPI v_GetViewport(IDirect3DDevice7 *This, LPD3DVIEWPORT7 v) { if (!v) return DDERR_INVALIDPARAMS; *v = dev_from(This)->vp; return D3D_OK; }

static HRESULT WINAPI v_SetMaterial(IDirect3DDevice7 *This, LPD3DMATERIAL7 m)
{
    Dev *d = dev_from(This);
    if (!m) return DDERR_INVALIDPARAMS;
    LOCK();
    D3DMATERIAL7 c = *m;
    if (cfg.specular && c.specular.r + c.specular.g + c.specular.b < 0.01f) {
        c.specular.r = c.specular.g = c.specular.b = 0.35f;
        c.power = cfg.spec_power;
    }
    if (d->recording && d->rec) { d->rec->mat_set = 1; d->rec->mat = c; }
    else { d->mat = c; d->vs_dirty = 1; }
    UNLOCK();
    return D3D_OK;
}
static HRESULT WINAPI v_GetMaterial(IDirect3DDevice7 *This, LPD3DMATERIAL7 m) { if (!m) return DDERR_INVALIDPARAMS; *m = dev_from(This)->mat; return D3D_OK; }

static HRESULT WINAPI v_SetLight(IDirect3DDevice7 *This, DWORD i, LPD3DLIGHT7 l)
{
    Dev *d = dev_from(This);
    if (!l || i >= MAX_LIGHTS) return DDERR_INVALIDPARAMS;
    LOCK();
    d->light[i] = *l;
    d->light_set[i] = 1;
    d->vs_dirty = 1;
    UNLOCK();
    return D3D_OK;
}
static HRESULT WINAPI v_GetLight(IDirect3DDevice7 *This, DWORD i, LPD3DLIGHT7 l)
{
    Dev *d = dev_from(This);
    if (!l || i >= MAX_LIGHTS || !d->light_set[i]) return DDERR_INVALIDPARAMS;
    *l = d->light[i];
    return D3D_OK;
}

static HRESULT WINAPI v_SetRenderState(IDirect3DDevice7 *This, D3DRENDERSTATETYPE s, DWORD v)
{
    Dev *d = dev_from(This);
    if ((unsigned)s >= 256) return DDERR_INVALIDPARAMS;
    LOCK();
    if (d->recording && d->rec) { d->rec->rs_mask[s] = 1; d->rec->rs[s] = v; }
    else if (d->rs[s] != v) {
        d->rs[s] = v;
        if (vs_reads_state(s)) d->vs_dirty = 1;
    }
    UNLOCK();
    return D3D_OK;
}
static HRESULT WINAPI v_GetRenderState(IDirect3DDevice7 *This, D3DRENDERSTATETYPE s, LPDWORD v)
{
    if ((unsigned)s >= 256 || !v) return DDERR_INVALIDPARAMS;
    *v = dev_from(This)->rs[s];
    return D3D_OK;
}

/* ---- state blocks */
static HRESULT WINAPI v_BeginStateBlock(IDirect3DDevice7 *This)
{
    Dev *d = dev_from(This);
    TRACE("Device::BeginStateBlock");
    LOCK();
    sb_free(d->rec);
    d->rec = calloc(1, sizeof(SBlock));
    d->recording = d->rec != NULL;
    UNLOCK();
    return d->rec ? D3D_OK : DDERR_OUTOFMEMORY;
}
static HRESULT WINAPI v_EndStateBlock(IDirect3DDevice7 *This, LPDWORD h)
{
    Dev *d = dev_from(This);
    if (!h) return DDERR_INVALIDPARAMS;
    LOCK();
    d->recording = 0;
    int i;
    for (i = 1; i < MAX_SB && d->sb[i]; i++) {}
    if (i == MAX_SB || !d->rec) { UNLOCK(); return DDERR_OUTOFMEMORY; }
    d->rec->used = 1;
    d->sb[i] = d->rec;
    d->rec = NULL;
    *h = (DWORD)i;
    UNLOCK();
    return D3D_OK;
}
static HRESULT WINAPI v_SetTexture(IDirect3DDevice7 *This, DWORD st, IDirectDrawSurface7 *s);
static HRESULT WINAPI v_SetTextureStageState(IDirect3DDevice7 *This, DWORD st, D3DTEXTURESTAGESTATETYPE t, DWORD v);
static HRESULT WINAPI v_ApplyStateBlock(IDirect3DDevice7 *This, DWORD h)
{
    Dev *d = dev_from(This);
    if (h >= MAX_SB || !d->sb[h]) return D3DERR_INVALIDSTATEBLOCK;
    SBlock *b = d->sb[h];
    for (int i = 0; i < 256; i++) if (b->rs_mask[i]) v_SetRenderState(This, (D3DRENDERSTATETYPE)i, b->rs[i]);
    for (int s = 0; s < 8; s++) for (int i = 0; i < 32; i++) if (b->tss_mask[s][i]) v_SetTextureStageState(This, (DWORD)s, (D3DTEXTURESTAGESTATETYPE)i, b->tss[s][i]);
    for (int s = 0; s < 8; s++) if (b->tex_mask[s]) v_SetTexture(This, (DWORD)s, (IDirectDrawSurface7 *)b->tex[s]);
    LOCK();
    for (int i = 0; i < 24; i++) if (b->tr_mask[i]) d->tr[i] = b->tr[i];
    if (b->vp_set) d->vp = b->vp;
    if (b->mat_set) d->mat = b->mat;
    d->vs_dirty = 1;
    UNLOCK();
    return D3D_OK;
}
static HRESULT WINAPI v_CaptureStateBlock(IDirect3DDevice7 *This, DWORD h)
{
    Dev *d = dev_from(This);
    if (h >= MAX_SB || !d->sb[h]) return D3DERR_INVALIDSTATEBLOCK;
    SBlock *b = d->sb[h];
    LOCK();
    for (int i = 0; i < 256; i++) if (b->rs_mask[i]) b->rs[i] = d->rs[i];
    for (int s = 0; s < 8; s++) for (int i = 0; i < 32; i++) if (b->tss_mask[s][i]) b->tss[s][i] = d->tss[s][i];
    for (int s = 0; s < 8; s++) if (b->tex_mask[s]) sb_texture(b, s, d->tex[s]);
    for (int i = 0; i < 24; i++) if (b->tr_mask[i]) b->tr[i] = d->tr[i];
    if (b->vp_set) b->vp = d->vp;
    if (b->mat_set) b->mat = d->mat;
    UNLOCK();
    return D3D_OK;
}
static HRESULT WINAPI v_DeleteStateBlock(IDirect3DDevice7 *This, DWORD h)
{
    Dev *d = dev_from(This);
    if (h >= MAX_SB || !d->sb[h]) return D3DERR_INVALIDSTATEBLOCK;
    LOCK();
    sb_free(d->sb[h]);
    d->sb[h] = NULL;
    UNLOCK();
    return D3D_OK;
}
static HRESULT WINAPI v_CreateStateBlock(IDirect3DDevice7 *This, D3DSTATEBLOCKTYPE t, LPDWORD h)
{
    Dev *d = dev_from(This);
    (void)t;
    if (!h) return DDERR_INVALIDPARAMS;
    LOCK();
    int i;
    for (i = 1; i < MAX_SB && d->sb[i]; i++) {}
    if (i == MAX_SB) { UNLOCK(); return DDERR_OUTOFMEMORY; }
    SBlock *b = calloc(1, sizeof *b);
    if (!b) { UNLOCK(); return DDERR_OUTOFMEMORY; }
    b->used = 1;
    memset(b->rs_mask, 1, sizeof b->rs_mask);
    memset(b->tss_mask, 1, sizeof b->tss_mask);
    memset(b->tr_mask, 1, sizeof b->tr_mask);
    memset(b->tex_mask, 1, sizeof b->tex_mask);
    b->vp_set = b->mat_set = 1;
    d->sb[i] = b;
    *h = (DWORD)i;
    UNLOCK();
    v_CaptureStateBlock(This, (DWORD)i);
    return D3D_OK;
}

static HRESULT WINAPI v_PreLoad(IDirect3DDevice7 *This, IDirectDrawSurface7 *s)
{
    (void)This;
    LOCK();
    surf_upload(surf_from(s));
    UNLOCK();
    return D3D_OK;
}

/* ---- drawing */
static HRESULT WINAPI v_DrawPrimitive(IDirect3DDevice7 *This, D3DPRIMITIVETYPE pt, DWORD fvf, LPVOID v, DWORD n, DWORD f)
{
    (void)f;
    TRACE("Device::DrawPrimitive");
    LOCK();
    draw(dev_from(This), pt, fvf, v, 0, (int)n, NULL, 0);
    UNLOCK();
    return D3D_OK;
}

static HRESULT WINAPI v_DrawIndexedPrimitive(IDirect3DDevice7 *This, D3DPRIMITIVETYPE pt, DWORD fvf, LPVOID v, DWORD nv,
                                             LPWORD idx, DWORD ni, DWORD f)
{
    (void)f;
    TRACE("Device::DrawIndexedPrimitive");
    LOCK();
    draw(dev_from(This), pt, fvf, v, 0, (int)nv, idx, (int)ni);
    UNLOCK();
    return D3D_OK;
}

static HRESULT WINAPI v_SetClipStatus(IDirect3DDevice7 *This, LPD3DCLIPSTATUS c) { (void)This; (void)c; return D3D_OK; }
static HRESULT WINAPI v_GetClipStatus(IDirect3DDevice7 *This, LPD3DCLIPSTATUS c) { (void)This; if (c) memset(c, 0, sizeof *c); return D3D_OK; }

static int strided_to_flat(DWORD fvf, LPD3DDRAWPRIMITIVESTRIDEDDATA s, int n, BYTE **out, int *stride)
{
    Layout L;
    fvf_layout(fvf, &L);
    BYTE *buf = malloc((size_t)L.stride * n + 16);
    if (!buf) return 0;
    for (int i = 0; i < n; i++) {
        BYTE *o = buf + (size_t)i * L.stride;
        memcpy(o, (BYTE *)s->position.lpvData + (size_t)i * s->position.dwStride, (size_t)L.posn * 4);
        if (L.nrm >= 0) memcpy(o + L.nrm, (BYTE *)s->normal.lpvData + (size_t)i * s->normal.dwStride, 12);
        if (L.dif >= 0) memcpy(o + L.dif, (BYTE *)s->diffuse.lpvData + (size_t)i * s->diffuse.dwStride, 4);
        if (L.spc >= 0) memcpy(o + L.spc, (BYTE *)s->specular.lpvData + (size_t)i * s->specular.dwStride, 4);
        for (int t = 0; t < L.ntex && t < D3DDP_MAXTEXCOORD; t++)
            memcpy(o + L.tex[t], (BYTE *)s->textureCoords[t].lpvData + (size_t)i * s->textureCoords[t].dwStride, (size_t)L.tsz[t] * 4);
    }
    *out = buf;
    *stride = L.stride;
    return 1;
}

static HRESULT WINAPI v_DrawPrimitiveStrided(IDirect3DDevice7 *This, D3DPRIMITIVETYPE pt, DWORD fvf,
                                             LPD3DDRAWPRIMITIVESTRIDEDDATA s, DWORD n, DWORD f)
{
    (void)f;
    TRACE("Device::DrawPrimitiveStrided");
    if (!s || !n) return D3D_OK;
    BYTE *buf; int st;
    LOCK();
    if (!strided_to_flat(fvf, s, (int)n, &buf, &st)) { UNLOCK(); return DDERR_OUTOFMEMORY; }
    draw(dev_from(This), pt, fvf, buf, st, (int)n, NULL, 0);
    UNLOCK();
    free(buf);
    return D3D_OK;
}

static HRESULT WINAPI v_DrawIndexedPrimitiveStrided(IDirect3DDevice7 *This, D3DPRIMITIVETYPE pt, DWORD fvf,
                                                    LPD3DDRAWPRIMITIVESTRIDEDDATA s, DWORD nv, LPWORD idx, DWORD ni, DWORD f)
{
    (void)f;
    TRACE("Device::DrawIndexedPrimitiveStrided");
    if (!s || !nv) return D3D_OK;
    BYTE *buf; int st;
    LOCK();
    if (!strided_to_flat(fvf, s, (int)nv, &buf, &st)) { UNLOCK(); return DDERR_OUTOFMEMORY; }
    draw(dev_from(This), pt, fvf, buf, st, (int)nv, idx, (int)ni);
    UNLOCK();
    free(buf);
    return D3D_OK;
}

static HRESULT WINAPI v_DrawPrimitiveVB(IDirect3DDevice7 *This, D3DPRIMITIVETYPE pt, LPDIRECT3DVERTEXBUFFER7 vb, DWORD start, DWORD n, DWORD f)
{
    VBuf *b = (VBuf *)vb;
    (void)f;
    TRACE("Device::DrawPrimitiveVB");
    if (!b || start + n > b->count) return DDERR_INVALIDPARAMS;
    LOCK();
    draw(dev_from(This), pt, b->fvf, b->mem + (size_t)start * b->stride, (int)b->stride, (int)n, NULL, 0);
    UNLOCK();
    return D3D_OK;
}

static HRESULT WINAPI v_DrawIndexedPrimitiveVB(IDirect3DDevice7 *This, D3DPRIMITIVETYPE pt, LPDIRECT3DVERTEXBUFFER7 vb, DWORD start,
                                               DWORD nv, LPWORD idx, DWORD ni, DWORD f)
{
    VBuf *b = (VBuf *)vb;
    (void)f;
    TRACE("Device::DrawIndexedPrimitiveVB");
    if (!b || start + nv > b->count) return DDERR_INVALIDPARAMS;
    LOCK();
    draw(dev_from(This), pt, b->fvf, b->mem + (size_t)start * b->stride, (int)b->stride, (int)nv, idx, (int)ni);
    UNLOCK();
    return D3D_OK;
}

static HRESULT WINAPI v_ComputeSphereVisibility(IDirect3DDevice7 *This, LPD3DVECTOR c, LPD3DVALUE r, DWORD n, DWORD f, LPDWORD out)
{
    Dev *d = dev_from(This);
    (void)f;
    TRACE("Device::ComputeSphereVisibility");
    if (!c || !r || !out) return DDERR_INVALIDPARAMS;
    D3DMATRIX vp, m;
    mat_mul(&d->tr[1], &d->tr[2], &vp);
    mat_mul(&d->tr[0], &vp, &m);
    /* frustum planes from the combined matrix (row vectors): left, right, top, bottom, front, back */
    float P[6][4];
    for (int k = 0; k < 4; k++) {
        float c1 = (&m._11)[k * 4 + 0], c2 = (&m._11)[k * 4 + 1], c3 = (&m._11)[k * 4 + 2], c4 = (&m._11)[k * 4 + 3];
        P[0][k] = c4 + c1; P[1][k] = c4 - c1; P[2][k] = c4 - c2; P[3][k] = c4 + c2; P[4][k] = c3; P[5][k] = c4 - c3;
    }
    for (int p = 0; p < 6; p++) {
        float l = sqrtf(P[p][0] * P[p][0] + P[p][1] * P[p][1] + P[p][2] * P[p][2]);
        if (l > 1e-20f) for (int k = 0; k < 4; k++) P[p][k] /= l;
    }
    for (DWORD i = 0; i < n; i++) {
        DWORD res = 0;
        for (int p = 0; p < 6; p++) {
            float dist = P[p][0] * c[i].x + P[p][1] * c[i].y + P[p][2] * c[i].z + P[p][3];
            if (dist < -r[i]) res |= (1u << p) | (0x1000u << p);
            else if (dist < r[i]) res |= 1u << p;
        }
        out[i] = res;
    }
    return D3D_OK;
}

static HRESULT WINAPI v_GetTexture(IDirect3DDevice7 *This, DWORD st, IDirectDrawSurface7 **out)
{
    Dev *d = dev_from(This);
    if (st >= 8 || !out) return DDERR_INVALIDPARAMS;
    *out = (IDirectDrawSurface7 *)d->tex[st];
    if (*out) IDirectDrawSurface7_AddRef(*out);
    return D3D_OK;
}

static HRESULT WINAPI v_SetTexture(IDirect3DDevice7 *This, DWORD st, IDirectDrawSurface7 *s)
{
    Dev *d = dev_from(This);
    if (st >= 8) return DDERR_INVALIDPARAMS;
    Surf *t = surf_from(s);
    LOCK();
    if (d->recording && d->rec) { d->rec->tex_mask[st] = 1; sb_texture(d->rec, (int)st, t); UNLOCK(); return D3D_OK; }
    if (t == d->tex[st]) { UNLOCK(); return D3D_OK; }
    if (t) IDirectDrawSurface7_AddRef(s);
    if (d->tex[st]) IDirectDrawSurface7_Release((IDirectDrawSurface7 *)d->tex[st]);
    d->tex[st] = t;
    if (t && t->kind != SK_TEX) UNIMPL("SetTexture with a non-texture surface");
    UNLOCK();
    return D3D_OK;
}

static HRESULT WINAPI v_GetTextureStageState(IDirect3DDevice7 *This, DWORD st, D3DTEXTURESTAGESTATETYPE t, LPDWORD v)
{
    if (st >= 8 || (unsigned)t >= 32 || !v) return DDERR_INVALIDPARAMS;
    *v = dev_from(This)->tss[st][t];
    return D3D_OK;
}

static HRESULT WINAPI v_SetTextureStageState(IDirect3DDevice7 *This, DWORD st, D3DTEXTURESTAGESTATETYPE t, DWORD v)
{
    Dev *d = dev_from(This);
    if (st >= 8 || (unsigned)t >= 32) return DDERR_INVALIDPARAMS;
    LOCK();
    if (d->recording && d->rec) { d->rec->tss_mask[st][t] = 1; d->rec->tss[st][t] = v; }
    else {
        if (t == D3DTSS_ADDRESS) { d->tss[st][D3DTSS_ADDRESSU] = d->tss[st][D3DTSS_ADDRESSV] = v; }
        d->tss[st][t] = v;
        if (t == D3DTSS_TEXCOORDINDEX || t == D3DTSS_TEXTURETRANSFORMFLAGS) d->vs_dirty = 1;
    }
    UNLOCK();
    return D3D_OK;
}

static HRESULT WINAPI v_ValidateDevice(IDirect3DDevice7 *This, LPDWORD n) { (void)This; if (n) *n = 1; return D3D_OK; }

static HRESULT WINAPI v_Load(IDirect3DDevice7 *This, IDirectDrawSurface7 *dst, LPPOINT pt, IDirectDrawSurface7 *src, LPRECT r, DWORD f)
{
    Surf *d = surf_from(dst), *s = surf_from(src);
    (void)This; (void)pt; (void)r; (void)f;
    TRACE("Device::Load");
    if (!d || !s) return DDERR_INVALIDPARAMS;
    LOCK();
    for (Surf *a = d->root, *b = s->root; a && b; a = a->next, b = b->next) {
        if (!b->mem || !a->mem) continue;
        int w = a->w < b->w ? a->w : b->w, h = a->h < b->h ? a->h : b->h;
        DWORD *row = malloc((size_t)w * 4);
        for (int y = 0; y < h && row; y++) {
            convert_row_to_bgra(b->fmt, b->mem + (size_t)y * b->pitch, row, w, NULL);
            convert_row_from_bgra(a->fmt, row, a->mem + (size_t)y * a->pitch, w);
        }
        free(row);
        a->dirty = 1;
    }
    if (s->root->has_ckey) for (Surf *a = d->root; a; a = a->next) { a->has_ckey = 1; a->ckey_lo = s->root->ckey_lo; a->ckey_hi = s->root->ckey_hi; }
    UNLOCK();
    return D3D_OK;
}

static HRESULT WINAPI v_LightEnable(IDirect3DDevice7 *This, DWORD i, BOOL on)
{
    Dev *d = dev_from(This);
    if (i >= MAX_LIGHTS) return DDERR_INVALIDPARAMS;
    LOCK();
    if (!d->light_set[i]) {
        memset(&d->light[i], 0, sizeof d->light[i]);
        d->light[i].dltType = D3DLIGHT_DIRECTIONAL;
        d->light[i].dcvDiffuse.r = d->light[i].dcvDiffuse.g = d->light[i].dcvDiffuse.b = 1.0f;
        d->light[i].dvDirection.z = 1.0f;
        d->light_set[i] = 1;
    }
    d->light_on[i] = on ? 1 : 0;
    d->vs_dirty = 1;
    UNLOCK();
    return D3D_OK;
}
static HRESULT WINAPI v_GetLightEnable(IDirect3DDevice7 *This, DWORD i, BOOL *on)
{
    if (i >= MAX_LIGHTS || !on) return DDERR_INVALIDPARAMS;
    *on = dev_from(This)->light_on[i];
    return D3D_OK;
}
static HRESULT WINAPI v_SetClipPlane(IDirect3DDevice7 *This, DWORD i, D3DVALUE *p) { (void)This; (void)i; (void)p; UNIMPL("SetClipPlane"); return D3D_OK; }
static HRESULT WINAPI v_GetClipPlane(IDirect3DDevice7 *This, DWORD i, D3DVALUE *p) { (void)This; (void)i; if (p) memset(p, 0, 16); return D3D_OK; }
static HRESULT WINAPI v_GetInfo(IDirect3DDevice7 *This, DWORD id, LPVOID p, DWORD n) { (void)This; (void)id; (void)p; (void)n; return S_FALSE; }

static IDirect3DDevice7Vtbl dev_vtbl = {
    v_QueryInterface, v_AddRef, v_Release, v_GetCaps, v_EnumTextureFormats, v_BeginScene, v_EndScene, v_GetDirect3D,
    v_SetRenderTarget, v_GetRenderTarget, v_Clear, v_SetTransform, v_GetTransform, v_SetViewport, v_MultiplyTransform,
    v_GetViewport, v_SetMaterial, v_GetMaterial, v_SetLight, v_GetLight, v_SetRenderState, v_GetRenderState,
    v_BeginStateBlock, v_EndStateBlock, v_PreLoad, v_DrawPrimitive, v_DrawIndexedPrimitive, v_SetClipStatus,
    v_GetClipStatus, v_DrawPrimitiveStrided, v_DrawIndexedPrimitiveStrided, v_DrawPrimitiveVB, v_DrawIndexedPrimitiveVB,
    v_ComputeSphereVisibility, v_GetTexture, v_SetTexture, v_GetTextureStageState, v_SetTextureStageState,
    v_ValidateDevice, v_ApplyStateBlock, v_CaptureStateBlock, v_DeleteStateBlock, v_CreateStateBlock, v_Load,
    v_LightEnable, v_GetLightEnable, v_SetClipPlane, v_GetClipPlane, v_GetInfo
};

/* ================================================================== vertex buffers */
static HRESULT WINAPI b_QueryInterface(IDirect3DVertexBuffer7 *This, REFIID iid, void **out)
{
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IDirect3DVertexBuffer7)) {
        *out = This; IDirect3DVertexBuffer7_AddRef(This); return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI b_AddRef(IDirect3DVertexBuffer7 *This) { return (ULONG)InterlockedIncrement(&((VBuf *)This)->ref); }
static ULONG WINAPI b_Release(IDirect3DVertexBuffer7 *This)
{
    VBuf *b = (VBuf *)This;
    LONG n = InterlockedDecrement(&b->ref);
    if (!n) { free(b->mem); free(b); }
    return (ULONG)(n < 0 ? 0 : n);
}
static HRESULT WINAPI b_Lock(IDirect3DVertexBuffer7 *This, DWORD f, LPVOID *p, LPDWORD size)
{
    VBuf *b = (VBuf *)This;
    (void)f;
    if (!p) return DDERR_INVALIDPARAMS;
    *p = b->mem;
    if (size) *size = b->count * b->stride;
    b->locked++;
    return D3D_OK;
}
static HRESULT WINAPI b_Unlock(IDirect3DVertexBuffer7 *This) { VBuf *b = (VBuf *)This; if (b->locked) b->locked--; return D3D_OK; }

static HRESULT WINAPI b_ProcessVertices(IDirect3DVertexBuffer7 *This, DWORD op, DWORD di, DWORD n, LPDIRECT3DVERTEXBUFFER7 src,
                                        DWORD si, LPDIRECT3DDEVICE7 dev, DWORD f)
{
    VBuf *dst = (VBuf *)This, *s = (VBuf *)src;
    Dev *d = dev_from(dev);
    (void)f;
    TRACE("VertexBuffer::ProcessVertices");
    if (!s || !d || di + n > dst->count || si + n > s->count) return DDERR_INVALIDPARAMS;
    Layout Ls, Ld;
    fvf_layout(s->fvf, &Ls);
    fvf_layout(dst->fvf, &Ld);
    D3DMATRIX wv, m;
    mat_mul(&d->tr[0], &d->tr[1], &wv);
    mat_mul(&wv, &d->tr[2], &m);
    float vx = (float)d->vp.dwX, vy = (float)d->vp.dwY, vw = (float)d->vp.dwWidth, vh = (float)d->vp.dwHeight;
    for (DWORD i = 0; i < n; i++) {
        const BYTE *a = s->mem + (size_t)(si + i) * s->stride;
        BYTE *b = dst->mem + (size_t)(di + i) * dst->stride;
        const float *p = (const float *)a;
        float x = p[0], y = p[1], z = p[2];
        float cx = x * m._11 + y * m._21 + z * m._31 + m._41, cy = x * m._12 + y * m._22 + z * m._32 + m._42;
        float cz = x * m._13 + y * m._23 + z * m._33 + m._43, cw = x * m._14 + y * m._24 + z * m._34 + m._44;
        float *o = (float *)b;
        if (Ld.posn == 4 && (op & D3DVOP_TRANSFORM)) {
            float rhw = fabsf(cw) > 1e-20f ? 1.0f / cw : 1.0f;
            o[0] = vx + (cx * rhw + 1) * 0.5f * vw;
            o[1] = vy + (1 - cy * rhw) * 0.5f * vh;
            o[2] = d->vp.dvMinZ + cz * rhw * (d->vp.dvMaxZ - d->vp.dvMinZ);
            o[3] = rhw;
        } else memcpy(o, p, 12);
        if (Ld.dif >= 0) *(DWORD *)(b + Ld.dif) = Ls.dif >= 0 ? *(const DWORD *)(a + Ls.dif) : 0xffffffffu;
        if (Ld.spc >= 0) *(DWORD *)(b + Ld.spc) = Ls.spc >= 0 ? *(const DWORD *)(a + Ls.spc) : 0xff000000u;
        for (int t = 0; t < Ld.ntex; t++)
            if (t < Ls.ntex) memcpy(b + Ld.tex[t], a + Ls.tex[t], (size_t)(Ld.tsz[t] < Ls.tsz[t] ? Ld.tsz[t] : Ls.tsz[t]) * 4);
    }
    return D3D_OK;
}
static HRESULT WINAPI b_GetVertexBufferDesc(IDirect3DVertexBuffer7 *This, LPD3DVERTEXBUFFERDESC d)
{
    VBuf *b = (VBuf *)This;
    if (!d) return DDERR_INVALIDPARAMS;
    d->dwSize = sizeof *d;
    d->dwCaps = b->caps;
    d->dwFVF = b->fvf;
    d->dwNumVertices = b->count;
    return D3D_OK;
}
static HRESULT WINAPI b_Optimize(IDirect3DVertexBuffer7 *This, LPDIRECT3DDEVICE7 d, DWORD f) { (void)This; (void)d; (void)f; return D3D_OK; }
static HRESULT WINAPI b_ProcessVerticesStrided(IDirect3DVertexBuffer7 *This, DWORD op, DWORD di, DWORD n, LPD3DDRAWPRIMITIVESTRIDEDDATA s,
                                               DWORD fvf, LPDIRECT3DDEVICE7 dev, DWORD f)
{ (void)This; (void)op; (void)di; (void)n; (void)s; (void)fvf; (void)dev; (void)f; UNIMPL("ProcessVerticesStrided"); return D3D_OK; }

static IDirect3DVertexBuffer7Vtbl vb_vtbl = {
    b_QueryInterface, b_AddRef, b_Release, b_Lock, b_Unlock, b_ProcessVertices, b_GetVertexBufferDesc, b_Optimize,
    b_ProcessVerticesStrided
};

/* ================================================================== IDirect3D7 */
#define D3D_THIS DDraw *dd = DDRAW_OF_D3D(This)

static HRESULT WINAPI t_QueryInterface(IDirect3D7 *This, REFIID iid, void **out)
{
    D3D_THIS;
    return IDirectDraw7_QueryInterface((IDirectDraw7 *)dd, iid, out);
}
static ULONG WINAPI t_AddRef(IDirect3D7 *This) { D3D_THIS; return IDirectDraw7_AddRef((IDirectDraw7 *)dd); }
static ULONG WINAPI t_Release(IDirect3D7 *This) { D3D_THIS; return IDirectDraw7_Release((IDirectDraw7 *)dd); }

static HRESULT WINAPI t_EnumDevices(IDirect3D7 *This, LPD3DENUMDEVICESCALLBACK7 cb, LPVOID ctx)
{
    (void)This;
    TRACE("Direct3D::EnumDevices");
    if (!cb) return DDERR_INVALIDPARAMS;
    D3DDEVICEDESC7 c;
    fill_caps(&c, &IID_IDirect3DRGBDevice);
    c.dwDevCaps &= ~(D3DDEVCAPS_HWRASTERIZATION | D3DDEVCAPS_HWTRANSFORMANDLIGHT);
    if (cb("Microsoft Direct3D RGB Software Emulation", "RGB Emulation", &c, ctx) == D3DENUMRET_CANCEL) return D3D_OK;
    fill_caps(&c, &IID_IDirect3DHALDevice);
    c.dwDevCaps &= ~D3DDEVCAPS_HWTRANSFORMANDLIGHT;
    if (cb("Microsoft Direct3D Hardware acceleration through Direct3D HAL", "Direct3D HAL", &c, ctx) == D3DENUMRET_CANCEL) return D3D_OK;
    fill_caps(&c, &IID_IDirect3DTnLHalDevice);
    cb("Microsoft Direct3D Hardware Transform and Lighting acceleration capable device", "Direct3D T&L HAL", &c, ctx);
    return D3D_OK;
}

static HRESULT WINAPI t_CreateDevice(IDirect3D7 *This, REFCLSID cls, LPDIRECTDRAWSURFACE7 rt, LPDIRECT3DDEVICE7 *out)
{
    D3D_THIS;
    (void)cls;
    if (!out) return DDERR_INVALIDPARAMS;
    Surf *t = surf_from(rt);
    if (t && t->kind == SK_PRIMARY && t->next) t = t->next;
    LOCK();
    Dev *d = calloc(1, sizeof *d);
    if (!d) { UNLOCK(); return DDERR_OUTOFMEMORY; }
    d->lpVtbl = &dev_vtbl;
    d->ref = 1;
    d->dd = dd;
    d->rt = t;
    if (t) IDirectDrawSurface7_AddRef((IDirectDrawSurface7 *)t);
    set_defaults(d);
    g_dev = d;
    g_rebind = 1;
    UNLOCK();
    *out = (LPDIRECT3DDEVICE7)d;
    ee_log("Direct3D device created (render target %dx%d, z-buffer %s)", G.rt_w, G.rt_h, t && t->zbuf ? "yes" : "no");
    return D3D_OK;
}

static HRESULT WINAPI t_CreateVertexBuffer(IDirect3D7 *This, LPD3DVERTEXBUFFERDESC desc, LPDIRECT3DVERTEXBUFFER7 *out, DWORD f)
{
    (void)This; (void)f;
    if (!desc || !out) return DDERR_INVALIDPARAMS;
    Layout L;
    fvf_layout(desc->dwFVF, &L);
    VBuf *b = calloc(1, sizeof *b);
    if (!b) return DDERR_OUTOFMEMORY;
    b->lpVtbl = &vb_vtbl;
    b->ref = 1;
    b->fvf = desc->dwFVF;
    b->count = desc->dwNumVertices;
    b->stride = (DWORD)L.stride;
    b->caps = desc->dwCaps;
    b->mem = calloc(1, (size_t)b->count * b->stride + 16);
    if (!b->mem) { free(b); return DDERR_OUTOFMEMORY; }
    *out = (LPDIRECT3DVERTEXBUFFER7)b;
    return D3D_OK;
}

static HRESULT WINAPI t_EnumZBufferFormats(IDirect3D7 *This, REFCLSID cls, LPD3DENUMPIXELFORMATSCALLBACK cb, LPVOID ctx)
{
    (void)This; (void)cls;
    if (!cb) return DDERR_INVALIDPARAMS;
    DDPIXELFORMAT pf;
    pf_from_fmt(FMT_Z16, &pf);
    if (cb(&pf, ctx) == D3DENUMRET_CANCEL) return D3D_OK;
    memset(&pf, 0, sizeof pf);
    pf.dwSize = sizeof pf; pf.dwFlags = DDPF_ZBUFFER; pf.dwZBufferBitDepth = 32; pf.dwZBitMask = 0xffffff00u;
    if (cb(&pf, ctx) == D3DENUMRET_CANCEL) return D3D_OK;
    pf_from_fmt(FMT_Z24S8, &pf);
    if (cb(&pf, ctx) == D3DENUMRET_CANCEL) return D3D_OK;
    pf_from_fmt(FMT_Z32, &pf);
    cb(&pf, ctx);
    return D3D_OK;
}

static HRESULT WINAPI t_EvictManagedTextures(IDirect3D7 *This) { (void)This; return D3D_OK; }

IDirect3D7Vtbl d3d7_vtbl = {
    t_QueryInterface, t_AddRef, t_Release, t_EnumDevices, t_CreateDevice, t_CreateVertexBuffer, t_EnumZBufferFormats,
    t_EvictManagedTextures
};

HRESULT d3d7_query(DDraw *dd, REFIID iid, void **out)
{
    (void)iid;
    *out = &dd->d3dVtbl;
    IDirectDraw7_AddRef((IDirectDraw7 *)dd);
    return S_OK;
}
