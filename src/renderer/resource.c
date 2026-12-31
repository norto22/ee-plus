/* resource.c - EE+ 3.13.0: the tooltip of a resource in the top bar. The rate is what the game's own statistics
   count as gathered, over the last 3 minutes of game time. Food is split by where the citizens and boats bring it
   from: their deliveries (what they carry going down) give each part's share of the total. */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "canvas.h"
#include "resource.h"
#include "game.h"

#define KIND_CITIZEN 6                       /* unit type +0x4b4 (EE_TYPE_KIND) */
#define KIND_BOAT 0x16

#define SAMPLES 40                           /* one every 5 s of game time: more than 3 minutes */
#define WORKERS 512
enum { FARM, WILD, FISH };

static struct { double t; int v[5]; } s_s[SAMPLES];
static int s_n, s_head;
static double s_last = -1, s_scan = -1;
static int s_got[36][3], s_slot;             /* food delivered, by part: 3 minutes in steps of 5 s */
static struct { const BYTE *entry; DWORD id; int carried, part; } s_w[WORKERS];
static int s_food[3], s_boats[3], s_all[5];  /* who is at it now */

static int readable(const void *p, size_t n) { return p && ee_readable(p, n); }

void res_reset(void)
{
    s_n = s_head = s_slot = 0;
    s_last = s_scan = -1;
    memset(s_got, 0, sizeof s_got);
    memset(s_w, 0, sizeof s_w);
}

/* what it carries going down is a delivery: counted for the part it last worked at */
static void delivery(int i, const BYTE *e, int kind)
{
    DWORD id = *(const DWORD *)(e + 0x24);
    int carried = *(const int *)(e + 0x38) == 2 ? *(const int *)(e + 0x40) : 0;
    if (s_w[i].entry != e || s_w[i].id != id) { s_w[i].entry = e; s_w[i].id = id; s_w[i].carried = 0; s_w[i].part = kind == KIND_BOAT ? FISH : WILD; }
    if (carried < s_w[i].carried) s_got[s_slot][s_w[i].part] += s_w[i].carried - carried;
    s_w[i].carried = carried;
}
static void food_worker(int i, int kind, int target)
{
    if (kind == KIND_BOAT) { s_w[i].part = FISH; s_boats[FISH]++; return; }
    if (res_source_of(target) == 0) s_w[i].part = target == RES_FARM ? FARM : WILD;
    s_food[s_w[i].part]++;
}
static void worker(int i, const BYTE *e, int kind)           /* one citizen or boat */
{
    const BYTE *u = *(BYTE *const *)(e + 0x30);
    if (!readable(u, 0x1f0)) return;
    delivery(i, e, kind);
    int target = res_target(u), type = *(const int *)(e + 0x38);
    if (target < 0) return;
    int r = res_source_of(target);
    if (r < 0 && type >= 2 && type <= 6) r = type - 2;      /* on the way home: what it carries says it */
    if (r < 0) return;
    s_all[r]++;
    if (!r) food_worker(i, kind, target);
}
static void scan(const BYTE *pl)
{
    memset(s_food, 0, sizeof s_food); memset(s_boats, 0, sizeof s_boats); memset(s_all, 0, sizeof s_all);
    int i = 0, guard = 0;
    for (const BYTE *e = *(BYTE *const *)(pl + 0x450); e && guard < 20000 && i < WORKERS && readable(e, 0x44); e = *(BYTE *const *)(e + 0x0c), guard++) {
        const BYTE *t = *(BYTE *const *)(e + 0x2c);
        if (!*(const DWORD *)(e + 0x14) || *(const int *)(e + 0x3c) <= 0 || !readable(t, EE_TYPE_SIZE)) continue;
        int kind = *(const int *)(t + EE_TYPE_KIND);
        if (kind == KIND_CITIZEN || kind == KIND_BOAT) worker(i++, e, kind);
    }
}

void res_sample(const BYTE *pl, double ms, const int total[5])
{
    if (ms < s_scan || ms < s_last) res_reset();                /* another match, or one loaded */
    if (!readable(pl + 0x450, 4)) return;
    if (s_scan < 0 || ms - s_scan >= 400.0) { scan(pl); s_scan = ms; }
    if (s_last >= 0 && ms - s_last < 5000.0) return;
    s_last = ms;
    s_s[s_head].t = ms;
    memcpy(s_s[s_head].v, total, sizeof s_s[0].v);
    s_head = (s_head + 1) % SAMPLES;
    if (s_n < SAMPLES) s_n++;
    s_slot = (s_slot + 1) % 36;
    memset(s_got[s_slot], 0, sizeof s_got[0]);
}

int res_rate(int r)
{
    if (s_n < 2) return -1;
    int cur = (s_head + SAMPLES - 1) % SAMPLES, old = cur;
    for (int i = 1; i < s_n; i++) {
        int k = (s_head + SAMPLES - 1 - i) % SAMPLES;
        if (s_s[cur].t - s_s[k].t > 182500.0) break;
        old = k;
    }
    double span = s_s[cur].t - s_s[old].t;
    int got = s_s[cur].v[r] - s_s[old].v[r];
    return span >= 30000.0 && got >= 0 ? (int)(got * 60000.0 / span + 0.5) : -1;
}

int res_rows(int r, ResRow out[3])
{
    int rate = res_rate(r);
    if (r) {
        out[0] = (ResRow){ L"Citizens", s_all[r], 0, rate };
        out[1] = (ResRow){ L"Each of them", 0, 0, rate >= 0 && s_all[r] ? (rate + s_all[r] / 2) / s_all[r] : -1 };
        return 2;
    }
    int part[3] = { 0 }, sum = 0;
    for (int i = 0; i < 36; i++) for (int p = 0; p < 3; p++) { part[p] += s_got[i][p]; sum += s_got[i][p]; }
    static const wchar_t *const NAME[3] = { L"Farming", L"Hunting and foraging", L"Fishing" };
    for (int p = 0; p < 3; p++)
        out[p] = (ResRow){ NAME[p], s_food[p], s_boats[p], rate >= 0 && sum ? (int)((double)rate * part[p] / sum + 0.5) : -1 };
    return 3;
}
