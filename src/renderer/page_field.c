/* page_field.c - the line to type in, the list that drops down and the question. */
#include "page_kit.h"

/* what was typed goes to the end of the text; 1 when it changed */
static int typed_into(wchar_t *text, int cap)
{
    int n = (int)wcslen(text), key = pk.typed;
    pk.typed = 0;
    if (key == -1 && n) text[n - 1] = 0;
    else if (key > 0 && n + 1 < cap) { text[n] = (wchar_t)key; text[n + 1] = 0; }
    else return 0;
    pk.again = 1;
    return 1;
}
/* the field's words with the writing mark after them, or the hint */
static void field_words(const Page *p, Place r, const wchar_t *text, const wchar_t *hint, int focus)
{
    Place in = { r.x + 15, r.y + 2, r.w - 30, r.h - 4 };
    if (*text) {                                          /* the end of a long text stays in sight */
        const wchar_t *from = text;
        HFONT f = pk_font(28, 0);
        while (from[1] && pk_measure(f, from, 0).cx > (int)(in.w * p->look.s) - 4) from++;
        look_text(&p->look, (Ink){ f, LOOK_LIGHT }, in, DT_LEFT | DT_VCENTER | DT_SINGLELINE, from);
        if (focus) {
            float x = in.x + pk_measure(f, from, 0).cx / p->look.s + 2;
            look_fill(&p->look, (Place){ x, r.y + 10, 3, r.h - 20 }, LOOK_LIGHT, 0);
        }
    } else {
        if (hint) pk_text_in(in, (PkStyle){ 28, 0, LOOK_SOFT }, PF_LEFT, hint);
        if (focus) look_fill(&p->look, (Place){ in.x - 5, r.y + 10, 3, r.h - 20 }, LOOK_LIGHT, 0);
    }
}
int page_field(Page *p, int id, Place r, PageTyped to)
{
    if (to.hint && !wcscmp(to.hint, L"Type to find")) pk.finder = id;
    int focus = pk.focus == id, changed = focus && pk.typed ? typed_into(to.text, to.cap) : 0;
    if (pk.act == id) pk.act = 0;                           /* a click only gives it the keyboard */
    look_sunk(&p->look, r, LOOK_SUNK, 0);
    if (focus) look_edges(&p->look, r, 2, LOOK_TITLE, LOOK_TITLE);
    field_words(p, r, to.text, to.hint, focus);
    page_solid(p, r);
    pk_part(id, K_FIELD, r, 0);
    return changed;
}
int page_drop(Page *p, int id, Place r, PageWords words, int *chosen)
{
    const wchar_t *const *names = words.names;
    int n = words.n;
    int ret = 0;
    if (pk.drop == id && pk.act >= OVERLAY_ID && pk.act < OVERLAY_ID + n) {
        ret = *chosen != pk.act - OVERLAY_ID;
        *chosen = pk.act - OVERLAY_ID;
        pk.act = 0; pk.drop = 0; pk.focus = id; pk.again = 1;
    }
    int hover = page_state(id) == LOOK_HOVER;
    look_sunk(&p->look, r, hover ? LOOK_LIST : LOOK_FIELD, 0);
    pk_text_in((Place){ r.x + 12, r.y + 2, r.w - r.h - 20, r.h - 4 }, (PkStyle){ 28, 0, LOOK_LIGHT }, PF_LEFT, *chosen >= 0 && *chosen < n ? names[*chosen] : L"");
    look_button(&p->look, (Place){ r.x + r.w - r.h, r.y, r.h, r.h }, hover ? LOOK_HOVER : LOOK_NORMAL);
    pk_text_in((Place){ r.x + r.w - r.h, r.y, r.h, r.h }, (PkStyle){ 20, 0, LOOK_INK }, PF_CENTER, L"\x25bc");
    pk_ring(id, r);
    page_solid(p, r);
    if (page_area(p, id, r, 0)) {
        pk.drop = pk.drop == id ? 0 : id;
        pk.drop_at = *chosen;
    }
    if (pk.drop == id) { pk.drop_names = names; pk.drop_n = n; pk.drop_r = r; }
    return ret;
}
/* the open list, over everything the page drew */
void pk_drop_list(void)
{
    if (!pk.drop || !pk.drop_names) return;
    const Look *l = &pk.page.look;
    float row = 48, h = pk.drop_n * row + 8;
    Place r = { pk.drop_r.x, pk.drop_r.y + pk.drop_r.h, pk.drop_r.w, h };
    if (r.y + h > pk.page.h - 8) r.y = pk.drop_r.y - h;
    if (r.y < 8) r.y = 8;
    look_fill(l, r, LOOK_LIST, 0);
    look_edges(l, r, 2, LOOK_SINK_HI, LOOK_SINK_HI);
    page_solid(&pk.page, r);
    for (int i = 0; i < pk.drop_n; i++) {
        Place one = { r.x + 4, r.y + 4 + i * row, r.w - 8, row };
        if (pk.hover == OVERLAY_ID + i || (pk.keys && pk.drop_at == i)) look_fill(l, one, LOOK_BLUE, 0);
        pk_text_in((Place){ one.x + 8, one.y, one.w - 16, one.h }, (PkStyle){ 28, 0, LOOK_LIGHT }, PF_LEFT, pk.drop_names[i]);
        pk_part(OVERLAY_ID + i, K_PART, one, 0);
    }
}
int page_ask(Page *p, int id, const wchar_t *question, const wchar_t *const *answers, int n)
{
    int ret = -1;
    (void)id;
    if (pk.act >= ASK_ID && pk.act < ASK_ID + n) { ret = pk.act - ASK_ID; pk.act = 0; pk.again = 1; }
    if (pk.modal && pk.esc) { ret = n - 1; pk.esc = 0; pk.again = 1; }
    if (ret >= 0) return ret;
    GdiFlush();
    for (size_t i = 0; i < (size_t)pk.cv.w * pk.cv.h; i++) pk.cv.px[i] = pk.cv.px[i] >> 1 & 0x7f7f7f;
    page_solid(p, (Place){ 0, 0, p->w, p->h });
    Place box = { p->w / 2 - 370, 340, 740, 400 };
    Place in = page_silver(p, box);
    pk_text_in((Place){ in.x, in.y, in.w, in.h - 100 }, (PkStyle){ 33, 0, LOOK_LIGHT }, PF_CENTER | PF_WRAP, question);
    float w = (in.w - 19 * (n - 1)) / n;
    if (w > 300) w = 300;
    float x = p->w / 2 - (w * n + 19 * (n - 1)) / 2;
    for (int i = 0; i < n; i++)
        page_oval(p, ASK_ID + i, (Place){ x + i * (w + 19), in.y + in.h - 76, w, 70 }, answers[i], 0);
    return -1;
}
int page_escape(Page *p)
{
    (void)p;
    if (!pk.esc || pk.modal) return 0;                      /* a question takes Esc itself */
    pk.esc = 0;
    pk.again = 1;
    return 1;
}
