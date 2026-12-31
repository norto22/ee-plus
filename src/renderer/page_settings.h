/* page_settings.h - what the Settings page's two files share: page_settings.c has the rows and the page,
   page_settings_rows.c draws and works one row. */
#ifndef EEPLUS_PAGE_SETTINGS_H
#define EEPLUS_PAGE_SETTINGS_H
#include "page.h"

enum { GS_NO_RES_IN_MATCH = 3355 };
enum { R_TICK,                                            /* a game tick box: control */
       R_RADIO,                                           /* a game set of round buttons: control, control + 1, ... */
       R_LIST, R_COMBO,                                   /* a game list: control */
       R_SLIDER,                                          /* a game slider: control */
       R_OWN,                                             /* an EE+ row: control is the panel's row */
       R_SWITCH };                                        /* an EE+ living-world switch */
typedef struct { int tab, kind, control, n; const wchar_t *label; const wchar_t *names[6]; } Row;

#define PS_ROWS_MOST 64
extern const Row ps_row[];
/* a part's id: each row has ten of its own */
static inline int ps_part_id(int r, int k) { return 100 + r * 10 + k; }

/* row r into its place */
void ps_radio(Page *p, int r, Place at);
void ps_radio_drop(Page *p, int r, Place at);
void ps_game_list(Page *p, int r, Place at);
void ps_slider(Page *p, int r, Place at);
void ps_own(Page *p, int r, Place at);
void ps_switch_row(Page *p, int r, Place at);
#endif
