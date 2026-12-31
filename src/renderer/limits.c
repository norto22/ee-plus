/* limits.c - EE+ 3.13.0: larger limits ([Rules] LargerLimits=1, off at first): 2000 units in a match instead of 1200
 * and 10 citizens on one resource instead of 6.
 *
 * Both are numbers in the game's parameter table (Data\db\dbworld.dat once it is read into memory). They are one rule:
 * everything is checked first, both are written and both are read back, and only then does the data check number that
 * players compare get a marker (net.c), so only players with the same rules can play together. If one cannot be set,
 * both are put back and there is no marker. If even that fails, the number is made one that matches nobody.
 *
 * What the maximum does (read in Steam's program): the setup screen's list runs from 50 to it in steps of 50, a
 * match's settings above it fall back to 50 (0x524d2c), and each player's share is the chosen limit divided by the
 * number of players in the match, rounded down (0x53b728), before the bonus for uneven teams. So 2000 gives 1000 each
 * to two players and 250 each to eight.
 *
 * A saved game keeps its own limit: one saved at 2000 and loaded or restarted with the switch off stays at 2000, it does
 * not fall to 50 (seen in the real game, so nothing has to be done for it). Citizens per resource are not saved: 6. */
#define WIN32_LEAN_AND_MEAN
#include "d3d11_backend.h"
#include "build.h"
#include "limits.h"

/* ---------------------------------------------------------------- the program's addresses (GOG / Steam) */
#define TABLE_BEGIN 0x917bb8             /* the parameter table: records from here ... (+4: to here) */
#define RECORD 0x1c                      /* a record: its ID at +8, its value at +0x10, its maximum at +0x14 */
typedef struct { DWORD at; int n; BYTE bytes[24]; } Reader;
/* the instructions that read the two numbers: if one is not there, this is another program */
static const Reader s_readers[] = {
    { 0x524d2c, 17, { 0xa1, 0xb8, 0x7b, 0x91, 0x00, 0x8b, 0x8f, 0xf0, 0x03, 0x00, 0x00, 0x3b, 0x88, 0xec, 0x02, 0x00, 0x00 } },  /* the maximum: a match's settings */
    { 0x5ce998, 12, { 0x8b, 0x0d, 0xb8, 0x7b, 0x91, 0x00, 0x3b, 0x81, 0xec, 0x02, 0x00, 0x00 } },                                /* the maximum: the setup list */
    { 0x611026, 22, { 0xa1, 0xb8, 0x7b, 0x91, 0x00, 0x8b, 0x75, 0x0c, 0x3b, 0xb0, 0x78, 0x02, 0x00, 0x00, 0x72, 0x06, 0x8b, 0xb0, 0x78, 0x02, 0x00, 0x00 } },  /* citizens */
    { 0x59e3c5, 18, { 0x8b, 0x54, 0x24, 0x08, 0x8b, 0x44, 0x24, 0x04, 0x6b, 0xd2, 0x1c, 0x03, 0x11, 0x89, 0x10, 0xc2, 0x08, 0x00 } },  /* a record by its place */
};
#define NREAD ((int)(sizeof s_readers / sizeof s_readers[0]))
/* the same in The Art of Conquest, which keeps each player's citizens on a resource with the player: it is taken from
   the table when the player is made, at a match's start */
static const Reader s_readers_aoc[NREAD] = {
    { 0x524d2c, 17, { 0xa1, 0xa8, 0xfc, 0x92, 0x00, 0x8b, 0x8f, 0xf0, 0x03, 0x00, 0x00, 0x3b, 0x88, 0xec, 0x02, 0x00, 0x00 } },
    { 0x5ce998, 12, { 0x8b, 0x0d, 0xa8, 0xfc, 0x92, 0x00, 0x3b, 0x81, 0xec, 0x02, 0x00, 0x00 } },
    { 0x611026, 23, { 0xa1, 0xa8, 0xfc, 0x92, 0x00, 0x8b, 0x80, 0x78, 0x02, 0x00, 0x00, 0xd9, 0x9e, 0x38, 0x0a, 0x00, 0x00, 0x89, 0x86, 0xe4, 0x0a, 0x00, 0x00 } },
    { 0x59e3c5, 18, { 0x8b, 0x54, 0x24, 0x08, 0x8b, 0x44, 0x24, 0x04, 0x6b, 0xd2, 0x1c, 0x03, 0x11, 0x89, 0x10, 0xc2, 0x08, 0x00 } },
};
static const Reader *readers(void) { return ON_AOC ? s_readers_aoc : s_readers; }
/* the two numbers: record, the ID it must carry, field, the game's own value, EE+'s */
typedef struct { int record; DWORD id; int field; DWORD own, larger; } Limit;
static const Limit s_limits[2] = {
    { 26, 27, 0x14, 1200, 2000 },        /* maximum units */
    { 22, 23, 0x10, 6, 10 },             /* citizens on one resource */
};

/* ---------------------------------------------------------------- where they are looked for (the tests put their own) */
static void write_value(DWORD *at, DWORD v)
{
    DWORD old;
    if (!VirtualProtect(at, 4, PAGE_READWRITE, &old)) return;
    *at = v;
    VirtualProtect(at, 4, old, &old);
}
static int can_mark(void) { return net_can_mark(); }
static const UINT_PTR *s_table_begin, *s_table_end;            /* NULL: the running program's */
static const BYTE *s_read_at[NREAD];                            /* NULL: the address in readers() */
static const UINT_PTR *table_begin(void) { return s_table_begin ? s_table_begin : (const UINT_PTR *)(UINT_PTR)AT(TABLE_BEGIN); }
static const UINT_PTR *table_end(void)
{
    if (s_table_end) return s_table_end;
    DWORD at = AT(TABLE_BEGIN);
    return at ? (const UINT_PTR *)(UINT_PTR)(at + 4) : NULL;
}
static void (*s_write)(DWORD *, DWORD) = write_value;
static int (*s_can_mark)(void) = can_mark;

static volatile LONG s_state;                                   /* LIM_* */
static DWORD *s_at[2];                                          /* the two numbers, once set */
static DWORD s_nobody;
static CRITICAL_SECTION s_lim_lock;
static INIT_ONCE s_lim_once = INIT_ONCE_STATIC_INIT;                /* a connection may arrive from another thread */
static BOOL CALLBACK make_lim_lock(PINIT_ONCE o, PVOID a, PVOID *c) { (void)o; (void)a; (void)c; InitializeCriticalSection(&s_lim_lock); return TRUE; }

/* the launcher reads this file: there while the switch is on and has no effect */
static void note(const char *why)
{
    char p[MAX_PATH];
    snprintf(p, sizeof p, "%s\\" EEP_DIR "\\limits_off.txt", g_dir);
    if (!why) { DeleteFileA(p); return; }
    FILE *f = fopen(p, "w");
    if (f) { fprintf(f, "%s\n", why); fclose(f); }
}
static int no_effect(const char *why)
{
    ee_log("larger limits: no effect, %s: 1200 units and 6 citizens on a resource, as the game has them", why);
    note(why);
    toast_show(L"Larger limits have no effect in this game.", L"Units stay at 1200 and citizens at 6 on one resource.", 16000);
    return LIM_NONE;
}
static int readers_ok(void)
{
    for (int i = 0; i < NREAD; i++) {
        const Reader *r = &readers()[i];
        const BYTE *at = s_read_at[i] ? s_read_at[i] : (const BYTE *)(UINT_PTR)AT(r->at);
        if (!at || !ee_readable(at, r->n) || memcmp(at, r->bytes, r->n)) return 0;
    }
    return 1;
}
/* 1 = both numbers are where they should be and hold the game's own values, 0 = the table is not there yet,
   -1 = it holds something else */
static int find(void)
{
    const UINT_PTR *from = table_begin(), *to = table_end();
    if (!from || !to || !ee_readable(from, sizeof *from) || !ee_readable(to, sizeof *to)) return 0;
    UINT_PTR begin = *from, end = *to;
    if (!begin || end <= begin || end - begin < 27 * RECORD || !ee_readable((const void *)begin, 27 * RECORD)) return 0;
    for (int i = 0; i < 2; i++) {
        const Limit *l = &s_limits[i];
        BYTE *r = (BYTE *)begin + l->record * RECORD;
        s_at[i] = (DWORD *)(r + l->field);
        if (*(DWORD *)(r + 8) != l->id || *s_at[i] != l->own) return -1;
    }
    return *(DWORD *)((BYTE *)begin + 26 * RECORD + 0x10) == 50 ? 1 : -1;       /* the list's lowest entry and step */
}
/* writes both and reads both back; if one does not hold, both get the game's own value again */
static int set_both(void)
{
    for (int i = 0; i < 2; i++) s_write(s_at[i], s_limits[i].larger);
    if (*s_at[0] == s_limits[0].larger && *s_at[1] == s_limits[1].larger) return LIM_ON;
    for (int i = 0; i < 2; i++) s_write(s_at[i], s_limits[i].own);
    if (*s_at[0] == s_limits[0].own && *s_at[1] == s_limits[1].own) return no_effect("they could not be written");
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    s_nobody = 0xe0000000u | ((t.LowPart ^ (GetCurrentProcessId() << 11)) & 0x1fffffff);
    ee_log("larger limits: one is set, the other not, and it could not be taken back: no network game until the game is started again");
    note("they could not be set or taken back");
    toast_show(L"Larger limits could not be set or taken back.", L"Network games are closed to you until you start the game again.", 20000);
    return LIM_BROKEN;
}
/* why the switch cannot have an effect, or NULL; *found is what find() said */
static const char *why_not(int final, int *found)
{
    if (!s_can_mark()) return "this program's data check is not known";
    if (!readers_ok()) return "this is another build of the game";
    *found = find();
    if (*found < 0) return "the game's parameter table is not the expected one";
    return !*found && final ? "the game's parameter table was not there in time" : NULL;
}
static int decide(int final)
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    note(NULL);                              /* an earlier game's is not true of this one */
    if (!GetPrivateProfileIntA("Rules", "LargerLimits", 0, ini)) return LIM_OFF;
    int found = 0;
    const char *why = why_not(final, &found);
    if (why) return no_effect(why);
    if (!found) return LIM_WAIT;
    int r = set_both();
    if (r == LIM_ON)
        ee_log("larger limits: 2000 units and 10 citizens on one resource; only players with them can join, and you only them");
    return r;
}

int limits_settle(int final)
{
    InitOnceExecuteOnce(&s_lim_once, make_lim_lock, NULL, NULL);
    EnterCriticalSection(&s_lim_lock);
    if (s_state == LIM_WAIT) s_state = decide(final);
    int r = s_state;
    LeaveCriticalSection(&s_lim_lock);
    return r;
}
void limits_tick(void)
{
    if (limits_settle(0) != LIM_ON) return;
    /* the table read again (not seen to happen): the number still says larger limits, so they are written again */
    if (find() == 1) { ee_log("larger limits: the table was read again"); s_state = set_both(); }
}
DWORD limits_number(DWORD plain)
{
    return s_state == LIM_ON ? plain + LIMITS_MARK : s_state == LIM_BROKEN ? s_nobody : plain;
}
static __attribute__((unused)) void limits_reset(void) { s_state = LIM_WAIT; s_nobody = 0; s_at[0] = s_at[1] = NULL; }
