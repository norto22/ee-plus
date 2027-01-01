/* page_ground.c - what a page draws on: grounds, panels, pictures and footer places. */
#include "page_kit.h"

static DWORD *s_ground;                                   /* the dark ground, made once for each size */
static int s_ground_w, s_ground_h;

void page_solid(Page *p, Place r)
{
    (void)p;
    if (pk.nsolid < MAX_SOLID) pk.solid[pk.nsolid++] = r;
}
Place page_ground(Page *p, const wchar_t *title)
{
    const Look *l = &p->look;
    Place all = { 0, 0, p->w, p->h };
    size_t bytes = (size_t)pk.cv.w * pk.cv.h * 4;
    if (s_ground && s_ground_w == pk.cv.w && s_ground_h == pk.cv.h) {
        GdiFlush();
        memcpy(pk.cv.px, s_ground, bytes);
    } else {
        look_dark(l, all);
        free(s_ground);
        s_ground = malloc(bytes);
        if (s_ground) { memcpy(s_ground, pk.cv.px, bytes); s_ground_w = pk.cv.w; s_ground_h = pk.cv.h; }
    }
    look_stone(l, (Place){ 0, 0, p->w, 143 });
    look_fill(l, (Place){ 0, 143, p->w, 3 }, LOOK_LINE, 0);
    look_trim(l, 0, 146, p->w);
    pk_text_in((Place){ 48, 20, p->w * 0.55f, 106 }, (PkStyle){ 58, 1, LOOK_INK }, PF_LEFT, title);
    page_solid(p, all);
    return (Place){ 48, 200, p->w - 96, 750 };
}
Place page_pan(Page *p, Place r, const wchar_t *heading)
{
    look_sunk(&p->look, r, LOOK_SUNK, 20);
    page_solid(p, r);
    Place in = look_inside(r, 23);
    if (heading) {
        page_text(p, (Place){ in.x, in.y, in.w, 40 }, PT_HEADING, PF_LEFT, heading);
        in.y += 53; in.h -= 53;
    }
    return in;
}
Place page_parch(Page *p, Place r, const wchar_t *heading)
{
    look_fill(&p->look, r, LOOK_PAGE, 14);
    look_edges(&p->look, r, 2, LOOK_RULE, LOOK_RULE);
    page_solid(p, r);
    Place in = look_inside(r, 23);
    if (heading) {
        page_text(p, (Place){ in.x, in.y, in.w, 40 }, PT_HEADING_INK, PF_LEFT, heading);
        in.y += 53; in.h -= 53;
    }
    return in;
}
Place page_silver(Page *p, Place r)
{
    look_panel(&p->look, r);
    page_solid(p, r);
    return look_inside(r, 40);
}
void page_picture(Page *p, Place r, float u, float v)
{
    look_fill(&p->look, r, LOOK_LINE, 0);
    look_fill(&p->look, look_inside(r, 2), LOOK_FIELD, 20);
    if (pk.npics < MAX_PICS) { pk.pics[pk.npics].r = look_inside(r, 2); pk.pics[pk.npics].u = u; pk.pics[pk.npics].v = v; pk.npics++; }
}
void page_painting(Page *p, Place r) { (void)p; pk.painting = r; }
Place page_foot(const Page *p, int side, float w)
{
    float x = side ? p->w - 48 - pk.foot[1] - w : 48 + pk.foot[0];
    pk.foot[side != 0] += w + 19;
    return (Place){ x, 976, w, 70 };
}
void page_columns(Place r, const float *weights, int n, float gap, Place *out)
{
    float sum = 0, x = r.x;
    for (int i = 0; i < n; i++) sum += weights[i];
    for (int i = 0; i < n; i++) {
        float w = (r.w - gap * (n - 1)) * weights[i] / sum;
        out[i] = (Place){ x, r.y, w, r.h };
        x += w + gap;
    }
}
void page_redraw(void) { pk.dirty = 1; }

void page_image(Page *p, Place r, PagePicture from)
{
    int w = from.w, h = from.h;
    if (!from.px || w <= 0 || h <= 0 || from.stride < w) return;
    DWORD *own = malloc((size_t)w * h * 4);               /* the rows side by side, as GDI reads them */
    if (!own) return;
    for (int y = 0; y < h; y++) memcpy(own + (size_t)y * w, from.px + (size_t)y * from.stride, (size_t)w * 4);
    BITMAPINFO bi = { .bmiHeader = { .biSize = sizeof bi.bmiHeader, .biWidth = w, .biHeight = -h, .biPlanes = 1, .biBitCount = 32 } };
    RECT to = look_rect(&p->look, r);
    SetStretchBltMode(p->look.dc, HALFTONE);
    SetBrushOrgEx(p->look.dc, 0, 0, NULL);
    StretchDIBits(p->look.dc, to.left, to.top, to.right - to.left, to.bottom - to.top, 0, 0, w, h, own, &bi, DIB_RGB_COLORS, SRCCOPY);
    free(own);
    page_solid(p, r);
}
