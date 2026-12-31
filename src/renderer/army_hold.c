/* army_hold.c - EE+ 3.13.0: hold fire: a unit's stance swapped in memory, and put back */
#define COBJMACROS
#include <windows.h>
#include <dinput.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "game.h"
#include "army_int.h"
#include "../look.h"

static struct { DWORD id; BYTE *unit; void *own; } s_held[512];
static int s_nheld;

/* -------- hold fire */
static void *stance(int i)
{
    void **b = *(void ***)EE_BEHAVIOURS;
    return ar_readable(b, 32) && ar_readable(b[i], 0xc) ? b[i] : NULL;
}
static int held_at(const BYTE *unit)
{
    for (int i = 0; i < s_nheld; i++) if (s_held[i].unit == unit) return i;
    return -1;
}
void *army_saved_stance(BYTE *unit)                          /* what a save writes: never our own object */
{
    void *now = *(void **)(unit + 0x208);
    if (now != (void *)ar_hold) return now;
    int i = held_at(unit);
    return i >= 0 ? s_held[i].own : stance(0);
}
void *army_shown_stance(BYTE *unit)                          /* what the unit panel is told */
{
    void *now = *(void **)(unit + 0x208);
    return now == (void *)ar_hold ? stance(1) : now;         /* it knows four stances and ends the game on any other */
}
static void release_unit(int i)
{
    BYTE *e = ar_entry_of(s_held[i].id);
    if (e && *(BYTE **)(e + 0x30) == s_held[i].unit && *(void **)(s_held[i].unit + 0x208) == (void *)ar_hold)
        *(void **)(s_held[i].unit + 0x208) = s_held[i].own;
    s_held[i] = s_held[--s_nheld];
}
void ar_release_ids(const DWORD *ids, int n)
{
    for (int k = 0; k < n; k++)
        for (int i = s_nheld - 1; i >= 0; i--) if (s_held[i].id == ids[k]) release_unit(i);
}
/* every selected unit that has stances holds fire: one without them must not keep the button from letting go */
int ar_all_holding(const DWORD *ids, int n)
{
    int can = 0, held = 0;
    for (int i = 0; i < n; i++) {
        BYTE *e = ar_entry_of(ids[i]);
        if (!e || !(*(BYTE **)(e + 0x2c))[EE_TYPE_STANCES]) continue;
        can++;
        held += *(void **)(*(BYTE **)(e + 0x30) + 0x208) == (void *)ar_hold;
    }
    return can && held == can;
}
static int with_stances(DWORD *ids, int n)                  /* keeps the units that have a stance: citizens have none */
{
    int kept = 0;
    for (int i = 0; i < n; i++) {
        BYTE *e = ar_entry_of(ids[i]);
        if (e && (*(BYTE **)(e + 0x2c))[EE_TYPE_STANCES]) ids[kept++] = ids[i];
    }
    return kept;
}
void ar_toggle_hold(void)
{
    DWORD ids[MAX_UNITS];
    int n = ar_selected(ids, MAX_UNITS, 1);
    if (net_role() != 0) { toast_show(L"Hold Fire is for single player", NULL, 3000); return; }
    void *sg = stance(1);
    if (n <= 0 || !sg) { ee_log("army commands: hold fire not possible (%d units, stance %p)", n, sg); return; }
    int chosen = n;
    n = with_stances(ids, n);
    if (!n) { ee_log("army commands: hold fire not possible: none of the %d units has a stance", chosen); return; }
    int off = ar_all_holding(ids, n);
    ar_drop_units(ids, n);
    if (off) { ar_release_ids(ids, n); ee_log("army commands: hold fire off for %d units", n); return; }
    memset(ar_hold, 0, sizeof ar_hold);
    *(void **)ar_hold = *(void **)sg;                         /* Stand Ground's table, every switch off */
    for (int k = 0; k < n && s_nheld < 512; k++) {
        BYTE *e = ar_entry_of(ids[k]);
        if (!e) continue;
        BYTE *u = *(BYTE **)(e + 0x30);
        if (*(void **)(u + 0x208) == (void *)ar_hold) continue;
        int i = held_at(u);
        if (i < 0) i = s_nheld++;
        s_held[i].id = ids[k]; s_held[i].unit = u; s_held[i].own = *(void **)(u + 0x208);
        *(void **)(u + 0x208) = ar_hold;
    }
    ee_log("army commands: hold fire for %d units", n);
}
void ar_forget_holds(void) { s_nheld = 0; }
