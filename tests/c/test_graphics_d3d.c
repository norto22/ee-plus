/* d3d_device.c on a Direct3D 11 made of counters: vertex layouts, what a draw uploads, state blocks, clears without targets, and the shaders in
   the program. */
#include "test_graphics_fake.h"
static float t_aref;
static int t_casters;
static void note_caster(const BYTE *v, int stride, const D3DMATRIX *wv, const D3DMATRIX *proj, int base, int nv, int io, int nidx,
                        D3D11_PRIMITIVE_TOPOLOGY topo, ID3D11ShaderResourceView *srv, float aref)
{ (void)v; (void)stride; (void)wv; (void)proj; (void)base; (void)nv; (void)io; (void)nidx; (void)topo; (void)srv; t_aref = aref; t_casters++; }
#include "../../src/renderer/dd_main.c"
#define shadow_caster note_caster
#include "../../src/renderer/d3d_device.c"
#include "../../src/renderer/hud.c"
#undef shadow_caster
#include "check.h"

static void layouts(void)
{
    Layout L;
    fvf_layout(D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_SPECULAR | D3DFVF_TEX2, &L);
    CHECK("position, normal, two colours, two textures", L.stride == 48 && L.posn == 3 && L.nrm == 12 && L.dif == 24 && L.spc == 28 && L.ntex == 2 && L.tex[1] == 40);
    fvf_layout(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1, &L);
    CHECK("a vertex already on the screen", L.stride == 28 && L.posn == 4 && L.dif == 16 && L.tex[0] == 20);
    fvf_layout(D3DFVF_XYZB2 | D3DFVF_TEX1 | D3DFVF_TEXCOORDSIZE3(0), &L);
    CHECK("weights and a texture coordinate of three", L.stride == 32 && L.tex[0] == 20 && L.tsz[0] == 3);
}

static void shaders(void)
{
    static const char *const by_level[] = { "ps_soft", "ps_apply", "ps_ao", "ps_bright", "ps_final" };
    static const char *const any[] = { "vs_main", "ps_main", "vs_quad", "ps_quad", "ps_minimap", "vs_text", "ps_text", "ps_text_ct", "ps_text_ac",
                                       "ps_text_ct_ac", "vs_smap", "ps_smap", "vs_post", "ps_down", "ps_blur" };
    int all = 1, other = 1;
    SIZE_T n, one;
    for (size_t i = 0; i < sizeof any / sizeof any[0]; i++) all &= shader_bytes(any[i], 1, &n) != NULL && shader_bytes(any[i], 8, &one) != NULL;
    for (size_t i = 0; i < sizeof by_level / sizeof by_level[0]; i++) {
        const void *first = shader_bytes(by_level[i], 0, &one);
        for (int s = 1; s <= 8; s *= 2) {
            const void *c = shader_bytes(by_level[i], s, &n);
            all &= c && !memcmp(c, "DXBC", 4);
            if (s > 1) other &= c != first;
        }
    }
    CHECK("every shader is in the program, for every anti-aliasing level", all);
    CHECK("each level has its own", other);
    CHECK("a shader that is not there is said to be missing", !shader_bytes("ps_nothing", 1, &n));
}

static IDirect3DDevice7 *dev;
static Dev *d;
static const VSC *vs_now(void) { for (int i = 0; i < 8; i++) if (f_cb[i].buffer == G.vcb) return (const VSC *)f_cb[i].data; return NULL; }
static int uploads(ID3D11Buffer *b) { for (int i = 0; i < 8; i++) if (f_cb[i].buffer == b) return f_cb[i].count; return 0; }

static void draws(void)
{
    struct { float p[3], n[3]; DWORD c; } a[3] = { { { 0, 0, 5 }, { 0, 0, -1 }, 0xffffffff }, { { 1, 0, 5 }, { 0, 0, -1 }, 0xffffffff }, { { 0, 1, 5 }, { 0, 0, -1 }, 0xffffffff } };
    struct { float p[3], n[3]; } b[3];
    for (int i = 0; i < 3; i++) memcpy(&b[i], &a[i], sizeof b[i]);
    DWORD fa = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE, fb = D3DFVF_XYZ | D3DFVF_NORMAL;
    D3DMATRIX proj;
    memset(&proj, 0, sizeof proj);
    proj._11 = proj._22 = proj._33 = proj._34 = 1; proj._43 = -1;
    IDirect3DDevice7_SetTransform(dev, D3DTRANSFORMSTATE_PROJECTION, &proj);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_LIGHTING, TRUE);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_COLORVERTEX, TRUE);
    IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLELIST, fa, a, 3, 0);
    CHECK("a draw arrives", f_draws > 0 && vs_now());
    VSC first = *vs_now();
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_AMBIENT, 0xff102030);
    IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLELIST, fb, b, 3, 0);
    VSC second = *vs_now();
    CHECK("a layout without colours has other settings", memcmp(first.f0, second.f0, sizeof first.f0 * 3) != 0);
    IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLELIST, fa, a, 3, 0);
    CHECK("the first layout gets its own settings back", !memcmp(first.f0, vs_now()->f0, sizeof first.f0 * 3));

    int v = uploads(G.vcb), p = uploads(G.pcb), n = f_draws;
    for (int i = 0; i < 10; i++) IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLELIST, fa, a, 3, 0);
    CHECK("ten equal draws upload no settings", f_draws == n + 10 && uploads(G.vcb) == v && uploads(G.pcb) == p);
    d->vs_dirty = 0;
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_ALPHABLENDENABLE, TRUE);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_ALPHAREF, 77);
    CHECK("a state only the pixels use leaves the vertices alone", !d->vs_dirty);
    int reads = 1;
    static const DWORD used[] = { D3DRENDERSTATE_AMBIENT, D3DRENDERSTATE_FOGENABLE, D3DRENDERSTATE_FOGSTART, D3DRENDERSTATE_FOGEND, D3DRENDERSTATE_FOGDENSITY,
                                  D3DRENDERSTATE_LIGHTING, D3DRENDERSTATE_SPECULARENABLE, D3DRENDERSTATE_COLORVERTEX, D3DRENDERSTATE_NORMALIZENORMALS };
    for (size_t i = 0; i < sizeof used / sizeof used[0]; i++) {
        d->vs_dirty = 0;
        IDirect3DDevice7_SetRenderState(dev, used[i], d->rs[used[i]] ^ 1);
        reads &= d->vs_dirty;
        IDirect3DDevice7_SetRenderState(dev, used[i], d->rs[used[i]] ^ 1);
    }
    CHECK("a state the vertices use does not", reads);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_ALPHABLENDENABLE, FALSE);
}

static Surf *texture(DDraw *dd)
{
    static DDSURFACEDESC2 desc;
    memset(&desc, 0, sizeof desc);
    desc.dwSize = sizeof desc;
    desc.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
    desc.ddsCaps.dwCaps = DDSCAPS_TEXTURE;
    desc.dwWidth = desc.dwHeight = 32;
    IDirectDrawSurface7 *s = NULL;
    IDirectDraw7_CreateSurface((IDirectDraw7 *)dd, &desc, &s, NULL);
    return surf_from(s);
}

static void shadows(DDraw *dd)
{
    Surf *t = texture(dd);
    struct { float p[3], n[3], uv[2]; } a[3] = { { { 0, 0, 5 }, { 0, 0, -1 }, { 0, 0 } }, { { 1, 0, 5 }, { 0, 0, -1 }, { 1, 0 } }, { { 0, 1, 5 }, { 0, 0, -1 }, { 0, 1 } } };
    IDirect3DDevice7_SetTexture(dev, 0, (IDirectDrawSurface7 *)t);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_ZENABLE, TRUE);
    IDirect3DDevice7_SetRenderState(dev, D3DRENDERSTATE_ZWRITEENABLE, TRUE);
    t_casters = 0;
    IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLELIST, D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX1, a, 3, 0);
    CHECK("a lit object casts a shadow", t_casters == 1);
    CHECK("a full one", t_aref == 0);
    DDCOLORKEY k = { 0, 0 };
    IDirectDrawSurface7_SetColorKey((IDirectDrawSurface7 *)t, DDCKEY_SRCBLT, &k);
    IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLELIST, D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_TEX1, a, 3, 0);
    CHECK("with a key colour the see-through part is cut out of the shadow", t_casters == 2 && t_aref > 0);
    /* the real one (shadow.c): the view stays until the shadows are drawn */
    Fake *v = (Fake *)t->root->srv;
    LONG ref = v->ref;
    D3DMATRIX m;
    memset(&m, 0, sizeof m);
    shadow_caster(NULL, 0, &m, &m, 0, 3, 0, 0, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, t->root->srv, 0.5f);
    CHECK("the shadow pass holds the texture it needs later", v->ref == ref + 1);
    shadow_frame_end();
    CHECK("and lets go of it with the frame", v->ref == ref);
    IDirect3DDevice7_SetTexture(dev, 0, NULL);
    IDirectDrawSurface7_Release((IDirectDrawSurface7 *)t);
}

static void state_blocks(DDraw *dd)
{
    Surf *t = texture(dd), *u = texture(dd);
    IDirectDrawSurface7 *s = (IDirectDrawSurface7 *)t;
    DWORD h = 0, h2 = 0;
    IDirect3DDevice7_BeginStateBlock(dev);
    IDirect3DDevice7_SetTexture(dev, 0, s);
    IDirect3DDevice7_EndStateBlock(dev, &h);
    CHECK("a recorded state block holds its texture", h && t->ref == 2);
    IDirect3DDevice7_SetTexture(dev, 0, (IDirectDrawSurface7 *)u);
    IDirect3DDevice7_CaptureStateBlock(dev, h);
    CHECK("captured again it holds the new one", t->ref == 1 && u->ref == 3);
    IDirect3DDevice7_CreateStateBlock(dev, D3DSBT_ALL, &h2);
    CHECK("a block of everything too", u->ref == 4);
    IDirect3DDevice7_DeleteStateBlock(dev, h);
    IDirect3DDevice7_DeleteStateBlock(dev, h2);
    CHECK("deleted blocks let go", u->ref == 2);
    IDirect3DDevice7_BeginStateBlock(dev);
    IDirect3DDevice7_SetTexture(dev, 0, s);
    IDirect3DDevice7_BeginStateBlock(dev);
    CHECK("so does a recording that starts again", t->ref == 1);
    IDirect3DDevice7_EndStateBlock(dev, &h);
    IDirect3DDevice7_DeleteStateBlock(dev, h);
    IDirect3DDevice7_SetTexture(dev, 0, NULL);
    IDirectDrawSurface7_Release(s);
    IDirectDrawSurface7_Release((IDirectDrawSurface7 *)u);
}

static int same_area(const RECT *r, int left, int top, int right, int bottom) { return r->left == left && r->top == top && r->right == right && r->bottom == bottom; }
/* the depth the game clears under its panels: made as large as the panels of this layout really are */
static void panels(DDraw *dd)
{
    RECT a, unit = { 0, 540, 300, 684 }, map = { 1100, 520, 1280, 684 }, top = { 0, 0, 300, 100 }, middle = { 400, 540, 900, 684 };
    s_layout = (HudLayout){ .unit_top = 0.75f, .unit_bottom = 0.95f, .unit_right = 0.5f, .map_top = 0.7f, .map_left = 0.8f };
    s_layout_read = 1;
    cfg.hud_protect = 1;
    backend_set_mode(dd, 1280, 720);
    CHECK("the whole unit panel is protected", hud_protect_clear(&unit, &a) && same_area(&a, 0, 540, 640, 684));
    CHECK("the map's too, to the screen's edge", hud_protect_clear(&map, &a) && same_area(&a, 1024, 504, 1280, 684));
    CHECK("other clears stay as they are", !hud_protect_clear(&top, &a) && !hud_protect_clear(&middle, &a));
    backend_set_mode(dd, 1600, 900);
    SetRect(&unit, 0, 675, 300, 855);
    CHECK("a new resolution moves them", hud_protect_clear(&unit, &a) && same_area(&a, 0, 675, 800, 855));
    cfg.hud_protect = 0;
    CHECK("switched off in the settings file", !hud_protect_clear(&unit, &a));
    s_layout_read = -1;
    cfg.hud_protect = 1;
    CHECK("nothing without the interface's tables", !hud_protect_clear(&unit, &a));
    backend_set_mode(dd, 1280, 720);
}
static void popups(void)
{
    CVert v[4];
    RECT at = { 10, 20, 110, 220 }, light = { 0, 0, 500, 500 }, box = { 0, 0, 100, 20 }, r;
    memset(v, 0, sizeof v);
    for (int i = 0; i < 4; i++) v[i].diff = 0xc0000000u;
    popup_solid(v, 4, &at);
    CHECK("an open list is solid", v[0].diff == (0xff000000u | LOOK_LIST) && v[3].diff == v[0].diff);
    for (int i = 0; i < 4; i++) v[i].diff = 0x60000000u;
    popup_solid(v, 4, &light);
    CHECK("a light shade over the screen is not", v[0].diff == 0x60000000u);
    for (int i = 0; i < 4; i++) v[i].diff = 0xff000000u;
    popup_solid(v, 4, &box);
    CHECK("a black box stays as it is", v[0].diff == 0xff000000u);
    r = popup_place();
    InflateRect(&at, 2, 2);
    CHECK("the open list is the largest black box, with its border", EqualRect(&r, &at));
    G.frames += 2;
    r = popup_place();
    CHECK("  until it is closed", IsRectEmpty(&r));
}

static void without_targets(DDraw *dd)
{
    f_max_width = 100;
    backend_set_mode(dd, 1600, 900);
    f_null_clears = 0;
    int n = f_draws;
    float v[3][4] = { { 0, 0, 0, 1 }, { 9, 0, 0, 1 }, { 0, 9, 0, 1 } };
    D3DRECT r = { { 1 }, { 1 }, { 5 }, { 5 } };
    D3DVIEWPORT7 vp = { 0, 0, (DWORD)G.rt_w, (DWORD)G.rt_h, 0, 1 };
    IDirect3DDevice7_SetViewport(dev, &vp);
    CHECK("no targets after a failure", !G.rtv && !G.dsv);
    IDirect3DDevice7_Clear(dev, 0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0, 1, 0);
    IDirect3DDevice7_Clear(dev, 1, &r, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0, 1, 0);
    IDirect3DDevice7_DrawPrimitive(dev, D3DPT_TRIANGLELIST, D3DFVF_XYZRHW, v, 3, 0);
    CHECK("clears and draws without targets do nothing", !f_null_clears && f_draws == n);
    f_max_width = 1 << 30;
    backend_set_mode(dd, 1280, 720);
}

int main(void)
{
    f_start();
    cfg.shadows = 1; cfg.shadow_map = 1024; cfg.post = 1; cfg.water = 1; cfg.shadow_strength = 0.5f;
    layouts();
    shaders();
    IDirectDraw7 *dd7 = NULL;
    my_DirectDrawCreateEx(NULL, (void **)&dd7, &IID_IDirectDraw7, NULL);
    CHECK("the device's objects are made", G.vs && G.ps && G.ps_minimap && G.il);
    DDraw *dd = dd_from(dd7);
    dd->mode_w = 1024; dd->mode_h = 768; dd->mode_bpp = 32;
    DDSURFACEDESC2 ds;
    memset(&ds, 0, sizeof ds);
    ds.dwSize = sizeof ds;
    ds.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    ds.dwBackBufferCount = 1;
    ds.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX | DDSCAPS_3DDEVICE;
    IDirectDrawSurface7 *prim = NULL, *z = NULL;
    IDirectDraw7_CreateSurface((IDirectDraw7 *)dd, &ds, &prim, NULL);
    ds.dwFlags = DDSD_CAPS; ds.ddsCaps.dwCaps = DDSCAPS_ZBUFFER;
    IDirectDraw7_CreateSurface((IDirectDraw7 *)dd, &ds, &z, NULL);
    IDirectDrawSurface7_AddAttachedSurface(prim, z);
    IDirect3D7_CreateDevice((IDirect3D7 *)&dd->d3dVtbl, &IID_IDirect3DHALDevice, prim, &dev);
    d = dev_from(dev);
    D3DVIEWPORT7 vp = { 0, 0, 1024, 768, 0, 1 };
    IDirect3DDevice7_SetViewport(dev, &vp);
    draws();
    shadows(dd);
    state_blocks(dd);
    panels(dd);
    popups();
    without_targets(dd);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), (UINT)g_failed);
    return g_failed;
}
