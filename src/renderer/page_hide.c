/* page_hide.c - the game's controls, for the pages, and hiding them behind a page. */
#include "page_kit.h"

static struct { void *form; int n; void *control[MAX_KEPT]; int mode[MAX_KEPT]; } s_hidden[4];

/* ------------------------------------------------------------------ the game's controls, for the pages */
void *page_control(int id) { return pk.form ? page_game->control(pk.form, id) : NULL; }
int page_has(int id) { return page_control(id) != NULL; }
/* how the control was before EE+ hid it */
static int real_mode(void *c)
{
    for (int k = 0; k < 4; k++)
        for (int i = 0; i < s_hidden[k].n; i++)
            if (s_hidden[k].control[i] == c && s_hidden[k].form == pk.form) return s_hidden[k].mode[i];
    return page_game->shown(c);
}
int page_shows(int id)
{
    void *c = page_control(id);
    return c && real_mode(c) != 0;
}
const wchar_t *page_name(int id)
{
    static wchar_t names[16][96];
    static int at;
    wchar_t *out = names[at = (at + 1) % 16];
    void *c = page_control(id);
    out[0] = 0;
    if (c) page_game->name(c, out, 96);
    return out;
}
/* A press is on its way until the game turns over. The next button of the same form has to wait half a second; the same
   one 3 s and 8 pictures: on a slow PC the game needs that long, and a second Start opened a second "Please wait"
   that nobody closed. */
static int press_on_its_way(int id, double now)
{
    if (pk.pressed_form != pk.form) return 0;
    if (id != pk.pressed_id) return now - pk.pressed_t < 500.0;
    return now - pk.pressed_t < 3000.0 || pk.pressed_frames < 8;
}
int page_press(int id)
{
    void *c = page_control(id);
    if (!c || !page_game->has_event(c, CLICK)) {
        ee_log("pages: %s cannot press control %d: the game's own page shows", pk.def ? pk.def->name : "?", id);
        pk.skip = pk.form;                                  /* this once: the next visit tries again */
        return 0;
    }
    double now = ee_now();
    if (press_on_its_way(id, now)) return 1;
    pk.pressed_form = pk.form; pk.pressed_t = now; pk.pressed_id = id; pk.pressed_frames = 0;
    ee_log("pages: %s presses control %d", pk.def ? pk.def->name : "?", id);
    page_game->sound(c);
    page_game->fire(c, CLICK);
    return 1;
}
/* a press the page makes by itself on its way through: once a visit, or again when 20 s led nowhere */
int page_pass(int id)
{
    if (pk.pressed_form == pk.form && pk.pressed_id == id && ee_now() - pk.pressed_t < 20000.0) return 1;
    return page_press(id);
}
void page_fire(int id, int event)
{
    void *c = page_control(id);
    if (c && page_game->has_event(c, event)) page_game->fire(c, event);
}
void page_words(int id, wchar_t *out, int cap)
{
    void *c = page_control(id);
    out[0] = 0;
    if (c) page_game->name(c, out, cap);
}
void page_give_way(void) { pk.skip = pk.form; }
/* controls that came or went since the last frame: listed, and the open page drawn again */
void pk_watch_controls(void *form)
{
    static void *of;
    static int had;
    void *all[128];
    int n = page_game->controls(form, all, 128);
    if (form == of && n == had) return;
    of = form; had = n;
    pk.dirty = 1;
    if (n) pk_trace_form(form);
}
/* a page whose picture never reaches the screen would leave it black: after a second the game's own shows */
void pk_unseen(void)
{
    if (!pk.drawn && pk.unseen >= 60 && ee_now() - pk.opened_at >= 1000.0) {
        ee_log("pages: %s has drawn nothing for a second: the game's own shows", pk.def->name);
        pk.skip = pk.form;
        page_leave();
    }
}
void page_get_text(int id, char *text, int cap)
{
    void *c = page_control(id);
    text[0] = 0;
    if (c) page_game->get_text(c, text, cap);
}
void page_set_text(int id, const char *text)
{
    void *c = page_control(id);
    if (c) page_game->set_text(c, text);
}
static int kept(const PageDef *d, int id)
{
    for (int i = 0; i < d->keeps; i++) if (d->keep[i] == id) return 1;
    return 0;
}
/* PAGE_OVER_GAME: the game's controls are hidden, so only its picture shows behind the page */
void pk_hide_controls(void)
{
    if (pk.def->keeps < 0) return;                         /* the page only adds to the game's screen */
    void *all[MAX_KEPT];
    int n = page_game->controls(pk.form, all, MAX_KEPT), k = 0;
    while (k < 4 && s_hidden[k].form != pk.form) k++;
    if (k == 4) {
        static int next;
        k = next = (next + 1) % 4;
        s_hidden[k].form = pk.form; s_hidden[k].n = 0;
    }
    for (int i = 0; i < n; i++) {
        int mode = page_game->shown(all[i]);
        if (!mode || kept(pk.def, page_game->control_id(all[i]))) continue;
        int at = 0;
        while (at < s_hidden[k].n && s_hidden[k].control[at] != all[i]) at++;
        if (at == MAX_KEPT) continue;
        if (at == s_hidden[k].n) s_hidden[k].n++;
        s_hidden[k].control[at] = all[i]; s_hidden[k].mode[at] = mode;
        page_game->set_shown(all[i], 0);
    }
}
void pk_show_controls(void)
{
    for (int k = 0; k < 4; k++) {
        if (s_hidden[k].form != pk.form) continue;
        for (int i = 0; i < s_hidden[k].n; i++) page_game->set_shown(s_hidden[k].control[i], s_hidden[k].mode[i]);
        s_hidden[k].n = 0; s_hidden[k].form = NULL;
    }
}
