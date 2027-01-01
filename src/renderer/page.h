/* page.h - EE+'s own pages over the game's screens (page.c is the kit, page_*.c are the pages).

   A page stands in for one of the game's forms. It opens only when that form is on top and every control the page
   names is there and can be pressed; otherwise the game's own page shows. A page never copies what a button does:
   page_press() runs the game's own control. [Pages] <Name>=0 in eeplus_renderer.ini turns a page off.

   Writing a page:

       static const int need[] = { 101, 102 };                  control ids from dbuicontrols.dat
       static void build(Page *p)
       {
           Place body = page_ground(p, L"Title");               dark stone, stone header, trim; returns the body
           if (page_oval(p, 1, page_foot(p, 1, 220), L"Back", 0) || page_escape(p)) page_press(102);
       }
       static PageDef def = { .name = "Saves", .form = 13, .need = need, .needs = 2, .build = build };
       PAGE_REGISTER(def)                                       and the file into RENDERER_C

   build() draws the whole page and asks about its parts in the same run; it runs again after every key, click, wheel
   step and change of what the pointer is over, so it keeps its state in static variables and draws from them.

   Places are in layout units: the screen is 1080 units high and as wide as its shape makes it (p->w: 1920 at 16:9,
   2580 at 3440x1440). Text sizes follow the height, so a wide screen gives more room, never larger text.

   Parts (each has an id of its own on the page, over 0; the answer is 1 in the run that the part was used in):
       page_button   a slab of stone; PB_ON chosen (parchment), PB_OFF not to be had, PB_DEFAULT where the keyboard
                     starts, PB_LEFT text to the left, PB_SUNK a dark entry. A row of them with PB_ON on one is a
                     row of tabs.
       page_oval     the game's black oval button
       page_tick     a tick box with its words
       page_field    a line of text to type in
       page_list     rows that scroll, drawn by a function of the page's (also for tables: the row draws its columns);
                     2 when a row is double-clicked or Enter is pressed on it
       page_drop     a drop-down list of words
       page_scroll_text  a long text that scrolls
       page_ask      a question over the page with its answers; call it last. While it is up only its answers can be
                     used; Enter takes the first, Esc the last. -1: not answered yet
   Arrows and Tab move the keyboard's place, Enter and Space use the part, page_escape() is true once for Esc.

   The game's controls (of the page's form): page_has, page_shows (the game has not hidden it), page_name (the game's
   own words for it, in its language), page_press, page_get_text / page_set_text (an edit box), page_control and
   page_ui to reach the rest of Low-Level Engine.dll (lists, ticks, combo boxes), page_fire for their other events. */
#ifndef EEPLUS_PAGE_H
#define EEPLUS_PAGE_H
#include "canvas.h"

#define PAGE_H 1080.0f

typedef struct Page {
    float w, h;                                           /* the screen in layout units */
    Look look;                                            /* for a page's own drawing with look.h */
} Page;

enum { PAGE_CARD = 2 };                                   /* a question over what was up: the page before it stays in
                                                             sight, darkened (give it PAGE_OVER_GAME too) */
enum { PAGE_OVER_GAME = 1 };                              /* the game's picture stays behind: its controls are hidden
                                                             and only what the page draws covers it */
typedef struct PageDef {
    const char *name;                                     /* the key in [Pages] */
    int form;                                             /* the game's form it stands in for (dbuiforms.dat) */
    const int *need;                                      /* the controls it presses or reads: all must be there */
    int needs, flags;
    void (*build)(Page *p);
    void (*opened)(void);                                 /* each time it opens (may be 0) */
    const int *keep;                                      /* PAGE_OVER_GAME: controls left to the game to draw
                                                             (keeps -1: all of them) */
    int keeps;
    int (*fits)(void *form);                              /* 0: the form shows something else now, and stays the
                                                             game's (may be 0: it always fits) */
    struct PageDef *next;
} PageDef;
void page_register(PageDef *def);
#define PAGE_REGISTER(def) static void __attribute__((constructor)) def##_register(void) { page_register(&def); }

/* ------------------------------------------------------------------ drawing */
enum { PT_TEXT, PT_SOFT, PT_SMALL, PT_SMALL_SOFT, PT_HEADING,        /* on dark stone */
       PT_INK, PT_SMALL_INK, PT_HEADING_INK,                         /* on stone and parchment */
       PT_LABEL_INK,                                                 /* small and bold: a heading over a few rows */
       PT_TITLE };                                                   /* a panel's name, large and gold */
enum { PF_LEFT = 0, PF_CENTER = 1, PF_RIGHT = 2, PF_WRAP = 4, PF_TOP = 8, PF_CUT = 16 };  /* PF_CUT: the player's own
                                                             words (a file's name), which may end in "..." */
/* text in a box. One line: made smaller, then put on two lines, before anything would be cut. Returns its height. */
float page_text(Page *p, Place r, int style, int flags, const wchar_t *text);
Place page_ground(Page *p, const wchar_t *title);         /* a full page: returns the body between header and footer */
Place page_pan(Page *p, Place r, const wchar_t *heading); /* a panel of dark stone; returns what is under the heading */
Place page_parch(Page *p, Place r, const wchar_t *heading);
Place page_silver(Page *p, Place r);                      /* the game's silver frame; returns the inside */
void page_solid(Page *p, Place r);                        /* PAGE_OVER_GAME: this place covers the game's picture */
/* a part of the game's own picture (u, v: where in it, 0 to 1), as it was last seen behind a PAGE_OVER_GAME page */
void page_picture(Page *p, Place r, float u, float v);
/* PAGE_OVER_GAME: the menu's whole painting, the 4:3 middle of the game's picture, stands here instead */
void page_painting(Page *p, Place r);
/* footer places for buttons of this width: from the left (side 0) or from the right (side 1), in the order asked */
Place page_foot(const Page *p, int side, float w);
void page_columns(Place r, const float *weights, int n, float gap, Place *out);
void page_redraw(void);                                   /* run build again (something changed by itself) */

/* ------------------------------------------------------------------ parts */
enum { PB_ON = 1, PB_OFF = 2, PB_DEFAULT = 4, PB_LEFT = 8, PB_SUNK = 16 };
int page_button(Page *p, int id, Place r, const wchar_t *label, int flags);
int page_oval(Page *p, int id, Place r, const wchar_t *label, int flags);
/* a button with no look of its own: the page draws it (ask page_state for hover and focus) */
int page_area(Page *p, int id, Place r, int flags);
int page_state(int id);                                   /* LOOK_NORMAL, or LOOK_HOVER under the pointer or keyboard */
int page_tick(Page *p, int id, Place r, const wchar_t *label, int *on);
typedef struct { wchar_t *text; int cap; const wchar_t *hint; } PageTyped;
int page_field(Page *p, int id, Place r, PageTyped to);
typedef void (*PageRow)(Page *p, int row, Place r, int chosen, void *ctx);
typedef struct { int n; float row_h; PageRow draw; void *ctx; } PageRows;
int page_list(Page *p, int id, Place r, PageRows rows, int *chosen);
/* right after page_list: how far from the list's left side the click was, -1 when it was a key */
extern float page_list_x;
typedef struct { const wchar_t *const *names; int n; } PageWords;
int page_drop(Page *p, int id, Place r, PageWords words, int *chosen);
void page_scroll_text(Page *p, int id, Place r, int style, const wchar_t *text);
int page_ask(Page *p, int id, const wchar_t *question, const wchar_t *const *answers, int n);
int page_escape(Page *p);

/* ------------------------------------------------------------------ the game's controls */
int page_has(int control);
int page_shows(int control);
const wchar_t *page_name(int control);
int page_press(int control);                              /* 0: it cannot be pressed (the page then steps aside) */
int page_pass(int control);                               /* the same for a press nobody clicked: once a visit */
void page_give_way(void);                                 /* the game's own screen shows, for this visit */
void page_words(int control, wchar_t *out, int cap);      /* all the words of a long text; an empty line stays one */
void page_fire(int control, int event);                   /* another event of a control (dbuicontrolevents.dat) */
void page_get_text(int control, char *text, int cap);
void page_set_text(int control, const char *text);
void *page_control(int control);                          /* NULL: not there */
void *page_ui(const char *mangled);                       /* a function of Low-Level Engine.dll (thiscall) */

/* A page that stands in for no form (PageDef .form 0, not registered): page_call shows it over whatever is up
   until page_leave(); the page below comes back as it was. It closes by itself when the game changes its form.
   With PAGE_OVER_GAME the game stays visible and keeps all its controls; keys and clicks are the page's. Both may
   be asked for from build(): they happen at the next frame. */
void page_call(PageDef *def);
void page_leave(void);
/* a picture (BGRA, opaque; stride in pixels) scaled smoothly into a place, on a panel or in a list's row */
typedef struct { const DWORD *px; int w, h, stride; } PagePicture;
void page_image(Page *p, Place r, PagePicture from);
/* the wiki (page_wiki.c) */
void wiki_open(int object_id);                            /* 0: the first page */
int wiki_ready(void);
int wiki_key(void);                                       /* F1: 1 when it was the wiki's */

/* Campaigns (page_campaigns.c), asked first by Single Player's page: 1 when the player only passes through it */
int campaigns_pass(Page *p);

/* what the Loading page says is being loaded (page_loading.c), set by the page that starts it */
extern wchar_t page_loading_line[128], page_loading_facts[160];

/* a saved game chosen outside the Saved Games page (its file name, "" none): that page selects it when it opens */
extern char page_wanted_save[260];

/* ------------------------------------------------------------------ for panel.c, dd_main.c and the tests */
void page_frame(void);                                    /* every frame of the game, on its thread */
void page_draw(int W, int H);                             /* over the game's picture on the window */
int page_capture(void);                                   /* a page is up: keys and buttons are its own */
void page_click(void);                                    /* the left button, where the game's cursor is */
void page_wheel(int notches);                             /* up is positive */
void page_key(int dik);
void page_release(void);                                 /* the screen's size changes */
void page_device_release(void);                          /* the graphics device goes */

/* what the kit asks of the game; the tests put a game of their own here */
typedef struct {
    void *(*form)(void);                                  /* the form on top, or NULL */
    int (*form_id)(void *form);
    void *(*control)(void *form, int id);                 /* NULL: the form has no such control */
    int (*controls)(void *form, void **out, int max);
    int (*control_id)(void *control);
    int (*shown)(void *control);                          /* 0: hidden */
    void (*set_shown)(void *control, int mode);
    int (*has_event)(void *control, int event);
    void (*fire)(void *control, int event);
    void (*sound)(void *control);                         /* what a click sounds like */
    void (*name)(void *control, wchar_t *out, int cap);
    void (*get_text)(void *control, char *out, int cap);
    void (*set_text)(void *control, const char *text);
    int (*pointer)(float *x, float *y);                   /* the pointer in the window's pixels */
    wchar_t (*key_char)(int dik);                         /* what a key types, 0 nothing */
    int (*screen)(int *w, int *h);                        /* the window's size in pixels */
    int (*enabled)(const char *name);                     /* [Pages] name */
} PageGame;
extern const PageGame *page_game;
/* the parts and texts of the last run, for the tests' layout checks */
typedef struct { int id, overlay; Place r; } PagePart;
int page_parts(PagePart *out, int max);
int page_misfits(void);                                   /* texts that did not fit their box */
const Page *page_shown_page(void);
const char *page_open_name(void);                         /* "" when the game's own page shows */
const DWORD *page_pixels(int *w, int *h);

#endif
