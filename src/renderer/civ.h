/* civ.h - what the Civilization Builder's pages share: the game's lists and labels (civ_game.c), and the bonuses in them
   (civ_bonus.c). page_civ.c is the builder, page_civ_files.c its Save and Load. */
#ifndef EEPLUS_CIV_H
#define EEPLUS_CIV_H
#include "page.h"

enum { CB_NAME = 196, CB_LOAD = 198, CB_FREE = 203, CB_CHOSEN = 204, CB_SPENT = 206, CB_LEFT = 210, CB_SAVE = 211,
       CB_BACK = 212, CB_ACCEPT = 448 };
enum { EV_DOUBLE = 1008 };
enum { MANY = 384 };
typedef struct { int id, cost, line, tab; wchar_t name[96], group[64]; } Bonus;
typedef struct { int n; Bonus b[MANY]; } Bonuses;

enum { SV_LIST = 420, SV_DELETE = 421, SV_SAVE = 422, SV_CANCEL = 423, SV_NAME = 562 };
enum { LD_LIST = 425, LD_DELETE = 426, LD_LOAD = 427, LD_CANCEL = 428 };
enum { TAB_ECONOMY, TAB_MILITARY, TAB_BUILDINGS, TABS };
#define ROW_H 54.0f

typedef struct { const Bonus *b; int heading; } Row;
typedef struct { int n; Row r[MANY * 2]; } Rows;

typedef struct {
    const char *(*line)(int control, int i);              /* NULL after the last */
    void (*choose)(int control, int i, int say);
    int (*to_look_at)(void);
    void (*label)(int control, char *out, int cap);
    void (*set_label)(int control, const char *name);
    void (*word)(int id, wchar_t *out, int cap);
} CivGame;
extern const CivGame *civ_game;
void civ_wide(const char *t, wchar_t *out, int cap);
int civ_number(int control);

void civ_read(int control, const Bonuses *chosen, Bonuses *out);  /* the bonuses of one of the game's lists, each once */
void civ_move(int control, int line);                             /* bought, or given back */
void civ_rows(const Bonuses *l, int tab, Rows *out);              /* tab -1: all */
void civ_draw(Page *p, const Row *row, Place r, int ink, float end);
void civ_points(Page *p, Place r);                                /* how many are left, as a ring that empties */
void civ_look(Page *p, const wchar_t *name, const Bonuses *chosen, const Bonuses *left);
#endif
