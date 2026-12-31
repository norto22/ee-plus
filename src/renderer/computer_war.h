/* EE+: what a computer player's choice of enemy is made from (computer_war_choose.c, computer_war.c). */
#ifndef EEP_COMPUTER_WAR_H
#define EEP_COMPUTER_WAR_H
#include "game.h"

/* a computer player's fields, Empire Earth's and The Art of Conquest's */
#define CPW_STANCE  PICK(0x9e4, 0x9dc)    /* 9 numbers: not 0, at war with that player */
#define CPW_GRUDGE  PICK(0xa70, 0xa68)    /* 9 counts: that player's attacks on this one */
#define CPW_DUE     PICK(0xef4, 0xf44)    /* attacks are on */
#define CPW_NEXT    PICK(0xed8, 0xf28)    /* game ms of the next attack */
#define CPW_SIZE    PICK(0xf10, 0xf60)    /* how much of a player is read */

/* what the choice is made from; players 1-8, 0 is nature */
typedef struct {
    unsigned char alive[9], cp[9], enemy[9][9];        /* enemy[a][b]: a is at war with b */
    int target[9];                                     /* whom each computer player goes for now, 0: nobody */
    float x[9], y[9];                                  /* each player's base */
    int strength[9];                                   /* its units */
    int grudge[9];                                     /* how much it has attacked the one who chooses */
} War;

/* the victim of computer player me: a living enemy, never an ally; 0 when it has none. chance: 9 numbers 0..1 */
int war_choose(const War *w, int me, const float *chance);

/* computer_war_read.c: player p (NULL: none), a player's number (0: none), and the war as me sees it */
unsigned char *war_player(int p);
int war_number(const unsigned char *pl);
void war_read(War *w, const unsigned char *me, const int *target);

#endif
