/* EE+ Renderer - drawing for the HUD parts that EE+ adds (canvas.h) */
#define LOOK_GRAIN_HERE
#include "canvas.h"
#include <stdlib.h>

int canvas_open(Canvas *c, int w, int h, DWORD rgb)
{
    BITMAPINFO bi;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void *bits = NULL;
    c->dc = CreateCompatibleDC(NULL);
    c->bm = CreateDIBSection(c->dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!c->bm) { DeleteDC(c->dc); return 0; }
    c->old = SelectObject(c->dc, c->bm);
    c->px = bits; c->w = w; c->h = h;
    for (size_t i = 0; i < (size_t)w * h; i++) c->px[i] = rgb;
    SetBkMode(c->dc, TRANSPARENT);
    return 1;
}
void canvas_close(Canvas *c) { SelectObject(c->dc, c->old); DeleteObject(c->bm); DeleteDC(c->dc); }

Look canvas_look(const Canvas *c, float s) { return (Look){ c->dc, c->px, c->w, c->h, s }; }
HFONT ui_font(float px, int bold) { return look_font(px, bold, 0); }

void ui_box(HDC dc, float s, float x, float y, float w, float h, float r, COLORREF fill, COLORREF line, int lw)
{
    HPEN pen = line == NOLINE ? (HPEN)GetStockObject(NULL_PEN) : CreatePen(PS_INSIDEFRAME, lw, line);
    HBRUSH br = fill == NOLINE ? (HBRUSH)GetStockObject(NULL_BRUSH) : CreateSolidBrush(fill);
    HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, br);
    if (r > 0) RoundRect(dc, (int)(x * s), (int)(y * s), (int)((x + w) * s) + 1, (int)((y + h) * s) + 1, (int)(r * 2 * s), (int)(r * 2 * s));
    else Rectangle(dc, (int)(x * s), (int)(y * s), (int)((x + w) * s) + 1, (int)((y + h) * s) + 1);
    SelectObject(dc, op); SelectObject(dc, ob);
    if (line != NOLINE) DeleteObject(pen);
    if (fill != NOLINE) DeleteObject(br);
}

void ui_text(HDC dc, float s, HFONT f, COLORREF c, float x, float y, float w, float h, UINT fmt, const wchar_t *t)
{
    RECT r = { (LONG)(x * s), (LONG)(y * s), (LONG)((x + w) * s), (LONG)((y + h) * s) };
    SelectObject(dc, f);
    SetTextColor(dc, c);
    DrawTextW(dc, t, -1, &r, fmt | DT_NOPREFIX);
}

int ui_upload(const DWORD *px, int w, int h, ID3D11Texture2D **tex, ID3D11ShaderResourceView **srv, int *tw, int *th)
{
    if (!*tex || *tw != w || *th != h) {
        SAFE_RELEASE(*srv); SAFE_RELEASE(*tex);
        D3D11_TEXTURE2D_DESC td = { (UINT)w, (UINT)h, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT,
                                    D3D11_BIND_SHADER_RESOURCE, 0, 0 };
        if (FAILED(ID3D11Device_CreateTexture2D(G.dev, &td, NULL, tex))) return 0;
        ID3D11Device_CreateShaderResourceView(G.dev, (ID3D11Resource *)*tex, NULL, srv);
        *tw = w; *th = h;
    }
    ID3D11DeviceContext_UpdateSubresource(G.ctx, (ID3D11Resource *)*tex, 0, NULL, px, (UINT)w * 4, 0);
    return 1;
}

/* four pixels into one; the ones in the key colour count as see-through */
static DWORD four_to_one(const DWORD *a, const DWORD *b, int alpha, int gamma)
{
    const DWORD four[4] = { a[0], a[1], b[0], b[1] };
    int r = 0, g = 0, bl = 0, n = 0;
    for (int i = 0; i < 4; i++) {
        DWORD c = four[i] & 0xffffff;
        if (c == KEY) continue;
        r += c >> 16 & 255; g += c >> 8 & 255; bl += c & 255; n++;
    }
    if (!n) return 0;
    r /= n; g /= n; bl /= n;
    if (gamma) { r = gamma_inverse(0, r); g = gamma_inverse(1, g); bl = gamma_inverse(2, bl); }
    return (DWORD)(n * alpha / 4) << 24 | (DWORD)r << 16 | (DWORD)g << 8 | (DWORD)bl;
}

void canvas_show(Canvas *c, int alpha, int gamma, ID3D11Texture2D **tex, ID3D11ShaderResourceView **srv, int *tw, int *th)
{
    int w = c->w / 2, h = c->h / 2;
    DWORD *out = malloc((size_t)w * h * 4);
    if (!out) return;
    GdiFlush();
    for (int y = 0; y < h; y++) {
        const DWORD *a = c->px + (size_t)(y * 2) * c->w, *b = a + c->w;
        for (int x = 0; x < w; x++) out[(size_t)y * w + x] = four_to_one(a + x * 2, b + x * 2, alpha, gamma);
    }
    ui_upload(out, w, h, tex, srv, tw, th);
    free(out);
}

void ui_plate(const Plate *p, Shown *to)
{
    const wchar_t *line = p->line;
    int head = p->head, least = p->least;
    float k = p->k;
    HFONT f = look_font(21 * k * 2, 1, 0);
    HDC m = CreateCompatibleDC(NULL);
    HGDIOBJ of = SelectObject(m, f);
    SIZE all = { 0, 0 }, first = { 0, 0 };
    GetTextExtentPoint32W(m, line, (int)wcslen(line), &all);
    GetTextExtentPoint32W(m, line, head, &first);
    SelectObject(m, of); DeleteDC(m);
    int pad = (int)(16 * k * 2), w = (int)all.cx + 2 * pad, h = (int)(38 * k + 0.5f) * 2;
    if (w < least * 2) w = least * 2;
    w &= ~1;
    Canvas cv;
    if (!canvas_open(&cv, w, h, LOOK_STONE)) { DeleteObject(f); return; }
    Look l = canvas_look(&cv, 2 * (k < 0.75f ? 0.75f : k));
    look_raised(&l, (Place){ 0, 0, w / l.s, h / l.s }, LOOK_STONE, 30);
    of = SelectObject(cv.dc, f);
    int x = (w - (int)all.cx) / 2, y = (h - (int)all.cy) / 2;
    SetTextColor(cv.dc, look_ref(LOOK_INK));
    TextOutW(cv.dc, x + first.cx, y, line + head, (int)wcslen(line) - head);
    SetTextColor(cv.dc, look_ref(p->colour));
    TextOutW(cv.dc, x, y, line, head);
    SelectObject(cv.dc, of); DeleteObject(f);
    canvas_show(&cv, 255, 0, &to->tex, &to->srv, &to->w, &to->h);
    canvas_close(&cv);
}

/* one pixel from four on black (a) and four on white (b): straight colour and alpha */
static DWORD over_pixel(const DWORD *a, const DWORD *b, int stride, int gamma)
{
    int v[3] = { 0, 0, 0 }, clear = 0;
    for (int i = 0; i < 4; i++) {
        DWORD on_black = a[(i >> 1) * stride + (i & 1)], on_white = b[(i >> 1) * stride + (i & 1)];
        clear += (int)(on_white >> 8 & 255) - (int)(on_black >> 8 & 255);
        for (int c = 0; c < 3; c++) v[c] += (int)(on_black >> (16 - 8 * c) & 255);
    }
    int alpha = 1020 - clear;
    if (alpha <= 0) return 0;
    DWORD out = (DWORD)(alpha / 4) << 24;
    for (int c = 0; c < 3; c++) {
        int x = v[c] * 255 / alpha;
        if (x > 255) x = 255;
        out |= (DWORD)(gamma ? gamma_inverse(c, x) : x) << (16 - 8 * c);
    }
    return out;
}
void canvas_over(SIZE size, float s, void (*paint)(const Look *l), int gamma, Shown *to)
{
    int w = size.cx, h = size.cy;
    Canvas black, white;
    DWORD *out = malloc((size_t)w * h * 4);
    if (!out) return;
    if (!canvas_open(&black, w * 2, h * 2, 0)) { free(out); return; }
    if (!canvas_open(&white, w * 2, h * 2, 0xffffff)) { canvas_close(&black); free(out); return; }
    Look l = canvas_look(&black, s * 2);
    paint(&l);
    l = canvas_look(&white, s * 2);
    paint(&l);
    GdiFlush();
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            size_t at = (size_t)(y * 2) * black.w + (size_t)x * 2;
            out[(size_t)y * w + x] = over_pixel(black.px + at, white.px + at, black.w, gamma);
        }
    ui_upload(out, w, h, &to->tex, &to->srv, &to->w, &to->h);
    canvas_close(&black); canvas_close(&white);
    free(out);
}

void ui_label(const Look *l, Ink ink, Place p, UINT fmt, const wchar_t *t)
{
    look_text(l, (Ink){ ink.f, LOOK_SINK_LO }, (Place){ p.x + 1, p.y + 1, p.w, p.h }, fmt, t);
    look_text(l, ink, p, fmt, t);
}
