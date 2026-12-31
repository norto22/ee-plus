/* army_orders.c - EE+ 3.13.0: the game's own messages, posted as the game posts them */
#define COBJMACROS
#include <windows.h>
#include <dinput.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "game.h"
#include "army_int.h"
#include "../look.h"

void *ar_new_message(size_t size, int type, DWORD vtable)
{
    typedef void *(__cdecl *new_fn)(size_t);
    typedef void (__attribute__((thiscall)) *ctor_fn)(void *, int, int);
    void *m = ((new_fn)EE_NEW)(size);
    if (!m) return NULL;
    memset(m, 0, size);
    ((ctor_fn)EE_MSG_CTOR)(m, type, 0);
    if (vtable) *(DWORD *)m = vtable;
    return m;
}
void ar_post(void *msg)
{
    void *disp = *(void **)EE_DISPATCH;
    if (!msg || !disp) return;
    ar_sending++;
    ((send_fn)(*(void ***)disp)[6])(disp, msg, 0xff);
    ar_sending--;
}
static void select_units(const DWORD *ids, int n)
{
    typedef void *(__cdecl *new_fn)(size_t);
    typedef void (__attribute__((thiscall)) *ctor_fn)(void *, void *);
    // cppcheck-suppress unusedStructMember ; the game's constructor reads the vector through its address
    struct { DWORD x; const DWORD *begin, *end, *cap; } v = { 0, ids, ids + n, ids + n };
    void *m = ((new_fn)EE_NEW)(0x20);
    if (!m) return;
    memset(m, 0, 0x20);
    ((ctor_fn)EE_SELECT_CTOR)(m, &v);
    ar_post(m);
}
/* an order for some units: choose them, order, choose what the screen shows again */
static void order(const DWORD *ids, int n, void *msg)
{
    DWORD back[MAX_UNITS];
    if (!n || !msg) return;
    int k = ar_selected(back, MAX_UNITS, 0);
    select_units(ids, n);
    ar_post(msg);
    select_units(back, k > 0 ? k : 0);
}
void ar_order_move(const DWORD *ids, int n, float x, float y)
{
    BYTE *m = ar_new_message(0x20, 0x4d, EE_VT_PATHTO);
    if (!m) return;
    *(float *)(m + 0x14) = x; *(float *)(m + 0x18) = y; m[0x1c] = 1;
    order(ids, n, m);
    ee_log("army commands: %d units move to %.1f, %.1f", n, x, y);
}
void ar_order_attack(const DWORD *ids, int n, DWORD target)
{
    BYTE *m = ar_new_message(0x18, 0x4c, EE_VT_ATTACK);
    if (!m) return;
    *(DWORD *)(m + 0x10) = target;
    order(ids, n, m);
    ee_log("army commands: %d units attack %08lx", n, target);
}
