/* army_enemy.c - EE+ 3.13.0: the nearest enemy of a place: units before buildings */
#define COBJMACROS
#include <windows.h>
#include <dinput.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "game.h"
#include "army_int.h"
#include "../look.h"

static int enemy_of(const BYTE *pl, const BYTE *other)       /* not me, and not in my alliance list */
{
    BYTE *const *b = *(BYTE *const *const *)(pl + EE_ALLY_BEGIN), *const *e = *(BYTE *const *const *)(pl + EE_ALLY_END);
    if (other == pl) return 0;
    if (b && e > b && e - b <= 16 && ar_readable(b, (size_t)(e - b) * 4))
        for (; b < e; b++) if (*b == other) return 0;
    return 1;
}
/* the nearest enemy so far: units [0] before buildings [1] */
typedef struct { float x, y, d[2]; DWORD id[2]; } Near;
static void consider(Near *best, const BYTE *e)
{
    if (!*(const DWORD *)(e + 0x14) || *(const int *)(e + 0x3c) <= 0) return;
    if (!ar_readable(*(BYTE *const *)(e + 0x30), 0x280) || !ar_readable(*(BYTE *const *)(e + 0x2c), EE_TYPE_READ)) return;
    int kind = *(const int *)(*(BYTE *const *)(e + 0x2c) + EE_TYPE_KIND), building = !(ar_is_army(e) || kind == 6 || kind == 0x16);
    float x, y;
    if (!kind) return;                                       /* walls */
    ar_place_of(e, &x, &y);
    float d = ar_dist2(best->x, best->y, x, y);
    if (d <= best->d[building]) { best->d[building] = d; best->id[building] = *(const DWORD *)(e + 0x24); }
}
static void consider_player(Near *best, const BYTE *o)
{
    int guard = 0;
    for (const BYTE *e = *(BYTE *const *)(o + 0x450); e && guard < 20000 && ar_readable(e, 0x40); e = *(BYTE *const *)(e + 0x0c), guard++)
        consider(best, e);
}
DWORD ar_nearest_enemy(float x, float y, float r)
{
    const BYTE *pl = ar_me();
    Near best = { x, y, { r * r, r * r }, { 0, 0 } };
    for (int p = 1; pl && p < 9; p++) {
        const BYTE *o = ar_readable((void *)(EE_PLAYERS + 4 * p), 4) ? *(BYTE **)(EE_PLAYERS + 4 * p) : NULL;
        if (ar_readable(o, 0x460) && enemy_of(pl, o)) consider_player(&best, o);
    }
    return best.id[0] ? best.id[0] : best.id[1];
}
