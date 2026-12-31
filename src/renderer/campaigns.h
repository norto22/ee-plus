/* campaigns.h - what the Campaigns page is made of: the campaigns themselves (campaigns.c), how they are drawn
   (campaign_view.c) the way between the game's three screens (campaign_way.c) and the pages
   over them (page_campaigns.c). */
#ifndef EEPLUS_CAMPAIGNS_H
#define EEPLUS_CAMPAIGNS_H
#include "page_ctl.h"
#include "campaign_file.h"

enum { FORM_ALL = 8, FORM_ONE = 33, FORM_LIST = 34 };
enum { PC_CUSTOM = 402, PC_SAVED, PC_BACK, CS_TITLE = 2951, CS_LIST = 2953, CS_TEXT = 2955, CS_LEVEL = 2957, CS_START, CS_BACK, CS_CUSTOM_LIST, CS_CUSTOM_TEXT = 3119,
       CC_TEXT = 3121, CC_LIST, CC_CANCEL, CC_OK, SP_CAMPAIGNS = 358, SP_LEARNING = 362 };
enum { ID_CARD = 10, ID_LEVEL = 30, ID_MISSIONS = 1, ID_START, ID_BACK, ID_SAVED, ID_CUSTOM };

enum { NOWHERE = -1, TO_LEAVE = -2, TO_SAVED = -3, TO_CUSTOM = -4 };

/* a campaign: the button on Play Campaign (0: it is in the list of custom campaigns, SP_LEARNING: on Single Player),
   its words in Language.dll or its name, its file */
typedef struct { int button, words; const wchar_t *name; const char *file; } Known;
#define MOST 8
#define PIC_W 480
#define PIC_H 360

typedef struct {
    wchar_t name[64], words[900];
    Campaign file;
    int readable, painted;                                /* painted -1: there is no picture */
    DWORD *px;
} Card;
typedef struct {
    void (*words)(int id, wchar_t *out, int cap);
    int (*file)(const char *name, Campaign *out);
    int (*painting)(const char *name, const Campaign *c, DWORD *px);
    int (*conquest)(void);                                /* The Art of Conquest runs */
    int (*there)(const char *name);
} CampGame;

extern Card camp_card[MOST];
extern const Known *camp_known;                           /* the cards that have been read, camp_n of them */
extern int camp_n;
extern const CampGame *camp_game;
void camp_read(void);
const DWORD *camp_painting(int i);                        /* NULL: there is none */

/* the campaign whose missions show, the mission chosen in it, the game's list of them (a custom campaign has its own),
   where the player wants to go, the campaign seen last, and when one was taken from the list of custom campaigns: the
   game shows Play Campaign once more before it opens it. 0: none is on its way. passed: on this visit to Play
   Campaign the page has pressed its button */
typedef struct { int open, mission, list, to, last, passed; double taken; } CampAt;
extern CampAt camp_at;
void camp_want(int to);
int camp_go_on(void);                                     /* 0: nowhere to go */
void camp_take(int press(int));                           /* OK in the list of custom campaigns */
int camp_coming(void);                                    /* the game is about to open the one taken */
int camp_shown(void);                                     /* NOWHERE: one of the player's own */
int camp_row_of_file(const char *file);

void camp_text(int control, wchar_t *out, int cap);
Place camp_frame(Page *p, int open);                      /* the page without the open campaign: the place for that */
int camp_details(Page *p, Place r);                       /* 1: start the chosen mission */
int camp_own_details(Page *p, Place r);
void camp_plain_row(Page *p, int row, Place r, int chosen, void *ctx);
#endif
