/* look.h - what EE+'s own screens are made of: the stone, parchment and silver of the game's own interface. One set of
   colours and parts for the renderer (canvas.c and the screens in a match) and the launcher.
   Everything is drawn into 32-bit pixels in memory. Places are in layout pixels, s is the scale from them to the picture. */
#ifndef EEPLUS_LOOK_H
#define EEPLUS_LOOK_H
#include <windows.h>
#include <math.h>
#include "look_grain.h"
#define LOOK_FN static __attribute__((unused))

enum {
    LOOK_STONE = 0x969487, LOOK_DARK = 0x504d42, LOOK_SUNK = 0x34322a, LOOK_PARCHMENT = 0xe2d4b2, LOOK_PAGE = 0xf0e8d0,
    LOOK_FIELD = 0x26251e, LOOK_LIST = 0x2f2d25,                            /* a closed list, and an open one */
    LOOK_INK = 0x1f1e18, LOOK_LIGHT = 0xf4f1e6, LOOK_SOFT = 0xddd8c4, LOOK_FAINT = 0xa9a593,     /* text: dark, light, quieter, not to be had */
    LOOK_TITLE = 0xecdcae, LOOK_BLUE = 0x1d3f9c, LOOK_RED = 0x8f1f16, LOOK_WARN = 0xf08c6c, LOOK_GREEN = 0x22d311,
    LOOK_EDGE_HI = 0xcbc9bb, LOOK_EDGE_LO = 0x56544a, LOOK_LINE = 0x26251f,                       /* raised edges, the line around */
    LOOK_SINK_HI = 0xbdbbad, LOOK_SINK_LO = 0x1c1b16, LOOK_SILVER = 0xc4cbc4, LOOK_SILVER_LO = 0x5d625c, LOOK_OVAL = 0x12100c,
    LOOK_RULE = 0x9a8455,                                                    /* lines on parchment */
};
#define LOOK_FACE L"Tahoma"
#define LOOK_TITLE_FACE L"Times New Roman"
enum { LOOK_NORMAL, LOOK_HOVER, LOOK_ON, LOOK_OFF };                         /* a button: ..., chosen, not to be had */

typedef struct { HDC dc; DWORD *px; int w, h; float s; } Look;
typedef struct { float x, y, w, h; } Place;
typedef struct { HFONT f; DWORD c; } Ink;                                    /* what a text is written with */

LOOK_FN Place look_inside(Place p, float by) { return (Place){ p.x + by, p.y + by, p.w - 2 * by, p.h - 2 * by }; }

LOOK_FN int look_clamp(int v, int most) { return v < 0 ? 0 : v > most ? most : v; }
LOOK_FN DWORD look_shade(DWORD c, int by)                                    /* lighter or darker by this much */
{
    DWORD out = 0;
    for (int i = 0; i < 24; i += 8) out |= (DWORD)look_clamp((int)(c >> i & 255) + by, 255) << i;
    return out;
}
LOOK_FN DWORD look_mix(DWORD a, DWORD b, int share)                          /* 0: a, 255: b */
{
    DWORD out = 0;
    for (int i = 0; i < 24; i += 8) {
        int u = (int)(a >> i & 255), v = (int)(b >> i & 255);
        out |= (DWORD)(u + (v - u) * share / 255) << i;
    }
    return out;
}
LOOK_FN LONG look_edge(float at, float s, int most)                         /* a place's edge in the picture, kept inside it */
{
    return look_clamp((int)floorf(at * s + 0.5f), most);
}
LOOK_FN RECT look_rect(const Look *l, Place p)
{
    return (RECT){ look_edge(p.x, l->s, l->w), look_edge(p.y, l->s, l->h), look_edge(p.x + p.w, l->s, l->w), look_edge(p.y + p.h, l->s, l->h) };
}
/* a rectangle of one colour, with this much grain (0: flat) */
LOOK_FN void look_fill(const Look *l, Place p, DWORD c, int grain)
{
    RECT r = look_rect(l, p);
    const signed char *g = look_grain();
    DWORD tone[256];
    int step = (int)(65536 / (l->s > 0.01f ? l->s : 1));
    for (int i = 0; i < 256; i++) tone[i] = look_shade(c, (i - 128) * grain / 128);
    GdiFlush();
    for (int py = r.top; py < r.bottom; py++) {
        DWORD *across = l->px + (size_t)py * l->w;
        const signed char *line = g + ((int)((long long)py * step >> 16) & 255) * 256;
        for (int at_x = r.left; at_x < r.right; at_x++) across[at_x] = tone[line[(int)((long long)at_x * step >> 16) & 255] + 128];
    }
}
LOOK_FN void look_edges(const Look *l, Place p, float t, DWORD top_left, DWORD bottom_right)
{
    look_fill(l, (Place){ p.x, p.y + p.h - t, p.w, t }, bottom_right, 0);
    look_fill(l, (Place){ p.x + p.w - t, p.y, t, p.h }, bottom_right, 0);
    look_fill(l, (Place){ p.x, p.y, p.w, t }, top_left, 0);
    look_fill(l, (Place){ p.x, p.y, t, p.h }, top_left, 0);
}
LOOK_FN void look_stone(const Look *l, Place p) { look_fill(l, p, LOOK_STONE, 34); }
LOOK_FN void look_dark(const Look *l, Place p) { look_fill(l, p, LOOK_DARK, 26); }
/* a raised slab with a line around it */
LOOK_FN void look_raised(const Look *l, Place p, DWORD c, int grain)
{
    Place in = look_inside(p, 1);
    look_fill(l, p, LOOK_LINE, 0);
    look_fill(l, in, c, grain);
    look_edges(l, in, 2, look_shade(c, 53), look_shade(c, -64));
}
/* a place cut into the stone */
LOOK_FN void look_sunk(const Look *l, Place p, DWORD c, int grain)
{
    look_fill(l, p, c, grain);
    look_edges(l, p, 1, LOOK_SINK_LO, LOOK_SINK_HI);
}
/* a button of stone; the chosen one is parchment, pressed in. Returns the colour of its text. */
LOOK_FN DWORD look_button(const Look *l, Place p, int state)
{
    if (state == LOOK_ON) {
        look_fill(l, p, LOOK_PARCHMENT, 14);
        look_edges(l, p, 2, LOOK_LINE, LOOK_SINK_HI);
        return LOOK_INK;
    }
    if (state == LOOK_OFF) {
        look_raised(l, p, 0x6e6c61, 14);
        return 0x3c3a32;
    }
    look_raised(l, p, state == LOOK_HOVER ? 0xaeac9e : LOOK_STONE, 30);
    return LOOK_INK;
}
/* the silver steps in a corner of a panel (bit 0: right, bit 1: bottom), or the line that shows around them */
LOOK_FN void look_corner(const Look *l, Place p, int corner, int silver)
{
    float o = silver ? 2 : 0, larger = silver ? 0 : 2;
    for (int i = 0; i < 4; i++) {
        float w = 36 - 9 * i + larger, h = 9 * (i + 1) + larger;
        look_fill(l, (Place){ corner & 1 ? p.x + p.w - o - w : p.x + o, corner & 2 ? p.y + p.h - o - h : p.y + o, w, h }, silver ? 0xc3c8bd : LOOK_LINE, 0);
    }
}
/* a panel of dark stone in the silver frame of the game's own panels */
LOOK_FN void look_panel(const Look *l, Place p)
{
    look_fill(l, p, LOOK_LINE, 0);
    look_fill(l, look_inside(p, 2), 0xaeb3a9, 0);
    look_fill(l, look_inside(p, 6), LOOK_LINE, 0);
    look_dark(l, look_inside(p, 8));
    for (int corner = 0; corner < 4; corner++) look_corner(l, p, corner, 0);
    for (int corner = 0; corner < 4; corner++) look_corner(l, p, corner, 1);
}
/* the row of small triangles between a header and what is under it: 16 high */
LOOK_FN void look_trim(const Look *l, float x, float y, float w)
{
    look_fill(l, (Place){ x, y, w, 16 }, 0x56544a, 0);
    look_fill(l, (Place){ x, y, w, 1 }, LOOK_LINE, 0);
    look_fill(l, (Place){ x, y + 1, w, 1 }, LOOK_EDGE_HI, 0);
    RECT r = look_rect(l, (Place){ x, y + 3, w, 10 });
    float tooth = 10 * l->s;
    for (int py = r.top; py < r.bottom; py++) {
        float half = (float)(py - r.top + 1) / (float)(r.bottom - r.top) * tooth / 2;
        for (int at_x = r.left; at_x < r.right; at_x++)
            if (fabsf(fmodf((float)at_x, tooth) - tooth / 2) <= half) l->px[(size_t)py * l->w + at_x] = LOOK_EDGE_HI;
    }
    look_fill(l, (Place){ x, y + 14, w, 1 }, LOOK_EDGE_HI, 0);
    look_fill(l, (Place){ x, y + 15, w, 1 }, LOOK_LINE, 0);
}
/* the oval button from its edge inwards */
LOOK_FN DWORD look_oval_tone(float in, int hover)
{
    static const struct { float to; DWORD c; } edge[] = { { 1.5f, LOOK_LINE }, { 3.5f, LOOK_SILVER_LO }, { 6, LOOK_SILVER }, { 7.5f, LOOK_SILVER_LO } };
    for (int i = 0; i < 4; i++) if (in < edge[i].to) return edge[i].c;
    return hover ? LOOK_SUNK : LOOK_OVAL;
}
/* a scroll around this point; way 1 or -1: which side it opens to */
LOOK_FN void look_scroll(const Look *l, float x, float y, float size, int way)
{
    POINT p[40];
    for (int i = 0; i < 40; i++) {
        float a = i * 0.27f, d = size * (0.195f - 0.0037f * i);
        p[i].x = (LONG)(x + way * cosf(a) * d);
        p[i].y = (LONG)(y + sinf(a) * d);
    }
    Polyline(l->dc, p, 40);
}
/* the game's own black oval button in silver, with a scroll at each end */
LOOK_FN void look_oval(const Look *l, Place p, int hover)
{
    RECT r = look_rect(l, p);
    float s = l->s, h = p.h * s, mid = p.y * s + h / 2, x0 = p.x * s + h / 2, x1 = (p.x + p.w) * s - h / 2;
    GdiFlush();
    for (int py = r.top; py < r.bottom; py++)
        for (int at_x = r.left; at_x < r.right; at_x++) {
            float fx = at_x + 0.5f, dx = fmaxf(0, fmaxf(x0 - fx, fx - x1)), in = (h / 2 - hypotf(dx, py + 0.5f - mid)) / s;
            if (in >= 0) l->px[(size_t)py * l->w + at_x] = look_oval_tone(in, hover);
        }
    LOGBRUSH lb = { BS_SOLID, RGB(LOOK_SILVER >> 16 & 255, LOOK_SILVER >> 8 & 255, LOOK_SILVER & 255), 0 };
    HPEN pen = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, (DWORD)(h * 0.05f + 0.5f), &lb, 0, NULL);
    HGDIOBJ old = SelectObject(l->dc, pen);
    look_scroll(l, x0 - h * 0.06f, mid, h, 1);
    look_scroll(l, x1 + h * 0.06f, mid, h, -1);
    SelectObject(l->dc, old);
    DeleteObject(pen);
    GdiFlush();
}
/* a tick box of 24 */
LOOK_FN void look_tick(const Look *l, float x, float y, int on, int hover)
{
    look_sunk(l, (Place){ x, y, 24, 24 }, on || hover ? 0x8b8979 : LOOK_FIELD, 0);
    if (!on) return;
    HPEN pen = CreatePen(PS_SOLID, (int)(3 * l->s + 0.5f), RGB(255, 255, 255));
    HGDIOBJ old = SelectObject(l->dc, pen);
    POINT p[3] = { { (LONG)((x + 6) * l->s), (LONG)((y + 13) * l->s) }, { (LONG)((x + 10) * l->s), (LONG)((y + 17) * l->s) }, { (LONG)((x + 18) * l->s), (LONG)((y + 7) * l->s) } };
    Polyline(l->dc, p, 3);
    SelectObject(l->dc, old);
    DeleteObject(pen);
    GdiFlush();
}
LOOK_FN HFONT look_font(float px, int bold, int title)                       /* px: pixels of the picture */
{
    return CreateFontW(-(int)(px + 0.5f), 0, 0, 0, bold || title ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0,
                       title ? LOOK_TITLE_FACE : LOOK_FACE);
}
LOOK_FN COLORREF look_ref(DWORD c) { return RGB(c >> 16 & 255, c >> 8 & 255, c & 255); }
LOOK_FN void look_text(const Look *l, Ink ink, Place p, UINT fmt, const wchar_t *t)
{
    RECT r = { (LONG)(p.x * l->s), (LONG)(p.y * l->s), (LONG)((p.x + p.w) * l->s), (LONG)((p.y + p.h) * l->s) };
    HGDIOBJ old = SelectObject(l->dc, ink.f);
    SetBkMode(l->dc, TRANSPARENT);
    SetTextColor(l->dc, look_ref(ink.c));
    DrawTextW(l->dc, t, -1, &r, fmt | DT_NOPREFIX);
    SelectObject(l->dc, old);
}
#endif
