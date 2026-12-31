/* army_run.c - EE+ 3.13.0: the commands that run: attack move, guard, follow */
#define COBJMACROS
#include <windows.h>
#include <dinput.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "game.h"
#include "army_int.h"
#include "../look.h"

Command ar_cmd[MAX_CMDS];

/* one command's living units */
typedef struct { BYTE *e[MAX_UNITS]; DWORD ids[MAX_UNITS]; float x, y; } Group;
static int gather_group(Command *c, Group *g)                /* the dead leave it; 0: nobody is left */
{
    int w = 0;
    float x, y;
    g->x = g->y = 0;
    for (int i = 0; i < c->n; i++) {
        BYTE *u = ar_entry_of(c->ids[i]);
        if (!u) continue;
        c->ids[w] = c->ids[i]; g->e[w++] = u;
        ar_place_of(u, &x, &y); g->x += x; g->y += y;
    }
    c->n = w;
    if (w) { g->x /= w; g->y /= w; }
    return w;
}
static int follow_target(Command *c)                         /* 0: the command is over */
{
    if (!c->target) return 1;
    const BYTE *t = ar_entry_of(c->target);
    if (t) ar_place_of(t, &c->x, &c->y);
    else c->target = 0;                                      /* guard: the place stays */
    return t || c->type != CMD_FOLLOW;
}
static void engage(Command *c, Group *g, DWORD foe, double now)
{
    int n = 0;
    for (int i = 0; i < c->n; i++) if (!ar_fighting(g->e[i])) g->ids[n++] = c->ids[i];
    if (!n || (foe == c->enemy && now - c->ordered <= 4000.0)) return;
    ar_order_attack(g->ids, n, foe);
    c->enemy = foe; c->ordered = now;
}
static void march(Command *c, Group *g, double now)          /* back to (or on to) its place */
{
    float away = c->type == CMD_ATTACK ? 1.5f : c->type == CMD_GUARD ? 3.5f : 3.0f, x, y;
    int moved = c->type == CMD_FOLLOW && ar_dist2(c->x, c->y, c->ox, c->oy) > 4, n = 0;
    for (int i = 0; i < c->n; i++) {
        ar_place_of(g->e[i], &x, &y);
        if (ar_fighting(g->e[i]) || ar_dist2(x, y, c->x, c->y) <= away * away) continue;
        if (ar_standing(g->e[i]) || moved) g->ids[n++] = c->ids[i];
    }
    if (!n) return;
    ar_order_move(g->ids, n, c->x, c->y);
    c->ox = c->x; c->oy = c->y; c->ordered = now;
}
static DWORD foe_of(const Command *c, const Group *g)
{
    if (c->type == CMD_ATTACK) return ar_nearest_enemy(g->x, g->y, 9);
    return c->type == CMD_GUARD ? ar_nearest_enemy(c->x, c->y, 7) : 0;
}
static void run_command(Command *c)
{
    static Group g;
    if (!gather_group(c, &g) || !follow_target(c)) { c->type = CMD_NONE; return; }
    double now = ee_now();
    if (now - c->ordered < 1500.0) return;
    DWORD foe = foe_of(c, &g);
    if (foe) { engage(c, &g, foe, now); return; }
    c->enemy = 0;
    if (c->type == CMD_ATTACK && ar_dist2(g.x, g.y, c->x, c->y) <= 2.5f * 2.5f) { ee_log("army commands: attack move arrived"); c->type = CMD_NONE; }
    else march(c, &g, now);
}
void ar_run_all(void)
{
    for (int i = 0; i < MAX_CMDS; i++) if (ar_cmd[i].type) run_command(&ar_cmd[i]);
}
