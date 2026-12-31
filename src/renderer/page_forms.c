/* page_forms.c - which page is up: opening over the game's form, stepping aside, and each frame. */
#include "page_kit.h"
#include "page_ctl.h"

static int s_enabled;
static PageDef *s_pages;
static void *s_last_form;
static PageDef *s_called;                                 /* page_call's page, and the form it came up over */
static void *s_called_over;
static struct { const PageDef *def; void *form; int focus; Scroll scroll[32]; } s_below;

void page_call(PageDef *def)
{
    s_called = def;
    s_called_over = page_game->form();
}
void page_leave(void) { s_called = NULL; }

void page_register(PageDef *def)
{
    def->next = s_pages;
    s_pages = def;
}

/* Steam shows a form before its controls are in it: asked again on every frame, said once */
static int complete(const PageDef *d, void *form)
{
    static void *said;
    for (int i = 0; i < d->needs; i++)
        if (!page_game->control(form, d->need[i])) {
            if (said != form) ee_log("pages: %s waits: the form has no control %d", d->name, d->need[i]);
            said = form;
            return 0;
        }
    return 1;
}
static void close_page(int restore)
{
    if (!pk.def) return;
    ee_log("pages: %s closes", pk.def->name);
    if (restore && pk.def->flags & PAGE_OVER_GAME) pk_show_controls();
    pk.def = NULL; pk.form = NULL;
    pk.nseen = 0; pk.rendered = 0;
}
static void open_page(PageDef *d, void *form, int back)
{
    pk.def = d; pk.form = form;
    pk.finder = pk.focus = pk.keys = pk.drop = pk.nseen = pk.modal = pk.hover = pk.act = pk.esc = 0;
    pk.hover_row = -1;
    pk.pressed_form = NULL;
    memset(pk.scroll, 0, sizeof pk.scroll);
    pk.dirty = 1;
    pk.drawn = pk.unseen = 0;
    pk.opened_at = ee_now();
    ee_log("pages: %s opens", d->name);
    if (d->opened && !back) d->opened();
}
/* a form the game did not show before: nothing is skipped, and a called page over another form closes */
static void form_changed(void *form, int id)
{
    s_last_form = form;
    pk.skip = NULL;
    s_enabled = -1;
    if (s_called && form != s_called_over) s_called = NULL;
    ee_log("pages: the game shows form %d", id);
}
/* the registered page for the form on top, when it is switched on and all its controls are there */
static PageDef *page_of(void *form, int id)
{
    PageDef *d = s_pages;
    while (d && (d->form != id || !d->form)) d = d->next;
    if (!d || !form || form == pk.skip) return NULL;
    if (s_enabled < 0) s_enabled = page_game->enabled(d->name);
    if (d == pk.def && form == pk.form) return d;
    return s_enabled && complete(d, form) && (!d->fits || d->fits(form)) ? d : NULL;
}
/* the page that is up gives way to the one wanted now */
static void change_page(PageDef *want, void *form)
{
    if (pk.def && want == pk.def && form == pk.form && (!form || pk.skip != form)) return;
    pk_keep_under(want && want->flags & PAGE_CARD ? pk.def : NULL);
    if (pk.def) {
        if (want && want == s_called && pk.def != s_called) {
            s_below.def = pk.def; s_below.form = pk.form; s_below.focus = pk.focus;
            memcpy(s_below.scroll, pk.scroll, sizeof pk.scroll);
        }
        /* the question box is one form used for every question, its buttons set each time: it gets them back as
           soon as its card goes, or the next one would be read from what was there before */
        close_page((pk.skip && pk.skip == pk.form) || pk.def->flags & PAGE_CARD);
    }
    if (!want || !pk_canvas_fits()) return;
    int back = want == s_below.def && form == s_below.form;
    open_page(want, form, back);
    if (back) {
        pk.focus = s_below.focus;
        memcpy(pk.scroll, s_below.scroll, sizeof pk.scroll);
        s_below.def = NULL;
    }
}
static int own_form_up(const void *form)
{
    if (!pk.def || !pk.def->form) return 0;
    return form == pk.form && pk.skip != form;
}
void page_frame(void)
{
    void *form = page_game->form();
    int id = form ? page_game->form_id(form) : 0;
    pk.pressed_frames++;
    if (form != s_last_form) form_changed(form, id);
    if (form) pk_watch_controls(form);
    PageDef *want = s_called ? s_called : page_of(form, id);
    /* a page whose own form is still up stays, whatever its ini or controls say now */
    if (!want && own_form_up(form)) want = pk.def;
    change_page(want, form);
    if (!pk.def || !pk_canvas_fits()) return;
    if (pk.def->flags & PAGE_OVER_GAME && pk.def->form) {
        pk_hide_controls();
        if (!(pk.def->flags & PAGE_CARD)) pk_picture_keep();   /* under a question the game still draws its own page */
    }
    pk_hover();
    if (pk.dirty || ctl_changed()) pk_run();
    if (pk.rendered) { pk.rendered = 0; pk_upload(); }
    pk_unseen();
}
