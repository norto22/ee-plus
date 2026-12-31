/* army_cmd.h - EE+ 3.13.0: army commands (attack move, guard, follow, hold fire) and what Esc does in a match (army.c) */
#ifndef EEP_ARMY_CMD_H
#define EEP_ARMY_CMD_H
#include "d3d11_backend.h"
#include "canvas.h"

enum { CMD_NONE, CMD_ATTACK, CMD_GUARD, CMD_FOLLOW, CMD_HOLD };
void army_tick(void);                       /* the game's thread, once a frame: gives the orders */
void army_frame(void);                      /* the buttons, when army units are selected */
void army_release(void);
void army_player_order(void);
void army_target(float x, float y, DWORD unit);
void *army_saved_stance(unsigned char *unit);
void *army_shown_stance(unsigned char *unit);
int army_click(int gx, int gy);             /* a click on the buttons */
int army_key(int dik, int down);            /* 0 the game's key, 1 taken, 2 to be given to the game as F10 */
int army_armed(void);                       /* a command waits for its target: the next left click is a right click */
void army_note_text(const char *s);         /* text the game draws: its chat line shows "Allies" / "Enemies" */
float mi_hud_size(void);                              /* the game's HUD size setting */
void mi_over_add(const Shown *s, int x, int y);      /* matchinfo.c: over the finished picture */
#endif
