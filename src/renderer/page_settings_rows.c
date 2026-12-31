/* page_settings_rows.c - one row of the Settings page: the game's round buttons, lists and sliders, and EE+'s own
   options. */
#include "page_settings.h"
#include "page_ctl.h"
#include "panel_api.h"

#define LIST_MOST 40

static wchar_t s_item[PS_ROWS_MOST][LIST_MOST][64];
static const wchar_t *s_items[PS_ROWS_MOST][LIST_MOST];

/* too many for a row of buttons: a drop-down of the same round buttons */
void ps_radio_drop(Page *p, int r, Place at)
{
    const Row *o = &ps_row[r];
    int chosen = -1;
    for (int k = 0; k < o->n; k++) {
        s_items[r][k] = o->names[k];
        if (ctl_ticked(o->control + k, 1)) chosen = k;
    }
    if (page_drop(p, ps_part_id(r, 0), at, (PageWords){ s_items[r], o->n }, &chosen)) {
        ctl_tick(o->control + chosen, 1, 1);
        page_redraw();
    }
}
void ps_radio(Page *p, int r, Place at)
{
    const Row *o = &ps_row[r];
    float w = (at.w - 6 * (o->n - 1)) / o->n;
    for (int k = 0; k < o->n; k++) {
        int on = ctl_ticked(o->control + k, 1);
        if (page_button(p, ps_part_id(r, k), (Place){ at.x + k * (w + 6), at.y, w, at.h }, o->names[k],
                        !page_has(o->control + k) ? PB_OFF : on ? PB_ON : 0)) {
            ctl_tick(o->control + k, 1, 1);
            page_redraw();
        }
    }
}
/* a game list as a drop-down: its words are read on each run */
void ps_game_list(Page *p, int r, Place at)
{
    const Row *o = &ps_row[r];
    int combo = o->kind == R_COMBO, n = ctl_rows(o->control, combo), chosen = ctl_chosen(o->control, combo);
    if (n > LIST_MOST) n = LIST_MOST;
    for (int i = 0; i < n; i++) {
        ctl_row(o->control, combo, i, s_item[r][i], 64);
        s_items[r][i] = s_item[r][i];
    }
    int in_match = o->control == 155 && page_shows(GS_NO_RES_IN_MATCH), off = !n || in_match;
    if (off) {
        page_button(p, ps_part_id(r, 0), at, chosen >= 0 && chosen < n ? s_items[r][chosen] : in_match ? L"Not in a match" : L"None to choose", PB_OFF | PB_SUNK);
        return;
    }
    if (page_drop(p, ps_part_id(r, 0), at, (PageWords){ s_items[r], n }, &chosen)) ctl_choose(o->control, combo, chosen);
}
void ps_slider(Page *p, int r, Place at)
{
    const Row *o = &ps_row[r];
    int lo, hi, v = ctl_slider(o->control, &lo, &hi), step = (hi - lo) / 10 ? (hi - lo) / 10 : 1, to = v;
    if (page_button(p, ps_part_id(r, 0), (Place){ at.x, at.y, at.h, at.h }, L"-", v > lo ? 0 : PB_OFF)) to = v - step < lo ? lo : v - step;
    if (page_button(p, ps_part_id(r, 1), (Place){ at.x + at.w - at.h, at.y, at.h, at.h }, L"+", v < hi ? 0 : PB_OFF)) to = v + step > hi ? hi : v + step;
    Place track = { at.x + at.h + 12, at.y + at.h / 2 - 8, at.w - 2 * at.h - 110, 16 };
    look_fill(&p->look, track, LOOK_LINE, 0);
    if (hi > lo) look_fill(&p->look, (Place){ track.x + 2, track.y + 2, (track.w - 4) * (v - lo) / (hi - lo), track.h - 4 }, LOOK_PARCHMENT, 0);
    wchar_t number[16];
    _snwprintf(number, 15, L"%d", v);
    number[15] = 0;
    page_text(p, (Place){ track.x + track.w + 8, at.y, 78, at.h }, PT_SMALL, PF_RIGHT, number);
    if (to != v) {
        ctl_slide(o->control, to);
        page_redraw();
    }
}
void ps_own(Page *p, int r, Place at)
{
    const wchar_t *label, *const *choice;
    int chosen, n = panel_option(ps_row[r].control, &label, &choice, &chosen);
    if (!n) return;
    page_text(p, (Place){ at.x, at.y - 34, at.w, 30 }, PT_SMALL, PF_LEFT, label);
    float w = (at.w - 6 * (n - 1)) / n;
    for (int k = 0; k < n; k++)
        if (page_button(p, ps_part_id(r, k), (Place){ at.x + k * (w + 6), at.y, w, at.h }, choice[k], chosen == k ? PB_ON : 0)) {
            panel_option_choose(ps_row[r].control, k);
            page_redraw();
        }
}
void ps_switch_row(Page *p, int r, Place at)
{
    const wchar_t *label;
    int on = panel_switch(ps_row[r].control, &label);
    if (on < 0) return;
    if (page_tick(p, ps_part_id(r, 0), at, label, &on)) panel_switch_flip(ps_row[r].control);
}
