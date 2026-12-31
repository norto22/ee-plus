/* dd_main.c on a Direct3D 11 made of counters: pixel formats, the picture in the window, a lost graphics card, hidden pictures,
   new resolutions, no memory, copies between surfaces. */
#include "test_graphics_fake.h"
static HANDLE WINAPI fake_prop(HWND w, LPCSTR name);
static BOOL WINAPI fake_post(HWND w, UINT m, WPARAM wp, LPARAM lp);
static int fake_in_match(void);
#define GetPropA fake_prop
#define PostMessageA fake_post
#define SetForegroundWindow(w) ((void)(w), TRUE)          /* the real one starts Wine's desktop */
#define mi_in_match fake_in_match
#include "../../src/renderer/dd_main.c"
#undef mi_in_match
#include "check.h"

static double t_clock;                                    /* (only for the parts that wait) */
static void later(double ms) { s_lost.since -= ms; s_lost.next -= ms; t_clock += ms; }

static IDirectDrawSurface7 *surface(IDirectDraw7 *dd, DWORD caps, int w, int h, HRESULT *hr)
{
    DDSURFACEDESC2 d;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    d.dwFlags = DDSD_CAPS | (w ? DDSD_WIDTH | DDSD_HEIGHT : DDSD_BACKBUFFERCOUNT);
    d.ddsCaps.dwCaps = caps;
    d.dwWidth = (DWORD)w; d.dwHeight = (DWORD)h; d.dwBackBufferCount = 1;
    IDirectDrawSurface7 *s = NULL;
    HRESULT r = IDirectDraw7_CreateSurface(dd, &d, &s, NULL);
    if (hr) *hr = r;
    return s;
}

static void formats(void)
{
    static const int all[] = { FMT_X8R8G8B8, FMT_A8R8G8B8, FMT_R5G6B5, FMT_X1R5G5B5, FMT_A1R5G5B5, FMT_A4R4G4B4, FMT_R8G8B8, FMT_P8, FMT_L8, FMT_A8,
                               FMT_Z16, FMT_Z24S8, FMT_Z32, FMT_X4R4G4B4 };
    int same = 1, back = 1;
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        DDPIXELFORMAT pf;
        pf_from_fmt(all[i], &pf);
        same &= fmt_from_pf(&pf) == all[i];
        if (all[i] >= FMT_Z16 && all[i] <= FMT_Z32) continue;
        for (int v = 0; v < 256; v += 5) {                /* a colour that came out of the format goes back in unchanged */
            BYTE raw[4] = { (BYTE)v, (BYTE)(v * 7), (BYTE)(v * 3), (BYTE)(255 - v) }, again[4] = { 0 };
            DWORD c, c2;
            convert_row_to_bgra(all[i], raw, &c, 1, NULL);
            convert_row_from_bgra(all[i], &c, again, 1);
            convert_row_to_bgra(all[i], again, &c2, 1, NULL);
            back &= c == c2;
        }
    }
    CHECK("every pixel format is recognised by its own description", same);
    CHECK("a colour keeps its value through every pixel format", back);
    WORD green = 0x07e0;
    DWORD c;
    convert_row_to_bgra(FMT_R5G6B5, (BYTE *)&green, &c, 1, NULL);
    CHECK("16-bit full green is full green", c == 0xff00ff00u);
    Surf key = { .has_ckey = 1, .ckey_lo = 0x07e0, .ckey_hi = 0x07e0 };
    convert_row_to_bgra(FMT_R5G6B5, (BYTE *)&green, &c, 1, &key);
    CHECK("the key colour is see-through", c == 0);
}

static void window_picture(void)
{
    RECT r;
    int f = letterbox(1632, 918, 1920, 1080, 0, 1, &r);
    CHECK("a window at 85% is drawn smoothly and with the brightness", f == (QUAD_SMOOTH | QUAD_GAMMA) && r.right == 1632 && r.bottom == 918);
    CHECK("1:1 is drawn pixel by pixel and with the brightness", letterbox(1920, 1080, 1920, 1080, 0, 1, &r) == QUAD_GAMMA);
    CHECK("exactly twice as large too", letterbox(3840, 2160, 1920, 1080, 0, 1, &r) == QUAD_GAMMA && r.right == 3840);
    CHECK("but smoothly when sharp scaling is off", letterbox(3840, 2160, 1920, 1080, 0, 0, &r) == (QUAD_SMOOTH | QUAD_GAMMA));
    letterbox(1920, 1080, 1024, 768, 0, 1, &r);
    CHECK("4:3 gets black sides", r.left == 240 && r.right == 1680 && r.top == 0 && r.bottom == 1080);
    letterbox(1920, 1080, 800, 600, 2, 1, &r);
    CHECK("whole-number scaling stays 1x in 1.8x the space", r.left == 560 && r.right == 1360);
    letterbox(1920, 1080, 800, 600, 1, 1, &r);
    CHECK("stretched fills the window", r.left == 0 && r.right == 1920 && r.bottom == 1080);
}

typedef struct { float dst[4], src[4], col[4]; int mode[4]; } Quad;     /* as in d3d_device.c */
static const Quad *last_quad(void)
{
    for (int i = 0; i < 8; i++) if (f_cb[i].buffer == G.qcb) return (const Quad *)f_cb[i].data;
    return NULL;
}
static void frame(void) { LOCK(); backend_present(0); UNLOCK(); }

static void brightness(IDirectDrawSurface7 *prim)
{
    IDirectDrawGammaControl *g = NULL;
    DDGAMMARAMP r;
    IDirectDrawSurface7_QueryInterface(prim, &IID_IDirectDrawGammaControl, (void **)&g);
    for (int i = 0; i < 256; i++) r.red[i] = r.green[i] = r.blue[i] = (WORD)(65535 * sqrt(i / 255.0));
    IDirectDrawGammaControl_SetGammaRamp(g, 0, &r);
    IDirectDrawGammaControl_Release(g);
    frame();
    CHECK("shown 1:1: the brightness is applied", last_quad() && last_quad()->mode[1] == 1 && f_smooth == G.smp_point);
    SetRect(&f_client, 0, 0, 1632, 918);
    frame();
    CHECK("shown at 85%: the brightness is applied, smoothly", last_quad()->mode[1] == 1 && f_smooth == G.smp_linear);
    SetRect(&f_client, 0, 0, 1920, 1080);
    frame();
}

static void hidden_pictures(void)
{
    CHECK("the flip model is used", G.sc_flip && f_chain_flip);
    f_present = DXGI_STATUS_OCCLUDED;
    f_in_front = 0;
    for (int i = 0; i < 40; i++) frame();
    CHECK("40 pictures hidden while another program is in front change nothing", G.sc_flip && !s_flip.blit);
    f_in_front = 1;
    for (int i = 0; i < 31; i++) frame();
    CHECK("30 hidden while the game is in front: the slower model", !G.sc_flip && !f_chain_flip);
    f_present = S_OK;
    f_in_front = 0; frame();
    f_in_front = 1; frame(); frame();
    CHECK("the player comes back: the fast model again", G.sc_flip && f_chain_flip);
    FlipWatch w = { 0 };
    int changes = 0;
    for (int round = 0; round < 10; round++) {
        flip_watch(&w, 0, 0, 1);
        for (int i = 0; i < 40; i++) changes += flip_watch(&w, 1, 1, !w.blit) == FLIP_CHANGE;
    }
    CHECK("when it never works, it is tried 3 times and not for ever", changes == 5 && w.blit);
}

static void cursor_thread(void)
{
    LOCK();
    drop_swapchain();
    int n = f_chains;
    G.last_present = 0;
    show_front();
    CHECK("the cursor thread makes no swap chain", f_chains == n && !G.sc);
    backend_present(0);
    CHECK("the game's thread does", G.sc != NULL);
    int shown = f_presents;
    SetRect(&f_client, 0, 0, 1000, 600);
    G.last_present = 0;
    show_front();
    CHECK("nor does it resize one", f_presents == shown && G.sc_w == 1920);
    SetRect(&f_client, 0, 0, 1920, 1080);
    G.last_present = 0;
    show_front();
    CHECK("with one that fits it shows the cursor", f_presents == shown + 1);
    SetRect(&f_client, 0, 0, 1000, 600);                  /* the window shrinks, that fails, and it goes back */
    f_resize = E_FAIL;
    backend_present(0);
    CHECK("a swap chain that takes no new size is made again", G.sc && G.sc_rtv && G.sc_w == 1000);
    f_resize = S_OK;
    SetRect(&f_client, 0, 0, 1920, 1080);
    backend_present(0);
    CHECK("and there is a target at the old size too", G.sc && G.sc_rtv && G.sc_w == 1920);
    UNLOCK();
}

static void lost_card(IDirectDrawSurface7 *tex)
{
    Surf *t = surf_from(tex);
    surf_upload(t);
    ID3D11Texture2D *old = t->tex;
    int was = f_device;
    CHECK("the texture is on the card", old != NULL && !t->dirty);
    f_removed[was] = DXGI_ERROR_DEVICE_HUNG;
    f_new_device = E_FAIL;
    frame();
    CHECK("a lost card is noticed", s_lost.on);
    int shown = f_presents;
    for (int i = 0; i < 50; i++) frame();
    CHECK("without a new device no picture is tried", f_presents == shown && s_lost.on);
    CHECK("a new resolution meanwhile is no error", backend_set_mode(NULL, 1280, 720) && G.rt_w == 1280 && !G.rt);
    later(13000);
    frame();
    CHECK("after 12 s the player is told", s_lost.said);
    f_new_device = S_OK;
    later(1000);
    frame();
    CHECK("the device is made again", !s_lost.on && f_device == was + 1 && G.dev);
    CHECK("the picture is back, in the new resolution", G.rt && G.rt_w == 1280 && f_presents == shown + 1);
    if (f_live[was]) printf("(%d objects of the lost device are still held)\n", f_live[was]);
    CHECK("nothing of the lost device is still held", f_live[was] == 0);
    CHECK("the brightness is back", G.gamma_on && G.gamma_srv);
    surf_upload(t);
    CHECK("the texture is uploaded again", t->tex && t->tex != old && ((Fake *)t->tex)->device == f_device);
    frame();
    was = f_device;
    f_removed[was] = DXGI_ERROR_DEVICE_RESET;
    frame(); later(1000); frame();
    CHECK("a second time as well", !s_lost.on && f_device == was + 1 && f_live[was] == 0);
}

static void resolutions(IDirectDraw7 *dd, IDirectDrawSurface7 *prim)
{
    IDirectDrawSurface7 *plain = surface(dd, DDSCAPS_OFFSCREENPLAIN, 300, 300, NULL);
    IDirectDraw7_SetDisplayMode(dd, 640, 480, 32, 0, 0);
    RECT a = { 0, 0, 100, 100 }, b = { 0, 0, 200, 200 };
    IDirectDrawSurface7_Blt(plain, &b, prim, &a, 0, NULL);          /* scaled: the primary gets its own memory */
    Surf *p = surf_from(prim);
    CHECK("the front buffer has memory", p->mem != NULL);
    BYTE *small = p->mem;
    IDirectDraw7_SetDisplayMode(dd, 1920, 1200, 32, 0, 0);
    CHECK("a larger resolution lets go of the memory for the small one", p->mem != small || !p->mem);
    RECT low = { 1700, 1000, 1900, 1200 };
    IDirectDrawSurface7_Blt(plain, &b, prim, &low, DDBLT_KEYSRC, NULL);
    CHECK("the front buffer's lower corner fits in its memory", p->mem && p->pitch * p->h == 1920 * 1200 * 4 && _msize(p->mem) >= 1920 * 1200 * 4);
    f_max_width = 2000;
    HRESULT hr = IDirectDraw7_SetDisplayMode(dd, 2560, 1440, 32, 0, 0);
    DDSURFACEDESC2 d;
    d.dwSize = sizeof d;
    IDirectDraw7_GetDisplayMode(dd, &d);
    CHECK("a resolution that does not fit is refused", hr == DDERR_OUTOFMEMORY);
    CHECK("the old one stays", d.dwWidth == 1920 && G.rt && G.rt_w == 1920 && p->w == 1920);
    f_max_width = 100;
    int tries = f_textures;
    IDirectDrawSurface7 *big = surface(dd, DDSCAPS_TEXTURE, 256, 256, &hr);
    for (int i = 0; i < 20; i++) surf_upload(surf_from(big));
    CHECK("a texture that does not fit is not tried with every draw", f_textures == tries + 1);
    f_max_width = 1 << 30;
    g_target_gen++;
    surf_upload(surf_from(big));
    CHECK("it is after a new setting", surf_from(big)->tex != NULL);
    IDirectDrawSurface7_Release(big);
    IDirectDrawSurface7_Release(plain);
}

static void no_memory(IDirectDraw7 *dd)
{
    HRESULT hr;
    CHECK("a texture larger than the process can hold is refused", !surface(dd, DDSCAPS_TEXTURE, 40000, 40000, &hr) && hr == DDERR_OUTOFMEMORY);
    CHECK("so is one whose size does not fit in 32 bits", !surface(dd, DDSCAPS_OFFSCREENPLAIN, 65536, 16385, &hr) && hr == DDERR_OUTOFMEMORY);
    IDirectDraw7 *two = NULL;
    my_DirectDrawCreateEx(NULL, (void **)&two, &IID_IDirectDraw7, NULL);
    f_max_width = 100;
    IDirectDraw7_SetDisplayMode(two, 800, 600, 32, 0, 0);
    CHECK("no video memory for the screen: CreateSurface says so", !surface(two, DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX, 0, 0, &hr) && hr == DDERR_OUTOFMEMORY);
    CHECK("without a target nothing is drawn or crashes", !G.rt);
    IDirectDrawSurface7 *plain = surface(two, DDSCAPS_OFFSCREENPLAIN, 32, 32, NULL);
    f_null_clears = 0;
    frame();
    f_max_width = 1 << 30;
    IDirectDrawSurface7 *prim = surface(two, DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX, 0, 0, &hr);
    CHECK("with memory again it works", prim && G.rt && !f_null_clears);
    IDirectDrawSurface7_Release(prim);
    Surf *s = surf_from(plain);
    IDirectDraw7_Release(two);
    CHECK("a surface keeps its DirectDraw object alive", s->dd->lpVtbl == &dd_vtbl && s->dd->ref == 1);
    IDirectDrawSurface7_Release(plain);
}

static void copies(IDirectDraw7 *dd, IDirectDrawSurface7 *back)
{
    /* saving and restoring the picture under the cursor */
    IDirectDrawSurface7 *plain = surface(dd, DDSCAPS_OFFSCREENPLAIN, 64, 64, NULL);
    RECT at = { 10, 10, 74, 74 };
    IDirectDrawSurface7_Blt(plain, NULL, back, &at, 0, NULL);
    CHECK("saved on the card", surf_from(plain)->gpu_newer);
    int maps = f_maps;
    IDirectDrawSurface7_Blt(back, &at, plain, NULL, 0, NULL);
    CHECK("putting it back does not wait for the card", f_maps == maps);
    DDSURFACEDESC2 d;
    d.dwSize = sizeof d;
    IDirectDrawSurface7_Lock(plain, NULL, &d, 0, NULL);
    IDirectDrawSurface7_Unlock(plain, NULL);
    CHECK("reading its pixels does", f_maps == maps + 1);
    int made = f_textures;
    for (int i = 0; i < 5; i++) {
        IDirectDrawSurface7_Blt(plain, NULL, back, &at, 0, NULL);
        IDirectDrawSurface7_Lock(plain, NULL, &d, 0, NULL);
        IDirectDrawSurface7_Unlock(plain, NULL);
    }
    CHECK("with one texture for all of them", f_textures == made);
    IDirectDrawSurface7_Release(plain);

    /* rectangles that leave the surfaces: the source ends where the readable memory ends */
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    size_t page = si.dwPageSize;
    BYTE *mem = VirtualAlloc(NULL, 3 * page, MEM_RESERVE, PAGE_NOACCESS);
    VirtualAlloc(mem + page, page, MEM_COMMIT, PAGE_READWRITE);
    enum { N = 16 };
    Surf s = { .w = N, .h = N, .fmt = FMT_X8R8G8B8, .bpp = 32, .pitch = N * 4 }, t = s;
    DWORD out[N * N];
    int right = 1;
    t.mem = (BYTE *)out;
    for (int end = 0; end < 2; end++) {
        s.mem = mem + page + (end ? page - N * N * 4 : 0);
        for (int i = 0; i < N * N; i++) ((DWORD *)s.mem)[i] = (DWORD)i + 1;
        for (int k = 0; k < 400; k++) {
            RECT S = { k % 7 * 4 - 12, k % 5 * 5 - 10, 0, 0 }, D = { k % 11 * 3 - 15, k % 3 * 7 - 7, 0, 0 };
            int sw = 1 + k % 23, sh = 1 + k % 19, dw = k % 2 ? sw : 1 + k % 29, dh = k % 2 ? sh : 1 + k % 13;
            S.right = S.left + sw; S.bottom = S.top + sh; D.right = D.left + dw; D.bottom = D.top + dh;
            memset(out, 0, sizeof out);
            cpu_blit(&t, &D, &s, &S, 0);
            for (int y = 0; y < N; y++)
                for (int x = 0; x < N; x++) {             /* each pixel on its own */
                    DWORD want = 0;
                    if (x >= D.left && x < D.right && y >= D.top && y < D.bottom) {
                        int sx = S.left + (x - D.left) * sw / dw, sy = S.top + (y - D.top) * sh / dh;
                        if (sx >= 0 && sx < N && sy >= 0 && sy < N) want = 0xff000000u | (DWORD)(sy * N + sx + 1);
                    }
                    right &= out[y * N + x] == want;
                }
        }
    }
    CHECK("a copy with rectangles partly outside draws what is inside, and reads nothing else", right);
}

static void minimap(IDirectDraw7 *dd)
{
    IDirectDrawSurface7 *tex = surface(dd, DDSCAPS_TEXTURE, 64, 64, NULL);
    Surf *t = surf_from(tex);
    t->minimap = 1;
    f_draws = 0;
    surf_upload(t);
    CHECK("the minimap is enlarged by the card", t->tex_w == 512 && f_draws == 1 && f_ps == G.ps_minimap);
    t->dirty = 1; t->mm_t = 0;
    surf_upload(t);
    CHECK("not again when nothing changed", f_draws == 1 && !t->dirty);
    t->mem[0] ^= 0xff; t->dirty = 1; t->mm_t = 0;
    surf_upload(t);
    CHECK("but when a pixel did", f_draws == 2);
    IDirectDrawSurface7_Release(tex);
}

/* window mode in a match: nothing starts the loop in which Windows waits for the mouse on the title bar */
static int t_match, t_posted;
static UINT t_got;
static LRESULT CALLBACK game_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) { (void)h; (void)wp; (void)lp; t_got = m; return 0; }
static HANDLE WINAPI fake_prop(HWND w, LPCSTR name) { (void)w; (void)name; return (HANDLE)game_proc; }
static BOOL WINAPI fake_post(HWND w, UINT m, WPARAM wp, LPARAM lp) { (void)w; (void)m; (void)lp; t_posted = (int)wp; return TRUE; }
static int fake_in_match(void) { return t_match; }
static int reaches(UINT m, WPARAM wp) { t_got = 0; sub_proc(F_GAME, m, wp, 0); return t_got == m; }
static void title_bar(void)
{
    static const struct { UINT m; WPARAM wp; } loop[] = { { WM_NCLBUTTONDOWN, HTCAPTION }, { WM_NCLBUTTONDOWN, HTSYSMENU }, { WM_NCLBUTTONDBLCLK, HTCAPTION }, { WM_NCLBUTTONDOWN, HTCLOSE },
        { WM_NCRBUTTONUP, HTCAPTION }, { WM_SYSCOMMAND, SC_MOVE | HTCAPTION }, { WM_SYSCOMMAND, SC_KEYMENU }, { WM_SYSCOMMAND, SC_MOUSEMENU | 3 } };
    int menu = 1, match = 0, n = (int)(sizeof loop / sizeof loop[0]);
    cfg.window = 1; G.sub_hwnd = F_GAME; s_win = (RECT){ 0, 0, 100, 100 };
    t_match = 0;
    for (int i = 0; i < n; i++) menu &= reaches(loop[i].m, loop[i].wp);
    t_match = 1;
    for (int i = 0; i < n; i++) match += reaches(loop[i].m, loop[i].wp);
    CHECK("window mode: outside a match the title bar works as Windows has it", menu);
    CHECK("  in a match no press on it and no system menu stops the game", !match);
    CHECK("  minimize and close still arrive", reaches(WM_SYSCOMMAND, SC_MINIMIZE) && reaches(WM_SYSCOMMAND, SC_CLOSE | HTCLOSE));
    t_posted = 0;
    CHECK("  and so do their buttons, when they are let go", !reaches(WM_NCLBUTTONUP, HTMINBUTTON) && t_posted == SC_MINIMIZE);
    CHECK("  the game's own keys and clicks are not touched", reaches(WM_LBUTTONDOWN, 0) && reaches(WM_KEYDOWN, VK_ESCAPE) && reaches(WM_NCLBUTTONDOWN, HTCLIENT));
    cfg.window = 0; G.sub_hwnd = NULL; t_match = 0;
}

int main(void)
{
    f_start();
    cfg.msaa = 4; cfg.shadows = 1; cfg.shadow_map = 1024; cfg.ao = 1; cfg.post = 1; cfg.water = 1; cfg.sharp = 1; cfg.text_mode = 1; cfg.fps_limit = 0;
    cfg.window = 0; cfg.scaling = 0; cfg.debug = 0;
    formats();
    window_picture();
    title_bar();
    IDirectDraw7 *dd = NULL;
    CHECK("the backend starts", my_DirectDrawCreateEx(NULL, (void **)&dd, &IID_IDirectDraw7, NULL) == DD_OK);
    dd_from(dd)->hwnd = F_GAME;
    IDirectDraw7_SetDisplayMode(dd, 1920, 1080, 32, 0, 0);
    IDirectDrawSurface7 *prim = surface(dd, DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX, 0, 0, NULL), *back = NULL;
    DDSCAPS2 bc = { DDSCAPS_BACKBUFFER, 0, 0, { 0 } };
    IDirectDrawSurface7_GetAttachedSurface(prim, &bc, &back);
    IDirectDrawSurface7 *tex = surface(dd, DDSCAPS_TEXTURE, 128, 128, NULL);
    brightness(prim);
    hidden_pictures();
    cursor_thread();
    minimap(dd);
    copies(dd, back);
    lost_card(tex);
    resolutions(dd, prim);
    no_memory(dd);
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), (UINT)g_failed);    /* the notices have a thread of their own */
    return g_failed;
}
