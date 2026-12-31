/* army_give.c - EE+ 3.13.0: which units a command takes, and when a newer command or order ends it */
#define COBJMACROS
#include <windows.h>
#include <dinput.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "game.h"
#include "army_int.h"
#include "../look.h"

void ar_drop_units(const DWORD *ids, int n)              /* a newer command or order takes them */
{
    for (int c = 0; c < MAX_CMDS; c++) {
        Command *cm = &ar_cmd[c];
        if (!cm->type) continue;
        int w = 0;
        for (int i = 0; i < cm->n; i++) {
            int gone = 0;
            for (int k = 0; k < n; k++) if (cm->ids[i] == ids[k]) gone = 1;
            if (!gone) cm->ids[w++] = cm->ids[i];
        }
        cm->n = w;
        if (!w) cm->type = CMD_NONE;
    }
}
void army_player_order(void)                                 /* the player ordered the selected units himself */
{
    DWORD ids[MAX_UNITS];
    int n = ar_selected(ids, MAX_UNITS, 1);
    if (n > 0) { ar_drop_units(ids, n); ar_release_ids(ids, n); }
}
static int without(DWORD *ids, int n, DWORD one)         /* a unit does not guard or follow itself */
{
    int w = 0;
    for (int i = 0; i < n; i++) if (ids[i] != one) ids[w++] = ids[i];
    return w;
}
/* the armed command takes this target: a place, or a unit's ID (0: none) */
void army_target(float x, float y, DWORD unit)
{
    DWORD ids[MAX_UNITS];
    int type = ar_armed, n = ar_selected(ids, MAX_UNITS, 1);
    ar_armed = CMD_NONE;
    const BYTE *t = unit ? ar_entry_of(unit) : NULL;
    if (t) n = without(ids, n, unit);
    if (type == CMD_NONE || n <= 0) return;
    if (type == CMD_FOLLOW && !t) { toast_show(L"Follow needs a unit", NULL, 2500); return; }
    ar_drop_units(ids, n);
    ar_release_ids(ids, n);
    Command *c = NULL;
    for (int i = 0; i < MAX_CMDS && !c; i++) if (!ar_cmd[i].type) c = &ar_cmd[i];
    if (!c) c = &ar_cmd[0];
    memset(c, 0, sizeof *c);
    c->type = type; c->n = n; c->target = t ? (int)unit : 0; c->x = x; c->y = y;
    memcpy(c->ids, ids, n * sizeof *ids);
    if (t) ar_place_of(t, &c->x, &c->y);
    c->ox = c->x; c->oy = c->y;
    ar_order_move(c->ids, c->n, c->x, c->y);
    c->ordered = ee_now();
    ee_log("army commands: %s for %d units", type == CMD_ATTACK ? "attack move" : type == CMD_GUARD ? "guard" : "follow", n);
}
void ar_forget_commands(void) { memset(ar_cmd, 0, sizeof ar_cmd); }
