/* army_game.c - EE+ 3.13.0: the army commands' view of the game: is it the build they know, the units, the selection */
#define COBJMACROS
#include <windows.h>
#include <dinput.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "game.h"
#include "army.h"
#include "army_int.h"
#include "../look.h"

int ar_readable(const void *p, size_t n) { return p && ee_readable(p, n); }

#ifndef EE_ARMY_SKIP_CHECK
static int code_is(DWORD at, const char *bytes) { return ar_readable((void *)at, 6) && !memcmp((void *)at, bytes, 6); }
static int slot_is(DWORD table, int i, DWORD fn) { return ar_readable((void *)(table + 4 * i), 4) && ((const DWORD *)table)[i] == fn; }
static int build_matches(void)
{
    int code = code_is(EE_MSG_CTOR, "\x8b\xc1\x8a\x4c\x24\x04") && code_is(EE_SELECT_CTOR, "\x55\x8b\xec\x8a\x45\x0b") &&
               code_is(EE_FIND_ENTRY, "\x8b\x44\x24\x04\xc1\xe8");
    int tables = slot_is(EE_VT_PATHTO, 10, EE_PATHTO_RUN) && slot_is(EE_VT_ATTACK, 10, EE_ATTACK_RUN) && ar_readable((void *)EE_VT_STOP, 4);
    return code && tables && ar_readable((void *)EE_NEW, 2) && *(const WORD *)EE_NEW == 0x25ff;
}
#endif
int ar_game_ok(void)
{
#ifdef EE_ARMY_SKIP_CHECK
    return 1;
#else
    static int ok = -1;
    if (ok < 0) {
        ok = build_matches();
        if (!ok) ee_log("army commands: off (another game build)");
    }
    return ok;
#endif
}
BYTE *ar_me(void)
{
    int p = *(int *)EE_ME;
    BYTE *pl = p >= 0 && p < 16 && ar_readable((void *)(EE_PLAYERS + 4 * p), 4) ? *(BYTE **)(EE_PLAYERS + 4 * p) : NULL;
    return ar_readable(pl, EE_PLAYER_SIZE) ? pl : NULL;
}

BYTE *ar_entry_of(DWORD id)                              /* a live unit with that ID, else NULL */
{
    typedef BYTE *(__attribute__((thiscall)) *find_fn)(void *, DWORD);
    BYTE *e = ((find_fn)EE_FIND_ENTRY)((void *)EE_GAME, id);
    if (!ar_readable(e, 0x40) || *(DWORD *)(e + 0x24) != id || !*(DWORD *)(e + 0x14) || *(int *)(e + 0x3c) <= 0) return NULL;
    return ar_readable(*(BYTE **)(e + 0x30), 0x280) && ar_readable(*(BYTE **)(e + 0x2c), EE_TYPE_READ) ? e : NULL;
}
int ar_object_id(const BYTE *e) { return *(const int *)(*(BYTE *const *)(e + 0x2c) + EE_TYPE_ID); }
int ar_is_army(const BYTE *e) { int id = ar_object_id(e); return id >= 0 && (army_group(id) || ar_all_army); }
void ar_place_of(const BYTE *e, float *x, float *y)
{
    const BYTE *u = *(BYTE *const *)(e + 0x30);
    *x = *(const float *)(u + 0x13c); *y = *(const float *)(u + 0x14c);
}
int ar_state_of(const BYTE *e)
{
    const BYTE *b = *(BYTE *const *)(*(BYTE *const *)(e + 0x30) + 0x1e8);
    return ar_readable(b, 0x28) ? *(const int *)(b + 0x24) : 0;
}
int ar_fighting(const BYTE *e) { int s = ar_state_of(e); return s == 0x7e5 || s == 0x7d1 || s == 0x7dc || s == 0x7e9; }
int ar_standing(const BYTE *e) { int s = ar_state_of(e); return s == 0x1388 || s == 0xfba; }
float ar_dist2(float ax, float ay, float bx, float by) { return (ax - bx) * (ax - bx) + (ay - by) * (ay - by); }

/* -------- what is selected on the screen */
void *ar_selection(void)
{
    BYTE *pl = ar_me();
    void *s = pl ? *(void **)(pl + EE_SELECTION) : NULL;
    return ar_readable(s, 4) && ar_readable(*(void **)s, 0x28) ? s : NULL;
}
int ar_selected(DWORD *ids, int max, int army_only)     /* the player's own selected units; -1: no selection object */
{
    typedef int (__attribute__((thiscall)) *count_fn)(void *);
    typedef BYTE *(__attribute__((thiscall)) *at_fn)(void *, int);
    void *s = ar_selection();
    if (!s) return -1;
    void **vt = *(void ***)s;
    int n = ((count_fn)vt[0x18 / 4])(s), k = 0;
    const BYTE *pl = ar_me();
    for (int i = 0; i < n && k < max; i++) {
        BYTE *e = ((at_fn)vt[0x14 / 4])(s, i);
        if (!ar_readable(e, 0x40) || *(BYTE **)(e + 0x18) != pl || (army_only && (!ar_entry_of(*(DWORD *)(e + 0x24)) || !ar_is_army(e)))) continue;
        ids[k++] = *(DWORD *)(e + 0x24);
    }
    return k;
}
int ar_anything_selected(void)
{
    typedef int (__attribute__((thiscall)) *count_fn)(void *);
    void *s = ar_selection();
    return s && ((count_fn)(*(void ***)s)[0x18 / 4])(s) > 0;
}
