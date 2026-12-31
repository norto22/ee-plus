/* army.c - EE+ 3.13.0: army commands for the selected units, by button and by key, and what Esc does in a match.
   Attack Move, Guard and Follow are the game's own orders (select, order, select what was selected again), so every
   PC of an online match plays the same. Hold Fire changes the units' stance in memory: single player only.
   Here: the frame by frame work. The other parts are army_*.c */
#define COBJMACROS
#include <windows.h>
#include <dinput.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "game.h"
#include "army_int.h"
#include "../look.h"

int ar_armed, ar_all_army, ar_sending, ar_chat_open, ar_can_hold, ar_can_target;
BYTE ar_hold[0xc];                                           /* the stance of a unit that holds fire */
volatile LONG ar_click;                                     /* a button, to be acted on by the game's thread */
double ar_clear_at, ar_moved_at;
static float s_ms;
static double s_next;

static void forget(void)                                     /* the match is over or another was loaded: write nothing */
{
    ar_forget_commands();
    ar_forget_holds();
    ar_armed = CMD_NONE; ar_clear_at = 0; ar_chat_open = 0;
}
void ar_choose(int cmd)                                  /* a button or its key */
{
    DWORD ids[MAX_UNITS];
    if (cmd == CMD_HOLD ? !ar_can_hold : !ar_can_target) return;    /* this build has another place there: no hook, no command */
    if (cmd == CMD_HOLD) { ar_armed = CMD_NONE; ar_toggle_hold(); return; }
    if (ar_selected(ids, MAX_UNITS, 1) > 0) ar_armed = ar_armed == cmd ? CMD_NONE : cmd;
}
static int setting(const char *key)
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    return GetPrivateProfileIntA("Renderer", key, 1, ini);
}
int ar_enabled(void) { static int on = -1; if (on < 0) on = setting("ArmyCommands"); return on; }
int ar_esc_menu(void) { static int on = -1; if (on < 0) on = setting("EscMenu"); return on; }

int army_armed(void) { return ar_armed; }

static void clear_selection(void)                            /* Esc: it goes, if the game's Esc left it */
{
    void *sel = ar_selection();
    ar_clear_at = 0;
    if (!sel || !ar_anything_selected()) return;
    void **vt = *(void ***)sel;
#ifndef EE_ARMY_SKIP_CHECK
    if (vt != (void **)EE_SEL_VT || vt[9] != (void *)EE_SEL_CLEAR) return;
#endif
    typedef void (__attribute__((thiscall)) *clear_fn)(void *);
    ((clear_fn)vt[9])(sel);
}
static int clock_moved(void)                                 /* 0: the game is paused */
{
    float ms = ar_readable(*(BYTE **)EE_WORLD, 0x98) ? *(float *)(*(BYTE **)EE_WORLD + 0x94) : 0;
    if (ms + 2000 < s_ms) forget();
    int moved = ms != s_ms;
    if (moved) ar_moved_at = ee_now();
    s_ms = ms;
    return moved;
}
void army_tick(void)
{
    if (!mi_in_match()) { forget(); return; }
    int moved = clock_moved();
    ar_cancel_window();
    if (ar_clear_at && ee_now() >= ar_clear_at) clear_selection();
    if (!ar_enabled()) return;
    ar_install();
    LONG b = InterlockedExchange(&ar_click, 0);
    // cppcheck-suppress knownConditionTrueFalse ; misread: the running game's bytes decide it
    if (b && ar_game_ok()) ar_choose(b);
    if (ar_armed && !ar_anything_selected()) ar_armed = CMD_NONE;
    // cppcheck-suppress knownConditionTrueFalse ; misread: the running game's bytes decide it
    if (!moved || !ar_game_ok() || ee_now() < s_next) return;
    s_next = ee_now() + 450.0;
    ar_run_all();
}
