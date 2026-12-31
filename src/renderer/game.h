/* game.h - where the game keeps what several files read: the addresses are Empire Earth's, AT() gives the running
   program's (build.h). The program is checked before any of it is used. */
#ifndef EEP_GAME_H
#define EEP_GAME_H
#include "build.h"
#define EE_GAME      AT(0x918300)  /* the game: players at +0x74, start resources setting +0x4fc */
#define EE_PLAYERS   AT(0x918374)  /* its players: 9 pointers, 0 is nature */
#define EE_ME        AT(0x918e84)  /* this PC's player */
#define EE_WORLD     AT(0x919774)  /* the world: game time in milliseconds at +0x94 */
#define EE_DISPATCH  AT(0x91984c)  /* takes messages for every PC in the match */
#define EE_STATS     0x4a8         /* a player's statistics, from the player */

/* offsets that differ: Empire Earth, The Art of Conquest */
#define EE_SELECTION PICK(0x9c0, 0x9b0)   /* player: what is selected */
#define EE_TECHTREE  PICK(0x9d4, 0x9cc)   /* player: the tech tree */
#define EE_STOCK     PICK(0xaf8, 0xafc)   /* player: the stock */
#define EE_PLAYER_SIZE PICK(0xb10, 0xb4c) /* how much of a player is read */
#define EE_TYPE_KIND PICK(0x4b4, 0x1b8)   /* unit type: its family (6 citizen) */
#define EE_TYPE_ID   PICK(0x4b8, 0x1bc)   /* unit type: the object ID of dbobjects.dat */
#define EE_TYPE_SIZE PICK(0x4bc, 0x1c0)   /* how much of a unit type is read */
#define EE_TC_LEFT   PICK(0x27c, 0x280)   /* Town Center or Capitol: research time left (game ms) */
#define EE_END_AGE   PICK(0x4ec, 0x540)   /* the game: the Ending Age setting */
#define EE_AGES      PICK(14, 15)         /* how many ages there are (The Art of Conquest has the Space Age) */
#endif
