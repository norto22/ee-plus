/* matchinfo.c - EE+ 3.2: match information in the unit panel
 *
 * The empty left part of the unit panel shows the match time, four statistics of this player and
 * three game-speed buttons (Normal, 2x, 3x). It is drawn into the game's own picture right after
 * the panel's background, so the unit information, tooltips and the cursor stay on top of it.
 *
 * Everything comes from the game itself (Gold "Empire Earth.exe": GOG's 6,321,152 bytes, Steam's 6,337,384, and The
 * Art of Conquest's EE-AOC.exe; on any other build this stays off). The addresses below are Empire Earth's, AT() gives
 * the running program's (build.h):
 *   game time   world object (0x919774) +0x94, float, milliseconds - what the F11 clock shows
 *   game speed  float at 0x9183c0 - what the F11 clock shows next to the time
 *   statistics  EEPlayerStatistics at player +0x4a8, 31 series in the order of the Language.dll
 *               texts 31200 + n: 1 buildings lost, 2 razed, 3 units killed, 4 lost, 7-11 food, wood,
 *               gold, stone, iron gathered, 12 ages advanced, 13 army, 14 citizens, 20 hot keys.
 *               Each series is a vector of (value, time) pairs; most hold only the latest value.
 *   speed lock  byte at 0x918812 (multiplayer "Lock Speed")
 * A speed button sends the game's own speed message (EEMGameSpeed, the one Numpad +/- sends),
 * so the change goes the same way as the game's hotkeys, also in multiplayer.
 *
 * 3.6, idle citizens: the block shows how many of this player's citizens stand idle; a click selects the next
 * one, as the game's own Idle Citizen button / Tab does. Both come from the game's handler for that button
 * (EEUIEHKUnitSelection, 0x5d8bf0): it walks the player's unit list (player +0x450; node +0x0c next,
 * +0x14 live, +0x2c unit type, +0x30 unit, +0x3c count) and takes the citizens (type +0x4b4 = 6 or 0x16)
 * whose behaviour (unit +0x1e8) is in state 0x1388 (idle) or 0xfba. The click calls that handler with
 * its "idle citizen" flag, on the game's thread, like the speed buttons send their message.
 *
 * 3.4, multiplayer: only the host sets the game speed (net.c tells who hosts).
 *   - The host's buttons always work, also when the host locked the speed in the game setup.
 *   - On the other players' PCs with EE+ the buttons are greyed out and the game's own speed
 *     hotkeys are held back (the lock byte is set on that PC only; the game reads it nowhere else).
 *   - Players without EE+ can still press the game's hotkeys. The host's EE+ then sets
 *     the host's speed again at once (a new speed message, so every PC stays in step); a speed the
 *     host chose with the buttons or the hotkeys is kept. The host's hotkeys are recognised by a
 *     counter at the start of the game's speed-hotkey function (0x64a2a3).
 *   - The speed message carries the speed as a plain float and the receiving side copies it as it
 *     is (EEMGameSpeed handler 0x4b6bd4), so 3x works on PCs without EE+ too.
 */
#include "canvas.h"
#include "army_cmd.h"      /* 3.13.0: army commands and Esc */
#include "resource.h"      /* 3.13.0: the resource tooltip */
#include "game.h"
#include <stdlib.h>

#define EE_SPEED      AT(0x9183c0)
#define EE_LOCK       AT(0x918812)
#define EE_NEW        AT(0x683718)     /* operator new (cdecl) */
#define EE_SPEED_MSG  AT(0x64a631)     /* EEMGameSpeed::EEMGameSpeed(float) */

enum { ST_BLD_LOST = 1, ST_BLD_RAZED = 2, ST_KILLED = 3, ST_LOST = 4, ST_HOTKEYS = 20 };   /* index = the Language.dll text 31200 + index (3.5: was one off) */
static const float speeds[3] = { 1.0f, 2.0f, 3.0f };

static int s_ok = -1;
static int check_build(void)
{
    if (s_ok >= 0) return s_ok;
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    s_ok = nt->OptionalHeader.ImageBase == 0x400000 && nt->OptionalHeader.SizeOfImage >= PICK(0x682000, 0x67b000) &&
           *(WORD *)AT(0x5463e3) == 0x05d9 && *(DWORD *)AT(0x5463e5) == EE_SPEED &&  /* F11 clock: fld [speed] */
           *(DWORD *)AT(0x64a655) == PICK(0x8d9c00c7, 0xdb0000c7) &&                 /* EEMGameSpeed ctor: mov [eax], vtable */
           *(WORD *)AT(0x64a2a9) == 0x3d80 && *(DWORD *)AT(0x64a2ab) == EE_LOCK;     /* speed hotkey: cmp byte [lock], 0 */
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    if (!GetPrivateProfileIntA("Renderer", "MatchInfo", 1, ini)) s_ok = 0;
    ee_log("match info: %s", s_ok ? "on" : "off (MatchInfo=0 or another game build)");
    return s_ok;
}

/* Is this memory there? The answer of Windows costs a system call, and the unit list asks thousands of times a
   second, so the last regions are remembered - within one picture (the game changes nothing meanwhile), for 50 ms
   at most, and only on the game's thread. */
#define RDN 8
static struct { const BYTE *from, *to; } s_rd[RDN];
static int s_rd_n, s_rd_next;
static DWORD s_rd_tid, s_rd_frame;
static double s_rd_t;
static unsigned s_rd_asked;                 /* how often Windows was asked (tests) */
static void readable_forget(void) { s_rd_n = s_rd_next = 0; s_rd_tid = GetCurrentThreadId(); s_rd_frame = G.frames; s_rd_t = ee_now(); }
static int readable(const void *p, size_t n)
{
    const BYTE *b = p;
    if (!p || (UINT_PTR)b + n < (UINT_PTR)b) return 0;
    int mine = s_rd_tid == GetCurrentThreadId() && s_rd_frame == G.frames && ee_now() - s_rd_t < 50.0;
    for (int i = 0; mine && i < s_rd_n; i++) if (b >= s_rd[i].from && b + n <= s_rd[i].to) return 1;
    const BYTE *from, *to;
    s_rd_asked++;
    if (!ee_memory(p, n, &from, &to)) return 0;
    if (mine) {
        s_rd[s_rd_next].from = from; s_rd[s_rd_next].to = to;
        s_rd_next = (s_rd_next + 1) % RDN;
        if (s_rd_n < RDN) s_rd_n++;
    }
    return 1;
}

static int stat_of(BYTE *st, int k)
{
    BYTE *e = st + (3 * k + 3) * 8;
    if (!readable(e, 12)) return 0;
    BYTE *b = *(BYTE **)(e + 4), *en = *(BYTE **)(e + 8);
    if (!b || en <= b || !readable(en - 8, 8)) return 0;
    return *(int *)(en - 8);
}

/* ------------------------------------------------------------------ idle citizens (3.6) */
#define EE_IDLE_FN    AT(0x5d8bf0)     /* EEUIEHKUnitSelection::Execute: select idle citizens / military / a unit type */
#define EE_IDLE_VT    AT(0x834870)     /* its vtable */
static int s_idle_ok = -1;
static int idle_build_ok(void)
{
    if (s_idle_ok < 0) {
        const BYTE pro[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, PICK(0x68, 0x78) };           /* push ebp / mov ebp, esp / sub esp */
        s_idle_ok = !memcmp((void *)EE_IDLE_FN, pro, sizeof pro) &&
             *(DWORD *)AT(0x5d8c55) == PICK(0x0450b78b, 0x0450b38b) &&                   /* mov esi, [player+450h] */
             *(DWORD *)AT(0x5d8cc9) == 0x88f07d81 && *(DWORD *)(EE_IDLE_VT + 4) == EE_IDLE_FN;   /* cmp [ebp-10h], 1388h; vtable slot 1 */
        ee_log("match info: idle citizens %s", s_idle_ok ? "on" : "off (another game build)");
    }
    return s_idle_ok;
}
/* the one walk over this player's unit list, four times a second (unit_scan, below); everything that counts units
   reads it from here */
static struct { int idle, army[11], total, research, idle_army; double t; } s_scan;   /* research: the longest time left at a Town Center or Capitol */
static void select_next_idle(int army)      /* on the game's thread (Flip): the next idle citizen, or army unit */
{
    if (!idle_build_ok()) return;
    struct { void *vt; DWORD pad[2]; int type; BYTE citizen, military, pad2[2]; DWORD more[8]; } ev;
    memset(&ev, 0, sizeof ev);
    ev.vt = (void *)EE_IDLE_VT;
    ev.type = -1;
    ev.citizen = !army;
    ev.military = !!army;
    typedef int (__attribute__((thiscall)) *exec_fn)(void *, DWORD, DWORD);
    int me = *(int *)EE_ME;
    BYTE *pl = me >= 0 && me < 16 ? *(BYTE **)(EE_PLAYERS + 4 * me) : NULL;
    int hk0 = pl ? stat_of(pl + EE_STATS, ST_HOTKEYS) : -1;
    ((exec_fn)EE_IDLE_FN)(&ev, 0, 0);
    s_scan.t = 0;                                         /* count again at the next picture */
    ee_log("match info: next idle %s (%d idle, hot keys %d -> %d)", army ? "army unit" : "citizen", army ? s_scan.idle_army : s_scan.idle, hk0, pl ? stat_of(pl + EE_STATS, ST_HOTKEYS) : -1);
}

/* ------------------------------------------------------------------ the next age (3.7) */
/* The reminder needs this player's food, gold and iron and the current age. Both come from what the game
   itself shows: the age from the top bar (post.c, g_epoch 1..14) and the stock from the resource counters
   in the HUD, which the game writes as text (text.c passes every short text in the lower half here). The
   counters are the five plain numbers on the line of the population counter ("12/50"): food, wood, stone,
   gold, iron from left to right. The age costs are the game's (dbtechtree.dat, "Epoch ..." techs):
   the same for every civilization. While the age is being researched the reminder stays quiet: the game
   takes the whole price at once, so a drop of food, gold and iron by about the price marks the start, and
   a rise by about the price a cancel. */
static const int age_cost[16][3] = {                        /* food, gold, iron to reach age i (1..15) */
    { 0, 0, 0 }, { 0, 0, 0 }, { 850, 0, 0 }, { 750, 400, 400 }, { 1000, 500, 500 }, { 1200, 625, 625 }, { 1450, 725, 725 },
    { 1650, 825, 825 }, { 1750, 850, 850 }, { 1800, 900, 900 }, { 2200, 1100, 1100 }, { 2250, 1150, 1150 },
    { 2350, 1175, 1175 }, { 2675, 1350, 1350 }, { 2700, 1375, 1375 }, { 3000, 1500, 1500 } };
static struct { int x, y, v; } s_nums[16];              /* this frame's numbers in the lower half */
static int s_nnum, s_pop_y = -1000, s_pop_x;
static int s_res[5] = { -1, -1, -1, -1, -1 };           /* food, wood, stone, gold, iron as the HUD shows them */
static double s_res_t;
static int s_res_x[5], s_res_y = -1000;                 /* 3.9.9: where the numbers are (game pixels) */
void mi_note_number(const char *str, int x, int y)
{
    const char *sl = strchr(str, '/');
    int digits = 0, other = 0;
    for (const char *c = str; *c; c++) { if (*c >= '0' && *c <= '9') digits++; else if (*c != '/' && *c != ' ') other++; }
    if (!digits || other) return;
    if (sl) { s_pop_y = y; s_pop_x = x; return; }       /* the population counter: its line holds the stock */
    if (s_nnum < 16) { s_nums[s_nnum].x = x; s_nums[s_nnum].y = y; s_nums[s_nnum].v = atoi(str); s_nnum++; }
}
static void stock_frame(void)                           /* once a frame: this frame's numbers -> the stock */
{
    int k = 0, xs[5], vs[5];
    for (int i = 0; i < s_nnum && k < 5; i++)
        if (abs(s_nums[i].y - s_pop_y) <= 6 && s_nums[i].x < s_pop_x) { xs[k] = s_nums[i].x; vs[k] = s_nums[i].v; k++; }
    if (k == 5) {
        for (int i = 0; i < 5; i++)                     /* left to right */
            for (int j = i + 1; j < 5; j++)
                if (xs[j] < xs[i]) { int t = xs[i]; xs[i] = xs[j]; xs[j] = t; t = vs[i]; vs[i] = vs[j]; vs[j] = t; }
        memcpy(s_res, vs, sizeof s_res);
        memcpy(s_res_x, xs, sizeof s_res_x);
        s_res_y = s_pop_y;
        s_res_t = ee_now();
        static int said;
        if (!said++) ee_log("match info: stock from the HUD: food %d, wood %d, stone %d, gold %d, iron %d", vs[0], vs[1], vs[2], vs[3], vs[4]);
    }
    s_nnum = 0;
}

static int cfg_age_reminder(void)                      /* [Renderer] AgeReminder=0 turns the notices off */
{
    static int v = -1;
    if (v < 0) {
        char ini[MAX_PATH];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        v = GetPrivateProfileIntA("Renderer", "AgeReminder", 1, ini) != 0;
    }
    return v;
}
static int topbar_on(void);                                 /* 3.9.6, at the end */
typedef struct { int next; int ready; int busy; int miss[3]; int need[5], miss5[5], live, pct, left_ms;
                 int bld_need, bld_have, bld_miss, last; } AgeState;     /* bld: buildings of this age; last: the match's last age */
static AgeState s_age;
/* 3.9.9: the price the game itself asks for a technology (the next age), with the game variant's and the
   civilization's changes (NeoEE's too): the player's tech tree (player +0x9d4, EE_TECHTREE) gives the node (0x4019a1), the
   node's own cost (vtable +0xc: resource, a building key, a factor; what 0x556faa compares with the stock at
   player +0xaf8) and the player's cost change (player vtable +0x6c). Resources 2..6. 0 = not readable. */
#ifndef EE_TREE_FIND                        /* a test has its own */
#define EE_TREE_FIND AT(0x4019a1)
#endif
static int tech_node_ok(void)
{
    static int ok = -1;
    if (ok < 0) ok = *(const BYTE *)EE_TREE_FIND == 0x56 && *(const DWORD *)AT(0x556fbe) == PICK(0x0af8be8d, 0x0afc868d) &&   /* lea, [player+stock] */
                     *(const BYTE *)AT(0x556fe0) == 0xff && *(const DWORD *)AT(0x5be8b4) == PICK(0x83ec8b55, 0x51ec8b55);
    return ok;
}
static BYTE *tech_node(BYTE *pl, int id)
{
    if (!tech_node_ok() || !readable(pl + EE_TECHTREE, 4)) return NULL;
    void *tree = *(void **)(pl + EE_TECHTREE);
    if (!readable(tree, 16)) return NULL;
    typedef BYTE *(__attribute__((thiscall)) *find_fn)(void *, int);
    BYTE *n = ((find_fn)EE_TREE_FIND)(tree, id);
    return readable(n, 0x20) && readable(*(void **)n, 0x10) ? n : NULL;
}
static int tech_price(BYTE *pl, int id, int out[7])
{
    BYTE *n = tech_node(pl, id);
    if (!n) return 0;
    typedef int (__attribute__((thiscall)) *cost_fn)(void *, int, int, float);
    typedef int (__attribute__((thiscall)) *mod_fn)(void *, int);
    cost_fn cf = (cost_fn)(*(void ***)n)[3];
    mod_fn mf = (mod_fn)(*(void ***)pl)[0x6c / 4];
    for (int r = 2; r < 7; r++) {
        int c = cf(n, r, -1, 1.0f);
        out[r] = mf(pl, (int)(c * 1.0f + 0.5f));
    }
    return 1;
}
/* 3.9.9: the research of the next age: the node lists the building researching it (+0x34..+0x38); that Town
   Center (object 35) or Capitol (41) counts the time left down at +0x27c (EE_TC_LEFT, game ms). The full time is the longest
   seen for this research, and at least the age's own research time (dbtechtree: 120 s + 5 s per age). */
static int research_left(BYTE *pl, int id, double *total_ms)
{
    BYTE *n = tech_node(pl, id);
    if (!n || !readable(n + 0x34, 8)) return -1;
    BYTE **b = *(BYTE ***)(n + 0x34), **be = *(BYTE ***)(n + 0x38);
    if (!b || be <= b) return 0;                         /* not being researched */
    int best = s_scan.research;
    double base = 120000.0 + 5000.0 * id;
    if (*total_ms < base) *total_ms = base;
    if (best > *total_ms) *total_ms = best;
    return best > 0 ? best : 1;
}
/* The game's second condition for an age: enough buildings finished in the present one. The next age's node is an
   EETechTreeEpoch (vtable 0x830838): +0x40 the buildings it asks for, +0x48 those finished since the age began
   (0x5bd9b8 counts them), +6 set when it has enough. Buildings the map placed do not count.
   +0x08 -> +0x4c is the node's age, +0x0c -> +0x4ec the game's Ending Age. 0 = not such a node. */
#define EE_EPOCH_VT AT(0x830838)
static int epoch_node(const BYTE *n, int *need, int *have, int *last)
{
    *need = *have = *last = 0;
    if (!readable(n, 0x54) || *(const DWORD *)n != EE_EPOCH_VT) return 0;
    const BYTE *a = *(BYTE *const *)(n + 8), *b = *(BYTE *const *)(n + 0xc);
    if (readable(a + 0x4c, 4) && readable(b + EE_END_AGE, 4)) *last = *(const int *)(a + 0x4c) > *(const int *)(b + EE_END_AGE);
    int want = *(const int *)(n + 0x40), got = *(const int *)(n + 0x48);
    if (want < 0 || want > 100 || got < 0) return 0;
    if (n[6] && got < want) got = want;                  /* the game says it is enough */
    *need = want;
    *have = got;
    return 1;
}
static void age_update(double game_ms)
{
    static int last_epoch, prev[5] = { -1, -1, -1, -1, -1 }, reminders;
    static double busy_until, last_toast, total_ms;
    double now = ee_now();
    int e = g_epoch;
    memset(&s_age, 0, sizeof s_age);
    if (e < 1 || e >= EE_AGES || now - s_res_t > 5000.0 || s_res[0] < 0) { last_epoch = e; return; }
    if (e != last_epoch) { last_epoch = e; busy_until = 0; reminders = 0; total_ms = 0; }
    int me = *(int *)EE_ME;
    BYTE *pl = me >= 0 && me < 16 && readable((void *)(EE_PLAYERS + 4 * me), 4) ? *(BYTE **)(EE_PLAYERS + 4 * me) : NULL;
    if (pl && !readable(pl, EE_PLAYER_SIZE)) pl = NULL;
    /* the price: the game's own (the node of the next age is the tech with this age's number); else the table */
    int pr[7] = { 0 }, live = pl && tech_price(pl, e, pr);
    const int *c = age_cost[e + 1];
    int need[5];
    if (live) for (int r = 0; r < 5; r++) need[r] = pr[r + 2] > 0 ? pr[r + 2] : 0;
    else { need[0] = c[0]; need[1] = 0; need[2] = 0; need[3] = c[1]; need[4] = c[2]; }
    /* researching: the game's own (the node), else the price taken at once / given back */
    int left = live ? research_left(pl, e, &total_ms) : -1;
    if (left < 0) {
        if (prev[0] >= 0) {
            int df = prev[0] - s_res[0], dg = prev[3] - s_res[3], di = prev[4] - s_res[4];
            int took = df >= c[0] - 80 && df <= c[0] + 5 && (!c[1] || (dg >= c[1] - 80 && dg <= c[1] + 5)) && (!c[2] || (di >= c[2] - 80 && di <= c[2] + 5));
            int back = -df >= c[0] - 5 && -df <= c[0] + 80 && (!c[1] || (-dg >= c[1] - 5 && -dg <= c[1] + 80));
            if (took) busy_until = game_ms + 200000.0 * 3;
            if (back) busy_until = 0;
        }
        s_age.busy = game_ms < busy_until;
        s_age.pct = -1;
    } else {
        s_age.busy = left > 0;
        if (!s_age.busy) total_ms = 0;
        s_age.pct = s_age.busy && total_ms > 0 ? (int)(100.0 * (1.0 - left / total_ms) + 0.5) : -1;
        if (s_age.pct > 99) s_age.pct = 99;
        s_age.left_ms = left;
    }
    memcpy(prev, s_res, sizeof prev);
    s_age.next = e + 1;
    s_age.live = live;
    int ok = 1;
    for (int r = 0; r < 5; r++) {
        s_age.need[r] = need[r];
        s_age.miss5[r] = need[r] > s_res[r] ? need[r] - s_res[r] : 0;
        if (s_age.miss5[r]) ok = 0;
    }
    s_age.miss[0] = s_age.miss5[0]; s_age.miss[1] = s_age.miss5[3]; s_age.miss[2] = s_age.miss5[4];
    if (live) epoch_node(tech_node(pl, e), &s_age.bld_need, &s_age.bld_have, &s_age.last);
    s_age.bld_miss = s_age.bld_need > s_age.bld_have ? s_age.bld_need - s_age.bld_have : 0;
    s_age.ready = !s_age.busy && !s_age.last && ok && !s_age.bld_miss;
    /* the gentle part: a notice when it becomes possible, once more two minutes later if still not started */
    if (s_age.busy) reminders = 2;
    if (s_age.ready && cfg_age_reminder() && (reminders == 0 || (reminders == 1 && now - last_toast > 120000.0))) {
        wchar_t l1[96], an[64];
        techtree_age_name(e + 1, an, 64);
        _snwprintf(l1, 96, L"You can advance to the %ls", an);
        toast_show(l1, L"Research it at your Town Center or Capitol", 6000);
        last_toast = now;
        reminders++;
    }
}

/* ------------------------------------------------------------------ the army overview (3.8) */
/* unit_scan walks the unit list once for all of these: the idle citizens, the army, the research time and the
   attack alerts. */
/* A small plate under the top bar, on the right: this player's army by group (infantry, archers, cavalry, siege, tanks,
   mechs, aircraft, ships, heroes and priests), counted four times a second from the same unit list as the
   idle citizens (the unit type's object ID at +0x4b8 -> army.h). [Renderer] ArmyOverview=0 turns it off. */
#include "army.h"
static int s_in_match;
static int army_on(void)
{
    static int v = -1;
    if (v < 0) {
        char ini[MAX_PATH];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        v = GetPrivateProfileIntA("Renderer", "ArmyOverview", 1, ini) != 0;
    }
    return v;
}
static int attack_begin(double game_ms);                /* 3.9, below */
static void attack_unit(BYTE *e, BYTE *u, BYTE *t, int watch);
static int alerts_on(void);
static int army_debug(void)                                /* [Debug] ArmyPlayer=n: count player n (tests) */
{
    static int v = -1;
    if (v < 0) { char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir); v = GetPrivateProfileIntA("Debug", "ArmyPlayer", 0, ini); }
    return v > 0 && v < 9 ? v : 0;
}
static BYTE *player_at(int p) { return p >= 0 && p < 16 && readable((void *)(EE_PLAYERS + 4 * p), 4) ? *(BYTE **)(EE_PLAYERS + 4 * p) : NULL; }
/* 3.13.0: idle army: the test of the game's own "next idle military", for one unit of this player */
static void idle_army_count(const BYTE *e, const BYTE *u, int fam, int hp)
{
    if (hp <= 0 || fam == 6 || fam == 0x16 || !readable(u + 0x1e8, 4)) return;
    const BYTE *bh = *(BYTE *const *)(u + 0x1e8), *mv = *(BYTE *const *)(e + 0x34);     /* 0x5d8ca4 */
    if (!bh || !mv || !readable(bh + 0x24, 4) || !readable(mv + 0xac, 4)) return;
    if (*(const int *)(bh + 0x24) == 0x1388 && *(const float *)(mv + 0xac) > 0) s_scan.idle_army++;
}
static void unit_scan(void)
{
    double now = ee_now();
    if (s_scan.t && now - s_scan.t < 250.0) return;
    memset(&s_scan, 0, sizeof s_scan);
    s_scan.t = now;
    if (!idle_build_ok()) return;
    int me = *(int *)EE_ME, dbg = army_debug(), guard = 0;
    BYTE *pl = player_at(me), *w = *(BYTE **)EE_WORLD;
    int alerts = alerts_on() && !dbg, watch = alerts && attack_begin(readable(w, 0xd4) ? *(float *)(w + 0x94) : 0);
    for (int pass = 0; pass < (dbg ? 2 : 1); pass++) {
        if (pass) pl = player_at(dbg);
        if (!pl || !readable(pl + 0x450, 4)) continue;
        guard = 0;
        for (BYTE *e = *(BYTE **)(pl + 0x450); e && guard < 20000; e = *(BYTE **)(e + 0x0c), guard++) {
            if (!readable(e, 0x40)) break;
            BYTE *u = *(BYTE **)(e + 0x30), *t = *(BYTE **)(e + 0x2c);
            if (!u || !readable(t + EE_TYPE_KIND, 8)) continue;
            int fam = *(int *)(t + EE_TYPE_KIND), id = *(int *)(t + EE_TYPE_ID), live = *(DWORD *)(e + 0x14) != 0, hp = *(int *)(e + 0x3c);
            if (!pass && (id == 35 || id == 41) && readable(u + EE_TC_LEFT, 4)) {
                int left = *(int *)(u + EE_TC_LEFT);
                if (left > s_scan.research && left < 2000000) s_scan.research = left;
            }
            if (!live) continue;
            if (hp > 0 && pass == (dbg != 0)) {
                int c = army_group(id);
                if (c > 0 && c < 11) { s_scan.army[c]++; s_scan.total++; }
            }
            if (pass) continue;
            if (hp > 0 && (fam == 6 || fam == 0x16)) {
                BYTE *bh = readable(u + 0x1e8, 4) ? *(BYTE **)(u + 0x1e8) : NULL;
                int state = bh && readable(bh + 0x24, 4) ? *(int *)(bh + 0x24) : 0;
                if (state == 0x1388 || state == 0xfba) s_scan.idle++;
            }
            idle_army_count(e, u, fam, hp);       /* 3.13.0 */
            if (alerts && readable(u + 0x160, 4)) attack_unit(e, u, t, watch);
        }
    }
    static int said;
    if (!said++) ee_log("army overview: on (player %d, %d units in the army)", dbg ? dbg : me, s_scan.total);
}
/* ------------------------------------------------------------------ attack alerts (3.9) */
/* The same walk over this player's units remembers each one's hit points (list node +0x3c, what the unit
   panel shows as "now/max", see 0x656017). Hit points that drop mean an attack: a notice says what is being
   attacked (buildings first, then citizens, then the army) and a plate under the army overview offers to
   look - a click on it, or the Home key, moves the camera there the way the game's own Idle Citizen button
   does (0x918cd0: 0x51ee1d, then 0x51ec85 with the unit's position at unit +0x13c / +0x14c / +0x15c).
   One notice per place every 20 seconds. [Renderer] AttackAlerts=0 turns it off. */
#define HPN 4096
static struct { BYTE *node; int hp; unsigned gen; } s_hp[HPN];
static unsigned s_hp_gen;
static struct { int kind; float pos[3]; double t; double shown; } s_alert;     /* kind 1 building, 2 citizen, 3 army */
static volatile LONG s_want_jump;
static int alerts_on(void)
{
    static int v = -1;
    if (v < 0) {
        char ini[MAX_PATH];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        v = GetPrivateProfileIntA("Renderer", "AttackAlerts", 1, ini) != 0;
    }
    return v;
}
static int hp_seen(BYTE *node, int hp)                     /* the hit points it had last time (-1: new) */
{
    unsigned h = ((unsigned)(UINT_PTR)node >> 4) * 2654435761u % HPN;
    for (int i = 0; i < HPN; i++) {
        unsigned k = (h + i) % HPN;
        if (s_hp[k].node == node) { int old = s_hp[k].hp; s_hp[k].hp = hp; s_hp[k].gen = s_hp_gen; return old; }
        if (!s_hp[k].node || s_hp[k].gen + 8 < s_hp_gen) { s_hp[k].node = node; s_hp[k].hp = hp; s_hp[k].gen = s_hp_gen; return -1; }
    }
    return -1;
}
static void attack_seen(int kind, BYTE *u)
{
    double now = ee_now();
    float p[3] = { *(float *)(u + 0x13c), *(float *)(u + 0x14c), *(float *)(u + 0x15c) };
    float dx = p[0] - s_alert.pos[0], dz = p[2] - s_alert.pos[2];
    int close_by = dx * dx + dz * dz < 40.0f * 40.0f;
    if (s_alert.t && now - s_alert.t < 20000.0 && close_by) {      /* the same fight: keep the place fresh */
        s_alert.t = now;
        if (kind < s_alert.kind) s_alert.kind = kind;
        return;
    }
    if (s_alert.shown && now - s_alert.shown < 20000.0 && kind >= s_alert.kind) return;
    s_alert.kind = kind;
    memcpy(s_alert.pos, p, sizeof p);
    s_alert.t = s_alert.shown = now;
    static const wchar_t *what[4] = { L"", L"Your buildings are under attack!", L"Your citizens are under attack!", L"Your army is under attack!" };
    ee_log("attack alerts: %s at %.0f, %.0f", kind == 1 ? "buildings" : kind == 2 ? "citizens" : "army", p[0], p[2]);
    toast_show(what[kind], L"Click the alert under the army overview, or press Home, to look", 5000);
}
static int attack_begin(double game_ms)                    /* once per walk; 0 = the first moments of a (loaded) game: just learn */
{
    static double start_ms = -1, last_ms = -1;
    s_hp_gen++;
    if (start_ms < 0 || game_ms < last_ms || game_ms - last_ms > 10000.0) start_ms = game_ms;   /* new or loaded game */
    last_ms = game_ms;
    return game_ms - start_ms > 3000.0;
}
static void attack_unit(BYTE *e, BYTE *u, BYTE *t, int watch)
{
    int hp = *(int *)(e + 0x3c), old = hp_seen(e, hp);
    static int test = -1;                                  /* [Debug] AlertTest=1: one made-up hit (tests) */
    if (test < 0) { char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir); test = GetPrivateProfileIntA("Debug", "AlertTest", 0, ini); }
    static double test_t;
    if (test == 1 && watch && old > 1 && *(int *)(t + EE_TYPE_KIND) == 2 && ee_now() - test_t > 25000.0) { test_t = ee_now(); old = hp + 1; ee_log("attack alerts: test hit"); }
    if (!watch || old < 0 || hp >= old) return;
    int ut = *(int *)(t + EE_TYPE_KIND), id = *(int *)(t + EE_TYPE_ID);
    int kind = ut == 2 || ut == 25 || ut == 29 ? 1 : (ut == 6 || ut == 22) ? 2 : army_group(id) ? 3 : 0;
    if (kind) attack_seen(kind, u);
}
static void jump_to_attack(void)                           /* on the game's thread (Flip) */
{
    if (!s_alert.t || !idle_build_ok()) return;
    static int ok = -1;
    if (ok < 0) {
        ok = *(BYTE *)AT(0x51ee1d) == 0x80 && *(BYTE *)AT(0x51ec85) == 0x55 &&
             *(BYTE *)AT(0x5d900f) == PICK(0xbe, 0xbf) && *(DWORD *)AT(0x5d9010) == AT(0x918cd0);   /* mov esi (edi), camera */
        if (!ok) ee_log("attack alerts: the camera move is not in this game build");
    }
    if (!ok) return;
    typedef void (__attribute__((thiscall)) *prep_fn)(void *);
    typedef void (__attribute__((thiscall)) *move_fn)(void *, float *, int, int);
    typedef void (__attribute__((thiscall)) *upd_fn)(void *);
    float p[3];
    memcpy(p, s_alert.pos, sizeof p);
    ((prep_fn)AT(0x51ee1d))((void *)AT(0x918cd0));
    ((move_fn)AT(0x51ec85))((void *)AT(0x918cd0), p, 0, 1);
    void *ui = *(void **)AT(0x9428a8);
    if (ui) ((upd_fn)AT(0x515611))(ui);
    ee_log("attack alerts: camera moved to %.0f, %.0f", p[0], p[2]);
}
/* computer.c (3.10): the last attack on this player: its place, when (ee_now ms) and what (1 buildings, 2 citizens, 3 army) */
int mi_last_attack(float p[3], double *t) { if (!s_alert.t) return 0; memcpy(p, s_alert.pos, sizeof s_alert.pos); *t = s_alert.shown; return s_alert.kind; }
int mi_alert_key(void) { if (!s_alert.t || ee_now() - s_alert.t > 30000.0) return 0; InterlockedExchange(&s_want_jump, 1); return 1; }

static RECT s_alert_rect;                                  /* the plate on the window */
static Shown s_line;
static unsigned s_lhash;

static Shown s_army;
static unsigned s_ahash;
void mi_army_release(void)
{
    SAFE_RELEASE(s_army.srv); SAFE_RELEASE(s_army.tex); s_army.w = s_army.h = 0; s_ahash = 0;
    SAFE_RELEASE(s_line.srv); SAFE_RELEASE(s_line.tex); s_line.w = s_line.h = 0; s_lhash = 0;
}
/* the plates' first row: below the game's own GAME PAUSED, which stands right under the top bar and grows with the HUD */
static int plates_top(int H, float k)
{
    const HudLayout *l = hud_layout();
    int below = l ? (int)(l->bar_bottom * 2.4f * (float)H) : 0, top = (int)(52 * k);
    return below > top ? below : top;
}
/* 3.9: the attack alert plate, under the army overview, for 12 seconds after the last hit */
void mi_alert_draw(int W, int H)
{
    s_alert_rect.right = 0;
    if (!s_in_match || !alerts_on() || !s_alert.t || ee_now() - s_alert.t > 12000.0 || ee_now() - s_res_t > 2000.0) return;
    static const wchar_t *what[4] = { L"", L"Buildings under attack", L"Citizens under attack", L"Army under attack" };
    wchar_t line[96];
    _snwprintf(line, 96, L"%s      click or Home: look", what[s_alert.kind]);
    float k = H / 1440.0f;
    if (k < 0.5f) k = 0.5f;
    unsigned h = (unsigned)s_alert.kind * 7919u + (unsigned)(k * 1000);
    if (!s_line.tex || h != s_lhash) { ui_plate(&(Plate){ line, (int)wcslen(what[s_alert.kind]), LOOK_RED, k, 0 }, &s_line); s_lhash = h; }
    if (!s_line.srv) return;
    int x0 = W - s_line.w - (int)(14 * k), y0 = plates_top(H, k) + (army_on() ? (int)(44 * k) : 0);
    SetRect(&s_alert_rect, x0, y0, x0 + s_line.w, y0 + s_line.h);
    quad_draw(s_line.srv, &s_alert_rect, NULL, s_line.w, s_line.h, 4, W, H, NULL);
}
/* panel.c: a click at the game's cursor (game pixels): 1 = it was on the alert plate */
int mi_alert_click(int gx, int gy)
{
    if (s_alert_rect.right <= s_alert_rect.left || !G.rt_w || g_game_dst.right <= g_game_dst.left) return 0;
    float wx = g_game_dst.left + gx * (float)(g_game_dst.right - g_game_dst.left) / G.rt_w;
    float wy = g_game_dst.top + gy * (float)(g_game_dst.bottom - g_game_dst.top) / G.rt_h;
    if (wx < s_alert_rect.left || wx >= s_alert_rect.right || wy < s_alert_rect.top || wy >= s_alert_rect.bottom) return 0;
    InterlockedExchange(&s_want_jump, 1);
    return 1;
}
/* dd_main.c, on the window's picture after the frame rate (y0: below it when that is shown) */
void mi_army_draw(int W, int H)
{
    if (!s_in_match || !army_on() || !check_build() || !idle_build_ok()) return;
    if (ee_now() - s_res_t > 2000.0) return;               /* only with the game's HUD (its resource counters) on screen */
    static const wchar_t *gname[11] = { L"", L"Infantry", L"Archers", L"Cavalry", L"Siege", L"Tanks", L"Mechs", L"Aircraft", L"Ships", L"", L"Heroes" };
    wchar_t line[200];
    _snwprintf(line, 200, L"Army %d", s_scan.total);
    int any = 0;
    for (int c = 1; c < 11; c++)
        if (s_scan.army[c]) { _snwprintf(line + wcslen(line), 200 - wcslen(line), L"%s%s %d", any ? L"   \x00b7   " : L"      ", gname[c], s_scan.army[c]); any = 1; }
    float k = H / 1440.0f;
    if (k < 0.5f) k = 0.5f;
    unsigned h = 2166136261u;
    for (const wchar_t *c = line; *c; c++) h = (h ^ *c) * 16777619u;
    h = (h ^ (unsigned)(k * 1000)) * 16777619u;
    if (!s_army.tex || h != s_ahash) {
        ui_plate(&(Plate){ line, 0, LOOK_INK, k, 0 }, &s_army);
        s_ahash = h;
    }
    if (!s_army.srv) return;
    int x0 = W - s_army.w - (int)(14 * k), y0 = plates_top(H, k);
    RECT d = { x0, y0, x0 + s_army.w, y0 + s_army.h };
    quad_draw(s_army.srv, &d, NULL, s_army.w, s_army.h, 4, W, H, NULL);
}

/* ------------------------------------------------------------------ selection rings (3.9) */
/* d3d_device.c, on the game's thread while it draws: this player's selected units (the game's own
   "is it selected" test, the selection at player +0x9c0, vtable +0xc, as 0x5d8ce6 uses it) as
   x, y, z on the ground, a ring radius and 1 for heroes. Buildings keep the game's own outline.
   [Renderer] SelectionRings=0 turns them off; [Debug] RingTest=1 rings every unit (tests). */
/* the camera (0x918cd0): at +0x84 a 3x4 matrix whose columns are its right, forward and up directions and
   whose last column is its place; the 3D view's space is (right, forward, up) from that place. Out: the three
   directions (as rows) and the place. */
static volatile LONG s_want_idle;
int mi_in_match(void) { return s_in_match; }
int mi_camera(float M[12])
{
    const float *c = (const float *)(AT(0x918cd0) + 0x84);
    if (!check_build() || !readable(c, 48)) return 0;
    for (int ax = 0; ax < 3; ax++) {                        /* right, forward, up */
        float l = 0;
        for (int r = 0; r < 3; r++) { M[ax * 3 + r] = c[r * 4 + ax]; l += c[r * 4 + ax] * c[r * 4 + ax]; }
        if (l < 0.9f || l > 1.1f) return 0;                 /* not a camera: another game build */
    }
    for (int r = 0; r < 3; r++) M[9 + r] = c[r * 4 + 3];
    return 1;
}
typedef BYTE (__attribute__((thiscall)) *is_sel_fn)(void *, void *);
/* the player at this PC, what they have selected and the game's question whether a unit is in it */
static int selection(BYTE **player, BYTE **sel, is_sel_fn *is_sel)
{
    int me = *(int *)EE_ME;
    BYTE *pl = me >= 0 && me < 16 && readable((void *)(EE_PLAYERS + 4 * me), 4) ? *(BYTE **)(EE_PLAYERS + 4 * me) : NULL;
    if (!pl || !readable(pl + EE_SELECTION, 4) || !readable(pl + 0x450, 4)) return 0;
    *player = pl;
    *sel = *(BYTE **)(pl + EE_SELECTION);
    if (!*sel || !readable(*sel, 4) || !readable(*(BYTE **)*sel + 0xc, 4)) return 0;
    *is_sel = *(is_sel_fn *)(*(BYTE **)*sel + 0xc);
    return (DWORD)(UINT_PTR)*is_sel >= 0x401000 && (DWORD)(UINT_PTR)*is_sel <= (DWORD)PICK(0x800000, 0x837000);     /* the game's code */
}
/* the object ID (dbobjects.dat) of what is selected, a unit before a building; 0: nothing */
int mi_selected_object(void)
{
    BYTE *pl, *sel;
    is_sel_fn is_sel;
    int building = 0, guard = 0;
    if (!s_in_match || !check_build() || !idle_build_ok() || !selection(&pl, &sel, &is_sel)) return 0;
    for (BYTE *e = *(BYTE **)(pl + 0x450); e && guard < 20000 && readable(e, 0x40); e = *(BYTE **)(e + 0x0c), guard++) {
        BYTE *u = *(BYTE **)(e + 0x30), *t = *(BYTE **)(e + 0x2c);
        if (!u || !*(DWORD *)(e + 0x14) || !readable(t + EE_TYPE_ID, 4) || !(is_sel(sel, u) & 1)) continue;
        int id = *(int *)(t + EE_TYPE_ID);
        if (*(int *)(t + EE_TYPE_KIND) != 3) return id;                              /* 3: the family of the buildings */
        building = id;
    }
    return building;
}
int mi_selected_units(float (*out)[5], int max)
{
    static int on = -1, test;
    if (on < 0) {
        char ini[MAX_PATH];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        on = GetPrivateProfileIntA("Renderer", "SelectionRings", 1, ini) != 0;
        test = GetPrivateProfileIntA("Debug", "RingTest", 0, ini);
    }
    if (!on || !s_in_match || !check_build() || !idle_build_ok()) return 0;
    if (test == 2) { test = 3; InterlockedExchange(&s_want_idle, 1); }     /* RingTest=2: select an idle citizen (tests) */
    int n = 0, guard = 0;
    BYTE *pl, *sel;
    is_sel_fn is_sel;
    if (!selection(&pl, &sel, &is_sel)) return 0;
    static const float rad[11] = { 0, 0.21f, 0.21f, 0.33f, 0.42f, 0.42f, 0.42f, 0.42f, 0.66f, 0, 0.25f };
    for (BYTE *e = *(BYTE **)(pl + 0x450); e && guard < 20000 && n < max; e = *(BYTE **)(e + 0x0c), guard++) {
        if (!readable(e, 0x40)) break;
        BYTE *u = *(BYTE **)(e + 0x30), *t = *(BYTE **)(e + 0x2c);
        if (!u || *(int *)(e + 0x3c) <= 0 || !*(DWORD *)(e + 0x14) || !readable(t + EE_TYPE_ID, 4) || !readable(u + 0x160, 4)) continue;
        int ut = *(int *)(t + EE_TYPE_KIND), id = *(int *)(t + EE_TYPE_ID);
        int c = army_group(id);
        if (!c && ut != 6 && ut != 22 && ut != 13 && ut != 23 && ut != 26) continue;   /* only units: citizens, fishing boats, priests, the army */
        if (test != 1 && !(is_sel(sel, u) & 1)) continue;
        float r = ut == 6 ? 0.2f : ut == 22 ? 0.45f : c > 0 && c < 11 && rad[c] > 0 ? rad[c] : 0.2f;
        out[n][0] = *(float *)(u + 0x13c); out[n][1] = *(float *)(u + 0x14c); out[n][2] = *(float *)(u + 0x15c);
        out[n][3] = r; out[n][4] = c == 10 ? 1.0f : 0.0f;
        n++;
    }
    static int said;
    if (!said && n) { said = 1; ee_log("selection rings: on (%d selected, first at %.1f, %.1f, %.1f)", n, out[0][0], out[0][1], out[0][2]); }
    return n;
}

/* ------------------------------------------------------------------ the game's state */
typedef struct { int ok; double ms; float speed; int lock; int st[4]; int hotkeys; int idle, idle_army; } State;
static State s_st;

static void read_state(void);
/* 3.9.7 (discord.c): how long the match has run in real seconds, about (game time over the game speed); -1 = no
   match. Written on the game's thread (mi_net_frame): the Discord thread never reads the game's memory, which may
   go away under it when a match ends */
static volatile LONG s_match_sec = -1;
static void set_match_seconds(double sec) { InterlockedExchange(&s_match_sec, sec < 0 ? -1 : (LONG)sec); }
double mi_match_seconds(void) { return s_match_sec; }
static void read_state(void)                            /* once a picture; the later callers get the same */
{
    static DWORD done;
    if (done == G.frames + 1) return;
    done = G.frames + 1;
    State n;
    memset(&n, 0, sizeof n);
    BYTE *w = *(BYTE **)EE_WORLD;
    if (!readable(w, 0xd4)) { s_st.ok = 0; return; }
    n.ms = *(float *)(w + 0x94);
    n.speed = *(float *)EE_SPEED;
    n.lock = *(BYTE *)EE_LOCK != 0;
    int me = *(int *)EE_ME;
    BYTE *pl = me >= 0 && me < 16 && readable((void *)(EE_PLAYERS + 4 * me), 4) ? *(BYTE **)(EE_PLAYERS + 4 * me) : NULL;
    if (pl && readable(pl, EE_STATS + 0x300)) {
        BYTE *st = pl + EE_STATS;
        n.st[0] = stat_of(st, ST_KILLED); n.st[1] = stat_of(st, ST_LOST);
        n.st[2] = stat_of(st, ST_BLD_RAZED); n.st[3] = stat_of(st, ST_BLD_LOST);
        n.hotkeys = stat_of(st, ST_HOTKEYS);
    }
    if (!s_in_match) unit_scan();                          /* a long pause counts as no match: mi_net_frame does not count then */
    n.idle = pl ? s_scan.idle : 0;
    n.idle_army = pl ? s_scan.idle_army : 0;
    n.ok = n.ms >= 0 && n.ms < 1e9f && n.speed > 0.05f && n.speed < 20.0f;
    s_st = n;
}

/* ------------------------------------------------------------------ the speed buttons */
static volatile LONG s_want = -1;       /* a button was clicked: the speed to send at the next frame */
static volatile LONG s_want_idle;       /* 3.6: a button: 1 idle citizens, 2 idle army */
static volatile LONG s_resend = -1;     /* the host puts its speed back (x100) */
static volatile LONG s_hotkey_presses;  /* counted at the start of the game's speed-hotkey function */
static double s_local_until;            /* a speed change of this PC's own is on its way until then */

static void send_speed(float f);
void mi_apply_pending(void)              /* called by Flip, outside the backend lock, on the game's thread */
{
    LONG idle = InterlockedExchange(&s_want_idle, 0);
    if (idle && check_build()) select_next_idle(idle == 2);
    army_tick();
    if (InterlockedExchange(&s_want_jump, 0) && check_build()) jump_to_attack();     /* 3.9 */
    LONG r = InterlockedExchange(&s_resend, -1);
    if (r > 0 && check_build() && net_role() == 1) send_speed(r / 100.0f);
    LONG k = InterlockedExchange(&s_want, -1);
    if (k < 0 || k > 2 || !check_build()) return;
    int role = net_role();
    if (role == 2 || (*(BYTE *)EE_LOCK && role != 1)) return;     /* only the host sets the speed */
    s_local_until = ee_now() + 5000.0;
    send_speed(speeds[k]);
}

static void send_speed(float f)
{
    typedef void *(__cdecl *new_fn)(unsigned);
    typedef void *(__attribute__((thiscall)) *ctor_fn)(void *, DWORD);
    typedef void (__attribute__((thiscall)) *post_fn)(void *, void *, int);
    void *disp = *(void **)EE_DISPATCH;
    if (!readable(disp, 4)) return;
    void *m = ((new_fn)EE_NEW)(0x14);
    if (!m) return;
    DWORD bits;
    memcpy(&bits, &f, 4);
    ((ctor_fn)EE_SPEED_MSG)(m, bits);
    post_fn post = *(post_fn *)(*(BYTE **)disp + 0x18);
    post(disp, m, 0xff);
    ee_log("match info: game speed %.1f", f);
}

/* ------------------------------------------------------------------ multiplayer: only the host sets the speed */
static void hook_speed_hotkey(void)
{
    static int done;
    if (done++) return;
    BYTE *f = (BYTE *)AT(0x64a2a3);
    static const BYTE pro[6] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x1c };    /* push ebp / mov ebp, esp / sub esp, 1Ch */
    if (memcmp(f, pro, 6)) { ee_log("match info: the speed hotkey function differs, not counted"); return; }
    BYTE *stub = VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!stub) return;
    BYTE *p = stub;
    *p++ = 0xf0; *p++ = 0xff; *p++ = 0x05; *(DWORD *)p = (DWORD)&s_hotkey_presses; p += 4;      /* lock inc dword [counter] */
    memcpy(p, pro, 6); p += 6;
    *p++ = 0xe9; *(DWORD *)p = (DWORD)(f + 6) - (DWORD)(p + 4); p += 4;                         /* jmp back */
    DWORD old;
    VirtualProtect(f, 6, PAGE_EXECUTE_READWRITE, &old);
    f[0] = 0xe9; *(DWORD *)(f + 1) = (DWORD)stub - (DWORD)(f + 5); f[5] = 0x90;
    VirtualProtect(f, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), f, 6);
}

static int s_lock_forced, s_lock_saved;
static int s_guard_on;
static float s_host_speed, s_prev_speed, s_prev_ms;
static double s_ms_moved;
static LONG s_hk_seen;

/* A match goes on while its clock stands: paused, with the game menu open, or minimized (no picture is shown then, so the
   time without pictures does not count). It is over when the clock stands and the world is another one or has no player,
   and while the game shows its statistics. */
static int match_goes_on(const BYTE *w, float ms, double now)
{
    static const BYTE *world;
    static double last;
    if (now - last > 1000.0) s_ms_moved += now - last;
    last = now;
    if (ms != s_prev_ms) { s_prev_ms = ms; s_ms_moved = now; }
    if (ms <= 1500.0f || graphs_statistics()) return 0;
    int me = *(int *)EE_ME, same = s_in_match && w == world;
    const BYTE *pl = me > 0 && me < 9 && readable((void *)(EE_PLAYERS + 4 * me), 4) ? *(BYTE **)(EE_PLAYERS + 4 * me) : NULL;
    world = w;
    return now - s_ms_moved < 10000.0 || (same && readable(pl, EE_PLAYER_SIZE));
}

void mi_net_frame(void)                  /* every frame (backend_present) */
{
    readable_forget();
    if (!check_build()) return;
    hook_speed_hotkey();
    int role = net_role();
    /* a client with EE+: the game's own speed hotkeys stay quiet on this PC */
    if (role == 2) {
        if (!s_lock_forced) { s_lock_saved = *(BYTE *)EE_LOCK; s_lock_forced = 1; ee_log("match info: client - the host sets the speed"); }
        if (!*(BYTE *)EE_LOCK) *(BYTE *)EE_LOCK = 1;
    } else if (s_lock_forced) { *(BYTE *)EE_LOCK = (BYTE)s_lock_saved; s_lock_forced = 0; }
    double now = ee_now();
    LONG hk = s_hotkey_presses;
    if (hk != s_hk_seen) { s_hk_seen = hk; if (role != 2) s_local_until = now + 5000.0; }
    BYTE *w = *(BYTE **)EE_WORLD;
    float ms = readable(w, 0xd4) ? *(float *)(w + 0x94) : -1.0f, sp = *(float *)EE_SPEED;
    int in_match = match_goes_on(w, ms, now);
    stock_frame();                                         /* 3.7: the next-age reminder */
    s_in_match = in_match;                                 /* 3.8: the army overview */
    if (in_match) { unit_scan(); age_update(ms); }
    else memset(&s_age, 0, sizeof s_age);
    set_match_seconds(in_match && ms < 1e9f && sp > 0.05f && sp < 20.0f ? ms / 1000.0 / sp : -1);
    if (role < 1 || !in_match) {                           /* -1 (not known) as in single player: only shown, nothing sent */
        if (!in_match) s_guard_on = 0;
        if (!s_guard_on) s_prev_speed = sp;
        return;
    }
    if (!s_guard_on) { s_guard_on = 1; s_host_speed = s_prev_speed = sp; return; }
    if (fabsf(sp - s_prev_speed) < 0.01f) return;
    s_prev_speed = sp;
    wchar_t l1[96];
    if (role == 2) {
        _snwprintf(l1, 96, L"Game speed %.1fx, set by the host", sp);
        toast_show(l1, NULL, 3500);
    } else if (fabsf(sp - s_host_speed) < 0.01f) {
        /* the host's speed again */
    } else if (now < s_local_until) {
        s_host_speed = sp;                                          /* the host's own change */
        s_local_until = 0;
    } else {
        InterlockedExchange(&s_resend, (LONG)(s_host_speed * 100.0f + 0.5f));
        _snwprintf(l1, 96, L"Another player changed the game speed: back to %.1fx (the host sets the speed)", s_host_speed);
        toast_show(l1, NULL, 5000);
    }
}

/* ------------------------------------------------------------------ layout and drawing */
#define LW 290                           /* logical size of the block (pixels at 1440p, HUD 100%) */
#define LH (topbar_on() ? 238 : 260)     /* without the top bar's parts the next age has a line here */
#define IDLE_Y 38
#define IDLE_H 38
#define STATS_Y (LH - 154)
#define SPEED_Y (LH - 40)
#define SPEED_W ((LW - 14) / 3.0f)
static RECT s_btn[3];                    /* the buttons on the game's screen */
static RECT s_area;                      /* the whole block on the game's screen */
static RECT s_idle_btn;                  /* 3.6: the idle citizens button */
static int s_idle_hover;
static RECT s_army_btn;                  /* 3.13.0: the idle army button, beside it */
static int s_army_hover;
static Shown s_block;
static unsigned s_hash = 1;
static int s_hover = -1;
static float s_hud = -1;

static float hud_size(void)
{
    if (s_hud > 0) return s_hud;
    char p[MAX_PATH], t[16] = { 0 };
    snprintf(p, sizeof p, "%s\\" EEP_BACKUP_DIR "\\hudsize.txt", g_dir);
    FILE *f = fopen(p, "rb");
    int v = 100;
    if (f) {
        size_t n = fread(t, 1, 15, f);
        fclose(f);
        if (n >= 2 && (BYTE)t[0] == 0xff && (BYTE)t[1] == 0xfe) { char u[4] = { t[2], t[4], t[6], 0 }; v = atoi(u); }
        else v = atoi((BYTE)t[0] == 0xef ? t + 3 : t);
    }
    s_hud = (v >= 80 && v <= 200) ? v / 100.0f : 1.0f;
    return s_hud;
}

static void clock_text(wchar_t *b, int n)
{
    long sec = s_st.ok ? (long)(s_st.ms / 1000.0) : 0;
    if (sec >= 3600) _snwprintf(b, n, L"%ld:%02ld:%02ld", sec / 3600, sec / 60 % 60, sec % 60);
    else _snwprintf(b, n, L"%02ld:%02ld", sec / 60, sec % 60);
}
static void next_age_text(wchar_t *m, int n)
{
    static const wchar_t *rn[3] = { L"food", L"gold", L"iron" };
    if (s_age.last) { _snwprintf(m, n, L"This is the last age"); return; }
    if (s_age.busy) { _snwprintf(m, n, L"Next age: researching"); return; }
    if (s_age.ready) { _snwprintf(m, n, L"Next age: ready"); return; }
    _snwprintf(m, n, L"Next age needs ");
    int first = 1;
    for (int i = 0; i < 3; i++)
        if (s_age.miss[i]) { _snwprintf(m + wcslen(m), n - wcslen(m), L"%s%d %s", first ? L"" : L", ", s_age.miss[i], rn[i]); first = 0; }
    if (s_age.bld_miss) _snwprintf(m + wcslen(m), n - wcslen(m), L"%s%d building%s", first ? L"" : L", ", s_age.bld_miss, s_age.bld_miss == 1 ? L"" : L"s");
}
#define AT_LEFT (DT_LEFT | DT_SINGLELINE | DT_VCENTER)
#define AT_RIGHT (DT_RIGHT | DT_SINGLELINE | DT_VCENTER)
typedef struct { HFONT time, lab, small, val; } BlockFonts;
/* 3.6: idle citizens, a button that selects the next one */
static void paint_idle(const Look *l, const BlockFonts *f)
{
    const wchar_t *const name[2] = { L"Idle citizens", L"Idle army" };
    const int count[2] = { s_st.idle, s_st.idle_army }, hover[2] = { s_idle_hover, s_army_hover };
    for (int i = 0; i < 2; i++) {
        const Place at = { i * (LW / 2 + 2), IDLE_Y, LW / 2 - 2, IDLE_H }, in = { at.x + 7, IDLE_Y, at.w - 14, IDLE_H };
        wchar_t b[16] = { 0 };
        DWORD ink = look_button(l, at, count[i] <= 0 ? LOOK_OFF : hover[i] ? LOOK_HOVER : LOOK_NORMAL);
        look_text(l, (Ink){ f->lab, ink }, in, AT_LEFT, name[i]);
        _snwprintf(b, 15, L"%d", count[i]);
        look_text(l, (Ink){ f->val, ink }, in, AT_RIGHT, b);
    }
}
static void paint_stats(const Look *l, const BlockFonts *f)
{
    static const wchar_t *lab[4] = { L"Units killed", L"Units lost", L"Buildings razed", L"Buildings lost" };
    for (int i = 0; i < 4; i++) {
        Place p = { (i % 2) * (LW / 2.0f + 4), (float)(STATS_Y + i / 2 * 36), LW / 2.0f - 4, 30 }, in = { p.x + 8, p.y, p.w - 16, p.h };
        wchar_t b[16] = { 0 };
        look_sunk(l, p, LOOK_SUNK, 14);
        look_text(l, (Ink){ f->small, LOOK_SOFT }, in, AT_LEFT, lab[i]);
        _snwprintf(b, 15, L"%d", s_st.st[i]);
        look_text(l, (Ink){ f->val, LOOK_LIGHT }, in, AT_RIGHT, b);
    }
}
static int speed_state(int i, int off)
{
    if (s_st.ok && fabsf(s_st.speed - speeds[i]) < 0.05f) return LOOK_ON;
    return off ? LOOK_OFF : s_hover == i ? LOOK_HOVER : LOOK_NORMAL;
}
static void paint_speed(const Look *l, const BlockFonts *f)
{
    static const wchar_t *bl[3] = { L"Normal", L"2x", L"3x" };
    const Place head = { 0, SPEED_Y - 34, LW, 28 };
    wchar_t b[48] = { 0 };
    int role = net_role();                                 /* 3.9.5: single player is never locked */
    ui_label(l, (Ink){ f->lab, LOOK_SOFT }, head, AT_LEFT, L"Game speed");
    if (role == 2) _snwprintf(b, 47, L"%.1fx, set by the host", s_st.speed);
    else if (role == 1) _snwprintf(b, 47, L"%.1fx, you are the host", s_st.speed);
    else _snwprintf(b, 47, s_st.lock ? L"locked by the host" : L"%.1fx", s_st.speed);
    ui_label(l, (Ink){ f->small, LOOK_SOFT }, head, AT_RIGHT, b);
    for (int i = 0; i < 3; i++) {
        Place p = { i * (SPEED_W + 7), SPEED_Y, SPEED_W, 38 };
        int state = speed_state(i, role == 2);
        DWORD ink = look_button(l, p, state);
        look_text(l, (Ink){ state == LOOK_ON ? f->val : f->lab, ink }, p, DT_CENTER | DT_SINGLELINE | DT_VCENTER, bl[i]);
    }
}
/* over the unit panel's own stone (canvas_over), so it changes with the age like the rest */
static void paint_block(const Look *l)
{
    float s = l->s;
    BlockFonts f = { look_font(28 * s, 1, 0), look_font(16 * s, 0, 0), look_font(14 * s, 0, 0), look_font(16 * s, 1, 0) };
    wchar_t b[96] = { 0 };
    ui_label(l, (Ink){ f.lab, LOOK_SOFT }, (Place){ 0, 0, LW, 32 }, AT_LEFT, L"Match time");
    clock_text(b, 95);
    ui_label(l, (Ink){ f.time, LOOK_LIGHT }, (Place){ 0, 0, LW - 2, 32 }, AT_RIGHT, b);
    paint_idle(l, &f);
    if (s_age.next && !topbar_on()) {                      /* 3.7: the next age (3.9.6: on the age name in the top bar) */
        next_age_text(b, 95);
        ui_label(l, (Ink){ f.small, s_age.ready ? LOOK_TITLE : LOOK_SOFT }, (Place){ 0, 80, LW, 20 }, AT_LEFT | DT_END_ELLIPSIS, b);
    }
    paint_stats(l, &f);
    paint_speed(l, &f);
    DeleteObject(f.time); DeleteObject(f.lab); DeleteObject(f.small); DeleteObject(f.val);
}

static int s_overs;
void mi_release(void) { army_release(); s_overs = 0; SAFE_RELEASE(s_block.srv); SAFE_RELEASE(s_block.tex); s_block.w = s_block.h = 0; s_hash = 1; }

/* the game's mouse cursor: where the cursor thread last drew it (dd_main.c) */
int g_cursor_x = -1000, g_cursor_y = -1000;

static int under_cursor(const RECT *r) { return PtInRect(r, (POINT){ g_cursor_x, g_cursor_y }); }
/* the block's scale in a unit panel this high, of which it can have the pixels up to right; 0: no room */
static float block_scale(float high, float right)
{
    float k = G.rt_h / 1440.0f * hud_size();
    if (LH * k > high - 16 * k) k = (high - 16 * k) / LH;
    if (LW * k + 32 * k <= right) return k;
    k = (right - 32 * k) / LW;                                       /* a large HUD on a 16:9 screen */
    return k < G.rt_h / 1440.0f * 0.55f ? 0 : k;
}
/* What is shown over the game's finished picture: the block, the clock and the tooltips. The game's thread chooses it once
   a frame (mi_frame); every picture shown in the window gets it (mi_show), also the ones the cursor thread shows between
   two frames. The game paints its panels only now and then and paints over whatever is put on its own picture, so nothing
   of this goes there: it cannot be painted over, and nothing of it stays behind. Places are pixels of the game's picture. */
typedef struct { ID3D11ShaderResourceView *srv; RECT at; int w, h; float colour[4]; } Over;
static Over s_over[8];
static void over_add(const Shown *s, int x, int y)
{
    if (!s->srv || s_overs == (int)(sizeof s_over / sizeof s_over[0])) return;
    s_over[s_overs++] = (Over){ s->srv, { x, y, x + s->w, y + s->h }, s->w, s->h, { 0 } };
}
void mi_over_add(const Shown *s, int x, int y) { over_add(s, x, y); }      /* army.c, resource.c */
float mi_hud_size(void) { return hud_size(); }
void mi_show(int W, int H)
{
    const RECT *g = &g_game_dst;
    float fx = G.rt_w ? (float)(g->right - g->left) / G.rt_w : 0, fy = G.rt_h ? (float)(g->bottom - g->top) / G.rt_h : 0;
    for (int i = 0; i < s_overs; i++) {
        const Over *o = &s_over[i];
        RECT d = { g->left + (LONG)(o->at.left * fx + 0.5f), g->top + (LONG)(o->at.top * fy + 0.5f),
                   g->left + (LONG)(o->at.right * fx + 0.5f), g->top + (LONG)(o->at.bottom * fy + 0.5f) };
        int same = d.right - d.left == o->w && d.bottom - d.top == o->h;
        quad_draw(o->srv, &d, NULL, o->w, o->h, QUAD_BLEND | (same ? 0 : QUAD_SMOOTH), W, H, o->srv ? NULL : o->colour);
    }
}

/* the block's and its buttons' places on the screen, and which one the cursor is over */
static void place_buttons(int x0, int y0, int w, int h, float k)
{
    SetRect(&s_area, x0, y0, x0 + w, y0 + h);
    SetRect(&s_idle_btn, x0, y0 + (int)(IDLE_Y * k), x0 + w / 2, y0 + (int)((IDLE_Y + IDLE_H) * k));
    SetRect(&s_army_btn, x0 + w / 2, s_idle_btn.top, x0 + w, s_idle_btn.bottom);
    s_idle_hover = idle_build_ok() && under_cursor(&s_idle_btn);
    s_army_hover = idle_build_ok() && under_cursor(&s_army_btn);
    s_hover = -1;
    for (int i = 0; i < 3; i++) {
        SetRect(&s_btn[i], x0 + (int)(i * (SPEED_W + 7) * k), y0 + (int)(SPEED_Y * k), x0 + (int)((i * (SPEED_W + 7) + SPEED_W) * k), y0 + (int)((SPEED_Y + 38) * k));
        if (under_cursor(&s_btn[i])) s_hover = i;
    }
}
/* the block's scale in the unit panel (NULL: none is up), of which it can have the pixels up to right. 0: it is not shown
   and takes no click. */
static float place_block(const RECT *panel, float right)
{
    float high = panel ? (float)(panel->bottom - panel->top) : 0, k = panel ? block_scale(high, right) : 0;
    if (k <= 0) {
        SetRectEmpty(&s_area); SetRectEmpty(&s_idle_btn); SetRectEmpty(&s_army_btn);
        for (int i = 0; i < 3; i++) SetRectEmpty(&s_btn[i]);
        s_hover = -1; s_idle_hover = 0; s_army_hover = 0;
        return 0;
    }
    int w = (int)(LW * k + 0.5f), h = (int)(LH * k + 0.5f);
    place_buttons((int)(16 * k), panel->top + (int)((high - h) / 2.0f + 6 * k), w, h, k);
    return k;
}
static void block_frame(void)
{
    const HudLayout *at = hud_layout();
    float k = place_block(at && s_in_match && s_st.ok ? hud_unit_panel() : NULL, at ? at->info_right * G.rt_w : 0);
    if (k <= 0) return;
    int w = s_area.right - s_area.left, h = s_area.bottom - s_area.top;
    unsigned hsh = 2166136261u;
#define MIX(v) hsh = (hsh ^ (unsigned)(v)) * 16777619u
    MIX((long)(s_st.ms / 1000.0)); MIX((int)(s_st.speed * 100)); MIX(s_st.lock); MIX(s_hover + 2); MIX(net_role() + 5);
    for (int i = 0; i < 4; i++) MIX(s_st.st[i]);
    MIX(s_st.idle + 7); MIX(s_idle_hover + 11); MIX(s_st.idle_army + 13); MIX(s_army_hover + 17);
    MIX(s_age.next); MIX(s_age.ready); MIX(s_age.busy); MIX(s_age.miss[0]); MIX(s_age.miss[1]); MIX(s_age.miss[2]);
    MIX(s_age.bld_miss); MIX(s_age.last);
    MIX(w); MIX(h);
#undef MIX
    if (!s_block.tex || hsh != s_hash) { canvas_over((SIZE){ w, h }, k, paint_block, 0, &s_block); s_hash = hsh; }
    over_add(&s_block, s_area.left, s_area.top);
    static int said;
    if (!said++) ee_log("match info: shown at %ld,%ld-%ld,%ld (HUD %.0f%%)", s_area.left, s_area.top, s_area.right, s_area.bottom, hud_size() * 100);
}
static void topbar_frame(void);
/* the game's thread, before its picture is shown */
void mi_frame(void)
{
    s_overs = 0;
    if (!check_build()) return;
    if (s_in_match) read_state();
    block_frame();
    army_frame();                 /* 3.13.0: the army command buttons */
    topbar_frame();
}

/* panel.c's input hook: a left click at the game's cursor. Returns 1 when it hit the block (the
   game does not get that click). */
int mi_click(void)
{
    if (!s_ok || s_area.right <= s_area.left) return 0;
    if (g_cursor_x < s_area.left || g_cursor_x >= s_area.right || g_cursor_y < s_area.top || g_cursor_y >= s_area.bottom) return 0;
    if (g_cursor_x >= s_idle_btn.left && g_cursor_x < s_idle_btn.right && g_cursor_y >= s_idle_btn.top && g_cursor_y < s_idle_btn.bottom) {
        if (idle_build_ok()) InterlockedExchange(&s_want_idle, 1);
        return 1;
    }
    if (g_cursor_x >= s_army_btn.left && g_cursor_x < s_army_btn.right && g_cursor_y >= s_army_btn.top && g_cursor_y < s_army_btn.bottom) {
        if (idle_build_ok()) InterlockedExchange(&s_want_idle, 2);
        return 1;
    }
    int role = net_role(), off = role == 2;               /* 3.9.5 */
    for (int i = 0; i < 3; i++)
        if (g_cursor_x >= s_btn[i].left && g_cursor_x < s_btn[i].right && g_cursor_y >= s_btn[i].top && g_cursor_y < s_btn[i].bottom) {
            if (off) toast_show(L"Only the host can change the game speed", NULL, 3000);
            else InterlockedExchange(&s_want, i);
        }
    return 1;
}

void mi_probe(void)
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    static int on = -1;
    if (on < 0) on = GetPrivateProfileIntA("Debug", "MatchProbe", 0, ini);
    if (!on || !check_build()) return;
    if (on >= 2) {                                   /* test harness: the cursor for closed-loop steering */
        static int lx = -1, ly = -1;
        if (g_cursor_x != lx || g_cursor_y != ly) {
            lx = g_cursor_x; ly = g_cursor_y;
            char p[MAX_PATH];
            snprintf(p, sizeof p, "%s\\" EEP_FILE_PREFIX "cursor.txt", g_dir);
            FILE *f = fopen(p, "w");
            if (f) { fprintf(f, "%d %d\n", lx, ly); fclose(f); }
        }
    }
    static double last;
    double now = ee_now();
    if (now - last < 10000.0) return;
    last = now;
    read_state();
    BYTE *g = *(BYTE **)AT(0x917bb8);          /* probe: the game's zoom (Empire Earth's offsets) */
    ee_log("probe: ok %d time %.0f speed %.2f lock %d killed %d lost %d razed %d blost %d hotkeys %d cursor %d,%d min %.2f max %.2f step %.2f",
           s_st.ok, s_st.ms, s_st.speed, s_st.lock, s_st.st[0], s_st.st[1], s_st.st[2], s_st.st[3], s_st.hotkeys, g_cursor_x, g_cursor_y,
           readable(g, 0x4d4) ? *(float *)(g + 0x4b4) : -1.f, readable(g, 0x4d4) ? *(float *)(g + 0x4b8) : -1.f,
           readable(g, 0x4d4) ? *(float *)(g + 0x4d0) : -1.f);
}

/* ------------------------------------------------------------------ the top bar (3.9.6) */
/* The match time sits left of the age name, where the era icons were (the HUD atlases no longer draw
   them), and the pointer on the age name shows what the next age still needs.
   [Renderer] TopBar=0 puts the time back in the match block and leaves the bar alone. */
static RECT s_title;                         /* the age name's text box (game pixels) */
static Shown s_clock;
static ID3D11Texture2D *s_ttex;
static ID3D11ShaderResourceView *s_tsrv;
static int s_ttw, s_tth;
static unsigned s_chash, s_thash;

static int topbar_on(void)
{
    static int v = -1;
    if (v < 0) {
        char ini[MAX_PATH];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        v = GetPrivateProfileIntA("Renderer", "TopBar", 1, ini) != 0;
    }
    return v;
}
void mi_note_title(int x, int y, int w, int h) { SetRect(&s_title, x, y, x + w, y + h); }

/* the match time in a place of its own in the top bar, cut into the stone like the age name's */
#define CLOCK_W 126
#define CLOCK_H 36
static void paint_clock(const Look *l)
{
    wchar_t t[24] = { 0 };
    clock_text(t, 23);
    look_sunk(l, (Place){ 0, 0, CLOCK_W, CLOCK_H }, LOOK_SUNK, 14);
    HFONT f = look_font(22 * l->s, 0, 0);
    ui_label(l, (Ink){ f, LOOK_LIGHT }, (Place){ 0, 0, CLOCK_W, CLOCK_H }, DT_CENTER | DT_SINGLELINE | DT_VCENTER, t);
    DeleteObject(f);
}

/* the next age's tooltip: a small panel of dark stone.
   3.9.9: the price the game asks (all five resources it may ask for); while researched, how far it is. */
static void tip_message(wchar_t *msg, int max)             /* what the player can do now (not while researching) */
{
    static const wchar_t *rl[5] = { L"food", L"wood", L"stone", L"gold", L"iron" };
    int first = 1, bm = s_age.bld_miss;
    if (s_age.last) { _snwprintf(msg, max, L"This match ends with this age"); return; }
    if (s_age.ready) { _snwprintf(msg, max, L"Ready: research it at your Town Center or Capitol"); return; }
    wcscpy(msg, L"Still needed: ");
    for (int i = 0; i < 5; i++)
        if (s_age.miss5[i]) { _snwprintf(msg + wcslen(msg), max - wcslen(msg), L"%s%d %s", first ? L"" : L", ", s_age.miss5[i], rl[i]); first = 0; }
    if (bm && first) _snwprintf(msg, max, L"Build %d more building%s in this age first", bm, bm == 1 ? L"" : L"s");
    else if (bm) _snwprintf(msg + wcslen(msg), max - wcslen(msg), L", %d building%s", bm, bm == 1 ? L"" : L"s");
}
/* the resources' names, and their colours on dark stone */
static const wchar_t *const RES_NAME[6] = { L"Food", L"Wood", L"Stone", L"Gold", L"Iron", L"Buildings" };
static const DWORD RES_COLOUR[6] = { 0xe08a5c, 0xc8a070, 0xc4c2b8, 0xecc94e, 0xb9bfc0, 0xddd8c4 };
static float text_width_of(HFONT f, const wchar_t *t, float s)
{
    HDC m = CreateCompatibleDC(NULL);
    HGDIOBJ o = SelectObject(m, f);
    SIZE z = { 0, 0 };
    GetTextExtentPoint32W(m, t, (int)wcslen(t), &z);
    SelectObject(m, o); DeleteDC(m);
    return z.cx / s;
}
static void tip_bar(const Look *l, Place p, float part, DWORD c)
{
    look_sunk(l, p, LOOK_FIELD, 0);
    if (part > 1) part = 1;
    if (part > 0) look_fill(l, (Place){ p.x + 1, p.y + 1, (p.w - 2) * part, p.h - 2 }, c, 0);
}
static void make_tip(float f)
{
    int col[6], n = 0, have[6], need[6], busy = s_age.busy && !s_age.last;
    for (int i = 0; i < 5; i++) { have[i] = s_res[i]; need[i] = s_age.need[i]; }
    have[5] = s_age.bld_have; need[5] = s_age.bld_need;
    for (int i = 0; i < 6; i++) if (need[i] > 0 && !s_age.last) col[n++] = i;
    wchar_t name[64], msg[160], head[128];
    techtree_age_name(s_age.last ? s_age.next - 1 : s_age.next, name, 64);
    _snwprintf(head, 128, s_age.last ? L"%s, the last age" : busy ? L"Researching: %s" : L"Next age: %s", name);
    if (busy && s_age.pct >= 0 && s_st.speed > 0.05f) {
        long sec = (long)(s_age.left_ms / 1000.0 / s_st.speed + 0.5);
        _snwprintf(msg, 160, L"About %ld:%02ld left at this game speed", sec / 60, sec % 60);
    } else if (busy) wcscpy(msg, L"Researching it now");
    else tip_message(msg, 160);
    float s = f * 2;                                         /* drawn at 2x */
    HFONT f_head = look_font(24 * s, 1, 1), f_lab = look_font(18 * s, 0, 0), f_val = look_font(18 * s, 1, 0);
    float width = busy ? 560 : 40 + n * 190 + (n > 1 ? (n - 1) * 22 : 0), a1 = text_width_of(f_head, head, s) + (busy ? 130 : 44), a2 = text_width_of(f_lab, msg, s) + 44;
    if (width < a1) width = a1;
    if (width < a2) width = a2;
    float height = s_age.last ? 84 : busy ? 112 : 126;
    int w = (int)(width * f + 0.5f) & ~1, h = (int)(height * f + 0.5f);
    Canvas cv;
    if (canvas_open(&cv, w * 2, h * 2, LOOK_DARK)) {
        Look l = canvas_look(&cv, s);
        width = w / f;
        look_raised(&l, (Place){ 0, 0, width, height }, LOOK_DARK, 26);
        ui_label(&l, (Ink){ f_head, LOOK_TITLE }, (Place){ 20, 12, width - 40, 32 }, DT_LEFT | DT_SINGLELINE | DT_VCENTER, head);
        if (busy) {
            if (s_age.pct >= 0) { wchar_t b[48]; _snwprintf(b, 48, L"%d %%", s_age.pct); ui_label(&l, (Ink){ f_head, LOOK_LIGHT }, (Place){ 20, 12, width - 40, 32 }, DT_RIGHT | DT_SINGLELINE | DT_VCENTER, b); }
            tip_bar(&l, (Place){ 20, 52, width - 40, 14 }, s_age.pct / 100.0f, LOOK_TITLE);
        }
        for (int k = 0; k < n && !busy; k++) {
            int i = col[k];
            float x = 20.0f + k * 212;
            ui_label(&l, (Ink){ f_lab, RES_COLOUR[i] }, (Place){ x, 50, 190, 24 }, DT_LEFT | DT_SINGLELINE | DT_VCENTER, RES_NAME[i]);
            wchar_t b[48];
            _snwprintf(b, 48, L"%d / %d", have[i], need[i]);
            ui_label(&l, (Ink){ f_val, LOOK_LIGHT }, (Place){ x, 50, 190, 24 }, DT_RIGHT | DT_SINGLELINE | DT_VCENTER, b);
            tip_bar(&l, (Place){ x, 77, 190, 9 }, (float)have[i] / need[i], have[i] >= need[i] ? LOOK_GREEN : RES_COLOUR[i]);
        }
        ui_label(&l, (Ink){ f_lab, s_age.ready && !busy ? LOOK_TITLE : LOOK_SOFT }, (Place){ 20, height - 36, width - 40, 24 }, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, msg);
        canvas_show(&cv, 255, 0, &s_ttex, &s_tsrv, &s_ttw, &s_tth);
        canvas_close(&cv);
    }
    DeleteObject(f_head); DeleteObject(f_lab); DeleteObject(f_val);
}

/* 3.9.9: pointing at a resource number: the rate and who brings it in (resource.c, 3.13.0). The game's own
   "gathered" statistics, player +0x4a8 keys 7 food, 8 wood, 10 stone, 9 gold, 11 iron */
static const int RES_KEY[5] = { 7, 8, 10, 9, 11 };
static void res_tip_draw(int W, int H, float k)
{
    int me = *(int *)EE_ME;
    BYTE *pl = me >= 0 && me < 16 && readable((void *)(EE_PLAYERS + 4 * me), 4) ? *(BYTE **)(EE_PLAYERS + 4 * me) : NULL;
    if (!pl || !readable(pl, EE_PLAYER_SIZE) || !readable(pl + EE_STATS, 0x300)) return;
    int total[5];
    for (int r = 0; r < 5; r++) total[r] = stat_of(pl + EE_STATS, RES_KEY[r]);
    res_sample(pl, s_st.ms, total);
    if (ee_now() - s_res_t > 2000.0 || s_res_y < 0) return;
    float f = H / 1440.0f * k;
    if (f < 0.5f) f = 0.5f;
    int hov = -1;
    for (int r = 0; r < 5; r++) {                          /* the icon left of the number, the number's box */
        int x0 = s_res_x[r] - (int)(52 * f), x1 = s_res_x[r] + (int)(112 * f);
        if (g_cursor_x >= x0 && g_cursor_x < x1 && g_cursor_y >= s_res_y - (int)(10 * f) && g_cursor_y < s_res_y + (int)(34 * f)) hov = r;
    }
    static int test = -1;
    if (test < 0) { char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir); test = GetPrivateProfileIntA("Debug", "ResTipTest", 0, ini); }
    if (test >= 1 && test <= 5) hov = test - 1;
    if (hov < 0) return;
    /* above the number, or under it when the game's bar is at the top */
    ResRow rows[3];
    int h = (int)((80 + 26 * res_rows(hov, rows)) * f + 0.5f), top = s_res_y < H / 2;
    res_tip_show(hov, s_res_x[hov] - (int)(70 * f), top ? s_res_y + (int)(40 * f) + h : s_res_y - (int)(14 * f), f, W);
}

void mi_topbar_release(void)
{
    s_overs = 0;
    SAFE_RELEASE(s_clock.srv); SAFE_RELEASE(s_clock.tex); s_clock.w = s_clock.h = 0; s_chash = 0;
    SAFE_RELEASE(s_tsrv); SAFE_RELEASE(s_ttex); s_ttw = s_tth = 0; s_thash = 0;
    res_release();
}

static void clock_frame(const HudLayout *at, float ck)
{
    wchar_t t[24] = { 0 };
    clock_text(t, 23);
    unsigned h = 2166136261u;
    for (const wchar_t *c = t; *c; c++) h = (h ^ *c) * 16777619u;
    h = (h ^ (unsigned)(ck * 1000)) * 16777619u;
    if (!s_clock.tex || h != s_chash) { canvas_over((SIZE){ (LONG)(CLOCK_W * ck + 0.5f), (LONG)(CLOCK_H * ck + 0.5f) }, ck, paint_clock, 0, &s_clock); s_chash = h; }
    over_add(&s_clock, (int)(at->clock_left * G.rt_w + 14 * ck), (int)((at->bar_bottom * G.rt_h - s_clock.h) / 2 + 0.5f));
}
static unsigned tip_hash(float f)
{
    const int v[] = { s_age.next, s_age.busy, s_age.ready, s_age.bld_need, s_age.bld_have, s_age.last, s_age.pct, (int)(s_age.left_ms / 1000), (int)(f * 1000) };
    unsigned h = 2166136261u;
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) h = (h ^ (unsigned)v[i]) * 16777619u;
    for (int r = 0; r < 5; r++) h = ((h ^ (unsigned)s_res[r]) * 16777619u ^ (unsigned)s_age.need[r]) * 16777619u;
    return h;
}
/* the age name underlined in gold */
static void underline(float f, float bar)
{
    int lw = f >= 0.75f ? 2 : 1;
    RECT u = { s_title.left, s_title.bottom - lw, s_title.right, s_title.bottom };
    if (u.bottom > (LONG)bar - 3 * lw) OffsetRect(&u, 0, (LONG)bar - 3 * lw - u.bottom);
    s_over[s_overs++] = (Over){ NULL, u, 1, 1, { 0xf0 / 255.0f, 0xc1 / 255.0f, 0x6a / 255.0f, 0.85f } };
}
/* what the next age needs, under the age name; middle: where the bar has its place for that name */
static void age_tip_frame(float f, float bar, int middle)
{
    unsigned h = tip_hash(f);
    if (!s_ttex || h != s_thash) { make_tip(f); s_thash = h; }
    if (s_title.right > s_title.left) { underline(f, bar); middle = (s_title.left + s_title.right) / 2; }
    int x = min(max(middle - s_ttw / 2, 4), G.rt_w - 4 - s_ttw);
    over_add(&(Shown){ .srv = s_tsrv, .w = s_ttw, .h = s_tth }, x, (int)(bar - 2 * f));
}
static int tip_test(void)                                  /* [Debug] TopBarTipTest=1 keeps the tooltip open (screenshots) */
{
    static int v = -1;
    char ini[MAX_PATH];
    if (v >= 0) return v;
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    return v = GetPrivateProfileIntA("Debug", "TopBarTipTest", 0, ini) != 0;
}
static void topbar_frame(void)
{
    const HudLayout *at = s_in_match && s_st.ok && topbar_on() ? hud_layout() : NULL;
    if (!at || !hud_top_bar()) return;
    float k = hud_size(), size = G.rt_h / 1440.0f * k, bar = at->bar_bottom * G.rt_h;
    RECT name = { (LONG)(at->title_left * G.rt_w), 0, (LONG)(at->title_right * G.rt_w), (LONG)bar };
    clock_frame(at, size);
    if ((tip_test() || under_cursor(&name)) && s_age.next && s_res[0] >= 0) age_tip_frame(max(size, 0.5f), bar, (name.left + name.right) / 2);
    res_tip_draw(G.rt_w, G.rt_h, k);                       /* 3.9.9 */
}
