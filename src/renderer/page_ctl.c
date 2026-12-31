/* page_ctl.c - the game's lists, ticks and sliders (page_ctl.h), through the functions Low-Level Engine.dll exports.
   A combo box keeps its list at +0xa8 and a list box keeps its chosen row where GetCurrentSelection reads it. */
#include "page_ctl.h"

typedef const void *(__attribute__((thiscall)) *t_data)(void *, unsigned);
typedef unsigned (__attribute__((thiscall)) *t_count)(void *);
typedef int (__attribute__((thiscall)) *t_current)(void *, unsigned *);
typedef void (__attribute__((thiscall)) *t_select)(void *, unsigned, int, int);
typedef void (__attribute__((thiscall)) *t_int)(void *, int);
typedef int (__attribute__((thiscall)) *t_get)(void *);
typedef unsigned char (__attribute__((thiscall)) *t_flag)(void *);
typedef void (__attribute__((thiscall)) *t_void)(void *);
typedef const char *(__attribute__((thiscall)) *t_narrow)(const void *);

static struct {
    t_data data;
    t_count lines;
    t_current current, combo_current;
    t_select select;
    t_int combo_select, set_checked, create, slide;
    t_void delete_all, check;
    t_flag box_checked, radio_checked;
    t_get value, lowest, highest;
    t_narrow narrow;
} ui;

static int ready(void)
{
    static int ok = -1;
    if (ok >= 0) return ok;
    if (!GetModuleHandleA("Low-Level Engine.dll")) return 0;
#define LB "@?$UIListBox@VUWideString@@@@"
    const struct { void *to; const char *name; } want[] = {
        { &ui.data, "?GetData" LB "QBEABVUWideString@@K@Z" }, { &ui.lines, "?GetLineCount" LB "QBEKXZ" },
        { &ui.current, "?GetCurrentSelection" LB "QBEJAAK@Z" }, { &ui.select, "?ChangeSelectionIndex" LB "UAEXK_N0@Z" },
        { &ui.delete_all, "?DeleteAllEntries" LB "UAEXXZ" }, { &ui.create, "?CreateEntries@UIFileListBox@@QAEXK@Z" },
        { &ui.combo_current, "?GetCurrentSelection@UIComboBox@@QBEJAAK@Z" }, { &ui.combo_select, "?SetCurrentSelection@UIComboBox@@QAEXK@Z" },
        { &ui.box_checked, "?GetIsChecked@UICheckBox@@QBE_NXZ" }, { &ui.set_checked, "?SetChecked@UICheckBox@@QAEX_N@Z" },
        { &ui.radio_checked, "?GetIsChecked@UIRadioButton@@QBE_NXZ" }, { &ui.check, "?Check@UIRadioButton@@UAEXXZ" },
        { &ui.value, "?GetCurrentRangeValue@UISlider@@QBEJXZ" }, { &ui.lowest, "?GetMinRange@UISlider@@QBEJXZ" },
        { &ui.highest, "?GetMaxRange@UISlider@@QBEJXZ" }, { &ui.slide, "?SetCurrentRangeValue@UISlider@@QAEXJ@Z" },
        { &ui.narrow, "??BUWideString@@QBEPBDXZ" },
    };
    ok = 1;
    for (size_t i = 0; i < sizeof want / sizeof want[0]; i++) {
        void *f = page_ui(want[i].name);
        if (f) memcpy(want[i].to, &f, sizeof f);
        else { ee_log("pages: the game has no %s", want[i].name); ok = 0; }
    }
    return ok;
}

static void *list_of(void *c, int combo) { return combo ? *(void **)((BYTE *)c + 0xa8) : c; }
static int ge_rows(void *c, int combo)
{
    void *l = ready() ? list_of(c, combo) : NULL;
    return ee_readable(l, 0x124) ? (int)ui.lines(l) : 0;
}
static void ge_row(void *c, int combo, int i, wchar_t *out, int cap)
{
    if (i < 0 || i >= ge_rows(c, combo)) return;
    const void *wide = ui.data(list_of(c, combo), (unsigned)i);
    const char *t = ee_readable(wide, 8) ? ui.narrow(wide) : NULL;
    if (t && ee_readable(t, 1) && !MultiByteToWideChar(CP_ACP, 0, t, -1, out, cap)) out[0] = 0;
    out[cap - 1] = 0;
}
static int ge_chosen(void *c, int combo)
{
    unsigned at = 0;
    if (!ge_rows(c, combo)) return -1;
    return (combo ? ui.combo_current(c, &at) : ui.current(c, &at)) ? -1 : (int)at;
}
static void ge_choose(void *c, int combo, int i)
{
    if (i < 0 || i >= ge_rows(c, combo)) return;
    if (combo) ui.combo_select(c, i);
    else ui.select(c, (unsigned)i, 1, 1);
}
static void ge_reread(void *c)
{
    if (!ready()) return;
    ui.delete_all(c);
    ui.create(c, 1);                                      /* 1: by name, as the game lists them */
}
static int ge_ticked(void *c, int radio) { return ready() ? (radio ? ui.radio_checked(c) : ui.box_checked(c)) != 0 : 0; }
static void ge_tick(void *c, int radio, int on)
{
    if (!ready() || ge_ticked(c, radio) == on) return;
    if (!radio) ui.set_checked(c, on);
    else if (on) ui.check(c);
}
static int ge_slider(void *c, int *lo, int *hi)
{
    if (!ready()) return 0;
    *lo = ui.lowest(c);
    *hi = ui.highest(c);
    return ui.value(c);
}
static void ge_slide(void *c, int value) { if (ready()) ui.slide(c, value); }
static const CtlGame the_game = { ge_rows, ge_row, ge_chosen, ge_choose, ge_reread, ge_ticked, ge_tick, ge_slider, ge_slide, ready };
const CtlGame *ctl_game = &the_game;
int ctl_ready(void) { return !ctl_game->ready || ctl_game->ready(); }

int ctl_rows(int id, int combo) { void *c = page_control(id); return c ? ctl_game->rows(c, combo) : 0; }
void ctl_row(int id, int combo, int i, wchar_t *out, int cap)
{
    void *c = page_control(id);
    out[0] = 0;
    if (c) ctl_game->row(c, combo, i, out, cap);
}
/* What the open page last read. The game sets some of its lists after the page has opened (The Art of Conquest a new
   player's last age): the page is then built again. */
static struct { int id, combo, was; } s_read[64];
static int s_reads;
static int chosen_now(int id, int combo) { void *c = page_control(id); return c ? ctl_game->chosen(c, combo) : -1; }
int ctl_chosen(int id, int combo)
{
    int i = 0, now = chosen_now(id, combo);
    while (i < s_reads && (s_read[i].id != id || s_read[i].combo != combo)) i++;
    if (i < 64) { s_read[i].id = id; s_read[i].combo = combo; s_read[i].was = now; }
    if (i == s_reads && i < 64) s_reads++;
    return now;
}
int ctl_changed(void)
{
    for (int i = 0; i < s_reads; i++)
        if (chosen_now(s_read[i].id, s_read[i].combo) != s_read[i].was) return 1;
    return 0;
}
void ctl_forget(void) { s_reads = 0; }
void ctl_choose(int id, int combo, int i) { void *c = page_control(id); if (c) ctl_game->choose(c, combo, i); }
void ctl_reread(int id) { void *c = page_control(id); if (c) ctl_game->reread(c); }
int ctl_ticked(int id, int radio) { void *c = page_control(id); return c ? ctl_game->ticked(c, radio) : 0; }
void ctl_tick(int id, int radio, int on) { void *c = page_control(id); if (c) ctl_game->tick(c, radio, on); }
int ctl_slider(int id, int *lo, int *hi)
{
    void *c = page_control(id);
    *lo = *hi = 0;
    return c ? ctl_game->slider(c, lo, hi) : 0;
}
void ctl_slide(int id, int value) { void *c = page_control(id); if (c) ctl_game->slide(c, value); }
