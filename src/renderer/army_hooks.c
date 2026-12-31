/* army_hooks.c - EE+ 3.13.0: the army commands' hooks into the game: the right click's order, a save's stance */
#define COBJMACROS
#include <windows.h>
#include <dinput.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "game.h"
#include "army_int.h"
#include "../look.h"

/* -------- hooks: the order a right click makes, the stance a save writes */
static int s_capture;                                        /* inside the right-click order with a command waiting */
static int s_dropped;                                        /* it was sent from in there, and held back */
static void *s_kept;                                         /* the player's order, not to be sent */
static DWORD s_kept_id;
static float s_kept_x, s_kept_y;
static int s_got;                                            /* 1 a place, 2 a unit */

static void read_order(const BYTE *m)
{
    DWORD vt = *(const DWORD *)m;
    if (vt == EE_VT_PATHTO) { s_kept_x = *(const float *)(m + 0x14); s_kept_y = *(const float *)(m + 0x18); s_got = 1; }
    else if (vt == AT(0x824db8)) { s_kept_x = *(const float *)(m + 0x10); s_kept_y = *(const float *)(m + 0x14); s_got = 1; }
    else if (vt == EE_VT_ATTACK || vt == AT(0x824f70) || vt == AT(0x824f3c) || vt == AT(0x824f08)) { s_kept_id = *(const DWORD *)(m + 0x10); s_got = 2; }
}
static send_fn o_send[2];
static void send_hook(int i, void *disp, void *msg, int to)
{
    if (!ar_sending && ar_readable(msg, 0x20)) {
        if (msg == s_kept || (s_capture && (read_order(msg), s_got))) { s_kept = NULL; s_dropped = 1; return; }     /* kept back: a few bytes are not freed */
        if (*(DWORD *)msg == EE_VT_STOP) army_player_order();
    }
    o_send[i](disp, msg, to);
}
static void __attribute__((thiscall)) send_hook1(void *d, void *m, int to) { send_hook(0, d, m, to); }
static void __attribute__((thiscall)) send_hook2(void *d, void *m, int to) { send_hook(1, d, m, to); }

typedef struct { DWORD v[7]; } RightArgs;                   /* the place (two floats) and what else the game passes */
typedef void (__attribute__((thiscall)) *right_fn)(void *, RightArgs);
static right_fn o_right;
static DWORD own_unit_at(float x, float y)                   /* the game makes a plain move on one's own unit */
{
    DWORD found = 0;
    float best = 1.5f * 1.5f, ux, uy;
    BYTE *pl = ar_me();
    int guard = 0;
    for (BYTE *u = pl ? *(BYTE **)(pl + 0x450) : NULL; u && guard < 20000 && ar_readable(u, 0x40); u = *(BYTE **)(u + 0x0c), guard++) {
        if (!ar_entry_of(*(DWORD *)(u + 0x24))) continue;
        ar_place_of(u, &ux, &uy);
        float d = ar_dist2(x, y, ux, uy);
        if (d <= best) { best = d; found = *(DWORD *)(u + 0x24); }
    }
    return found;
}
static void take_order(void *self, RightArgs a)              /* runs the game's handler and keeps its order back */
{
    void **msg = (void **)((BYTE *)self + 0xc), *old = *msg;
    *msg = NULL;
    s_got = 0; s_kept = NULL; s_dropped = 0; s_capture = 1;
    o_right(self, a);
    s_capture = 0;
    if (!*msg || !ar_readable(*msg, 0x20)) { *msg = old; return; }
    s_kept = s_dropped ? NULL : *msg;                        /* else it is sent a moment later */
    if (!s_got) read_order(*msg);
}
static void __attribute__((thiscall)) right_hook(void *self, RightArgs a)
{
    if (!ar_armed) { s_kept = NULL; army_player_order(); o_right(self, a); return; }
    take_order(self, a);
    float x, y;
    memcpy(&x, &a.v[0], 4); memcpy(&y, &a.v[1], 4);
    DWORD own = s_got != 2 && ar_armed != CMD_ATTACK ? own_unit_at(x, y) : 0;    /* guard or follow him, not the spot */
    if (s_got == 2) army_target(0, 0, s_kept_id);
    else if (own || s_got != 1) army_target(x, y, own);
    else army_target(s_kept_x, s_kept_y, 0);
}

static int put(void *at, const void *bytes, int n)
{
    DWORD old;
    if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(at, bytes, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return 1;
}
int ar_patch_loads(const ar_load *l, int n)                  /* all of them, or none */
{
    for (int i = 0; i < n; i++) {
        const BYTE expect[6] = { 0x8b, l[i].modrm, 0x08, 0x02, 0, 0 };
        if (!ar_readable(l[i].at, 6) || memcmp(l[i].at, expect, 6)) return 0;
    }
    for (int i = 0; i < n; i++) {
        BYTE call[6] = { 0xe8, 0, 0, 0, 0, 0x90 };
        LONG rel = (LONG)((BYTE *)l[i].stub - (l[i].at + 5));
        memcpy(call + 1, &rel, 4);
        if (!put(l[i].at, call, 6)) return 0;
    }
    return 1;
}
static int hook_slot(DWORD slot, DWORD expect, void *fn, void *orig)
{
    if (!ar_readable((void *)slot, 4) || *(DWORD *)slot != expect) return 0;
    memcpy(orig, &expect, 4);
    return put((void *)slot, &fn, 4);
}
#ifndef EE_ARMY_SKIP_CHECK
/* ecx = the unit's stance for the save; eax and edx stay as they are */
static void __attribute__((naked, used)) save_stance(void)
{
    __asm__ __volatile__("push %eax\n\t" "push %edx\n\t" "push %edi\n\t" "call _army_saved_stance\n\t" "add $4,%esp\n\t"
                         "mov %eax,%ecx\n\t" "pop %edx\n\t" "pop %eax\n\t" "ret");
}
/* the stance the unit panel names, one stub for each way the programs read it; the other registers stay as they are */
static void __attribute__((naked, used)) shown_ebx_eax(void) /* ebx = that of the unit in eax */
{
    __asm__ __volatile__("push %eax\n\t" "push %ecx\n\t" "push %edx\n\t" "push %eax\n\t" "call _army_shown_stance\n\t"
                         "add $4,%esp\n\t" "mov %eax,%ebx\n\t" "pop %edx\n\t" "pop %ecx\n\t" "pop %eax\n\t" "ret");
}
static void __attribute__((naked, used)) shown_eax_ebp(void) /* eax = that of the unit in ebp */
{
    __asm__ __volatile__("push %ecx\n\t" "push %edx\n\t" "push %ebp\n\t" "call _army_shown_stance\n\t"
                         "add $4,%esp\n\t" "pop %edx\n\t" "pop %ecx\n\t" "ret");
}
static void __attribute__((naked, used)) shown_ebp_ebp(void) /* ebp, the unit until now, = its stance */
{
    __asm__ __volatile__("push %eax\n\t" "push %ecx\n\t" "push %edx\n\t" "push %ebp\n\t" "call _army_shown_stance\n\t"
                         "add $4,%esp\n\t" "mov %eax,%ebp\n\t" "pop %edx\n\t" "pop %ecx\n\t" "pop %eax\n\t" "ret");
}
static int hook_stance(void)                                 /* hold fire only where the save and the panel both cope with it */
{
    const DWORD shown[] = EE_SHOWN_STANCE;
    const BYTE modrm[] = EE_SHOWN_MODRM;
    const BYTE save[6] = { 0x8b, 0x8f, 0x08, 0x02, 0, 0 };
    ar_load l[sizeof modrm];
    for (int i = 0; i < (int)sizeof modrm; i++) {
        l[i].at = (BYTE *)(UINT_PTR)shown[i];
        l[i].modrm = modrm[i];
        l[i].stub = modrm[i] == 0x98 ? (void *)shown_ebx_eax : modrm[i] == 0x85 ? (void *)shown_eax_ebp : (void *)shown_ebp_ebp;
    }
    if (!ar_readable((void *)EE_SAVE_STANCE, 6) || memcmp((void *)EE_SAVE_STANCE, save, 6) || !ar_patch_loads(l, sizeof modrm)) return 0;
    BYTE call[6] = { 0xe8, 0, 0, 0, 0, 0x90 };
    LONG rel = (LONG)((BYTE *)save_stance - (BYTE *)(EE_SAVE_STANCE + 5));
    memcpy(call + 1, &rel, 4);
    return put((void *)EE_SAVE_STANCE, call, 6);
}
#endif
void ar_install(void)
{
    static int done;
    // cppcheck-suppress knownConditionTrueFalse ; misread: the running game's bytes decide it
    if (done || !ar_game_ok()) return;
    done = 1;
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    ar_all_army = GetPrivateProfileIntA("Debug", "ArmyAll", 0, ini);
#ifndef EE_ARMY_SKIP_CHECK
    ar_can_hold = hook_stance();
    ar_can_target = hook_slot(EE_RIGHT_SLOT, EE_RIGHT_FN, (void *)right_hook, &o_right) &&
                   hook_slot(EE_SERVER_VT1 + 24, EE_SERVER_SEND1, (void *)send_hook1, &o_send[0]) &&
                   hook_slot(EE_SERVER_VT2 + 24, EE_SERVER_SEND2, (void *)send_hook2, &o_send[1]);
#else
    ar_can_hold = ar_can_target = 1;
#endif
    ee_log("army commands: ready (targets %s, hold fire %s)", ar_can_target ? "yes" : "NO", ar_can_hold ? "yes" : "NO");
}
