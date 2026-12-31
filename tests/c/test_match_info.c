/* The next age and the walk over the unit list, on a made-up match (matchinfo.c included as it is). This program's own
   memory lies at the game's addresses; the few functions of the game that are called are written there too. */
#define EE_TREE_FIND 0x5b0000
#include "../../src/renderer/matchinfo.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
static BYTE t_game[0x5c0000];
static BYTE t_player[0x1000], t_node[0x100], t_age[0x100], t_rules[0x500], t_type[3][0x500], t_unit[400][0x300], t_list[400][0x40], t_behave[0x40], t_world[0x100];
static void *t_tree[8], *t_pvt[64];

static int __attribute__((thiscall)) cost(void *n, int r, int k, float f) { return r == 2 ? 850 : r == 5 ? 400 : 0; }   /* food, gold */
static int __attribute__((thiscall)) same(void *p, int c) { return c; }
static void bytes(DWORD at, const char *b, int n) { memcpy((void *)(UINT_PTR)at, b, n); }

static void age(int buildings, int enough, int its_age, int ending)
{
    *(int *)(t_node + 0x40) = 2; *(int *)(t_node + 0x48) = buildings; t_node[6] = (BYTE)enough;
    *(int *)(t_age + 0x4c) = its_age; *(int *)(t_rules + 0x4ec) = ending;
    s_res_t = ee_now();
    readable_forget();
    age_update(60000);
}

static void army_of_400(void)
{
    /* 400 units: citizens (every second one idle), swordsmen, one Town Center that researches */
    int soldier = 0;
    for (int i = 0; i <= ARMY_MAXID; i++) if (army_cat[i] == 1) { soldier = i; break; }
    *(int *)(t_type[0] + 0x4b4) = 6;
    *(int *)(t_type[1] + 0x4b4) = 1; *(int *)(t_type[1] + 0x4b8) = soldier;
    *(int *)(t_type[2] + 0x4b4) = 2; *(int *)(t_type[2] + 0x4b8) = 35;
    *(int *)(t_behave + 0x24) = 0x1388;
    for (int i = 0; i < 400; i++) {
        BYTE *e = t_list[i];
        *(BYTE **)(e + 0x0c) = i < 399 ? t_list[i + 1] : NULL;
        *(DWORD *)(e + 0x14) = 1; *(int *)(e + 0x3c) = 50;
        *(BYTE **)(e + 0x2c) = t_type[i == 399 ? 2 : i % 2];
        *(BYTE **)(e + 0x30) = t_unit[i];
        if (i % 4 == 0) *(BYTE **)(t_unit[i] + 0x1e8) = t_behave;
        static BYTE moves[0xb0], stays[0xb0];               /* 3.13.0: every second swordsman stands and can move */
        *(float *)(moves + 0xac) = 1;
        if (i % 4 == 1 || i == 399) { *(BYTE **)(t_unit[i] + 0x1e8) = t_behave; *(BYTE **)(e + 0x34) = i == 399 ? stays : moves; }
    }
}
static void match_time(void)
{
    static BYTE w1[0x100], w2[0x100];
    double t = 1e6;
    s_in_match = 0; s_prev_ms = 0; s_ms_moved = 0;
    CHECK("a running clock is a match", (s_in_match = match_goes_on(w1, 60000, t)));
    for (int i = 0; i < 600; i++) s_in_match = match_goes_on(w1, 60000, t += 100);
    CHECK("paused for a minute it is still one", s_in_match);
    s_in_match = match_goes_on(w1, 60000, t += 300000);
    CHECK("minimized for five minutes too", s_in_match);
    s_in_match = match_goes_on(w2, 60000, t += 100);
    for (int i = 0; i < 150; i++) s_in_match = match_goes_on(w2, 60000, t += 100);
    CHECK("another world whose clock stands is none", !s_in_match);
}
int main(void)
{
    wchar_t m[160];
    DWORD old;
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);         /* the log's lock, as in the game */
    if (&t_game[0] > (BYTE *)0x556f00 || &t_game[sizeof t_game] < (BYTE *)0x942900) { printf("FAIL  the made-up game memory is at %p\n", (void *)t_game); return 1; }
    VirtualProtect((void *)0x5b0000, 16, PAGE_EXECUTE_READWRITE, &old);
    bytes(EE_TREE_FIND, "\x56\x5e\x8b\x01\xc2\x04\x00", 7);          /* the tree's node: its first dword */
    bytes(0x556fbe, "\x8d\xbe\xf8\x0a", 4); bytes(0x556fe0, "\xff", 1); bytes(0x5be8b4, "\x55\x8b\xec\x83", 4);
    bytes(EE_IDLE_FN, "\x55\x8b\xec\x83\xec\x68", 6); bytes(0x5d8c55, "\x8b\xb7\x50\x04", 4); bytes(0x5d8cc9, "\x81\x7d\xf0\x88", 4);
    *(DWORD *)(EE_IDLE_VT + 4) = EE_IDLE_FN;
    *(int *)EE_ME = 1;
    *(BYTE **)(EE_PLAYERS + 4) = t_player;
    *(void ***)t_player = t_pvt; t_pvt[0x6c / 4] = same;
    *(void ***)(t_player + 0x9d4) = t_tree; t_tree[0] = t_node;
    *(DWORD *)t_node = EE_EPOCH_VT; ((void **)EE_EPOCH_VT)[3] = cost;
    *(BYTE **)(t_node + 8) = t_age; *(BYTE **)(t_node + 0xc) = t_rules;

    g_epoch = 3;
    int stock[5] = { 900, 0, 0, 500, 0 };
    memcpy(s_res, stock, sizeof stock);
    age(0, 0, 4, 14);
    CHECK("the price is the game's own", s_age.live && s_age.need[0] == 850 && s_age.need[3] == 400);
    CHECK("enough food and gold but no building: not READY", s_age.next == 4 && !s_age.ready && s_age.bld_miss == 2);
    tip_message(m, 160);
    CHECK("  and the notice says so", !wcscmp(m, L"Build 2 more buildings in this age first"));
    age(1, 0, 4, 14);
    CHECK("one building: not READY", !s_age.ready && s_age.bld_miss == 1);
    age(2, 1, 4, 14);
    CHECK("two buildings: READY", s_age.ready && !s_age.bld_miss);
    age(0, 1, 4, 14);
    CHECK("the game says it is enough: READY", s_age.ready);
    s_res[0] = 100;
    age(1, 0, 4, 14);
    tip_message(m, 160);
    CHECK("both missing: both are named", !s_age.ready && !wcscmp(m, L"Still needed: 750 food, 1 building"));
    s_res[0] = 900;
    age(2, 1, 4, 3);
    CHECK("the match's last age: not READY", s_age.last && !s_age.ready);
    *(DWORD *)t_node = 0x830000; ((void **)0x830000)[3] = cost;
    age(0, 0, 4, 14);
    CHECK("another kind of node: the price alone decides", s_age.ready && !s_age.bld_need);

    army_of_400();
    *(int *)(t_unit[399] + 0x27c) = 45000;
    *(BYTE **)(t_player + 0x450) = t_list[0];
    readable_forget();
    s_rd_asked = 0;
    unit_scan();
    CHECK("one walk counts the idle citizens", s_scan.idle == 100);
    CHECK("  and the idle army, without the Town Center", s_scan.idle_army == 100);
    CHECK("  the army", s_scan.total == 199 && s_scan.army[1] == 199);
    CHECK("  and the research time", s_scan.research == 45000);
    printf("      (Windows was asked %u times for 400 units)\n", s_rd_asked);
    CHECK("  and Windows is asked a few times, not for every unit", s_rd_asked < 20);
    s_in_match = 0; s_scan.t = 0; s_scan.idle = 0;
    *(BYTE **)EE_WORLD = t_world; *(float *)EE_SPEED = 1;
    read_state();
    CHECK("a long pause keeps the number of idle citizens", s_st.ok && s_st.idle == 100);
    *(BYTE **)(t_player + 0x450) = NULL;
    unit_scan();
    CHECK("within a quarter of a second the list is not walked again", s_scan.idle == 100);
    Sleep(300);
    readable_forget();
    unit_scan();
    CHECK("after that it is", s_scan.idle == 0 && s_scan.total == 0);
    BYTE *page = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    readable_forget();
    int before = readable(page, 4);
    VirtualFree(page, 0, MEM_RELEASE);
    readable_forget();
    CHECK("memory that is gone is not remembered after the picture", before && !readable(page, 4));

    set_match_seconds(-1);
    s_in_match = 1;
    *(BYTE **)EE_WORLD = (BYTE *)0x10;                      /* a match that is just being taken away */
    CHECK("the match time does not come from the game's memory", mi_match_seconds() == -1);
    set_match_seconds(83.4);
    CHECK("  but from what the game's thread noted", mi_match_seconds() == 83);

    G.rt_w = 3440; G.rt_h = 1440; s_hud = 1; s_ok = 1;
    RECT unit = { 0, 1038, 648, 1356 };
    CHECK("the block is in the unit panel", place_block(&unit, 322) > 0 && s_area.left >= 0 && s_area.right <= 322 && s_area.top > 1038 && s_area.bottom < 1356);
    g_cursor_x = (s_btn[1].left + s_btn[1].right) / 2; g_cursor_y = (s_btn[1].top + s_btn[1].bottom) / 2;
    CHECK("  a click on 2x is taken", mi_click() && s_want == 1);
    CHECK("no unit panel: no block", place_block(NULL, 322) == 0);
    s_want = -1;
    CHECK("  and the click where it was goes to the ground", !mi_click() && s_want == -1);

    match_time();
    return g_failed;
}
