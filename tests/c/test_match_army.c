/* Army commands and Esc, on a made-up match: the game's functions are this test's own (army.c included as it is),
   its memory lies at the game's addresses. */
#define COBJMACROS
#include <windows.h>
#include "../../src/renderer/army_cmd.h"
#define EE_NEW t_new
#define EE_MSG_CTOR t_ctor
#define EE_SELECT_CTOR t_select
#define EE_FIND_ENTRY t_find
#define EE_ARMY_SKIP_CHECK
static double g_now = 10000;
static int g_role, g_in_match = 1, g_ctrl, g_cleared;
#define ee_now() g_now
#define net_role() g_role
#define mi_in_match() g_in_match
#define GetAsyncKeyState(k) ((short)(g_ctrl ? 0x8000 : 0))
#include <stdlib.h>
static void *__cdecl t_new(size_t n) { return malloc(n); }
static void __attribute__((thiscall)) t_ctor(void *m, int type, int flag);
static void __attribute__((thiscall)) t_select(void *m, void *vec);
static void *__attribute__((thiscall)) t_find(void *game, DWORD id);
#include "../../src/renderer/army.c"
#include "../../src/renderer/army_game.c"
#include "../../src/renderer/army_orders.c"
#include "../../src/renderer/army_run.c"
#include "../../src/renderer/army_give.c"
#include "../../src/renderer/army_enemy.c"
static char t_said[256];                                /* the last line hold fire put in the log */
#define ee_log(...) snprintf(t_said, sizeof t_said, __VA_ARGS__)
#include "../../src/renderer/army_hold.c"
#undef ee_log
#include "../../src/renderer/army_hooks.c"
#include "../../src/renderer/army_keys.c"
#include "../../src/renderer/army_panel.c"
#include "../../src/renderer/page.h"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static BYTE t_game[0x5c0000];
static BYTE t_pl[3][0x1000], t_worldm[0x100], t_beh[2][0xc];
static struct Unit { BYTE e[0x50], u[0x300], bh[0x40]; } t_u[8];
static BYTE *t_sel[8];
static int t_nsel;
static void *t_behaviours[8], *t_selvt[16], *t_dispvt[8], *t_disp[1];
static struct { int type; DWORD a; float x, y; int n; DWORD ids[8]; } t_sent[64];
static int t_nsent;

static void __attribute__((thiscall)) t_ctor(void *m, int type, int flag) { *(int *)((BYTE *)m + 4) = 0; ((BYTE *)m)[8] = (BYTE)type; }
static void __attribute__((thiscall)) t_select(void *m, void *vec)
{
    DWORD **v = vec;
    ((BYTE *)m)[8] = 0x96;
    int n = (int)(v[2] - v[1]);
    *(int *)((BYTE *)m + 0x10) = n;
    memcpy((BYTE *)m + 0x14, v[1], n * 4 < 12 ? n * 4 : 12);
}
static void *__attribute__((thiscall)) t_find(void *game, DWORD id) { return id >= 100 && id < 108 ? t_u[id - 100].e : NULL; }
static void __attribute__((thiscall)) t_send(void *disp, void *msg, int to)
{
    BYTE *m = msg;
    int k = t_nsent++ & 63;
    t_sent[k].type = m[8];
    t_sent[k].a = *(DWORD *)(m + 0x10); t_sent[k].x = *(float *)(m + 0x14); t_sent[k].y = *(float *)(m + 0x18);
    if (m[8] == 0x96) { t_sent[k].n = *(int *)(m + 0x10); memcpy(t_sent[k].ids, m + 0x14, 12); }
}
static int __attribute__((thiscall)) sel_count(void *s) { return t_nsel; }
static void *__attribute__((thiscall)) sel_at(void *s, int i) { return t_sel[i]; }
static void __attribute__((thiscall)) sel_clear(void *s) { t_nsel = 0; g_cleared++; }
static void *t_selobj[1];

static void __attribute__((thiscall)) t_right(void *self, RightArgs a)     /* as the game: a move order, kept at +0xc, sent */
{
    static BYTE m[0x20];
    memset(m, 0, sizeof m);
    *(DWORD *)m = EE_VT_PATHTO; m[8] = 0x4d; memcpy(m + 0x14, &a.v[0], 4); memcpy(m + 0x18, &a.v[1], 4);
    *(void **)((BYTE *)self + 0xc) = m;
    send_hook1(t_disp, m, 0xff);
}

/* the game's forms: 11 the match screen, 27 Alliances & Tributes, whose Cancel button is control 2889 */
static int t_form = 11, t_cancelled;
static int t_cancel_button;
static void *f_form(void) { return &t_form; }
static int f_form_id(void *f) { return t_form; }
static void *f_control(void *f, int id) { return t_form == 27 && id == 2889 ? &t_cancel_button : NULL; }
static int f_has_event(void *c, int event) { return c == &t_cancel_button && event == 0x3f0; }
static void f_fire(void *c, int event) { if (c == &t_cancel_button && event == 0x3f0) t_cancelled++, t_form = 11; }
static void f_sound(void *c) { }
static const PageGame t_page = { .form = f_form, .form_id = f_form_id, .control = f_control, .has_event = f_has_event, .fire = f_fire, .sound = f_sound };

static void unit(int i, int player, int objid, float x, float y)
{
    struct Unit *t = &t_u[i];
    memset(t, 0, sizeof *t);
    *(DWORD *)(t->e + 0x14) = 1; *(BYTE **)(t->e + 0x18) = t_pl[player]; *(DWORD *)(t->e + 0x24) = 100 + i;
    static BYTE types[8][0x700];
    *(int *)(types[i] + 0x4b4) = 1; *(int *)(types[i] + 0x4b8) = objid; types[i][0x621] = 1;
    *(BYTE **)(t->e + 0x2c) = types[i]; *(BYTE **)(t->e + 0x30) = t->u; *(int *)(t->e + 0x3c) = 50;
    *(float *)(t->u + 0x13c) = x; *(float *)(t->u + 0x14c) = y;
    *(BYTE **)(t->u + 0x1e8) = t->bh; *(int *)(t->bh + 0x24) = 0x1388;
    *(void **)(t->u + 0x208) = t_beh[0];
}
static void chain(void)
{
    for (int p = 0; p < 3; p++) *(BYTE **)(t_pl[p] + 0x450) = NULL;
    for (int i = 7; i >= 0; i--) {
        BYTE *pl = *(BYTE **)(t_u[i].e + 0x18);
        if (!pl) continue;
        *(BYTE **)(t_u[i].e + 0x0c) = *(BYTE **)(pl + 0x450);
        *(BYTE **)(pl + 0x450) = t_u[i].e;
    }
}
static void world(float ms) { *(float *)(t_worldm + 0x94) = ms; }
static int sent(int type) { int n = 0; for (int i = 0; i < t_nsent && i < 64; i++) n += t_sent[i].type == type; return n; }
static void run(int ms) { for (int i = 0; i < ms; i += 500) { g_now += 500; world(*(float *)(t_worldm + 0x94) + 500); army_tick(); } }
static int press(int dik) { g_now += 1000; world(*(float *)(t_worldm + 0x94) + 1000); army_tick(); int r = army_key(dik, 1); army_key(dik, 0); return r; }

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    if (&t_game[0] > (BYTE *)0x8d2000 || &t_game[sizeof t_game] < (BYTE *)0x91a000) { printf("FAIL  the made-up game memory is at %p\n", (void *)t_game); return 1; }
    page_game = &t_page;
    t_selvt[0x14 / 4] = sel_at; t_selvt[0x18 / 4] = sel_count; t_selvt[0x24 / 4] = sel_clear; t_selobj[0] = t_selvt;
    t_dispvt[6] = t_send; t_disp[0] = t_dispvt;
    *(void **)EE_DISPATCH = t_disp;
    *(int *)EE_ME = 1;
    for (int p = 0; p < 3; p++) { *(BYTE **)(EE_PLAYERS + 4 * p) = t_pl[p]; *(int *)(t_pl[p] + 0x45c) = p; }
    *(void **)(t_pl[1] + 0x9c0) = t_selobj;
    *(BYTE **)EE_WORLD = t_worldm; world(1000);
    t_behaviours[0] = t_beh[0]; t_behaviours[1] = t_beh[1]; *(void **)t_beh[1] = (void *)0x1234; memset(t_beh[1] + 4, 1, 7);
    *(void ***)EE_BEHAVIOURS = t_behaviours;
    int swordsman = 4;                                  /* army_cat: infantry */
    unit(0, 1, swordsman, 10, 10); unit(1, 1, swordsman, 11, 10); unit(2, 2, swordsman, 60, 60);
    chain();
    t_sel[0] = t_u[0].e; t_sel[1] = t_u[1].e; t_nsel = 2;

    g_ctrl = 0;
    CHECK("A without Ctrl is the game's own key", press(DIK_A) == 0 && !army_armed());
    g_ctrl = 1;
    CHECK("Ctrl+A is taken and waits for a target", press(DIK_A) == 1 && army_armed() == CMD_ATTACK);
    CHECK("Esc takes it back", press(DIK_ESCAPE) == 1 && !army_armed());
    press(DIK_A);
    army_target(30, 30, 0);
    CHECK("attack move: the units are chosen, sent, and the selection comes back", t_sent[0].type == 0x96 && t_sent[0].n == 2 && t_sent[1].type == 0x4d && t_sent[1].x == 30 && t_sent[2].type == 0x96);
    t_nsent = 0;
    *(float *)(t_u[2].u + 0x13c) = 15; *(float *)(t_u[2].u + 0x14c) = 10;
    run(2000);
    CHECK("an enemy on the way is attacked", sent(0x4c) == 1);
    *(int *)(t_u[2].e + 0x3c) = 0;
    t_nsent = 0; run(4000);
    CHECK("then the march goes on", sent(0x4d) >= 1 && !sent(0x4c));
    *(float *)(t_u[0].u + 0x13c) = 30; *(float *)(t_u[0].u + 0x14c) = 30; *(float *)(t_u[1].u + 0x13c) = 30; *(float *)(t_u[1].u + 0x14c) = 31;
    t_nsent = 0; run(4000);
    CHECK("arrived: the command is over", !t_nsent);

    t_nsent = 0; press(DIK_F); army_target(0, 0, 0);
    CHECK("follow needs a unit", !t_nsent);
    unit(3, 1, swordsman, 50, 50); chain();
    press(DIK_F); army_target(0, 0, 103); run(2000);
    CHECK("follow: a move to the unit", sent(0x4d) >= 1);
    army_player_order();
    t_nsent = 0; run(4000);
    CHECK("another order of the player ends it", !t_nsent);

    t_nsent = 0; g_role = 1; press(DIK_H);
    CHECK("hold fire is single player only", *(void **)(t_u[0].u + 0x208) == t_beh[0]);
    g_role = 0; press(DIK_H);
    void *held = *(void **)(t_u[0].u + 0x208);
    CHECK("hold fire: a copy of Stand Ground with every switch off", held != t_beh[0] && held != t_beh[1] && *(void **)held == (void *)0x1234 && !((BYTE *)held)[4] && !((BYTE *)held)[10]);
    CHECK("  and nothing goes to the other players", !t_nsent);
    CHECK("a save writes the unit's own stance", army_saved_stance(t_u[0].u) == t_beh[0] && army_saved_stance(t_u[2].u) == t_beh[0]);
    CHECK("the unit panel is told Stand Ground: it ends the game on a stance it does not know", army_shown_stance(t_u[0].u) == t_beh[1]);
    press(DIK_H);
    CHECK("  and afterwards the unit's own again", army_shown_stance(t_u[0].u) == t_beh[0]);
    press(DIK_H); press(DIK_H);
    static BYTE code[2][8] = { { 0x8b, 0x98, 0x08, 0x02, 0, 0, 0x90 }, { 0x8b, 0x85, 0x08, 0x02, 0, 0, 0x90 } };
    ar_load sites[2] = { { code[0], 0x98, (void *)t_right }, { code[1], 0x85, (void *)t_send } };     /* each program's own */
    code[1][1] = 0x8b;
    CHECK("another build's bytes at one place: nothing is changed", !ar_patch_loads(sites, 2) && code[0][0] == 0x8b);
    code[1][1] = 0x85;
    CHECK("each place calls its own stub", ar_patch_loads(sites, 2) && code[0][0] == 0xe8 && code[1][5] == 0x90
          && code[0] + 5 + *(LONG *)(code[0] + 1) == (BYTE *)t_right && code[1] + 5 + *(LONG *)(code[1] + 1) == (BYTE *)t_send);
    CHECK("again: the own stance is back", *(void **)(t_u[0].u + 0x208) == t_beh[0]);
    (*(BYTE **)(t_u[1].e + 0x2c))[0x621] = 0;                /* a unit that has no stances is selected with them */
    press(DIK_H); press(DIK_H);
    CHECK("a unit without stances does not stop it from being switched off", *(void **)(t_u[0].u + 0x208) == t_beh[0]);
    press(DIK_H);
    CHECK("the log counts only the units that have a stance", !strcmp(t_said, "army commands: hold fire for 1 units"));
    press(DIK_H);
    CHECK("  and so when it is switched off", !strcmp(t_said, "army commands: hold fire off for 1 units"));
    (*(BYTE **)(t_u[0].e + 0x2c))[0x621] = 0;                /* citizens alone: nothing to hold */
    press(DIK_H);
    CHECK("no unit with a stance: the log says none holds", !strcmp(t_said, "army commands: hold fire not possible: none of the 2 units has a stance"));
    (*(BYTE **)(t_u[0].e + 0x2c))[0x621] = 1;
    (*(BYTE **)(t_u[1].e + 0x2c))[0x621] = 1;

    static BYTE self[0x40];
    RightArgs at = { { 0 } };
    float tx = 40, ty = 41;
    memcpy(&at.v[0], &tx, 4); memcpy(&at.v[1], &ty, 4);
    o_right = t_right; o_send[0] = t_send;
    t_nsent = 0; g_ctrl = 1; press(DIK_G); right_hook(self, at);
    CHECK("a right click while a command waits is its target, not a move of its own", sent(0x4d) == 1 && !army_armed() && ar_cmd[0].type == CMD_GUARD);
    t_nsent = 0; right_hook(self, at);
    CHECK("a right click with none waiting goes out as it is, and ends the command", sent(0x4d) == 1 && !ar_cmd[0].type);
    RightArgs on = { { 0 } };                                 /* the game makes a plain move there, not "no order" */
    float ux = 50, uy = 50;
    memcpy(&on.v[0], &ux, 4); memcpy(&on.v[1], &uy, 4);
    press(DIK_F); right_hook(self, on);
    CHECK("follow, clicked on an own unit: that unit is followed", ar_cmd[0].type == CMD_FOLLOW && ar_cmd[0].target == 103);
    ar_forget_commands();
    press(DIK_G); right_hook(self, on);
    CHECK("  guard: the unit is guarded, not the ground under it", ar_cmd[0].type == CMD_GUARD && ar_cmd[0].target == 103);
    ar_forget_commands();
    press(DIK_A); right_hook(self, on);
    CHECK("  attack move still goes to the place", ar_cmd[0].type == CMD_ATTACK && !ar_cmd[0].target);
    ar_forget_commands();
    DWORD first = *(DWORD *)(t_u[0].e + 0x24);
    press(DIK_F); army_target(0, 0, first);
    int self_in = 0;
    for (int i = 0; i < ar_cmd[0].n; i++) self_in |= ar_cmd[0].ids[i] == first;
    CHECK("follow one of the selected: the others follow it, it does not follow itself", ar_cmd[0].type == CMD_FOLLOW && ar_cmd[0].n && !self_in);
    ar_forget_commands();

    g_ctrl = 0; g_cleared = 0;
    CHECK("Esc with a selection is the game's own", press(DIK_ESCAPE) == 0);
    run(500);
    CHECK("  and the selection is cleared", g_cleared == 1 && !t_nsel);
    CHECK("Esc with nothing selected opens the menu", press(DIK_ESCAPE) == 2);
    t_form = 27;
    CHECK("Alliances & Tributes open: Esc is taken, not made the menu's key", press(DIK_ESCAPE) == 1);
    army_tick(); army_tick();
    CHECK("  and its Cancel button is pressed, once", t_cancelled == 1);
    t_form = 27; t_nsel = 2; g_cleared = 0;
    int taken = press(DIK_ESCAPE);
    run(1000);
    CHECK("  with a selection: the window goes first and the selection stays", taken == 1 && t_cancelled == 2 && t_nsel == 2 && !g_cleared);
    t_nsel = 0;
    g_now += 1000;
    world(*(float *)(t_worldm + 0x94) + 1000); army_tick();
    army_note_text("Allies");                             /* drawn every frame while the chat line is open */
    CHECK("chat open: Esc closes it", army_key(DIK_ESCAPE, 1) == 0);
    g_now += 2000;
    press(DIK_RETURN);
    CHECK("chat opened by Enter: Esc closes it", press(DIK_ESCAPE) == 0);
    CHECK("  and the next one opens the menu", press(DIK_ESCAPE) == 2);
    g_in_match = 0;
    CHECK("outside a match Esc is left alone", press(DIK_ESCAPE) == 0);
    g_in_match = 1;
    g_now += 1000;
    CHECK("the clock stands (the menu is open): Esc is the game's own", army_key(DIK_ESCAPE, 1) == 0);
    g_now += 1000; world(*(float *)(t_worldm + 0x94) + 1000); army_tick();
    CHECK("one press seen twice is one decision", army_key(DIK_ESCAPE, 1) == 2 && army_key(DIK_ESCAPE, 1) == 2 && army_key(DIK_ESCAPE, 0) == 2);
    return 0;
}
