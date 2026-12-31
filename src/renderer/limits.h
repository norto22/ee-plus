/* limits.h - larger limits (limits.c): 2000 units instead of 1200 and 10 citizens on a resource instead of 6 */
#pragma once
#define LIMITS_MARK 0x00000b5du          /* added to the data check number of a game that plays with them */
enum { LIM_WAIT, LIM_OFF, LIM_ON, LIM_NONE, LIM_BROKEN };   /* not settled, switch off, both set, no effect, half set */
int limits_settle(int final);            /* sets both or neither; final: a network game is near, waiting is over */
void limits_tick(void);                  /* every frame */
DWORD limits_number(DWORD plain);        /* the data check number with what the limits add to it */
int net_can_mark(void);                  /* net.c: the data check number of this program can be marked */
