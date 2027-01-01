/* page_kit.h - what the files of the page kit share among themselves. Pages use page.h only. */
#ifndef EEPLUS_PAGE_KIT_H
#define EEPLUS_PAGE_KIT_H
#include "page.h"
#include "build.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PARTS 256
#define MAX_PICS 8
#define MAX_SOLID 64
#define MAX_KEPT 64
#define OVERLAY_ID 20000                                  /* the ids of an open list's rows */
#define ASK_ID 30000                                      /* and of a question's answers */
#define CLICK 0x3f0                                       /* the event of a control that a click runs */
enum { K_PART, K_LIST, K_FIELD, K_TEXT };
typedef struct { int id, kind, flags, overlay, row_count; float row_h; Place r; } Part;
typedef struct { int id, top, rows, seen; } Scroll;       /* a list's or a text's place, kept while the page is up */
typedef struct { float size; int bold; DWORD colour; } PkStyle;
extern const PkStyle pk_style[];                          /* by PT_ */

struct PageKit {
    Page page;
    PageDef *def;                                         /* the page that is up */
    void *form, *skip, *pressed_form;
    double pressed_t;                                     /* the last button pressed on this form, and the frames since */
    int pressed_id, pressed_frames;
    Canvas cv;
    int cv_ok;
    DWORD *back;                                          /* what a PAGE_CARD page came up over */
    Part parts[MAX_PARTS], seen[MAX_PARTS];               /* this run's, and the last whole run's */
    int n, nseen;
    Place solid[MAX_SOLID];
    int nsolid;
    struct { Place r; float u, v; } pics[MAX_PICS];
    int npics;
    Place painting;                                       /* where the whole painting stands (page_painting), w 0: the game's place */
    Scroll scroll[32];
    int dirty, act, twice, esc, focus, keys, hover, hover_row, misfit, again;
    float px, py, cx, cy;                                 /* the pointer now, and where the last click was */
    int drop, drop_at, drop_n;                            /* the open drop-down list and the row the keys are on */
    const wchar_t *const *drop_names;
    Place drop_r;
    int modal;                                            /* a question is up */
    int listkey, typed, enter_row;
    float foot[2];
    double click_t;
    int finder;                                           /* the field a page finds things with */
    int have_pic, rendered;
    int drawn, unseen;                                    /* on the screen at least once; else the frames waited */
    double opened_at;
};
extern struct PageKit pk;

/* the game's interface (page_engine.c) */
typedef void *(__attribute__((thiscall)) *p_p)(void *);
typedef void *(__attribute__((thiscall)) *p_pi)(void *, unsigned);
typedef unsigned (__attribute__((thiscall)) *u_p)(void *);
typedef void (__attribute__((thiscall)) *v_p)(void *);
typedef const char *(__attribute__((thiscall)) *s_p)(void *);
typedef void (__attribute__((thiscall)) *v_pi)(void *, unsigned);
typedef const char *(__attribute__((thiscall)) *s_pi)(void *, unsigned);
typedef const char *(__attribute__((thiscall)) *s_ps)(void *, const char *);
typedef void (__attribute__((thiscall)) *v_pii)(void *, unsigned, unsigned);
struct PkEngine {
    p_p current;
    p_pi control_at, trigger;
    u_p form_id, count, id, shown, table_id, lines;
    v_pi fire, set_shown, set_dirty;
    s_pi text_at;
    s_ps add_chars;
    v_p delete_text, button_up;
    void *button_down;
    v_pii caret;
    p_p button_text, text_of;                             /* UIButton's GEText, and its words */
    p_pi label_line;
    u_p label_lines;
    s_p narrow;                                           /* UWideString as the code page's text */
    void *label_draw, *button_draw;          /* the game's own buttons override ButtonUp, not this */
};
extern struct PkEngine pk_ue;
void *pk_ge_form(void);
int pk_ge_form_id(void *f);
void *pk_ge_control(void *form, int id);
int pk_ge_controls(void *form, void **out, int max);
int pk_ge_control_id(void *c);
int pk_ge_shown(void *c);
void pk_ge_set_shown(void *c, int mode);
int pk_ge_has_event(void *c, int event);
void pk_ge_fire(void *c, int event);
int pk_is_of(void *c, const void *fn);
int pk_tracing(void);                                     /* [Debug] PagesTrace */
void pk_trace_form(void *form);
void pk_unseen(void);
void pk_watch_controls(void *form);

/* drawing */
HFONT pk_font(float units, int bold);
SIZE pk_measure(HFONT f, const wchar_t *t, int width);
float pk_text_in(Place r, PkStyle st, int flags, const wchar_t *t);

/* parts */
Part *pk_part(int id, int kind, Place r, int flags);
int pk_used(int id, int flags);
void pk_ring(int id, Place r);
void pk_drop_list(void);
Scroll *pk_scroll_of(int id);
int pk_clamp(int v, int most);

/* a run */
int pk_usable(const Part *a);
int pk_overlay_up(void);
const Part *pk_part_of(int id);
const Part *pk_part_at(float x, float y);
void pk_run(void);
int pk_canvas_fits(void);
void pk_keep_under(const PageDef *under);
void pk_hover(void);
int pk_nearest(int from, float dx, float dy);
void pk_next_part(int by);
void pk_arrow(int dik);                                   /* an arrow key */
void pk_hide_controls(void);
void pk_show_controls(void);
void pk_upload(void);
void pk_picture_keep(void);
#endif
