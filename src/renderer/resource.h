/* resource.h - EE+ 3.13.0: what a resource brings in, and who brings it (resource.c) */
#ifndef EEP_RESOURCE_H
#define EEP_RESOURCE_H
#include "d3d11_backend.h"
typedef struct { const wchar_t *name; int workers, boats, rate; } ResRow;    /* rate -1: not known yet */
/* every frame of a match: the player, the game's clock (ms) and the game's "gathered" totals
   (food, wood, stone, gold, iron, the order of the top bar) */
void res_sample(const BYTE *player, double ms, const int total[5]);
int res_rate(int r);                                        /* a minute of game time over the last 3; -1: too early */
int res_rows(int r, ResRow out[3]);
void res_tip_show(int r, int x, int y_bottom, float f, int screen_w);        /* the tooltip over the picture */
void res_release(void);
#define RES_FARM 42                                          /* a farm's object ID */
int res_source_of(int id);                                   /* what this object gives: 0 food .. 4 iron, -1 nothing */
int res_target(const BYTE *unit);                            /* the object ID a unit gathers at: -1 it does not, 0 not known */
void res_reset(void);                                        /* another match: count from the start */
#endif
