/* army_int.h - EE+ 3.13.0: what the parts of the army commands (army*.c) share */
#ifndef EEP_ARMY_INT_H
#define EEP_ARMY_INT_H
#include "army_cmd.h"
#include "build.h"

/* -------- Empire Earth's addresses (all of this feature's are here); AT() gives the running program's */
#ifndef EE_NEW
#define EE_NEW AT(0x683718)             /* operator new */
#endif
#ifndef EE_MSG_CTOR
#define EE_MSG_CTOR AT(0x404b58)        /* NEMessage of the game: thiscall(this, type, flag) */
#endif
#ifndef EE_SELECT_CTOR
#define EE_SELECT_CTOR AT(0x644ba5)     /* EEMSelectTheseUnits: thiscall(this, vector of unit IDs) */
#endif
#ifndef EE_FIND_ENTRY
#define EE_FIND_ENTRY AT(0x53b889)      /* thiscall(game, id): the unit's entry */
#endif
#define EE_VT_PATHTO AT(0x824d84)       /* type 0x4d: place +0x14, +0x18 */
#define EE_VT_ATTACK AT(0x824ed4)       /* type 0x4c: target ID +0x10 */
#define EE_VT_STOP AT(0x8294d8)
#define EE_PATHTO_RUN AT(0x4b9d7b)      /* slot 10 of those two tables */
#define EE_ATTACK_RUN AT(0x4b3958)
#define EE_BEHAVIOURS AT(0x8d2044)      /* the eight stances (dbunitbehavior.dat); 1 is Stand Ground */
#define EE_SAVE_STANCE AT(0x5e7a34)     /* "mov ecx,[edi+0x208]": a save writes which of the eight a unit has */
/* the unit panel reads the stance four times in a row to name it, and ends the game on one it does not know.
   Each is "mov reg,[unit+0x208]": Empire Earth's "ebx,[eax]", The Art of Conquest's "eax,[ebp]" and last "ebp,[ebp]" */
#define EE_SHOWN_STANCE { AT(0x651c42), AT(0x651c8d), AT(0x651cd8), AT(0x651d20) }
#define EE_SHOWN_MODRM  { PICK(0x98, 0x85), PICK(0x98, 0x85), PICK(0x98, 0x85), PICK(0x98, 0xad) }
#define EE_SEL_VT AT(0x82d224)          /* the screen selection (player +EE_SELECTION); slot 9 clears it */
#define EE_SEL_CLEAR AT(0x5f94e4)
#define EE_RIGHT_SLOT AT(0x824df8)      /* the one table entry of the right-click order */
#define EE_RIGHT_FN AT(0x403cf1)
#define EE_SERVER_VT1 AT(0x8283c4)      /* the message server's two tables: slot 6 sends */
#define EE_SERVER_VT2 AT(0x829718)
#define EE_SERVER_SEND1 AT(0x6839e2)
#define EE_SERVER_SEND2 AT(0x683bc8)
/* offsets that differ: Empire Earth, The Art of Conquest */
#define EE_TYPE_STANCES PICK(0x621, 0x31f)   /* unit type: it has stances */
#define EE_TYPE_READ    PICK(0x624, 0x320)   /* how much of a unit type the army commands read */
#define EE_ALLY_BEGIN   PICK(0x888, 0x898)   /* player: its alliance list, first and past the last */
#define EE_ALLY_END     PICK(0x88c, 0x89c)

/* the one window of a match the game does not close on Esc: form and button of dbuiforms.dat / dbuicontrols.dat */
#define EE_ALLIANCES_FORM 27            /* Alliances & Tributes */
#define EE_ALLIANCES_CANCEL 2889        /* its Cancel button: nothing is sent */
#define EE_CLICK_EVENT 0x3f0            /* the event of a control that a click runs */

#define MAX_UNITS 200
#define MAX_CMDS 12
typedef struct { int type, n, target; DWORD ids[MAX_UNITS]; float x, y, ox, oy; double ordered; DWORD enemy; } Command;
extern Command ar_cmd[MAX_CMDS];                             /* the commands that run */
typedef void (__attribute__((thiscall)) *send_fn)(void *, void *, int);

extern int ar_armed, ar_all_army, ar_sending, ar_chat_open, ar_can_hold, ar_can_target;
extern BYTE ar_hold[0xc];
extern volatile LONG ar_click;
extern double ar_clear_at, ar_moved_at;

void ar_forget_commands(void);
void ar_forget_holds(void);
typedef struct { BYTE *at; BYTE modrm; void *stub; } ar_load; /* a "mov reg,[unit+0x208]" and what it calls instead */
int ar_patch_loads(const ar_load *l, int n);
void ar_run_all(void);
void ar_cancel_window(void);
DWORD ar_nearest_enemy(float x, float y, float r);
void ar_choose(int cmd);
int ar_enabled(void);
int ar_esc_menu(void);
int ar_readable(const void *p, size_t n);
int ar_game_ok(void);
BYTE *ar_me(void);
BYTE *ar_entry_of(DWORD id);
int ar_object_id(const BYTE *e);
int ar_is_army(const BYTE *e);
void ar_place_of(const BYTE *e, float *x, float *y);
int ar_state_of(const BYTE *e);
int ar_fighting(const BYTE *e);
int ar_standing(const BYTE *e);
float ar_dist2(float ax, float ay, float bx, float by);
void *ar_selection(void);
int ar_selected(DWORD *ids, int max, int army_only);
int ar_anything_selected(void);
void *ar_new_message(size_t size, int type, DWORD vtable);
void ar_post(void *msg);
void ar_order_move(const DWORD *ids, int n, float x, float y);
void ar_order_attack(const DWORD *ids, int n, DWORD target);
void ar_drop_units(const DWORD *ids, int n);
void ar_release_ids(const DWORD *ids, int n);
int ar_all_holding(const DWORD *ids, int n);
void ar_toggle_hold(void);
void ar_install(void);
#endif
