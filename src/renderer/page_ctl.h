/* page_ctl.h - the game's lists, combo boxes, ticks and sliders, for EE+'s pages (page.h). Each call takes the
   control's id on the open page's form; a control that is not there, or a program that is not the expected one,
   answers empty and does nothing. Choosing, ticking and sliding do what the game's control does on a click: the
   control changes and runs its own event. */
#ifndef EEPLUS_PAGE_CTL_H
#define EEPLUS_PAGE_CTL_H
#include "page.h"

/* a list box or a file list (combo 0), or a combo box's list (combo 1) */
int ctl_rows(int control, int combo);
void ctl_row(int control, int combo, int i, wchar_t *out, int cap);
int ctl_chosen(int control, int combo);                   /* -1: none */
void ctl_choose(int control, int combo, int i);
int ctl_changed(void);                                    /* for the kit: the game chose something since the page read it */
void ctl_forget(void);                                    /* for the kit: the page is about to read them all again */
void ctl_reread(int control);                             /* a file list reads its folder again */
/* a tick box (radio 0) or one of a set of round buttons (radio 1, which can only be turned on) */
int ctl_ticked(int control, int radio);
void ctl_tick(int control, int radio, int on);
int ctl_ready(void);                                      /* the game has every function these need */
int ctl_slider(int control, int *lo, int *hi);            /* its value */
void ctl_slide(int control, int value);

/* what these ask of the game; the tests put a game of their own here */
typedef struct {
    int (*rows)(void *control, int combo);
    void (*row)(void *control, int combo, int i, wchar_t *out, int cap);
    int (*chosen)(void *control, int combo);
    void (*choose)(void *control, int combo, int i);
    void (*reread)(void *control);
    int (*ticked)(void *control, int radio);
    void (*tick)(void *control, int radio, int on);
    int (*slider)(void *control, int *lo, int *hi);
    void (*slide)(void *control, int value);
    int (*ready)(void);                                   /* may be 0: always */
} CtlGame;
extern const CtlGame *ctl_game;

#endif
