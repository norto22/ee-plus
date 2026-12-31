/* page_settings.c - EE+'s Settings page over the game's Game Settings (form 5), from the menu and in a match: the
   game's own options and EE+'s (the F12 panel's) on tabs. The game's options are its own controls, changed as a
   click changes them; OK and Cancel are the game's, and EE+'s are kept or taken back with them. */
#include "page.h"
#include "page_ctl.h"
#include "page_settings.h"
#include "panel_api.h"

enum { GS_OK = 163, GS_CANCEL = 164, GS_DEFAULTS = 229 };
enum { TAB_DISPLAY, TAB_GRAPHICS, TAB_WORLD, TAB_AUDIO, TAB_INTERFACE, TABS };
const Row ps_row[] = {
    { TAB_DISPLAY, R_LIST, 155, 0, L"Screen size", { 0 } },
    { TAB_DISPLAY, R_COMBO, 151, 0, L"Video card", { 0 } },
    { TAB_DISPLAY, R_LIST, 153, 0, L"3D rendering", { 0 } },
    { TAB_DISPLAY, R_OWN, PO_FPS, 0, 0, { 0 } },
    { TAB_DISPLAY, R_OWN, PO_VSYNC, 0, 0, { 0 } },
    { TAB_DISPLAY, R_OWN, PO_COUNTER, 0, 0, { 0 } },
    { TAB_DISPLAY, R_TICK, 157, 0, L"Allow zoom", { 0 } },
    { TAB_DISPLAY, R_TICK, 158, 0, L"Show blood", { 0 } },

    { TAB_GRAPHICS, R_OWN, PO_PRESET, 0, 0, { 0 } },
    { TAB_GRAPHICS, R_OWN, PO_AA, 0, 0, { 0 } },
    { TAB_GRAPHICS, R_OWN, PO_SHADOWS, 0, 0, { 0 } },
    { TAB_GRAPHICS, R_OWN, PO_WATER, 0, 0, { 0 } },
    { TAB_GRAPHICS, R_OWN, PO_AO, 0, 0, { 0 } },
    { TAB_GRAPHICS, R_OWN, PO_WORLD, 0, 0, { 0 } },
    { TAB_GRAPHICS, R_OWN, PO_WEATHER, 0, 0, { 0 } },
    { TAB_GRAPHICS, R_RADIO, 3011, 6, L"Game detail", { L"Lowest", L"Low", L"Middle", L"High", L"Highest", L"Custom" } },
    { TAB_GRAPHICS, R_RADIO, 3019, 3, L"Model detail", { L"High", L"Medium", L"Low" } },
    { TAB_GRAPHICS, R_RADIO, 3023, 3, L"Effects detail", { L"High", L"Medium", L"Low" } },
    { TAB_GRAPHICS, R_TICK, 3026, 0, L"Sharp filtering", { 0 } },
    { TAB_GRAPHICS, R_TICK, 3027, 0, L"Fine lighting", { 0 } },
    { TAB_GRAPHICS, R_TICK, 3028, 0, L"Large textures", { 0 } },
    { TAB_GRAPHICS, R_TICK, 3030, 0, L"The game's shadows", { 0 } },
    { TAB_GRAPHICS, R_TICK, 3031, 0, L"The game's clouds", { 0 } },
    { TAB_GRAPHICS, R_TICK, 3032, 0, L"The game's weather", { 0 } },
    { TAB_GRAPHICS, R_TICK, 3287, 0, L"The game's anti-aliasing", { 0 } },

    { TAB_WORLD, R_SWITCH, 0, 0, 0, { 0 } }, { TAB_WORLD, R_SWITCH, 1, 0, 0, { 0 } }, { TAB_WORLD, R_SWITCH, 2, 0, 0, { 0 } },
    { TAB_WORLD, R_SWITCH, 3, 0, 0, { 0 } }, { TAB_WORLD, R_SWITCH, 4, 0, 0, { 0 } }, { TAB_WORLD, R_SWITCH, 5, 0, 0, { 0 } },
    { TAB_WORLD, R_SWITCH, 6, 0, 0, { 0 } },

    { TAB_AUDIO, R_SLIDER, 174, 0, L"Music volume", { 0 } },
    { TAB_AUDIO, R_RADIO, 176, 3, L"Music", { L"High quality", L"Low quality", L"Off" } },
    { TAB_AUDIO, R_SLIDER, 183, 0, L"Sound volume", { 0 } },
    { TAB_AUDIO, R_SLIDER, 187, 0, L"Sounds at once", { 0 } },
    { TAB_AUDIO, R_TICK, 804, 0, L"Ambient sounds", { 0 } },
    { TAB_AUDIO, R_TICK, 3400, 0, L"Battlefield sounds", { 0 } },     /* only The Art of Conquest has it */

    { TAB_INTERFACE, R_SLIDER, 218, 0, L"Scroll speed", { 0 } },
    { TAB_INTERFACE, R_SLIDER, 444, 0, L"Drag scroll speed", { 0 } },
    { TAB_INTERFACE, R_SLIDER, 225, 0, L"Mouse sensitivity", { 0 } },
    { TAB_INTERFACE, R_RADIO, 222, 2, L"Mouse", { L"Right-handed", L"Left-handed" } },
    { TAB_INTERFACE, R_SLIDER, 3073, 0, L"Autosave every (minutes)", { 0 } },
    { TAB_INTERFACE, R_SLIDER, 3076, 0, L"Autosaves kept", { 0 } },
    { TAB_INTERFACE, R_COMBO, 3372, 0, L"Network adapter", { 0 } },
};
#define ROWS ((int)(sizeof ps_row / sizeof ps_row[0]))
_Static_assert(ROWS <= PS_ROWS_MOST, "page_settings.h: PS_ROWS_MOST");

static int s_tab, s_ask;

static void one_row(Page *p, int r, Place cell)
{
    const Row *o = &ps_row[r];
    Place at = { cell.x, cell.y + 34, cell.w, 48 };
    if (o->kind == R_OWN) { ps_own(p, r, at); return; }
    if (o->kind == R_SWITCH) { ps_switch_row(p, r, at); return; }
    if (o->kind == R_TICK) {
        int on = ctl_ticked(o->control, 0);
        if (!page_has(o->control)) return;
        if (page_tick(p, ps_part_id(r, 0), at, o->label, &on)) ctl_tick(o->control, 0, on);
        return;
    }
    page_text(p, (Place){ cell.x, cell.y, cell.w, 30 }, PT_SMALL, PF_LEFT, o->label);
    if (o->kind == R_RADIO) (o->n > 3 ? ps_radio_drop : ps_radio)(p, r, at);
    else if (o->kind == R_SLIDER) ps_slider(p, r, at);
    else ps_game_list(p, r, at);
}
/* the tab's rows in columns, filled down and then across */
static void tab_rows(Page *p, Place body)
{
    int columns = s_tab == TAB_GRAPHICS ? 3 : 2, per = s_tab == TAB_GRAPHICS ? 7 : 6, at = 0;
    float gap = 64, w = (body.w - gap * (columns - 1)) / columns, h = body.h / per;
    if (h > 100) h = 100;
    for (int r = 0; r < ROWS; r++) {
        if (ps_row[r].tab != s_tab) continue;
        one_row(p, r, (Place){ body.x + (at / per) * (w + gap), body.y + (at % per) * h, w, h });
        at++;
    }
}
static void defaults_question(Page *p)
{
    static const wchar_t *const yes_no[2] = { L"Yes", L"No" };
    if (!s_ask) return;
    int a = page_ask(p, 1, L"Set every setting back to how it was first?", yes_no, 2);
    if (a < 0) return;
    s_ask = 0;
    if (a == 0) {
        panel_settings_default();
        page_press(GS_DEFAULTS);
    }
    page_redraw();
}
static void build(Page *p)
{
    static const wchar_t *const tab[TABS] = { L"Display", L"Graphics", L"Living world", L"Audio", L"Interface" };
    Place body = page_ground(p, L"Game Settings"), col[TABS];
    static const float weights[TABS] = { 1, 1, 1, 1, 1 };
    page_columns((Place){ body.x, body.y, body.w > 1400 ? 1400 : body.w, 60 }, weights, TABS, 12, col);
    for (int i = 0; i < TABS; i++)
        if (page_button(p, 1 + i, col[i], tab[i], i == s_tab ? PB_ON : 0)) {
            s_tab = i;
            page_redraw();
        }
    Place in = page_pan(p, (Place){ body.x, body.y + 76, body.w, body.h - 76 }, NULL);
    tab_rows(p, in);
    if (page_button(p, 10, page_foot(p, 0, 300), L"Reset defaults", page_shows(GS_DEFAULTS) ? 0 : PB_OFF)) s_ask = 1;
    if (page_oval(p, 11, page_foot(p, 1, 240), L"OK", PB_DEFAULT)) {
        panel_settings_keep();
        page_press(GS_OK);
    }
    if (page_oval(p, 12, page_foot(p, 1, 240), L"Cancel", 0) || (!s_ask && page_escape(p))) {
        panel_settings_drop();
        page_press(GS_CANCEL);
    }
    defaults_question(p);
}
static void opened(void)
{
    s_tab = s_ask = 0;
    panel_settings_open();
}
static const int need[] = { GS_OK, GS_CANCEL, GS_DEFAULTS, 155, 174, 183, 218, 3011 };
static PageDef def = { .name = "Settings", .form = 5, .need = need, .needs = 8, .build = build, .opened = opened };
PAGE_REGISTER(def)
