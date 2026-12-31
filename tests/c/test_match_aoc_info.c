/* matchinfo.c in The Art of Conquest: its own places and offsets (15 ages, the unit type's family and ID, the tech
   tree at +0x9cc, the Ending Age at +0x540). One changed byte turns off only the part that reads it. */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
static IMAGE_NT_HEADERS32 t_nt;
static struct { IMAGE_DOS_HEADER dos; } t_dos;
static HMODULE t_module(const char *name);
#define GetModuleHandleA t_module
#include "../../src/renderer/matchinfo.c"
#undef GetModuleHandleA
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
static HMODULE t_module(const char *name) { return name ? GetModuleHandleA(name) : (HMODULE)(void *)&t_dos; }
static BYTE t_player[0x1000], t_node[0x100], t_age[0x100], t_rules[0x600], t_type[3][0x200], t_unit[3][0x300], t_list[3][0x40], t_behave[0x40];
static void *t_tree[8], *t_pvt[64];

static int __attribute__((thiscall)) cost(void *n, int r, int k, float f) { return r == 2 ? 3000 : r == 5 || r == 6 ? 1500 : 0; }
static int __attribute__((thiscall)) same(void *p, int c) { return c; }

static void places(void)
{
    aoc_put(0x55263d, "d9 05"); aoc_dw(0x55263f, A(0x930e00));   /* F11 clock */
    aoc_dw(0x660a09, 0xdb0000c7);                            /* EEMGameSpeed's constructor */
    aoc_put(0x6608fa, "80 3d"); aoc_dw(0x6608fc, A(0x931252));   /* the speed hotkey */
    aoc_put(0x5e964a, "55 8b ec 83 ec 78");                  /* idle citizens */
    aoc_dw(0x5e96c1, 0x0450b38b); aoc_dw(0x5e9735, 0x88f07d81); aoc_dw(0x842b2c, A(0x5e964a));
    aoc_put(0x4018a4, "56 5e 8b 01 c2 04 00");               /* the tech tree's node: its first entry */
    aoc_dw(0x565438, 0x0afc868d); aoc_put(0x565474, "ff"); aoc_dw(0x5cef26, 0x51ec8b55);
}
static void age(int its_age, int ending)
{
    *(int *)(t_node + 0x40) = 2; *(int *)(t_node + 0x48) = 2;
    *(int *)(t_age + 0x4c) = its_age; *(int *)(t_rules + 0x540) = ending;
    s_res_t = ee_now();
    readable_forget();
    age_update(60000);
}
static void units(void)          /* a citizen, a Space Corvette and a Town Center that researches */
{
    static const int fam[3] = { 6, 58, 3 }, id[3] = { 32, 757, 35 };
    for (int i = 0; i < 3; i++) {
        *(int *)(t_type[i] + 0x1b8) = fam[i]; *(int *)(t_type[i] + 0x1bc) = id[i];
        BYTE *e = t_list[i];
        *(BYTE **)(e + 0x0c) = i < 2 ? t_list[i + 1] : NULL;
        *(DWORD *)(e + 0x14) = 1; *(int *)(e + 0x3c) = 50;
        *(BYTE **)(e + 0x2c) = t_type[i]; *(BYTE **)(e + 0x30) = t_unit[i];
    }
    *(int *)(t_behave + 0x24) = 0x1388;
    *(BYTE **)(t_unit[0] + 0x1e8) = t_behave;
    *(int *)(t_unit[2] + 0x280) = 45000;
    *(BYTE **)(t_player + 0x450) = t_list[0];
}

int main(void)
{
    DllMain(GetModuleHandleW(NULL), DLL_PROCESS_ATTACH, NULL);
    CHECK("The Art of Conquest's addresses can be made up", aoc_image());
    t_dos.dos.e_lfanew = (LONG)((BYTE *)&t_nt - (BYTE *)&t_dos);
    t_nt.OptionalHeader.ImageBase = 0x400000;
    t_nt.OptionalHeader.SizeOfImage = 0x67b000;
    places();
    aoc_flip(0x55263d);
    CHECK("another byte at the clock: no match information", !check_build());
    aoc_flip(0x55263d);
    s_ok = -1;
    CHECK("with the byte back: on", check_build());

    *(int *)EE_ME = 1;
    *(BYTE **)(EE_PLAYERS + 4) = t_player;
    *(void ***)t_player = t_pvt; t_pvt[0x6c / 4] = same;
    *(void ***)(t_player + 0x9cc) = t_tree; t_tree[0] = t_node;
    *(DWORD *)t_node = EE_EPOCH_VT; *(DWORD *)(EE_EPOCH_VT + 12) = (DWORD)(UINT_PTR)cost;
    *(BYTE **)(t_node + 8) = t_age; *(BYTE **)(t_node + 0xc) = t_rules;
    CHECK("the addresses are this program's", EE_EPOCH_VT == A(0x84612c) && (DWORD)EE_ME == A(0x9318c4));

    g_epoch = 14;                                            /* Nano Age: the Space Age is next */
    int stock[5] = { 3000, 0, 0, 1500, 1500 };
    memcpy(s_res, stock, sizeof stock);
    age(15, 15);
    CHECK("the Nano Age has a next age", s_age.next == 15 && s_age.ready && s_age.live && s_age.need[4] == 1500);
    age(15, 14);
    CHECK("the Ending Age is read where this program keeps it", s_age.last && !s_age.ready);
    g_epoch = 15;
    age(15, 15);
    CHECK("the Space Age has none", !s_age.next);

    units();
    readable_forget();
    unit_scan();
    CHECK("the citizen is counted as idle", s_scan.idle == 1);
    CHECK("the Space Corvette is in the army, with the ships", s_scan.total == 1 && s_scan.army[8] == 1);
    CHECK("the Town Center's research time is read", s_scan.research == 45000);

    /* one changed byte at the idle citizens: they are off, the next age is not */
    aoc_flip(0x5e964e);
    s_idle_ok = -1;
    CHECK("another byte at the idle citizens: off", !idle_build_ok());
    g_epoch = 14;
    age(15, 15);
    CHECK("  the next age's price stays", s_age.live && s_age.need[0] == 3000);

    /* the block in the unit panel: it needs the room EE+'s interface tables give it. The game's own tables start the
       panel's content at its left edge (info_right 0, test_match_aoc_hud), so there is none then */
    s_hud = 1;
    static const struct { int w, h, top, bottom; float info; } at[2] = { { 1920, 1080, 778, 1017, 0.1258f }, { 3440, 1440, 1038, 1356, 0.0936f } };
    for (int i = 0; i < 2; i++) {
        G.rt_w = at[i].w; G.rt_h = at[i].h;
        RECT panel = { 0, at[i].top, at[i].w / 3, at[i].bottom };
        float right = at[i].info * at[i].w;
        CHECK("the game's own panel: no block", place_block(&panel, 0) == 0 && IsRectEmpty(&s_area));
        CHECK("EE+'s panel: the block is in the room left for it", place_block(&panel, right) > 0 && !IsRectEmpty(&s_area) &&
              s_area.right <= right + 1 && s_area.top >= panel.top && s_area.bottom <= panel.bottom);
    }
    CHECK("nothing selected, no panel: no block, as in Empire Earth", place_block(NULL, 300) == 0);
    return g_failed;
}
