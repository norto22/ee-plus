/* graphs.c - EE+ 3.5: the match report (graphs at the end of a match)
 *
 * The game keeps a history of only a few statistics (army size, citizens, ages), so EE+ records
 * its own: every 10 seconds of game time, for every player, the game's counters (EEPlayerStatistics
 * at player + 0x4a8, see matchinfo.c) - resources gathered, units killed and lost, buildings razed and
 * lost, army, citizens, ages, research, wonders - and the score. In multiplayer every PC runs the same
 * game, so every player's numbers are there on every PC.
 *
 * The score is the game's own (Post Game Statistics, Summary page), worked out the same way the game
 * does it at the end of a match (0x52f853), so the graph shows what the score was at each moment:
 *   Military  = 10 x army + 20 x units killed + 20 x conversions + 50 x buildings razed
 *               - 5 x units lost - 15 x buildings lost
 *   Economy   = food, wood, stone / 10 + gold, iron / 8 + resources gathered / 4
 *   Society   = 10 x citizens + 2 x research + 100 x heroes + 500 x wonders
 *   Age       = for each sample of the ages series: match length / its time x ages advanced x 100
 * At the end the game's own final numbers (the Post Game Statistics data, 0x9183dc) replace the last
 * point, and give the players' names and who lost.
 *
 * A saved game started part way: the army, citizens and ages before it come from the game's own
 * history; the rest is recorded from the moment the game was loaded.
 *
 * When the game opens its Post Game Statistics (the EEUIEPGSEOpen event), the match report opens
 * over it. "Game statistics" and Continue show the game's own pages; a GRAPHS button in the top-right
 * corner brings the report back. GOG / Gold exe and The Art of Conquest's (the code is checked; the
 * addresses here are Empire Earth's, AT() gives the running program's); [Renderer] MatchReport=0 turns it off.
 */
#include "canvas.h"
#include "game.h"
#include <stdlib.h>
#include <math.h>
#include <wchar.h>

#define NP         9            /* player slots 1..8 (0 is nature) */
#define MAXS       3000         /* 3000 samples x 10 s = more than 8 hours */
#define STEP_MS    10000.0f

enum { V_FOOD, V_WOOD, V_GOLD, V_STONE, V_IRON, V_KILLED, V_LOST, V_RAZED, V_BLOST, V_ARMY, V_CITIZENS, V_AGES,
       V_CONV, V_RESEARCH, V_WONDER, V_TRIBUTE, NSER,
       V_MIL = NSER, V_ECO, V_SOC, V_AGESC, V_SCORE, NV };
static const int SERIES[NSER] = { 7, 8, 9, 10, 11, 3, 4, 2, 1, 13, 14, 12, 5, 19, 16, 18 };

typedef struct { float t; int full; int v[NP][NV]; } Sample;   /* full = 0: only army, citizens and ages (from the game's history) */
static Sample *s_samp;
static int s_ns;
static float s_last_ms = -1, s_next_ms;
static void *s_last_world;
static unsigned s_present;              /* bit p: player p took part */
int graphs_player_count(void) { return __builtin_popcount(s_present); }   /* 3.9.7: discord.c */
static int s_start_age = 1;             /* the age that the "ages advanced" counter starts from */
static int s_me;
static char s_name[NP][32];             /* the players' names (the game's statistics keep them) */
static int s_stid[NP];                  /* statistics +0x0c, to find each player in the game's final data */
static int s_final, s_fin_score[NP], s_fin_lost[NP];   /* the game's final numbers (Post Game Statistics) */
static volatile LONG s_open;            /* the report is shown over the game's statistics */
static volatile LONG s_pgs;             /* the game's Post Game Statistics are open */
static volatile LONG s_want_exit;       /* CONTINUE: leave the game's statistics as its own button does */
typedef int (__attribute__((thiscall)) *ev_fn)(void *, void *, void *);
static ev_fn o_open, o_close, o_exit;   /* the events' Execute (this, form, control) */
static void *s_form;                    /* the statistics' form */
static unsigned s_fin_have;

static int s_ok = -1;
static int check_build(void)
{
    if (s_ok >= 0) return s_ok;
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    const struct { DWORD at, is, bits; } want[] = {
        { AT(0x5463e3), 0x05d9, 0xffff }, { AT(0x5463e5), AT(0x9183c0), ~0u },          /* F11 clock */
        { AT(0x834f88), AT(0x5d342a), ~0u }, { AT(0x834f74), AT(0x5d4dd8), ~0u },       /* PGS open / close */
        { AT(0x835618), AT(0x5d3143), ~0u },                                            /* PGS exit */
        { AT(0x5d53e4), 0x0378c069, ~0u },                                              /* final data */
        { AT(0x5d3143), 0x83ec8b55, ~0u }, { AT(0x5d3147), 0x7cec, 0xffff },            /* Exit: no use of its arguments */
    };
    s_ok = nt->OptionalHeader.ImageBase == 0x400000 && nt->OptionalHeader.SizeOfImage >= PICK(0x682000, 0x67b000);
    for (size_t k = 0; s_ok && k < sizeof want / sizeof want[0]; k++) s_ok = (*(DWORD *)want[k].at & want[k].bits) == want[k].is;
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    s_ok &= GetPrivateProfileIntA("Renderer", "MatchReport", 1, ini) != 0;
    ee_log("match report: %s", s_ok ? "on" : "off (MatchReport=0 or another game build)");
    return s_ok;
}

/* statistic k: 24 bytes from +0x18 - the history (value, time ms) at +4 .. +8, the current value at +0x10 */
static int stat_of(BYTE *st, int k) { return *(int *)(st + 24 * k + 0x28); }
static int hist(BYTE *st, int k, const int **e)
{
    BYTE *r = st + 24 * k + 0x18, *b = *(BYTE **)(r + 4), *en = *(BYTE **)(r + 8);
    if (!b || en <= b || (en - b) % 8 || en - b > 8 * 200000 || !ee_readable(b, (size_t)(en - b))) return 0;
    *e = (const int *)b;
    return (int)((en - b) / 8);
}
static int hist_at(BYTE *st, int k, float ms)         /* the value a history had at a moment */
{
    const int *e;
    int n = hist(st, k, &e), v = n ? e[0] : 0;
    for (int i = 0; i < n && e[2 * i + 1] <= ms; i++) v = e[2 * i];
    return v;
}
static BYTE *player(int p)
{
    BYTE *pl = ee_readable((void *)(EE_PLAYERS + 4 * p), 4) ? *(BYTE **)(EE_PLAYERS + 4 * p) : NULL;
    return pl && ee_readable(pl, EE_PLAYER_SIZE) ? pl : NULL;
}

/* the game's score at this moment (as 0x52f853 works it out at the end) */
static void score(const BYTE *pl, float ms, int *v)
{
    BYTE *st = (BYTE *)pl + EE_STATS;
    v[V_MIL] = 10 * v[V_ARMY] + 20 * v[V_KILLED] + 20 * v[V_CONV] + 50 * v[V_RAZED] - 5 * v[V_LOST] - 15 * v[V_BLOST];
    unsigned f = (unsigned)v[V_FOOD], w = (unsigned)v[V_WOOD], g = (unsigned)v[V_GOLD], s = (unsigned)v[V_STONE], i = (unsigned)v[V_IRON];
    int eco = (int)(f / 10 + w / 10 + s / 10 + (g >> 3) + (i >> 3));
    /* + a quarter of everything gathered (the game takes off what came from elsewhere in its last seconds: a few points) */
    int gathered = v[V_FOOD] + v[V_WOOD] + v[V_GOLD] + v[V_STONE] + v[V_IRON] + v[V_TRIBUTE];
    v[V_ECO] = eco + (gathered > 0 ? gathered / 4 : 0);
    const int *e;
    int n = hist(st, 15, &e), heroes = 0;
    for (int k = 0; k + 1 < n; k++) if ((unsigned)e[2 * k] < (unsigned)e[2 * k + 2]) heroes++;
    v[V_SOC] = 10 * v[V_CITIZENS] + 2 * v[V_RESEARCH] + 100 * heroes + 500 * v[V_WONDER];
    n = hist(st, 12, &e);
    int base = n > 1 ? e[2] : 0, age = 0;
    for (int k = 0; k < n && e[2 * k + 1] < 1000; k++)       /* a scenario's later ages, given at its start, are no advances */
        if (e[2 * k] > base) base = e[2 * k];
    for (int k = 0; k < n; k++) {
        if (e[2 * k + 1] > ms) break;
        unsigned a = (unsigned)e[2 * k] < (unsigned)base ? (unsigned)base : (unsigned)e[2 * k];
        age += (int)((double)(unsigned)ms / ((double)(unsigned)e[2 * k + 1] + 1) * (a - base) * 100.0 + 0.5);
    }
    v[V_AGESC] = age;
    v[V_SCORE] = v[V_MIL] + v[V_ECO] + v[V_SOC] + v[V_AGESC];
}

/* ------------------------------------------------------------------ recording */
static Sample *new_sample(void)
{
    if (!s_samp) s_samp = calloc(MAXS, sizeof(Sample));
    if (!s_samp) return NULL;
    if (s_ns >= MAXS) {                                   /* very long match: keep every second sample */
        for (int i = 0; i < MAXS / 2; i++) s_samp[i] = s_samp[2 * i];
        s_ns = MAXS / 2;
    }
    return &s_samp[s_ns];
}
static int take_sample(float ms)                          /* 0: no players (the menus' world) */
{
    Sample *S = new_sample();
    if (!S) return 0;
    memset(S, 0, sizeof *S);
    S->t = ms; S->full = 1;
    unsigned got = 0;
    for (int p = 1; p < NP; p++) {
        BYTE *pl = player(p);
        if (!pl) continue;
        got |= 1u << p;
        BYTE *st = pl + EE_STATS;
        for (int j = 0; j < NSER; j++) S->v[p][j] = stat_of(st, SERIES[j]);
        score(pl, ms, S->v[p]);
        /* the score counts what the game counts (the statistics' values); the graphs show the units there are now
           (the last entries of the game's own history: the values only ever go up for the citizens of a defeated player) */
        const int *e;
        int n = hist(st, 13, &e);
        if (n) S->v[p][V_ARMY] = e[2 * n - 2];
        n = hist(st, 14, &e);
        if (n) S->v[p][V_CITIZENS] = e[2 * n - 2];
        const char *nm = *(const char **)(st + 8);
        if (ee_readable(nm, 1)) {
            int k = 0;
            while (k < 31 && ee_readable(nm + k, 1) && (BYTE)nm[k] >= ' ') { s_name[p][k] = nm[k]; k++; }
            s_name[p][k] = 0;
        }
        s_stid[p] = *(int *)(st + 0x0c);
    }
    if (!got) return 0;
    s_present |= got;
    s_ns++;
    return 1;
}
/* a saved game: the time before it from the game's own history (army, citizens, ages) */
static void backfill(void)
{
    if (s_ns != 1 || s_samp[0].t < 15000.0f) return;
    Sample first = s_samp[0];
    int n = (int)(first.t / STEP_MS);
    if (n > MAXS / 2) n = MAXS / 2;
    s_ns = 0;
    for (int i = 0; i < n; i++) {
        Sample *S = &s_samp[s_ns++];
        memset(S, 0, sizeof *S);
        S->t = i * first.t / n;
        for (int p = 1; p < NP; p++) {
            BYTE *pl = (s_present >> p & 1) ? player(p) : NULL;
            if (!pl) continue;
            S->v[p][V_ARMY] = hist_at(pl + EE_STATS, 13, S->t);
            S->v[p][V_CITIZENS] = hist_at(pl + EE_STATS, 14, S->t);
            S->v[p][V_AGES] = hist_at(pl + EE_STATS, 12, S->t);
        }
    }
    s_samp[s_ns++] = first;
    ee_log("match report: a saved game from %.0f s: army, citizens and ages before it from the game's history", first.t / 1000);
}

/* 0 where the game counts the first age as an advance too (some campaign scenarios) */
static void note_start_age(int epoch, int advanced)
{
    int a = epoch - advanced;
    if (a >= 0 && a <= EE_AGES) s_start_age = a;
}
/* the match ended between two samples */
static void last_sample(void)
{
    if (!s_ns || s_ns >= MAXS || s_last_ms <= s_samp[s_ns - 1].t) return;
    if (ee_readable((void *)EE_WORLD, 4) && *(void **)EE_WORLD == s_last_world && take_sample(s_last_ms)) return;
    s_samp[s_ns] = s_samp[s_ns - 1];
    s_samp[s_ns++].t = s_last_ms;
}

void graphs_init(void);
static void my_start_age(void)
{
    BYTE *me = g_epoch > 0 && s_ns && s_me > 0 && s_me < NP ? player(s_me) : NULL;
    if (me) note_start_age(g_epoch, stat_of(me + EE_STATS, SERIES[V_AGES]));
}
void graphs_frame(void)                  /* every frame (backend_present) */
{
    if (!check_build()) return;
    graphs_init();
    if (s_want_exit) {                                    /* after the frame: what the game's "Exit Game Summary" button does */
        s_want_exit = 0;
        if (s_pgs && o_exit) { s_pgs = 0; s_open = 0; ee_log("match report: continue"); o_exit(NULL, s_form, NULL); }
    }
    if (s_pgs) return;                                    /* the report is up: keep the match as it was */
    void *w = *(void **)EE_WORLD;
    if (!ee_readable(w, 0xd4)) return;
    float ms = *(float *)((BYTE *)w + 0x94);
    if (!(ms >= 0 && ms < 1e9f)) return;
    static int pending;
    if (s_last_ms >= 0 && (ms + 2000.0f < s_last_ms || w != s_last_world)) pending = 1;   /* another match, or the menus */
    s_last_world = w;
    if (ms == s_last_ms) return;                          /* paused, or the menus */
    s_last_ms = ms;
    if (pending || s_ns == 0 || ms >= s_next_ms) {
        if (pending) {
            /* only a world with players replaces the match recorded so far (the menus' world has none) */
            for (int p = 1; p < NP; p++) if (player(p)) { pending = 2; break; }
            if (pending != 2) return;
            if (s_ns) ee_log("match report: a new match (or another saved game) at %.0f s", ms / 1000.0f);
            s_ns = 0; s_present = 0; s_start_age = 1; s_final = 0; s_fin_have = 0;
            memset(s_name, 0, sizeof s_name);
            pending = 0;
        }
        s_me = *(int *)EE_ME;
        if (!take_sample(ms)) return;
        s_next_ms = (floorf(ms / STEP_MS) + 1) * STEP_MS;
        if (s_ns == 1) {
            ee_log("match report: recording from %.0f s (player %d of %d)", ms / 1000.0f, s_me, __builtin_popcount(s_present));
            backfill();
        }
    }
    my_start_age();
}

/* the game's final numbers, when its Post Game Statistics open (a copy of every player's statistics) */
enum { FINAL_SIZE = 0x378, FINAL_MAX = 32 };
static int fin(const BYTE *o, int at) { return *(const int *)(o + at); }
/* an entry that is a player: some scenarios have one that is none, with a score of 2147483647 and no parts */
static int final_ok(const BYTE *o)
{
    long long parts = (long long)fin(o, 0x358) + fin(o, 0x350) + fin(o, 0x354) + fin(o, 0x35c);
    return *(const DWORD *)o == AT(0x82c8c8) && fin(o, 0x34c) == parts;
}
static int final_is(const BYTE *o, int p)
{
    const char *nm = *(const char *const *)(o + 8);
    char t[32] = "";
    int k = 0;
    while (k < 31 && ee_readable(nm + k, 1) && (BYTE)nm[k] >= ' ') { t[k] = nm[k]; k++; }
    t[k] = 0;
    return (s_present >> p & 1) && !(s_fin_have >> p & 1) && s_stid[p] == fin(o, 0x0c) && !strcmp(s_name[p], t);
}
static void take_final(const BYTE *o, int p)
{
    s_fin_have |= 1u << p;
    s_fin_score[p] = fin(o, 0x34c);
    s_fin_lost[p] = o[0x362];
    int *last = s_ns ? s_samp[s_ns - 1].v[p] : NULL;
    ee_log("match report: final player %d: score %d (military %d, economy %d, age %d, society %d) lost %d; recorded %d (%d %d %d %d)",
           p, s_fin_score[p], fin(o, 0x358), fin(o, 0x350), fin(o, 0x354), fin(o, 0x35c), s_fin_lost[p],
           last ? last[V_SCORE] : 0, last ? last[V_MIL] : 0, last ? last[V_ECO] : 0, last ? last[V_AGESC] : 0, last ? last[V_SOC] : 0);
    if (!last) return;
    last[V_MIL] = fin(o, 0x358); last[V_ECO] = fin(o, 0x350);
    last[V_AGESC] = fin(o, 0x354); last[V_SOC] = fin(o, 0x35c); last[V_SCORE] = s_fin_score[p];
}
/* several players can have one name ("Computer"): the nearest recorded score decides, the best pair first */
static int nearest_final(const BYTE *bg, int n, unsigned used, int *player)       /* -1: none is left */
{
    long long best = -1;
    int at = -1;
    for (int k = 0; k < n * NP; k++) {
        const BYTE *o = bg + k / NP * FINAL_SIZE;
        int p = k % NP;
        if (!p || (used >> k / NP & 1) || !final_ok(o) || !final_is(o, p)) continue;
        long long off = llabs((long long)fin(o, 0x34c) - (s_ns ? s_samp[s_ns - 1].v[p][V_SCORE] : 0));
        if (best < 0 || off < best) { best = off; at = k / NP; *player = p; }
    }
    return at;
}
static void give_final(const BYTE *bg, int n)
{
    unsigned used = 0;
    int p = 0;
    for (int i; (i = nearest_final(bg, n, used, &p)) >= 0; used |= 1u << i) take_final(bg + i * FINAL_SIZE, p);
}
static void read_final(void)
{
    const BYTE *bg = *(BYTE **)AT(0x9183dc), *en = *(BYTE **)AT(0x9183e0);
    if (!ee_readable(bg, 4) || en <= bg || (en - bg) % FINAL_SIZE || !ee_readable(bg, (size_t)(en - bg))) return;
    int n = (int)((en - bg) / FINAL_SIZE);
    give_final(bg, n < FINAL_MAX ? n : FINAL_MAX);
    s_final = 1;
}

/* ------------------------------------------------------------------ the report's state */
static int s_hidden_shown;              /* the player hid the report (the GRAPHS button brings it back) */
static int s_mil = 0, s_eco = 0;        /* chips: army, killed, lost / all, food, wood, stone, gold, iron, population */
static unsigned s_off;                  /* bit p: player p unchecked */
static unsigned s_hash = 1;
static ID3D11Texture2D *s_tex;
static ID3D11ShaderResourceView *s_srv;
static int s_tw, s_th;
static ID3D11Texture2D *s_ttex;         /* the tooltip */
static ID3D11ShaderResourceView *s_tsrv;
static int s_ttw, s_tth;
static unsigned s_thash = 1;
static ID3D11Texture2D *s_btex;         /* the GRAPHS button */
static ID3D11ShaderResourceView *s_bsrv;
static int s_btw, s_bth;
static ID3D11Texture2D *s_dtex;         /* the dots on the lines at the pointer, one per player colour */
static ID3D11ShaderResourceView *s_dsrv;
static int s_dtw, s_dth;
static RECT s_brect;                    /* the GRAPHS button on the window */
                     /* 1: the report's own fonts are loaded */

int graphs_capture(void) { return s_open; }
int graphs_statistics(void) { return s_pgs; }

/* a value of a chart at a sample; 0 = not known there (before a saved game was loaded) */
static int value_of(int chart, int p, const Sample *S, float *out)
{
    const int *v = S->v[p];
    switch (chart) {
    case 0: *out = (float)v[V_SCORE]; return S->full;
    case 2: *out = (float)(s_mil == 0 ? v[V_ARMY] : s_mil == 1 ? v[V_KILLED] : v[V_LOST]); return s_mil == 0 || S->full;
    default:
        if (s_eco == 6) { *out = (float)(v[V_ARMY] + v[V_CITIZENS]); return 1; }
        if (s_eco == 0) *out = (float)v[V_FOOD] + v[V_WOOD] + v[V_GOLD] + v[V_STONE] + v[V_IRON];
        else { static const int R[6] = { 0, V_FOOD, V_WOOD, V_STONE, V_GOLD, V_IRON }; *out = (float)v[R[s_eco]]; }
        return S->full;
    }
}
static int first_full(void) { for (int i = 0; i < s_ns; i++) if (s_samp[i].full) return i; return s_ns; }
/* a player whose last units were lost: the moment it happened, or -1 */
static float out_search(int p)
{
    if (!s_ns || s_samp[s_ns - 1].v[p][V_ARMY] + s_samp[s_ns - 1].v[p][V_CITIZENS] > 0) return -1;
    for (int i = s_ns - 1; i >= 0; i--)
        if (s_samp[i].v[p][V_ARMY] + s_samp[i].v[p][V_CITIZENS] > 0) return s_samp[i + 1].t;
    return -1;                                            /* never had units (a scenario of buildings only) */
}
/* worked out once for all players: the graphs ask for every sample, and nothing changes while the report is open */
static float s_out[NP];
static int s_out_ns = -1;                /* the samples it was made from; -1 = again */
static float out_time(int p)
{
    if (s_out_ns != s_ns) { for (int i = 0; i < NP; i++) s_out[i] = out_search(i); s_out_ns = s_ns; }
    return s_out[p];
}
static float end_of(int p) { float o = out_time(p); return o >= 0 ? o : (s_ns ? s_samp[s_ns - 1].t : 0); }
static int final_score(int p)
{
    if (s_fin_have >> p & 1) return s_fin_score[p];
    float e = end_of(p);
    int sc = 0;
    for (int i = 0; i < s_ns && s_samp[i].t <= e + 1; i++) if (s_samp[i].full) sc = s_samp[i].v[p][V_SCORE];
    return sc;
}

/* player colours: the game's colour of each slot, dark enough for parchment, and a dash pattern each */
static const DWORD PCOL[NP] = { 0x7a7a7a, 0x1d3f9c, 0xa3271c, 0x1f7a34, 0x96700c, 0x117d80, 0x78339a, 0x5d6066, 0xb35712 };
static const int DASH[NP][4] = { { 0 }, { 0 }, { 14, 7 }, { 4, 6 }, { 16, 6, 4, 6 }, { 10, 4 }, { 2, 5 }, { 18, 5 }, { 6, 3, 2, 3 } };
static const DWORD AGECOL[16] = { 0, 0xb9a283, 0xa9a698, 0xc07f3f, 0xb58d3c, 0x98908a, 0x9aa386, 0xc7a263, 0xc58a72, 0xa28c78, 0x9aa06f,
                                  0x8b9a7c, 0x93a3ab, 0x86a5b5, 0xa7b3b8, 0x9d9ac2 };
static const wchar_t *AGENAME[16] = { L"", L"Prehistoric", L"Stone", L"Copper", L"Bronze", L"Dark", L"Middle", L"Renaissance",
                                      L"Imperial", L"Industrial", L"WWI", L"WWII", L"Modern", L"Digital", L"Nano", L"Space" };
static const wchar_t *AGEFULL[16] = { L"", L"Prehistoric Age", L"Stone Age", L"Copper Age", L"Bronze Age", L"Dark Age", L"Middle Ages",
                                      L"Renaissance", L"Imperial Age", L"Industrial Age", L"World War I", L"World War II", L"Modern Age",
                                      L"Digital Age", L"Nano Age", L"Space Age" };
static int age_of(int ages_advanced) { int a = s_start_age + ages_advanced; return a < 1 ? 1 : a > EE_AGES ? EE_AGES : a; }

static void player_name(int p, wchar_t *out, int n)
{
    if (!s_name[p][0]) { _snwprintf(out, n, L"Player %d", p); return; }
    if (!strcmp(s_name[p], "Computer")) {                 /* the game numbers its computer players */
        int k = 0, many = 0;
        for (int q = 1; q < NP; q++) if ((s_present >> q & 1) && !strcmp(s_name[q], "Computer")) { many++; if (q <= p) k++; }
        if (many > 1) { _snwprintf(out, n, L"Computer %d", k); return; }
    }
    MultiByteToWideChar(CP_ACP, 0, s_name[p], -1, out, n);
}

/* ------------------------------------------------------------------ layout (logical pixels at 2560x1440) */
#define LW 2560.0f
#define LHh 1440.0f
typedef struct { float x, y, w, h; } Box;
static float s_k = 1;                   /* window pixels per logical pixel */
static float s_ox, s_oy;                /* the report's top-left corner in window pixels */
static Box s_cardbox[4], s_chart[4];    /* 0 score, 1 ages, 2 military, 3 economy: the card, the plot (logical) */
static Box s_card[NP];
static Box s_mchip[3], s_echip[7];
static Box s_btn_graphs, s_btn_stats, s_btn_continue;
static float s_tmin, s_tmax;
static int s_np;

static void layout(void)
{
    float gx = 64, gw = LW - 128, gy = 284, gh = LHh - 124 - 284, gap = 24;
    float c1 = (gw - gap) * 1.25f / 2.25f, c2 = gw - gap - c1, r = (gh - gap) / 2;
    Box card[4] = { { gx, gy, c1, r }, { gx + c1 + gap, gy, c2, r }, { gx, gy + r + gap, c1, r }, { gx + c1 + gap, gy + r + gap, c2, r } };
    for (int i = 0; i < 4; i++) {
        float L = i == 1 ? 200 : 100, R = i == 1 ? 48 : 175, T = 82, B = 54;
        s_cardbox[i] = card[i];
        s_chart[i] = (Box){ card[i].x + L, card[i].y + T, card[i].w - L - R, card[i].h - T - B };
    }
    s_np = 0;
    for (int p = 1; p < NP; p++) if (s_present >> p & 1) s_np++;
    int n = s_np ? s_np : 1;
    float cw = (gw - 20 * (n - 1)) / n;
    if (cw > 642) cw = 642;
    int k = 0;
    for (int p = 1; p < NP; p++) {
        memset(&s_card[p], 0, sizeof s_card[p]);
        if (!(s_present >> p & 1)) continue;
        s_card[p] = (Box){ gx + k * (cw + 20), 150, cw, 112 };
        k++;
    }
    static const float mw[3] = { 130, 136, 124 }, ew[7] = { 56, 78, 82, 84, 74, 68, 128 };
    float x = card[2].x + card[2].w - 26;
    for (int i = 2; i >= 0; i--) { x -= mw[i]; s_mchip[i] = (Box){ x, card[2].y + 14, mw[i], 44 }; x -= 8; }
    x = card[3].x + card[3].w - 26;
    for (int i = 6; i >= 0; i--) { x -= ew[i]; s_echip[i] = (Box){ x, card[3].y + 14, ew[i], 44 }; x -= 8; }
    s_btn_graphs = (Box){ gx, LHh - 94, 236, 66 };
    s_btn_stats = (Box){ gx + 244, LHh - 94, 238, 66 };
    s_btn_continue = (Box){ LW - gx - 396, LHh - 100, 396, 78 };
    s_tmax = s_ns ? s_samp[s_ns - 1].t : 1;
    s_tmin = s_ns && s_samp[0].t >= 15000.0f ? s_samp[0].t : 0;      /* (a saved game without history) */
    if (s_tmax - s_tmin < 60000.0f) s_tmax = s_tmin + 60000.0f;
}
static int inbox(const Box *b, float x, float y) { return x >= b->x && y >= b->y && x < b->x + b->w && y < b->y + b->h; }

/* ------------------------------------------------------------------ drawing (GDI at twice the size, then reduced) */
enum { F_UI, F_TITLE };
static HFONT mkfont(float px, int bold, int kind) { return look_font(px, bold, kind == F_TITLE); }
static void fill(HDC dc, float s, float x, float y, float w, float h, COLORREF c)
{
    RECT r = { (LONG)(x * s), (LONG)(y * s), (LONG)((x + w) * s + 0.5f), (LONG)((y + h) * s + 0.5f) };
    if (r.bottom <= r.top) r.bottom = r.top + 1;
    if (r.right <= r.left) r.right = r.left + 1;
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}
/* text; sp = letter spacing in logical pixels */
static void txt(HDC dc, float s, HFONT f, COLORREF c, float x, float y, float w, float h, UINT fmt, const wchar_t *t, float sp)
{
    RECT r = { (LONG)(x * s), (LONG)(y * s), (LONG)((x + w) * s), (LONG)((y + h) * s) };
    SelectObject(dc, f);
    SetTextColor(dc, c);
    SetTextCharacterExtra(dc, (int)(sp * s + 0.5f));
    if (sp > 0 && (fmt & (DT_RIGHT | DT_CENTER))) {
        /* 3.9.9: DrawText places right-aligned or centred text by its width without the letter spacing, and then
           cuts off what runs past the box ("DEFEAT" lost its last letters): placed here by its real width */
        SIZE z = { 0, 0 };
        GetTextExtentPoint32W(dc, t, (int)wcslen(t), &z);
        int wd = z.cx - (int)(sp * s + 0.5f);                                /* without the spacing after the last letter */
        if (fmt & DT_RIGHT) r.left = r.right - wd;
        else r.left = (r.left + r.right - wd) / 2;
        r.right = r.left + z.cx + 2;
        fmt = (fmt & ~(DT_RIGHT | DT_CENTER)) | DT_LEFT | DT_NOCLIP;
    }
    DrawTextW(dc, t, -1, &r, fmt | DT_NOPREFIX);
    SetTextCharacterExtra(dc, 0);
}
static HPEN line_pen(float s, float width, COLORREF c, const int *dash)
{
    LOGBRUSH lb = { BS_SOLID, c, 0 };
    DWORD st[4];
    int n = 0;
    for (int i = 0; i < 4 && dash[i]; i++) { st[i] = (DWORD)(dash[i] * s); n++; }
    return ExtCreatePen(PS_GEOMETRIC | (n ? PS_USERSTYLE : PS_SOLID) | (n ? PS_ENDCAP_FLAT : PS_ENDCAP_ROUND) | PS_JOIN_ROUND,
                        (DWORD)(width * s + 0.5f), &lb, n, n ? st : NULL);
}
static void swatch(HDC dc, float s, int p, float x, float y, float w, float width)
{
    HPEN pen = line_pen(s, width, C(PCOL[p]), DASH[p]);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, (int)(x * s), (int)(y * s), NULL);
    LineTo(dc, (int)((x + w) * s), (int)(y * s));
    SelectObject(dc, op);
    DeleteObject(pen);
}
static void fmt_val(float v, wchar_t *b, int n)
{
    float a = fabsf(v);
    if (a >= 1e6f) _snwprintf(b, n, L"%.1fM", v / 1e6f);
    else if (a >= 1e4f) _snwprintf(b, n, L"%.0fk", v / 1000);
    else if (a >= 1000) _snwprintf(b, n, L"%.1fk", v / 1000);
    else _snwprintf(b, n, L"%.0f", v);
}
static void fmt_int(int v, wchar_t *b, int n)          /* 23,167 */
{
    wchar_t t[24];
    _snwprintf(t, 24, L"%d", v < 0 ? -v : v);
    int L = (int)wcslen(t), o = 0;
    if (v < 0 && o < n - 1) b[o++] = L'-';
    for (int i = 0; i < L && o < n - 1; i++) { if (i && (L - i) % 3 == 0 && o < n - 1) b[o++] = L','; b[o++] = t[i]; }
    b[o] = 0;
}
static void fmt_time(float ms, wchar_t *b, int n)
{
    long sec = (long)(ms / 1000);
    if (sec >= 3600) _snwprintf(b, n, L"%ld:%02ld:%02ld", sec / 3600, sec / 60 % 60, sec % 60);
    else _snwprintf(b, n, L"%ld:%02ld", sec / 60, sec % 60);
}
static void chart_range(int chart, float *lo, float *hi)
{
    float mn = 0, mx = 1;
    for (int i = 0; i < s_ns; i++)
        for (int p = 1; p < NP; p++) {
            float v;
            if ((s_present >> p & 1) && !(s_off >> p & 1) && s_samp[i].t <= end_of(p) + 1 && value_of(chart, p, &s_samp[i], &v)) {
                if (v > mx) mx = v;
                if (v < mn) mn = v;
            }
        }
    *lo = mn < 0 ? mn * 1.08f : 0;
    *hi = mx * 1.08f;
}
static float nice_step(float span)
{
    float st = powf(10, floorf(log10f(span / 4)));
    static const float m[5] = { 1, 2, 2.5f, 5, 10 };
    for (int i = 0; i < 5; i++) if (span / (m[i] * st) <= 5) return m[i] * st;
    return 10 * st;
}
static float tx(const Box *b, float t) { return b->x + (t - s_tmin) / (s_tmax - s_tmin) * b->w; }
static void time_axis(HDC dc, float s, HFONT f, const Box *b)
{
    float span = (s_tmax - s_tmin) / 60000.0f;
    float st = (span <= 12 ? 2 : span <= 30 ? 5 : span <= 75 ? 10 : span <= 150 ? 20 : 30) * 60000.0f;
    for (float t = ceilf(s_tmin / st) * st; t <= s_tmax + 1; t += st) {
        wchar_t w[16];
        fmt_time(t, w, 16);
        txt(dc, s, f, C(0x57503c), tx(b, t) - 60, b->y + b->h + 12, 120, 26, DT_CENTER | DT_SINGLELINE, w, 0);
    }
}

/* the players' names at the lines' right ends (y, sorted from the top): each its own line of text, all within lo..hi */
#define NAME_STEP 26.0f
static void push_apart(float *y, int n, float lo, float hi)
{
    for (int i = 0; i < n; i++) y[i] = fmaxf(y[i], i ? y[i - 1] + NAME_STEP : lo);
    for (int i = n - 1; i >= 0; i--) y[i] = fminf(y[i], i < n - 1 ? y[i + 1] - NAME_STEP : hi);
}
/* the width of a text in logical pixels, in the font f made for the scale s */
static float wide_of(HDC dc, float s, HFONT f, const wchar_t *t)
{
    SIZE z = { 0, 0 };
    HGDIOBJ before = SelectObject(dc, f);
    GetTextExtentPoint32W(dc, t, (int)wcslen(t), &z);
    SelectObject(dc, before);
    return z.cx / s;
}
/* a player's name in a place w wide: in the font as given, smaller when it is too long (down to two thirds; then
   DT_END_ELLIPSIS cuts it). px = the font's size; the caller deletes the font */
static HFONT name_font(HDC dc, float s, float px, float w, const wchar_t *nm)
{
    HFONT f = mkfont(px * s, 1, F_UI);
    float have = wide_of(dc, s, f, nm);
    if (have <= w) return f;
    DeleteObject(f);
    return mkfont(px * s * fmaxf(w / have * 0.97f, 0.66f), 1, F_UI);
}
static void draw_line_chart(HDC dc, float s, HFONT f_ax, HFONT f_lab, int chart)
{
    const Box *b = &s_chart[chart];
    float lo, hi;
    chart_range(chart, &lo, &hi);
    float st = nice_step(hi - lo);
#define VY(v) (b->y + b->h - ((v) - lo) / (hi - lo) * b->h)
    for (float v = ceilf(lo / st) * st; v <= hi; v += st) {
        float y = VY(v);
        fill(dc, s, b->x, y, b->w, v == 0 ? 1.5f : 1, v == 0 ? C(LOOK_RULE) : C(0xc9b98f));
        wchar_t w[16];
        fmt_val(v, w, 16);
        txt(dc, s, f_ax, C(0x57503c), b->x - 92, y - 12, 78, 26, DT_RIGHT | DT_SINGLELINE, w, 0);
    }
    time_axis(dc, s, f_ax, b);
    int f0 = first_full();
    if (s_ns - (chart == 2 && s_mil == 0 ? 0 : f0) < 2) {
        txt(dc, s, f_lab, C(0x57503c), b->x, b->y, b->w, b->h, DT_CENTER | DT_VCENTER | DT_SINGLELINE, L"The match was too short for this graph", 0);
        return;
    }
    struct { int p; float y; } ends[NP];
    int ne = 0;
    for (int pass = 0; pass < 2; pass++)                  /* the player's own line last (on top) and thicker */
        for (int p = 1; p < NP; p++) {
            if (!(s_present >> p & 1) || (s_off >> p & 1) || (p == s_me) != pass) continue;
            float end = end_of(p), o = out_time(p);
            POINT *pt = malloc(sizeof(POINT) * s_ns);
            if (!pt) continue;
            int n = 0;
            for (int i = 0; i < s_ns && s_samp[i].t <= end + 1; i++) {
                float v;
                if (!value_of(chart, p, &s_samp[i], &v)) continue;
                pt[n].x = (LONG)(tx(b, s_samp[i].t) * s); pt[n].y = (LONG)(VY(v) * s); n++;
            }
            HPEN pen = line_pen(s, p == s_me ? 4.0f : 2.6f, C(PCOL[p]), DASH[p]);
            HGDIOBJ op = SelectObject(dc, pen);
            if (n > 1) Polyline(dc, pt, n);
            SelectObject(dc, op);
            DeleteObject(pen);
            if (n) {
                float lx = pt[n - 1].x / s, ly = pt[n - 1].y / s;
                if (o >= 0) {                              /* out of the match: a small cross where the line ends */
                    HPEN cp = CreatePen(PS_SOLID, (int)(3 * s), C(PCOL[p]));
                    op = SelectObject(dc, cp);
                    MoveToEx(dc, (int)((lx - 7) * s), (int)((ly - 7) * s), NULL); LineTo(dc, (int)((lx + 7) * s), (int)((ly + 7) * s));
                    MoveToEx(dc, (int)((lx + 7) * s), (int)((ly - 7) * s), NULL); LineTo(dc, (int)((lx - 7) * s), (int)((ly + 7) * s));
                    SelectObject(dc, op); DeleteObject(cp);
                } else {
                    ui_box(dc, s, lx - 5, ly - 5, 10, 10, 5, C(PCOL[p]), C(LOOK_PAGE), (int)(2 * s));
                    ends[ne].p = p; ends[ne].y = ly; ne++;
                }
            }
            free(pt);
        }
    /* names at the right end, pushed apart so they never overlap */
    for (int i = 1; i < ne; i++) for (int j = i; j > 0 && ends[j].y < ends[j - 1].y; j--) { typeof(ends[0]) t = ends[j]; ends[j] = ends[j - 1]; ends[j - 1] = t; }
    float at[NP];
    for (int i = 0; i < ne; i++) at[i] = ends[i].y;
    push_apart(at, ne, b->y, b->y + b->h + 16);
    for (int i = 0; i < ne; i++) {
        wchar_t nm[48];
        player_name(ends[i].p, nm, 48);
        HFONT f = name_font(dc, s, 20, 160, nm);
        txt(dc, s, f, C(PCOL[ends[i].p]), b->x + b->w + 14, at[i] - 14, 160, 28, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, nm, 0);
        SelectObject(dc, f_lab);
        DeleteObject(f);
    }
#undef VY
}

typedef struct { HFONT axis, name, age; } AgeFonts;
/* a player's ages, each as long as it lasted, in the lane from y0 */
static void draw_age_blocks(const Look *l, HFONT f, int p, float y0, float h)
{
    const Box *b = &s_chart[1];
    float end = end_of(p);
    int last = 0, off = s_off >> p & 1;
    while (last < s_ns && s_samp[last].t <= end + 1) last++;
    for (int i = 0, j; i < last; i = j) {
        int a = s_samp[i].v[p][V_AGES], age = age_of(a);
        for (j = i + 1; j < last && s_samp[j].v[p][V_AGES] == a; j++) { }
        float x0 = tx(b, s_samp[i].t), wide = tx(b, j < last ? s_samp[j].t : end) - x0;
        if (wide < 2) continue;
        look_raised(l, (Place){ x0 + 1, y0, wide - 2, h }, off ? 0xd6c9a4 : AGECOL[age], 12);
        if (!off && wide_of(l->dc, l->s, f, AGENAME[age]) + 18 <= wide)
            txt(l->dc, l->s, f, C(LOOK_INK), x0 + 10, y0, wide - 12, h, DT_LEFT | DT_SINGLELINE | DT_VCENTER, AGENAME[age], 0);
    }
}
static float age_step(float span)                    /* minutes between two lines, of this many in all */
{
    static const float most[4] = { 12, 30, 75, 150 }, step[5] = { 2, 5, 10, 20, 30 };
    int i = 0;
    while (i < 4 && span > most[i]) i++;
    return step[i];
}
static void draw_ages(const Look *l, const AgeFonts *f)
{
    const Box *b = &s_chart[1];
    HDC dc = l->dc;
    float s = l->s, st = age_step((s_tmax - s_tmin) / 60000.0f) * 60000.0f;
    for (float t = ceilf(s_tmin / st) * st; t <= s_tmax + 1; t += st) fill(dc, s, tx(b, t), b->y, 1, b->h, C(0xc9b98f));
    time_axis(dc, s, f->axis, b);
    if (!s_np || !s_ns) return;
    float lane = fminf(b->h / s_np, 80), h = lane * 0.72f, y0 = b->y + (lane - h) / 2;
    for (int p = 1; p < NP; p++) {
        if (!(s_present >> p & 1)) continue;
        wchar_t nm[48];
        player_name(p, nm, 48);
        swatch(dc, s, p, b->x - 182, y0 + h / 2, 26, 4);
        HFONT fit = name_font(dc, s, 20, 140, nm);
        txt(dc, s, fit, s_off >> p & 1 ? C(0x9a8f74) : C(PCOL[p]), b->x - 148, y0, 140, h, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, nm, 0);
        SelectObject(dc, f->name);
        DeleteObject(fit);
        draw_age_blocks(l, f->age, p, y0, h);
        if (out_time(p) >= 0) txt(dc, s, f->axis, C(0x57503c), tx(b, end_of(p)) + 8, y0, 120, h, DT_LEFT | DT_SINGLELINE | DT_VCENTER, L"defeated", 0);
        y0 += lane;
    }
}

static void chip(const Look *l, HFONT f, HFONT fb, const Box *b, int on, const wchar_t *t)
{
    DWORD ink = look_button(l, (Place){ b->x, b->y, b->w, b->h }, on ? LOOK_ON : LOOK_NORMAL);
    look_text(l, (Ink){ on ? fb : f, ink }, (Place){ b->x, b->y, b->w, b->h }, DT_CENTER | DT_SINGLELINE | DT_VCENTER, t);
}
static void oval(const Look *l, HFONT f, const Box *b, const wchar_t *t)
{
    look_oval(l, (Place){ b->x, b->y, b->w, b->h }, 0);
    look_text(l, (Ink){ f, 0xffffff }, (Place){ b->x, b->y, b->w, b->h }, DT_CENTER | DT_SINGLELINE | DT_VCENTER, t);
}

/* the result for the local player, from the game's final data: 1 victory, -1 defeat, 0 not known */
static int result(void)
{
    if (!(s_fin_have >> s_me & 1)) return 0;
    if (s_fin_lost[s_me]) return -1;
    for (int p = 1; p < NP; p++) if (p != s_me && (s_fin_have >> p & 1) && s_fin_lost[p]) return 1;
    return 0;
}

static void paint_player(const Look *l, int p, HFONT f_name, HFONT f_small, HFONT f_big)
{
    const Box *b = &s_card[p];
    float s = l->s;
    int off = s_off >> p & 1, narrow = b->w < 430;         /* many players: the score under the name */
    DWORD ink = off ? 0x5a574b : LOOK_INK;
    wchar_t nm[48], v[24], out[40] = L"Score";
    look_raised(l, (Place){ b->x, b->y, b->w, b->h }, off ? 0x7f7d72 : LOOK_STONE, 30);
    look_fill(l, (Place){ b->x + 16, b->y + 16, 20, b->h - 32 }, LOOK_LINE, 0);
    look_fill(l, (Place){ b->x + 18, b->y + 18, 16, b->h - 36 }, off ? 0x7f7d72 : PCOL[p], 0);
    look_tick(l, b->x + 48, b->y + 18, !off, 0);
    swatch(l->dc, s, p, b->x + 46, b->y + 78, 30, 4);
    player_name(p, nm, 48);
    fmt_int(final_score(p), v, 24);
    float o = out_time(p), x = b->x + 90, w = b->w - 106;
    if (o >= 0) { wchar_t t[24]; fmt_time(o, t, 24); _snwprintf(out, 40, narrow ? L"Out %s" : L"Defeated at %s", t); }
    const wchar_t *age = s_ns ? AGEFULL[age_of(s_samp[s_ns - 1].v[p][V_AGES])] : L"";
    UINT left = DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, right = DT_RIGHT | DT_SINGLELINE | DT_VCENTER;
    HFONT fit = name_font(l->dc, s, 28, narrow ? w : w - 180, nm);
    look_text(l, (Ink){ fit, ink }, (Place){ x, b->y + (narrow ? 10 : 18), narrow ? w : w - 180, narrow ? 32 : 36 }, left, nm);
    SelectObject(l->dc, f_name);
    DeleteObject(fit);
    if (narrow) {
        look_text(l, (Ink){ f_small, ink }, (Place){ x, b->y + 42, w, 26 }, left, age);
        look_text(l, (Ink){ f_name, ink }, (Place){ x, b->y + 70, w, 30 }, left, v);
        look_text(l, (Ink){ f_small, ink }, (Place){ x + 60, b->y + 72, w - 60, 26 }, right, out);
    } else {
        look_text(l, (Ink){ f_small, ink }, (Place){ x, b->y + 60, w - 220, 28 }, left, age);
        look_text(l, (Ink){ f_big, ink }, (Place){ x + w - 180, b->y + 16, 180, 40 }, right, v);
        look_text(l, (Ink){ f_small, ink }, (Place){ x + w - 240, b->y + 60, 240, 28 }, right, out);
    }
}
/* where the line beside the title starts: after it, however wide its font draws it */
static float after_title(HDC dc, HFONT f_title, float s)
{
    SIZE title = { 0, 0 };
    HGDIOBJ before = SelectObject(dc, f_title);
    GetTextExtentPoint32W(dc, L"Match report", 12, &title);
    SelectObject(dc, before);
    return fmaxf(470, 64 + title.cx / s + 40);
}
static void paint_header(const Look *l)
{
    float s = l->s;
    HFONT f_title = look_font(62 * s, 1, 1), f_small = look_font(24 * s, 0, 0);
    wchar_t line[160], tm[24], me[48];
    look_stone(l, (Place){ 0, 0, LW, 108 });
    look_fill(l, (Place){ 0, 0, LW, 2 }, LOOK_EDGE_HI, 0);
    look_trim(l, 0, 108, LW);
    look_text(l, (Ink){ f_title, LOOK_INK }, (Place){ 64, 10, 1500, 88 }, DT_LEFT | DT_SINGLELINE | DT_VCENTER, L"Match report");
    fmt_time(s_ns ? s_samp[s_ns - 1].t : 0, tm, 24);
    int res = result();
    player_name(s_me, me, 48);
    if (res) look_text(l, (Ink){ f_title, res > 0 ? LOOK_INK : LOOK_RED }, (Place){ LW - 64 - 900, 10, 900, 88 }, DT_RIGHT | DT_SINGLELINE | DT_VCENTER, res > 0 ? L"Victory" : L"Defeat");
    _snwprintf(line, 160, L"%d player%s, %s%s%s", s_np, s_np == 1 ? L"" : L"s", tm, res ? L". " : L"", res ? me : L"");
    if (res) wcsncat(line, res > 0 ? L" won the match" : L" lost the match", 159 - wcslen(line));
    float after = after_title(l->dc, f_title, s);
    look_text(l, (Ink){ f_small, LOOK_INK }, (Place){ after, 26, LW - 64 - 420 - after, 64 }, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, line);
    DeleteObject(f_title); DeleteObject(f_small);
}

static void render(void)
{
    double t0 = ee_now();
    int ss = LW * LHh * s_k * s_k * 4 <= 16.0e6f ? 2 : 1;      /* drawn at twice the size, or as is on very large screens */
    float s = s_k * ss;
    int W2 = (int)(LW * s + 0.5f), H2 = (int)(LHh * s + 0.5f), w = W2 / ss, h = H2 / ss;
    Canvas cv;
    if (!canvas_open(&cv, W2, H2, LOOK_PARCHMENT)) { ee_log("match report: no memory for the picture (%dx%d)", W2, H2); return; }
    HDC dc = cv.dc;
    DWORD *px = cv.px;
    const Look look = canvas_look(&cv, s), *l = &look;
    look_fill(l, (Place){ 0, 0, LW, LHh }, LOOK_PARCHMENT, 22);
    HFONT f_head = mkfont(34 * s, 0, F_TITLE), f_name = mkfont(28 * s, 1, F_UI), f_civ = mkfont(21 * s, 0, F_UI), f_big = mkfont(36 * s, 1, F_UI),
          f_ax = mkfont(19 * s, 0, F_UI), f_lab = mkfont(20 * s, 1, F_UI), f_seg = mkfont(19 * s, 1, F_UI), f_chip = mkfont(19 * s, 0, F_UI),
          f_chipb = mkfont(19 * s, 1, F_UI), f_tab = mkfont(23 * s, 0, F_UI), f_tabb = mkfont(23 * s, 1, F_UI), f_btn = mkfont(30 * s, 1, F_UI),
          f_hint = mkfont(19 * s, 0, F_UI);
    HGDIOBJ of = SelectObject(dc, f_head);
    paint_header(l);
    for (int p = 1; p < NP; p++) if (s_present >> p & 1) paint_player(l, p, f_name, f_civ, f_big);
    /* the four cards */
    static const wchar_t *heads[4] = { L"Score", L"Ages", L"Military", L"Economy" };
    for (int i = 0; i < 4; i++) {
        const Box *c = &s_cardbox[i];
        look_fill(l, (Place){ c->x, c->y, c->w, c->h }, LOOK_PAGE, 12);
        look_edges(l, (Place){ c->x, c->y, c->w, c->h }, 2, LOOK_RULE, LOOK_RULE);
        look_text(l, (Ink){ f_head, LOOK_BLUE }, (Place){ c->x + 26, c->y + 14, 400, 44 }, DT_LEFT | DT_SINGLELINE | DT_VCENTER, heads[i]);
    }
    int f0 = first_full();
    wchar_t hint[120] = L"Move the mouse over a graph to read the values";
    if (f0 > 0 && f0 < s_ns) {
        wchar_t t2[24];
        fmt_time(s_samp[f0].t, t2, 24);
        _snwprintf(hint, 120, L"From %s, when the saved game was loaded", t2);
    }
    txt(dc, s, f_hint, C(0x57503c), s_cardbox[0].x + s_cardbox[0].w - 26 - 900, s_cardbox[0].y + 24, 900, 28, DT_RIGHT | DT_SINGLELINE, hint, 0);
    txt(dc, s, f_hint, C(0x57503c), s_cardbox[1].x + s_cardbox[1].w - 26 - 700, s_cardbox[1].y + 24, 700, 28, DT_RIGHT | DT_SINGLELINE,
        L"When each player reached each age", 0);
    static const wchar_t *mil[3] = { L"Army size", L"Units killed", L"Units lost" },
                         *eco[7] = { L"All", L"Food", L"Wood", L"Stone", L"Gold", L"Iron", L"Population" };
    for (int i = 0; i < 3; i++) chip(l, f_chip, f_chipb, &s_mchip[i], s_mil == i, mil[i]);
    for (int i = 0; i < 7; i++) chip(l, f_chip, f_chipb, &s_echip[i], s_eco == i, eco[i]);
    draw_line_chart(dc, s, f_ax, f_lab, 0);
    draw_ages(l, &(AgeFonts){ f_ax, f_lab, f_seg });
    draw_line_chart(dc, s, f_ax, f_lab, 2);
    draw_line_chart(dc, s, f_ax, f_lab, 3);
    /* the bottom: this page, the game's own pages, continue */
    chip(l, f_tab, f_tabb, &s_btn_graphs, 1, L"Graphs");
    chip(l, f_tab, f_tabb, &s_btn_stats, 0, L"Game statistics");
    oval(l, f_btn, &s_btn_continue, L"Continue");
    GdiFlush();
    SelectObject(dc, of);
    HFONT fs[] = { f_head, f_name, f_civ, f_big, f_ax, f_lab, f_seg, f_chip, f_chipb, f_tab, f_tabb, f_btn, f_hint };
    for (size_t i = 0; i < sizeof fs / sizeof fs[0]; i++) DeleteObject(fs[i]);
    DWORD *out = ss == 1 ? px : malloc((size_t)w * h * 4);
    if (out) {
        if (ss == 2)
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++) {
                    const DWORD *a = px + (size_t)(2 * y) * W2 + 2 * x, *b = a + W2;
                    DWORD c0 = a[0], c1 = a[1], c2 = b[0], c3 = b[1];
                    DWORD r = ((c0 >> 16 & 255) + (c1 >> 16 & 255) + (c2 >> 16 & 255) + (c3 >> 16 & 255) + 2) / 4;
                    DWORD g = ((c0 >> 8 & 255) + (c1 >> 8 & 255) + (c2 >> 8 & 255) + (c3 >> 8 & 255) + 2) / 4;
                    DWORD bl = ((c0 & 255) + (c1 & 255) + (c2 & 255) + (c3 & 255) + 2) / 4;
                    out[(size_t)y * w + x] = 0xff000000u | r << 16 | g << 8 | bl;
                }
        else for (size_t i = 0; i < (size_t)w * h; i++) out[i] |= 0xff000000u;
        ui_upload(out, w, h, &s_tex, &s_srv, &s_tw, &s_th);
        if (out != px) free(out);
    }
    canvas_close(&cv);
    static int logged;
    if (logged++ < 3) ee_log("match report: drawn %dx%d in %.0f ms", w, h, ee_now() - t0);
}

/* a small picture drawn with GDI at twice the size on a key colour: the tooltip, the GRAPHS button, the dots */
static const Canvas *s_paint;           /* the picture that small_tex has open */
static void small_tex(int w, int h, void (*paint)(HDC, float, int, int), ID3D11Texture2D **tex, ID3D11ShaderResourceView **srv, int *tw, int *th)
{
    Canvas cv;
    if (!canvas_open(&cv, w * 2, h * 2, KEY)) return;
    s_paint = &cv;
    paint(cv.dc, 2, w, h);
    canvas_show(&cv, 255, 0, tex, srv, tw, th);
    canvas_close(&cv);
}

/* the tooltip: the time and every shown player's value there, largest first */
static int s_tip_chart = -1, s_tip_i;
static void paint_tip(HDC dc, float s, int w, int h)
{
    float k = s_k;
    HFONT f = mkfont(18 * k * s, 0, F_UI), fb = mkfont(18 * k * s, 1, F_UI), ft = mkfont(16 * k * s, 0, F_UI);
    Look l = { dc, s_paint->px, s_paint->w, s_paint->h, s };
    look_raised(&l, (Place){ 0, 0, w, h }, LOOK_DARK, 26);
    static const wchar_t *what[4] = { L"Score", L"Ages", L"Military", L"Economy" };
    static const wchar_t *mil[3] = { L"Army size", L"Units killed", L"Units lost" },
                         *eco[7] = { L"All resources", L"Food", L"Wood", L"Stone", L"Gold", L"Iron", L"Population" };
    wchar_t t[64];
    fmt_time(s_samp[s_tip_i].t, t, 64);
    wcscat(t, L"   ");
    wcscat(t, s_tip_chart == 2 ? mil[s_mil] : s_tip_chart == 3 ? eco[s_eco] : what[s_tip_chart]);
    txt(dc, s, ft, C(LOOK_SOFT), 16 * k, 10 * k, w - 32 * k, 24 * k, DT_LEFT | DT_SINGLELINE, t, 0);
    struct { int p; float v; } r[NP];
    int n = 0;
    for (int p = 1; p < NP; p++) {
        float v;
        if ((s_present >> p & 1) && !(s_off >> p & 1) && s_samp[s_tip_i].t <= end_of(p) + 1 && value_of(s_tip_chart, p, &s_samp[s_tip_i], &v)) {
            r[n].p = p; r[n].v = v; n++;
        }
    }
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && r[j].v > r[j - 1].v; j--) { typeof(r[0]) x = r[j]; r[j] = r[j - 1]; r[j - 1] = x; }
    for (int i = 0; i < n; i++) {
        float y = (40 + i * 30) * k;
        swatch(dc, s, r[i].p, 16 * k, y + 13 * k, 30 * k, 3 * k);
        wchar_t nm[48], v[24];
        player_name(r[i].p, nm, 48);
        txt(dc, s, f, C(LOOK_LIGHT), 58 * k, y, w - 58 * k - 120 * k, 26 * k, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, nm, 0);
        fmt_int((int)r[i].v, v, 24);
        txt(dc, s, fb, C(LOOK_LIGHT), w - 120 * k, y, 104 * k, 26 * k, DT_RIGHT | DT_SINGLELINE, v, 0);
    }
    DeleteObject(f); DeleteObject(fb); DeleteObject(ft);
}
static void paint_button(HDC dc, float s, int w, int h)
{
    HFONT f = mkfont(20 * s_k * s, 1, F_UI);
    Look l = { dc, s_paint->px, s_paint->w, s_paint->h, s };
    look_oval(&l, (Place){ 0, 0, w, h }, 0);
    look_text(&l, (Ink){ f, 0xffffff }, (Place){ 0, 0, w, h }, DT_CENTER | DT_SINGLELINE | DT_VCENTER, L"Match report");
    DeleteObject(f);
}
static int s_dot;                       /* the dots' size in window pixels */
static void paint_dots(HDC dc, float s, int w, int h)
{
    for (int p = 0; p < NP; p++) ui_box(dc, s, p * s_dot + 1, 1, s_dot - 2, s_dot - 2, s_dot / 2.0f, C(PCOL[p]), C(LOOK_PAGE), (int)(s * s_dot / 6));
}

/* ------------------------------------------------------------------ the game's statistics open and close */
static void opened(void)
{
    s_pgs = 1;
    s_out_ns = -1;
    modes_match_over();
    last_sample();
    read_final();
    if (s_ns >= 2 && s_present) { s_open = 1; s_hidden_shown = 0; s_off = 0; s_mil = 0; s_eco = 0; s_hash = 1; }
    ee_log("match report: the game's statistics opened (%d samples from %.0f to %.0f s, %d players)%s", s_ns, s_ns ? s_samp[0].t / 1000 : 0.0,
           s_ns ? s_samp[s_ns - 1].t / 1000 : 0.0, __builtin_popcount(s_present), s_open ? ", report shown" : "");
}
static int __attribute__((thiscall)) my_open(void *self, void *a, void *b)
{
    int r = o_open(self, a, b);
    s_form = a;
    opened();
    return r;
}
static int __attribute__((thiscall)) my_close(void *self, void *a, void *b) { s_pgs = 0; s_open = 0; return o_close(self, a, b); }
static int __attribute__((thiscall)) my_exit(void *self, void *a, void *b)
{
    s_pgs = 0; s_open = 0;
    return o_exit(self, a, b);
}
static void hook_slot(DWORD at, void *repl, ev_fn *orig)
{
    DWORD old;
    if (!VirtualProtect((void *)at, 4, PAGE_READWRITE, &old)) return;
    *orig = *(ev_fn *)at;
    *(void **)at = repl;
    VirtualProtect((void *)at, 4, old, &old);
}
void graphs_init(void)
{
    static int done;
    if (done++ || !check_build()) return;
    hook_slot(AT(0x834f88), (void *)my_open, &o_open);
    hook_slot(AT(0x834f74), (void *)my_close, &o_close);
    hook_slot(AT(0x835618), (void *)my_exit, &o_exit);
    ee_log("match report: ready");
}

/* ------------------------------------------------------------------ input (panel.c hands it on) */
void graphs_click(float wx, float wy)
{
    float x = (wx - s_ox) / s_k, y = (wy - s_oy) / s_k;
    for (int p = 1; p < NP; p++) if ((s_present >> p & 1) && inbox(&s_card[p], x, y)) { s_off ^= 1u << p; return; }
    for (int i = 0; i < 3; i++) if (inbox(&s_mchip[i], x, y)) { s_mil = i; return; }
    for (int i = 0; i < 7; i++) if (inbox(&s_echip[i], x, y)) { s_eco = i; return; }
    if (inbox(&s_btn_stats, x, y)) { s_open = 0; s_hidden_shown = 1; }
    if (inbox(&s_btn_continue, x, y)) { s_open = 0; s_want_exit = 1; }
}
void graphs_key(int dik)
{
    if (dik == 0x01 || dik == 0x1c || dik == 0x9c) { s_open = 0; s_hidden_shown = 1; }   /* Esc, Enter: the game's statistics */
}
/* a click on the button over the game's statistics (cursor in the game's pixels); 1 = taken */
int graphs_button_click(int gx, int gy)
{
    if (!s_pgs || s_open || !s_hidden_shown || s_brect.right <= s_brect.left || !G.rt_w || g_game_dst.right <= g_game_dst.left) return 0;
    float wx = g_game_dst.left + gx * (float)(g_game_dst.right - g_game_dst.left) / G.rt_w;
    float wy = g_game_dst.top + gy * (float)(g_game_dst.bottom - g_game_dst.top) / G.rt_h;
    if (wx >= s_brect.left && wx < s_brect.right && wy >= s_brect.top && wy < s_brect.bottom) { s_open = 1; s_hash = 1; return 1; }
    return 0;
}

void graphs_release(void)
{
    SAFE_RELEASE(s_srv); SAFE_RELEASE(s_tex); SAFE_RELEASE(s_tsrv); SAFE_RELEASE(s_ttex); SAFE_RELEASE(s_bsrv); SAFE_RELEASE(s_btex);
    SAFE_RELEASE(s_dsrv); SAFE_RELEASE(s_dtex);
    s_tw = s_th = s_ttw = s_tth = s_btw = s_bth = s_dtw = s_dth = 0;
    s_hash = s_thash = 1;
}

void graphs_draw(int W, int H, float cx, float cy)
{
    if (!s_pgs) return;
    float k = H / LHh;
    if (LW * k > W) k = W / LW;
    if (!s_open) {                                              /* the button over the game's own pages */
        if (!s_hidden_shown) return;
        int bw = (int)(250 * k), bh = (int)(56 * k);
        if (!s_btex || s_btw != bw || s_bth != bh) { s_k = k; small_tex(bw, bh, paint_button, &s_btex, &s_bsrv, &s_btw, &s_bth); }
        SetRect(&s_brect, W - bw - (int)(30 * k), (int)(20 * k), W - (int)(30 * k), (int)(20 * k) + bh);
        if (s_bsrv) quad_draw(s_bsrv, &s_brect, NULL, s_btw, s_bth, 4, W, H, NULL);
        return;
    }
    if (k != s_k) { s_k = k; s_hash = 1; s_thash = 1; SAFE_RELEASE(s_dsrv); SAFE_RELEASE(s_dtex); s_dtw = 0; }
    s_ox = floorf((W - LW * k) / 2); s_oy = floorf((H - LHh * k) / 2);
    layout();
    unsigned hsh = 2166136261u;
#define MIX(v) hsh = (hsh ^ (unsigned)(v)) * 16777619u
    MIX(s_ns); MIX(s_off); MIX(s_mil); MIX(s_eco); MIX(W); MIX(H); MIX(s_present); MIX(s_start_age); MIX(s_fin_have);
    if (!s_tex || hsh != s_hash) { render(); s_hash = hsh; }
    const float bg[4] = { 0.196f, 0.188f, 0.157f, 1.0f };                /* dark stone beside the report on a wide screen */
    RECT full = { 0, 0, W, H };
    quad_draw(NULL, &full, NULL, 1, 1, 4, W, H, bg);
    if (s_srv) {
        RECT dst = { (LONG)s_ox, (LONG)s_oy, (LONG)s_ox + s_tw, (LONG)s_oy + s_th };
        quad_draw(s_srv, &dst, NULL, s_tw, s_th, 4, W, H, NULL);
    }
    /* the pointer over a graph: a line at the nearest sample, a dot on each line, the values */
    float mx = (cx - s_ox) / k, my = (cy - s_oy) / k;
    s_tip_chart = -1;
    for (int c = 0; c < 4 && s_ns >= 2; c++) {
        if (c == 1 || !inbox(&s_chart[c], mx, my)) continue;
        float t = s_tmin + (mx - s_chart[c].x) / s_chart[c].w * (s_tmax - s_tmin);
        int best = -1;
        for (int i = 0; i < s_ns; i++) {
            float v;
            int any = 0;
            for (int p = 1; p < NP && !any; p++) any = (s_present >> p & 1) && !(s_off >> p & 1) && value_of(c, p, &s_samp[i], &v);
            if (any && (best < 0 || fabsf(s_samp[i].t - t) < fabsf(s_samp[best].t - t))) best = i;
        }
        if (best >= 0) { s_tip_chart = c; s_tip_i = best; }
    }
    if (s_tip_chart < 0) return;
    const Box *b = &s_chart[s_tip_chart];
    float lx = floorf(s_ox + tx(b, s_samp[s_tip_i].t) * k);
    const float lc[4] = { 0.20f, 0.18f, 0.12f, 0.60f };
    for (float y = b->y; y < b->y + b->h; y += 10) {                    /* dashed */
        RECT ln = { (LONG)lx, (LONG)(s_oy + y * k), (LONG)lx + (k >= 0.75f ? 2 : 1), (LONG)(s_oy + (y + 5) * k) };
        quad_draw(NULL, &ln, NULL, 1, 1, 4, W, H, lc);
    }
    int dsz = (int)(14 * k) & ~1;
    if (dsz < 8) dsz = 8;
    if (!s_dtex || s_dot != dsz) { s_dot = dsz; small_tex(dsz * NP, dsz, paint_dots, &s_dtex, &s_dsrv, &s_dtw, &s_dth); }
    float lo, hi;
    chart_range(s_tip_chart, &lo, &hi);
    int n = 0;
    for (int p = 1; p < NP; p++) {
        float v;
        if (!(s_present >> p & 1) || (s_off >> p & 1) || s_samp[s_tip_i].t > end_of(p) + 1 || !value_of(s_tip_chart, p, &s_samp[s_tip_i], &v)) continue;
        n++;
        float y = s_oy + (b->y + b->h - (v - lo) / (hi - lo) * b->h) * k;
        RECT d = { (LONG)lx + 1 - dsz / 2, (LONG)y - dsz / 2, (LONG)lx + 1 + dsz / 2, (LONG)y + dsz / 2 };
        RECT src = { p * dsz, 0, (p + 1) * dsz, dsz };
        if (s_dsrv) quad_draw(s_dsrv, &d, &src, s_dtw, s_dth, 4, W, H, NULL);
    }
    int tw = (int)(340 * k), th = (int)((52 + n * 30) * k);
    unsigned h2 = (unsigned)s_tip_chart * 7919u + (unsigned)s_tip_i * 31u + s_off * 131u + (unsigned)s_mil * 3u + (unsigned)s_eco * 5u + (unsigned)(k * 1000) + s_fin_have;
    if (!s_ttex || h2 != s_thash) { small_tex(tw, th, paint_tip, &s_ttex, &s_tsrv, &s_ttw, &s_tth); s_thash = h2; }
    float x = lx + 24 * k, y = s_oy + (b->y + 4) * k;
    if (x + s_ttw > s_ox + (b->x + b->w + 160) * k) x = lx - 24 * k - s_ttw;
    RECT d = { (LONG)x, (LONG)y, (LONG)x + s_ttw, (LONG)y + s_tth };
    if (s_tsrv) quad_draw(s_tsrv, &d, NULL, s_ttw, s_tth, 4, W, H, NULL);
}
