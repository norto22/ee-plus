/* A Direct3D 11 made of counters: it draws nothing, but it keeps what the renderer made, uploaded and bound, counts references,
   and can fail on purpose. For the tests that need no graphics card (Wine without a screen has none). */
#include "renderer/d3d11_backend.h"
#include <dxgi1_5.h>
#include <stdlib.h>
#include <malloc.h>

typedef struct Fake Fake;
struct Fake { const void *vtbl; LONG ref; int device, w, h; void *mem; size_t bytes; };
static int f_device;                                      /* the number of the newest device; objects remember theirs */
static int f_live[16], f_created, f_draws, f_maps, f_chains, f_null_clears, f_presents, f_chain_flip, f_updates;
static HRESULT f_present, f_removed[16], f_new_device;
static int f_max_width = 1 << 30;                         /* textures wider than this do not fit in "video memory" */
static void *f_ps, *f_smooth, *f_target;                  /* bound now */
static struct { void *buffer; BYTE data[4096]; UINT size; int count; } f_cb[8];     /* the last upload into each constant buffer */

static BYTE *f_bytes(Fake *f) { if (!f->mem) f->mem = calloc(1, f->bytes + 64); return f->mem; }
static HRESULT WINAPI f_query(ID3D11Texture2D *t, REFIID iid, void **out);
static ULONG WINAPI f_addref(ID3D11Texture2D *t) { return (ULONG)++((Fake *)t)->ref; }
static ULONG WINAPI f_release(ID3D11Texture2D *t)
{
    Fake *f = (Fake *)t;
    if (--f->ref) return (ULONG)f->ref;
    f_live[f->device]--;
    f->vtbl = NULL;                                       /* (never freed: a use after this crashes for sure) */
    return 0;
}
static void WINAPI f_desc(ID3D11Texture2D *t, D3D11_TEXTURE2D_DESC *d) { memset(d, 0, sizeof *d); d->Width = (UINT)((Fake *)t)->w; d->Height = (UINT)((Fake *)t)->h; d->SampleDesc.Count = 1; }
static const ID3D11Texture2DVtbl f_vtbl = { .QueryInterface = f_query, .AddRef = f_addref, .Release = f_release, .GetDesc = f_desc };
static Fake *f_new(const void *vtbl, int device, int w, int h)
{
    Fake *f = calloc(1, sizeof *f);
    f->vtbl = vtbl; f->ref = 1; f->device = device; f->w = w; f->h = h; f->bytes = (size_t)w * h * 4;
    f_live[device]++; f_created++;
    return f;
}
#define F_MAKE(self, out) do { if (FAILED(f_removed[((Fake *)(self))->device])) return DXGI_ERROR_DEVICE_REMOVED; \
                               *(void **)(out) = f_new(&f_vtbl, ((Fake *)(self))->device, 1, 1); return S_OK; } while (0)

/* ---- the context */
static HRESULT WINAPI fc_query(ID3D11DeviceContext *t, REFIID i, void **o) { (void)t; (void)i; *o = NULL; return E_NOINTERFACE; }
static void WINAPI fc_clear_ds(ID3D11DeviceContext *t, ID3D11DepthStencilView *v, UINT f, FLOAT d, UINT8 s) { (void)t; (void)f; (void)d; (void)s; f_null_clears += !v; }
static void WINAPI fc_clear_rt(ID3D11DeviceContext *t, ID3D11RenderTargetView *v, const FLOAT c[4]) { (void)t; (void)c; f_null_clears += !v; }
static void WINAPI fc_nothing(ID3D11DeviceContext *t) { (void)t; }
static void WINAPI fc_copy(ID3D11DeviceContext *t, ID3D11Resource *d, ID3D11Resource *s) { (void)t; f_null_clears += !d || !s; }
static void WINAPI fc_copy_sub(ID3D11DeviceContext *t, ID3D11Resource *d, UINT ds, UINT x, UINT y, UINT z, ID3D11Resource *s, UINT ss, const D3D11_BOX *b)
{ (void)t; (void)ds; (void)x; (void)y; (void)z; (void)ss; (void)b; f_null_clears += !d || !s; }
static void WINAPI fc_draw(ID3D11DeviceContext *t, UINT n, UINT s) { (void)t; (void)n; (void)s; f_draws++; }
static void WINAPI fc_draw_indexed(ID3D11DeviceContext *t, UINT n, UINT s, INT b) { (void)t; (void)n; (void)s; (void)b; f_draws++; }
static void WINAPI fc_mips(ID3D11DeviceContext *t, ID3D11ShaderResourceView *v) { (void)t; (void)v; }
static void WINAPI fc_ib(ID3D11DeviceContext *t, ID3D11Buffer *b, DXGI_FORMAT f, UINT o) { (void)t; (void)b; (void)f; (void)o; }
static void WINAPI fc_il(ID3D11DeviceContext *t, ID3D11InputLayout *l) { (void)t; (void)l; }
static void WINAPI fc_topo(ID3D11DeviceContext *t, D3D11_PRIMITIVE_TOPOLOGY p) { (void)t; (void)p; }
static void WINAPI fc_vb(ID3D11DeviceContext *t, UINT s, UINT n, ID3D11Buffer *const *b, const UINT *st, const UINT *o) { (void)t; (void)s; (void)n; (void)b; (void)st; (void)o; }
static HRESULT WINAPI fc_map(ID3D11DeviceContext *t, ID3D11Resource *r, UINT s, D3D11_MAP m, UINT f, D3D11_MAPPED_SUBRESOURCE *o)
{
    (void)s; (void)f;
    if (FAILED(f_removed[((Fake *)t)->device])) return DXGI_ERROR_DEVICE_REMOVED;
    f_maps += m == D3D11_MAP_READ;
    o->pData = f_bytes((Fake *)r); o->RowPitch = (UINT)((Fake *)r)->w * 4; o->DepthPitch = 0;
    return S_OK;
}
static void WINAPI fc_unmap(ID3D11DeviceContext *t, ID3D11Resource *r, UINT s) { (void)t; (void)r; (void)s; }
static void WINAPI fc_blend(ID3D11DeviceContext *t, ID3D11BlendState *b, const FLOAT f[4], UINT m) { (void)t; (void)b; (void)f; (void)m; }
static void WINAPI fc_depth(ID3D11DeviceContext *t, ID3D11DepthStencilState *b, UINT m) { (void)t; (void)b; (void)m; }
static void WINAPI fc_targets(ID3D11DeviceContext *t, UINT n, ID3D11RenderTargetView *const *v, ID3D11DepthStencilView *d) { (void)t; (void)d; f_target = n && v ? v[0] : NULL; }
static void WINAPI fc_cbs(ID3D11DeviceContext *t, UINT s, UINT n, ID3D11Buffer *const *b) { (void)t; (void)s; (void)n; (void)b; }
static void WINAPI fc_samplers(ID3D11DeviceContext *t, UINT s, UINT n, ID3D11SamplerState *const *b) { (void)t; (void)n; if (!s) f_smooth = b[0]; }
static void WINAPI fc_vs(ID3D11DeviceContext *t, ID3D11VertexShader *s, ID3D11ClassInstance *const *c, UINT n) { (void)t; (void)s; (void)c; (void)n; }
static void WINAPI fc_ps(ID3D11DeviceContext *t, ID3D11PixelShader *s, ID3D11ClassInstance *const *c, UINT n) { (void)t; f_ps = s; (void)c; (void)n; }
static void WINAPI fc_srvs(ID3D11DeviceContext *t, UINT s, UINT n, ID3D11ShaderResourceView *const *v) { (void)t; (void)s; for (UINT i = 0; i < n; i++) if (v[i]) { f_addref((ID3D11Texture2D *)v[i]); v[i]->lpVtbl->Release(v[i]); } }
static void WINAPI fc_resolve(ID3D11DeviceContext *t, ID3D11Resource *d, UINT a, ID3D11Resource *s, UINT b, DXGI_FORMAT f) { (void)t; (void)d; (void)a; (void)s; (void)b; (void)f; }
static void WINAPI fc_rs(ID3D11DeviceContext *t, ID3D11RasterizerState *s) { (void)t; (void)s; }
static void WINAPI fc_viewports(ID3D11DeviceContext *t, UINT n, const D3D11_VIEWPORT *v) { (void)t; (void)n; (void)v; }
static void WINAPI fc_update(ID3D11DeviceContext *t, ID3D11Resource *r, UINT s, const D3D11_BOX *b, const void *data, UINT p, UINT q)
{
    Fake *f = (Fake *)r;
    (void)t; (void)s; (void)b; (void)p; (void)q;
    f_updates++;
    if (!f || f->h != -1) return;                         /* only constant buffers are kept */
    for (int i = 0; i < 8; i++)
        if (!f_cb[i].buffer || f_cb[i].buffer == f) {
            f_cb[i].buffer = f; f_cb[i].size = (UINT)f->w; f_cb[i].count++;
            memcpy(f_cb[i].data, data, f->w < 4096 ? (size_t)f->w : 4096);
            return;
        }
}
static const ID3D11DeviceContextVtbl fc_vtbl = {
    .QueryInterface = fc_query, .AddRef = (void *)f_addref, .Release = (void *)f_release, .ClearDepthStencilView = fc_clear_ds,
    .ClearRenderTargetView = fc_clear_rt, .ClearState = fc_nothing, .Flush = fc_nothing, .CopyResource = fc_copy, .CopySubresourceRegion = fc_copy_sub,
    .Draw = fc_draw, .DrawIndexed = fc_draw_indexed, .GenerateMips = fc_mips, .IASetIndexBuffer = fc_ib, .IASetInputLayout = fc_il,
    .IASetPrimitiveTopology = fc_topo, .IASetVertexBuffers = fc_vb, .Map = fc_map, .Unmap = fc_unmap, .OMSetBlendState = fc_blend,
    .OMSetDepthStencilState = fc_depth, .OMSetRenderTargets = fc_targets, .PSSetConstantBuffers = fc_cbs, .VSSetConstantBuffers = fc_cbs,
    .PSSetSamplers = fc_samplers, .VSSetShader = fc_vs, .PSSetShader = fc_ps, .PSSetShaderResources = fc_srvs, .ResolveSubresource = fc_resolve,
    .RSSetState = fc_rs, .RSSetViewports = fc_viewports, .UpdateSubresource = fc_update };

/* ---- the device */
static HRESULT WINAPI fd_msaa(ID3D11Device *t, DXGI_FORMAT f, UINT n, UINT *q) { (void)t; (void)f; (void)n; *q = 1; return S_OK; }
static HRESULT WINAPI fd_blend(ID3D11Device *t, const D3D11_BLEND_DESC *d, ID3D11BlendState **o) { (void)d; F_MAKE(t, o); }
static HRESULT WINAPI fd_depth(ID3D11Device *t, const D3D11_DEPTH_STENCIL_DESC *d, ID3D11DepthStencilState **o) { (void)d; F_MAKE(t, o); }
static HRESULT WINAPI fd_raster(ID3D11Device *t, const D3D11_RASTERIZER_DESC *d, ID3D11RasterizerState **o) { (void)d; F_MAKE(t, o); }
static HRESULT WINAPI fd_sampler(ID3D11Device *t, const D3D11_SAMPLER_DESC *d, ID3D11SamplerState **o) { (void)d; F_MAKE(t, o); }
static HRESULT WINAPI fd_dsv(ID3D11Device *t, ID3D11Resource *r, const D3D11_DEPTH_STENCIL_VIEW_DESC *d, ID3D11DepthStencilView **o) { (void)r; (void)d; F_MAKE(t, o); }
static HRESULT WINAPI fd_rtv(ID3D11Device *t, ID3D11Resource *r, const D3D11_RENDER_TARGET_VIEW_DESC *d, ID3D11RenderTargetView **o) { (void)r; (void)d; F_MAKE(t, o); }
static HRESULT WINAPI fd_srv(ID3D11Device *t, ID3D11Resource *r, const D3D11_SHADER_RESOURCE_VIEW_DESC *d, ID3D11ShaderResourceView **o) { (void)r; (void)d; F_MAKE(t, o); }
static HRESULT WINAPI fd_layout(ID3D11Device *t, const D3D11_INPUT_ELEMENT_DESC *d, UINT n, const void *c, SIZE_T z, ID3D11InputLayout **o) { (void)d; (void)n; (void)c; (void)z; F_MAKE(t, o); }
static HRESULT WINAPI fd_ps(ID3D11Device *t, const void *c, SIZE_T n, ID3D11ClassLinkage *l, ID3D11PixelShader **o) { (void)c; (void)n; (void)l; F_MAKE(t, o); }
static HRESULT WINAPI fd_vs(ID3D11Device *t, const void *c, SIZE_T n, ID3D11ClassLinkage *l, ID3D11VertexShader **o) { (void)c; (void)n; (void)l; F_MAKE(t, o); }
static HRESULT WINAPI fd_buffer(ID3D11Device *t, const D3D11_BUFFER_DESC *d, const D3D11_SUBRESOURCE_DATA *i, ID3D11Buffer **o)
{
    (void)i;
    if (FAILED(f_removed[((Fake *)t)->device])) return DXGI_ERROR_DEVICE_REMOVED;
    Fake *f = f_new(&f_vtbl, ((Fake *)t)->device, (int)d->ByteWidth, d->BindFlags == D3D11_BIND_CONSTANT_BUFFER ? -1 : 1);
    f->bytes = d->ByteWidth;
    *o = (ID3D11Buffer *)f;
    return S_OK;
}
static HRESULT WINAPI fd_tex1(ID3D11Device *t, const D3D11_TEXTURE1D_DESC *d, const D3D11_SUBRESOURCE_DATA *i, ID3D11Texture1D **o) { (void)d; (void)i; F_MAKE(t, o); }
static int f_textures;                                    /* how often one was asked for */
static HRESULT WINAPI fd_tex2(ID3D11Device *t, const D3D11_TEXTURE2D_DESC *d, const D3D11_SUBRESOURCE_DATA *i, ID3D11Texture2D **o)
{
    (void)i;
    f_textures++;
    *o = NULL;
    if (FAILED(f_removed[((Fake *)t)->device])) return DXGI_ERROR_DEVICE_REMOVED;
    if ((int)d->Width > f_max_width) return E_OUTOFMEMORY;
    *o = (ID3D11Texture2D *)f_new(&f_vtbl, ((Fake *)t)->device, (int)d->Width, (int)d->Height);
    return S_OK;
}
static HRESULT WINAPI fd_reason(ID3D11Device *t) { return f_removed[((Fake *)t)->device]; }
static const ID3D11DeviceVtbl fd_vtbl = {
    .QueryInterface = (void *)f_query, .AddRef = (void *)f_addref, .Release = (void *)f_release, .CheckMultisampleQualityLevels = fd_msaa,
    .CreateBlendState = fd_blend, .CreateBuffer = fd_buffer, .CreateDepthStencilState = fd_depth, .CreateDepthStencilView = fd_dsv,
    .CreateInputLayout = fd_layout, .CreatePixelShader = fd_ps, .CreateRasterizerState = fd_raster, .CreateRenderTargetView = fd_rtv,
    .CreateSamplerState = fd_sampler, .CreateShaderResourceView = fd_srv, .CreateTexture1D = fd_tex1, .CreateTexture2D = fd_tex2,
    .CreateVertexShader = fd_vs, .GetDeviceRemovedReason = fd_reason };

/* ---- the swap chain and what leads to it */
static HRESULT f_resize;
static HRESULT WINAPI fs_present(IDXGISwapChain *t, UINT i, UINT f)
{
    (void)i; (void)f;
    f_presents++;
    return FAILED(f_removed[((Fake *)t)->device]) ? DXGI_ERROR_DEVICE_REMOVED : f_present;
}
static HRESULT WINAPI fs_buffer(IDXGISwapChain *t, UINT i, REFIID iid, void **o) { (void)i; (void)iid; F_MAKE(t, o); }
static HRESULT WINAPI fs_resize(IDXGISwapChain *t, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl) { (void)t; (void)n; (void)w; (void)h; (void)f; (void)fl; return f_resize; }
static const IDXGISwapChainVtbl fs_vtbl = { .AddRef = (void *)f_addref, .Release = (void *)f_release, .Present = fs_present, .GetBuffer = fs_buffer, .ResizeBuffers = fs_resize };
static HRESULT WINAPI ff_query(IDXGIFactory *t, REFIID i, void **o) { (void)t; (void)i; *o = NULL; return E_NOINTERFACE; }
static HRESULT WINAPI ff_assoc(IDXGIFactory *t, HWND w, UINT f) { (void)t; (void)w; (void)f; return S_OK; }
static HRESULT WINAPI ff_chain(IDXGIFactory *t, IUnknown *d, DXGI_SWAP_CHAIN_DESC *s, IDXGISwapChain **o)
{
    (void)d;
    f_chains++;
    f_chain_flip = s->SwapEffect == 4;
    *o = NULL;
    if (FAILED(f_removed[((Fake *)t)->device])) return DXGI_ERROR_DEVICE_REMOVED;
    *o = (IDXGISwapChain *)f_new(&fs_vtbl, ((Fake *)t)->device, 1, 1);
    return S_OK;
}
static const IDXGIFactoryVtbl ff_vtbl = { .QueryInterface = ff_query, .AddRef = (void *)f_addref, .Release = (void *)f_release, .MakeWindowAssociation = ff_assoc, .CreateSwapChain = ff_chain };
static HRESULT WINAPI fa_desc(IDXGIAdapter *t, DXGI_ADAPTER_DESC *d) { (void)t; memset(d, 0, sizeof *d); wcscpy(d->Description, L"made of counters"); return S_OK; }
static HRESULT WINAPI fa_parent(IDXGIAdapter *t, REFIID i, void **o) { (void)i; *o = f_new(&ff_vtbl, ((Fake *)t)->device, 1, 1); return S_OK; }
static const IDXGIAdapterVtbl fa_vtbl = { .AddRef = (void *)f_addref, .Release = (void *)f_release, .GetDesc = fa_desc, .GetParent = fa_parent };
static HRESULT WINAPI fx_adapter(IDXGIDevice *t, IDXGIAdapter **o) { *o = (IDXGIAdapter *)f_new(&fa_vtbl, ((Fake *)t)->device, 1, 1); return S_OK; }
static HRESULT WINAPI fx_latency(IDXGIDevice1 *t, UINT n) { (void)t; (void)n; return S_OK; }
static const IDXGIDevice1Vtbl fx_vtbl = { .AddRef = (void *)f_addref, .Release = (void *)f_release, .GetAdapter = (void *)fx_adapter, .SetMaximumFrameLatency = fx_latency };
static HRESULT WINAPI f_query(ID3D11Texture2D *t, REFIID iid, void **out)
{
    *out = NULL;
    if (!IsEqualGUID(iid, &IID_IDXGIDevice) && !IsEqualGUID(iid, &IID_IDXGIDevice1)) return E_NOINTERFACE;
    *out = f_new(&fx_vtbl, ((Fake *)t)->device, 1, 1);
    return S_OK;
}
static HRESULT WINAPI fake_create_device(IDXGIAdapter *a, D3D_DRIVER_TYPE type, HMODULE m, UINT f, const D3D_FEATURE_LEVEL *want, UINT n, UINT v,
                                         ID3D11Device **dev, D3D_FEATURE_LEVEL *fl, ID3D11DeviceContext **ctx)
{
    (void)a; (void)type; (void)m; (void)f; (void)want; (void)n; (void)v;
    *dev = NULL; *ctx = NULL;
    if (FAILED(f_new_device)) return f_new_device;
    f_device++;
    *dev = (ID3D11Device *)f_new(&fd_vtbl, f_device, 1, 1);
    *ctx = (ID3D11DeviceContext *)f_new(&fc_vtbl, f_device, 1, 1);
    *fl = D3D_FEATURE_LEVEL_11_0;
    return S_OK;
}
#define D3D11CreateDevice fake_create_device

/* ---- the game's window: Wine has none without a screen */
static RECT f_client = { 0, 0, 1920, 1080 };
static int f_in_front = 1;
#define F_GAME ((HWND)0x1234)
static BOOL WINAPI fake_client(HWND w, RECT *r) { (void)w; *r = f_client; return TRUE; }
static HWND WINAPI fake_front(void) { return f_in_front ? F_GAME : (HWND)0x9999; }
static BOOL WINAPI fake_iconic(HWND w) { (void)w; return FALSE; }
static DWORD WINAPI fake_owner(HWND w, DWORD *pid) { *pid = w == F_GAME ? GetCurrentProcessId() : 1; return 1; }
#define GetClientRect fake_client
#define GetForegroundWindow fake_front
#define IsIconic fake_iconic
#define GetWindowThreadProcessId fake_owner

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
static void f_start(void)                                 /* what loading the DLL does: the log, its folder */
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
}
