/* game.h - where the GOG / Gold exe keeps what several files read (the exe is checked before any of it is used) */
#define EE_GAME      0x918300     /* the game: players at +0x74, start resources setting +0x4fc */
#define EE_PLAYERS   0x918374     /* its players: 9 pointers, 0 is nature */
#define EE_ME        0x918e84     /* this PC's player */
#define EE_WORLD     0x919774     /* the world: game time in milliseconds at +0x94 */
#define EE_DISPATCH  0x91984c     /* takes messages for every PC in the match */
#define EE_STATS     0x4a8        /* a player's statistics, from the player */
