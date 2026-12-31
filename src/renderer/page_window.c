/* page_window.c - the picture on the window, and what the tests ask. */
#include "page_kit.h"

static ID3D11Texture2D *s_tex, *s_pic;
static ID3D11ShaderResourceView *s_srv, *s_pic_srv;
static int s_tw, s_th, s_pic_w, s_pic_h, s_over;

void pk_upload(void)
{
    if (G.dev) ui_upload(pk.cv.px, pk.cv.w, pk.cv.h, &s_tex, &s_srv, &s_tw, &s_th);
}
/* the game's picture behind a PAGE_OVER_GAME page, kept for page_picture: everything but the place of its pointer */
/* a texture of the screen's size to keep the picture in; 0: none to be had */
static int picture_room(void)
{
    if (s_pic && (s_pic_w != G.rt_w || s_pic_h != G.rt_h)) { SAFE_RELEASE(s_pic_srv); SAFE_RELEASE(s_pic); pk.have_pic = 0; }
    if (s_pic) return 1;
    D3D11_TEXTURE2D_DESC td;
    ID3D11Texture2D_GetDesc(G.rt, &td);
    td.MipLevels = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE; td.CPUAccessFlags = 0; td.MiscFlags = 0;
    if (FAILED(ID3D11Device_CreateTexture2D(G.dev, &td, NULL, &s_pic))) { s_pic = NULL; return 0; }
    if (FAILED(ID3D11Device_CreateShaderResourceView(G.dev, (ID3D11Resource *)s_pic, NULL, &s_pic_srv))) { SAFE_RELEASE(s_pic); return 0; }
    s_pic_w = G.rt_w; s_pic_h = G.rt_h;
    return 1;
}
/* a part of the game's picture into the kept one at x, y; nothing when the part is empty */
static void picture_part(UINT x, UINT y, D3D11_BOX from)
{
    if (from.right > from.left && from.bottom > from.top && from.right <= (UINT)G.rt_w)
        ID3D11DeviceContext_CopySubresourceRegion(G.ctx, (ID3D11Resource *)s_pic, 0, x, y, 0, (ID3D11Resource *)G.rt, 0, &from);
}
/* where the square round the game's pointer starts, one way: a little before it, inside the screen */
static UINT pointer_edge(int cursor, UINT pad, UINT most)
{
    UINT at = cursor > (int)(pad / 4) ? (UINT)cursor - pad / 4 : 0;
    return at > most ? most : at;
}
void pk_picture_keep(void)
{
    static int frames;
    /* the first one soon, but not before the game has drawn itself without its buttons */
    if (!G.dev || !G.rt || ++frames % (pk.have_pic ? 30 : 3) != 0 || !picture_room()) return;
    UINT W = (UINT)G.rt_w, H = (UINT)G.rt_h, pad = H / 12;
    UINT l = pointer_edge(g_cursor_x, pad, W), t = pointer_edge(g_cursor_y, pad, H);
    UINT r = l + pad < W ? l + pad : W, b = t + pad < H ? t + pad : H;
    if (!pk.have_pic) {                                    /* the first copy: what is beside the pointer goes over it */
        ID3D11DeviceContext_CopyResource(G.ctx, (ID3D11Resource *)s_pic, (ID3D11Resource *)G.rt);
        UINT from = r + pad <= W ? r : l >= pad ? l - pad : 0;
        picture_part(l, t, (D3D11_BOX){ from, t, 0, from + (r - l), b, 1 });
    } else {
        const D3D11_BOX around[4] = { { 0, 0, 0, W, t, 1 }, { 0, b, 0, W, H, 1 }, { 0, t, 0, l, b, 1 }, { r, t, 0, W, b, 1 } };
        for (int i = 0; i < 4; i++) picture_part(around[i].left, around[i].top, around[i]);
    }
    pk.have_pic = 1;
}
/* A crop of the menu's painting for a card: from inside the painting itself, which is the 4:3 middle of a wider
   screen (what lies beside it is a blur), and clear of its gold frame, its title lettering and its small print.
   u, v: where in that room, 0 to 1; shape: the card's picture, width over height. */
static RECT crop_of(int w, int h, float shape, float u, float v)
{
    int art = h * 4 / 3 < w ? h * 4 / 3 : w;
    int left = (w - art) / 2 + art * 9 / 100, width = art * 82 / 100;
    int top = h / 4, height = h - top - h / 10;
    int cw = art * 2 / 5, ch = (int)(cw / shape);
    if (ch > height) { ch = height; cw = (int)(ch * shape); }
    if (cw > width) { cw = width; ch = (int)(cw / shape); }
    int x = left + (int)(u * (width - cw)), y = top + (int)(v * (height - ch));
    return (RECT){ x, y, x + cw, y + ch };
}
void page_draw(int W, int H)
{
    const PageDef *d = pk.def;
    if (!d) return;
    if (!s_srv || s_tw != W || s_th != H) { pk.unseen++; return; }   /* a frame without the page */
    s_over = (d->flags & PAGE_OVER_GAME) != 0;
    if (pk.have_pic && s_pic_srv && !s_over)
        for (int i = 0; i < pk.npics; i++) {               /* the crops show through the page's open places */
            RECT dst = look_rect(&pk.page.look, pk.pics[i].r);
            float ww = (float)(dst.right - dst.left), hh = (float)(dst.bottom - dst.top);
            if (ww <= 0 || hh <= 0) continue;
            RECT src = crop_of(s_pic_w, s_pic_h, ww / hh, pk.pics[i].u, pk.pics[i].v);
            quad_draw(s_pic_srv, &dst, &src, s_pic_w, s_pic_h, QUAD_GAMMA | QUAD_SMOOTH, W, H, NULL);
        }
    if (pk.have_pic && s_pic_srv && s_over && pk.painting.w > 0) {
        RECT dst = look_rect(&pk.page.look, pk.painting), src = { (s_pic_w - s_pic_h * 4 / 3) / 2, 0, (s_pic_w + s_pic_h * 4 / 3) / 2, s_pic_h };
        quad_draw(s_pic_srv, &dst, &src, s_pic_w, s_pic_h, QUAD_GAMMA | QUAD_SMOOTH, W, H, NULL);
    }
    RECT all = { 0, 0, W, H };
    int see = s_over || (pk.have_pic && pk.npics);
    quad_draw(s_srv, &all, NULL, s_tw, s_th, see ? QUAD_BLEND : 0, W, H, NULL);
    pk.drawn = 1;
}
/* the screen has another size: the kept picture stays, the Scenario Editor has its own and leads back to pages with cards */
void page_release(void)
{
    SAFE_RELEASE(s_srv); SAFE_RELEASE(s_tex);
    s_tw = s_th = 0;
    pk.dirty = 1;
}
void page_device_release(void)
{
    page_release();
    SAFE_RELEASE(s_pic_srv); SAFE_RELEASE(s_pic);
    s_pic_w = s_pic_h = pk.have_pic = 0;
}

int pk_canvas_fits(void)
{
    int w, h;
    if (!page_game->screen(&w, &h)) return 0;
    if (pk.cv_ok && pk.cv.w == w && pk.cv.h == h) return 1;
    free(pk.back); pk.back = NULL;                          /* of another size */
    if (pk.cv_ok) canvas_close(&pk.cv);
    pk.cv_ok = canvas_open(&pk.cv, w, h, 0);
    if (!pk.cv_ok) return 0;
    pk.page.look = canvas_look(&pk.cv, h / PAGE_H);
    pk.page.h = PAGE_H;
    pk.page.w = w / pk.page.look.s;
    pk.dirty = 1;
    return 1;
}
/* the page that was up, darkened, kept under the card that comes up over it */
void pk_keep_under(const PageDef *under)
{
    free(pk.back);
    pk.back = NULL;
    if (!under || !pk.cv_ok) return;
    size_t n = (size_t)pk.cv.w * pk.cv.h;
    pk.back = malloc(n * 4);
    if (!pk.back) return;
    DWORD solid = under->flags & PAGE_OVER_GAME ? 0 : 0xff000000u;
    GdiFlush();
    for (size_t i = 0; i < n; i++) pk.back[i] = (pk.cv.px[i] & 0xff000000u) | solid | (pk.cv.px[i] >> 1 & 0x7f7f7f);
}
