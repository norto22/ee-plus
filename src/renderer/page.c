/* page.c - the kit of EE+'s pages (page.h): one run of the page that is up, its parts and its canvas.
   The kit: page_forms.c which page is up; page_hide.c the game's controls; page_engine.c and page_words.c the game;
   page_text.c and page_ground.c drawing; page_parts.c, page_field.c and page_list.c the parts; page_pointer.c,
   page_keys.c and page_arrows.c input; page_window.c the picture on the window. What they share: page_kit.h.
   Everything runs on the game's thread except page_draw, which only shows what is already there. */
#include "page_kit.h"
#include "page_ctl.h"

struct PageKit pk;
char page_wanted_save[260];

int pk_usable(const Part *a) { return !(a->flags & PB_OFF) && a->kind != K_TEXT ? 1 : a->kind == K_TEXT && a->row_count * a->row_h > a->r.h; }
int pk_overlay_up(void)
{
    for (int i = 0; i < pk.nseen; i++) if (pk.seen[i].overlay) return 1;
    return 0;
}
const Part *pk_part_of(int id)
{
    for (int i = 0; i < pk.nseen; i++) if (pk.seen[i].id == id) return &pk.seen[i];
    return NULL;
}
/* the keyboard's place is on a part that can be used: the default one, else the first */
static int settle_focus(void)
{
    int over = pk_overlay_up();
    const Part *a = pk_part_of(pk.focus);
    if (a && pk_usable(a) && (!over || a->overlay)) return 0;
    int to = 0;
    for (int i = 0; i < pk.nseen; i++) {
        a = &pk.seen[i];
        if (!pk_usable(a) || (over && !a->overlay) || a->kind == K_TEXT) continue;
        if (!to) to = a->id;
        if (a->flags & PB_DEFAULT) { to = a->id; break; }
    }
    if (to == pk.focus) return 0;
    pk.focus = to;
    return 1;
}
/* the pixels that cover the game's picture get their alpha; a picture's place stays open */
static void alpha_of(Place r, DWORD alpha)
{
    RECT c = look_rect(&pk.page.look, r);
    for (int y = c.top; y < c.bottom; y++) {
        DWORD *row = pk.cv.px + (size_t)y * pk.cv.w;
        for (int x = c.left; x < c.right; x++) row[x] = (row[x] & 0xffffff) | alpha;
    }
}
static void draw_page(void)
{
    pk.n = pk.nsolid = pk.npics = pk.misfit = 0;
    pk.foot[0] = pk.foot[1] = 0;
    if (!(pk.def->flags & PAGE_CARD)) pk.painting = (Place){ 0, 0, 0, 0 };      /* under a question it stays where it is */
    GdiFlush();
    if (pk.back && pk.def->flags & PAGE_CARD) memcpy(pk.cv.px, pk.back, (size_t)pk.cv.w * pk.cv.h * 4);
    else memset(pk.cv.px, 0, (size_t)pk.cv.w * pk.cv.h * 4);
    pk.modal = 0;
    for (int i = 0; i < pk.nseen; i++) if (pk.seen[i].id >= ASK_ID) pk.modal = 1;
    pk.def->build(&pk.page);
    pk_drop_list();
    GdiFlush();
    for (int i = 0; i < pk.nsolid; i++) alpha_of(pk.solid[i], 0xff000000u);
    for (int i = 0; i < pk.npics; i++) if (!pk.drop && !pk.modal) alpha_of(pk.pics[i].r, 0);
    memcpy(pk.seen, pk.parts, (size_t)pk.n * sizeof pk.parts[0]);
    pk.nseen = pk.n;
    pk.modal = 0;
    for (int i = 0; i < pk.nseen; i++) if (pk.seen[i].id >= ASK_ID) pk.modal = 1;
}
void pk_run(void)
{
    if (!pk.def || !pk.cv_ok) return;
    pk.dirty = 0;
    ctl_forget();
    for (int i = 0; i < 4; i++) {
        pk.again = 0;
        draw_page();
        pk.act = pk.esc = pk.typed = pk.listkey = pk.enter_row = 0;     /* what no part took is over */
        if (!pk.again && !settle_focus()) break;
    }
    pk.rendered = 1;
}

/* ------------------------------------------------------------------ for the tests */
int page_parts(PagePart *out, int max)
{
    int n = 0;
    for (int i = 0; i < pk.nseen && n < max; i++) out[n++] = (PagePart){ pk.seen[i].id, pk.seen[i].overlay, pk.seen[i].r };
    return n;
}
int page_misfits(void) { return pk.misfit; }
const Page *page_shown_page(void) { return &pk.page; }
const char *page_open_name(void) { return pk.def ? pk.def->name : ""; }
const DWORD *page_pixels(int *w, int *h)
{
    if (!pk.cv_ok) return NULL;
    GdiFlush();
    *w = pk.cv.w; *h = pk.cv.h;
    return pk.cv.px;
}
