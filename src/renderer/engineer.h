/* engineer.h - EE+ 3.13.0: the Engineer, chosen per match: rules set in memory and put back (engineer.c) */
#ifndef EEP_ENGINEER_H
#define EEP_ENGINEER_H
#include "d3d11_backend.h"
int eng_available(void);                    /* this game build has the tech tree this was made for */
int eng_wanted(void);                       /* the tick box: eeplus_renderer.ini [Rules] Engineer */
void eng_set_wanted(int on);
void eng_start(int on);                     /* Start on the setup screen: the match's rule */
void eng_match(void);                       /* its match is on the screen: every player's tree */
void eng_end(void);                         /* the match is over: the game's own rules */
int eng_on(void);
#endif
