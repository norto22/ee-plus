/* page_parts.c - parts that are used by a click: areas, buttons and ticks. */
#include "page_kit.h"

Part *pk_part(int id, int kind, Place r, int flags)
{
    static Part none;
    Part *a = pk.n < MAX_PARTS ? &pk.parts[pk.n++] : &none;
    *a = (Part){ id, kind, flags, id >= OVERLAY_ID, 0, 0, r };
    return a;
}
/* 1 once, in the run after the part was used */
int pk_used(int id, int flags)
{
    if (pk.act != id) return 0;
    pk.act = 0;
    if (flags & PB_OFF) return 0;
    pk.again = 1;
    return 1;
}
int page_state(int id) { return pk.hover == id || (pk.keys && pk.focus == id) ? LOOK_HOVER : LOOK_NORMAL; }
void pk_ring(int id, Place r)
{
    if (pk.keys && pk.focus == id) look_edges(&pk.page.look, look_inside(r, 1), 3, LOOK_TITLE, LOOK_TITLE);
}
int page_area(Page *p, int id, Place r, int flags)
{
    (void)p;
    pk_part(id, K_PART, r, flags);
    return pk_used(id, flags);
}
int page_button(Page *p, int id, Place r, const wchar_t *label, int flags)
{
    const Look *l = &p->look;
    int hover = page_state(id) == LOOK_HOVER && !(flags & PB_OFF);
    DWORD ink;
    if (flags & PB_SUNK && !(flags & PB_ON)) {
        look_sunk(l, r, hover ? 0x4a483d : LOOK_SUNK, 14);
        ink = flags & PB_OFF ? LOOK_FAINT : LOOK_LIGHT;
    } else {
        ink = look_button(l, r, flags & PB_OFF ? LOOK_OFF : flags & PB_ON ? LOOK_ON : hover ? LOOK_HOVER : LOOK_NORMAL);
    }
    pk_text_in((Place){ r.x + 16, r.y + 4, r.w - 32, r.h - 8 }, (PkStyle){ 28, (flags & PB_ON) != 0, ink }, flags & PB_LEFT ? PF_LEFT : PF_CENTER, label);
    pk_ring(id, r);
    page_solid(p, r);
    return page_area(p, id, r, flags);
}
int page_oval(Page *p, int id, Place r, const wchar_t *label, int flags)
{
    look_oval(&p->look, r, page_state(id) == LOOK_HOVER && !(flags & PB_OFF));
    /* the scrolls at both ends take a little more than the oval's height */
    pk_text_in((Place){ r.x + r.h * 0.8f, r.y + 6, r.w - r.h * 1.6f, r.h - 12 }, (PkStyle){ 31, 1, flags & PB_OFF ? LOOK_FAINT : 0xffffff }, PF_CENTER, label);
    if (pk.keys && pk.focus == id) look_edges(&p->look, look_inside(r, -4), 3, LOOK_TITLE, LOOK_TITLE);
    page_solid(p, r);
    return page_area(p, id, r, flags);
}
int page_tick(Page *p, int id, Place r, const wchar_t *label, int *on)
{
    int hover = page_state(id) == LOOK_HOVER;
    look_tick(&p->look, r.x, r.y + (r.h - 24) / 2, *on, hover);
    pk_text_in((Place){ r.x + 36, r.y, r.w - 36, r.h }, (PkStyle){ 28, 0, hover ? LOOK_TITLE : LOOK_LIGHT }, PF_LEFT, label);
    pk_ring(id, r);
    page_solid(p, r);
    if (!page_area(p, id, r, 0)) return 0;
    *on = !*on;
    return 1;
}
