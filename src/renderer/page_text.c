/* page_text.c - text in a box, made to fit. */
#include "page_kit.h"

/* ------------------------------------------------------------------ drawing */
const PkStyle pk_style[] = {
    [PT_TEXT] = { 28, 0, LOOK_LIGHT }, [PT_SOFT] = { 28, 0, LOOK_SOFT }, [PT_SMALL] = { 23, 0, LOOK_LIGHT },
    [PT_SMALL_SOFT] = { 23, 0, LOOK_SOFT }, [PT_HEADING] = { 33, 1, LOOK_TITLE }, [PT_INK] = { 28, 0, LOOK_INK },
    [PT_SMALL_INK] = { 23, 0, LOOK_INK }, [PT_HEADING_INK] = { 33, 1, LOOK_BLUE }, [PT_LABEL_INK] = { 23, 1, LOOK_INK }, [PT_TITLE] = { 74, 1, LOOK_TITLE } };

HFONT pk_font(float units, int bold)
{
    static struct { int px, bold; HFONT f; } made[32];
    static int n, next;
    int px = (int)(units * pk.page.look.s + 0.5f);
    for (int i = 0; i < n; i++) if (made[i].px == px && made[i].bold == bold) return made[i].f;
    int i = n < 32 ? n++ : (next = (next + 1) % 32);
    if (made[i].f) DeleteObject(made[i].f);
    made[i].px = px; made[i].bold = bold;
    return made[i].f = look_font((float)px, bold, 0);
}
SIZE pk_measure(HFONT f, const wchar_t *t, int width)           /* pixels; width 0: on one line */
{
    RECT r = { 0, 0, width, 0 };
    HGDIOBJ old = SelectObject(pk.cv.dc, f);
    DrawTextW(pk.cv.dc, t, -1, &r, DT_CALCRECT | DT_NOPREFIX | (width ? DT_WORDBREAK : DT_SINGLELINE));
    SelectObject(pk.cv.dc, old);
    return (SIZE){ r.right, r.bottom };
}
/* the size a text gets in a box of w by h pixels: one line made smaller, then two, before anything is cut */
typedef struct { HFONT font; SIZE size; int wrap, fits; } Fit;
static Fit fit_text(const wchar_t *t, const PkStyle *st, int flags, SIZE box)
{
    float units = st->size;
    int bold = st->bold, w = box.cx, h = box.cy;
    static const float line[3] = { 1.0f, 0.88f, 0.76f }, two[4] = { 1.0f, 0.88f, 0.76f, 0.66f };
    Fit out = { NULL, { 0, 0 }, 0, 1 };
    for (int i = 0; i < 3 && !(flags & PF_WRAP); i++) {
        out.size = pk_measure(out.font = pk_font(units * line[i], bold), t, 0);
        if (out.size.cx <= w && out.size.cy <= h) return out;
    }
    if (flags & PF_CUT) {                                 /* a name of the player's own stays on its line */
        out.size = pk_measure(out.font = pk_font(units * line[2], bold), t, 0);
        out.size.cx = w;
        return out;
    }
    out.wrap = 1;
    for (int i = 0; i < 4; i++) {
        out.size = pk_measure(out.font = pk_font(units * two[i], bold), t, w);
        if (out.size.cx <= w && out.size.cy <= h) return out;
    }
    out.fits = 0;
    return out;
}
float pk_text_in(Place r, PkStyle st, int flags, const wchar_t *t)
{
    if (!t || !*t || r.w <= 0) return 0;
    const Look *l = &pk.page.look;
    UINT fmt = flags & PF_CENTER ? DT_CENTER : flags & PF_RIGHT ? DT_RIGHT : DT_LEFT;
    Fit f = fit_text(t, &st, flags, (SIZE){ (int)(r.w * l->s), (int)(r.h * l->s) + 1 });
    if (!f.fits) {
        pk.misfit++;
        ee_log("pages: a text does not fit its box: %ls", t);
    }
    float high = f.size.cy / l->s;
    Place at = r;
    if (!(flags & PF_TOP) && high < r.h) { at.y = r.y + (r.h - high) / 2; at.h = high + 1; }
    look_text(l, (Ink){ f.font, st.colour }, at, fmt | (f.wrap ? DT_WORDBREAK : DT_SINGLELINE) | (flags & PF_CUT ? DT_END_ELLIPSIS : 0), t);
    return high;
}
float page_text(Page *p, Place r, int style, int flags, const wchar_t *text)
{
    (void)p;
    return pk_text_in(r, pk_style[style], flags, text);
}
