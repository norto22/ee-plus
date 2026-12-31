/* The match report's end times (graphs.c included as it is). */
#include "../../src/renderer/graphs.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

/* one of the game's final entries, as in its memory */
static BYTE t_final[4][FINAL_SIZE];
static void entry(int i, const char *name, int mil, int eco, int age, int soc, int total)
{
    BYTE *o = t_final[i];
    memset(o, 0, FINAL_SIZE);
    *(DWORD *)o = 0x82c8c8; *(const char **)(o + 8) = name; *(int *)(o + 0x0c) = 7;
    *(int *)(o + 0x34c) = total; *(int *)(o + 0x350) = eco; *(int *)(o + 0x354) = age; *(int *)(o + 0x358) = mil; *(int *)(o + 0x35c) = soc;
}
static void campaign(void)
{
    s_ns = 1; s_present = 2 | 4 | 8; s_fin_have = 0;
    memset(s_samp, 0, sizeof *s_samp);
    for (int p = 1; p <= 3; p++) { s_stid[p] = 7; strcpy(s_name[p], p == 1 ? "" : "Computer"); }
    s_samp[0].v[1][V_SCORE] = 300; s_samp[0].v[2][V_SCORE] = 5000; s_samp[0].v[3][V_SCORE] = 900;
    entry(0, "", 0, 0, 0, 0, 2147483647);
    entry(1, "Computer", 400, 300, 100, 110, 910);
    entry(2, "", 100, 100, 50, 60, 310);
    entry(3, "Computer", 3000, 1000, 500, 510, 5010);
    give_final(t_final[0], 4);
    CHECK("an entry that is no player is left out", final_score(1) == 310 && s_samp[0].v[1][V_SCORE] == 310);
    CHECK("two players of one name get their own numbers", final_score(2) == 5010 && final_score(3) == 910);
    s_start_age = 1;
    note_start_age(1, 1);
    CHECK("a scenario that counts its first age: Prehistoric stays Prehistoric", age_of(1) == 1);
    note_start_age(9, 9);
    CHECK("  and Industrial stays Industrial", age_of(9) == 9);
    note_start_age(5, 2);
    CHECK("  a match from a later age as before", age_of(2) == 5 && age_of(0) == 3);
    s_samp[0].t = 50000; s_samp[0].v[1][V_ARMY] = 4;
    s_last_ms = 56000; s_last_world = (void *)1;
    last_sample();
    CHECK("an end between two samples is the match's end", s_ns == 2 && s_samp[1].t == 56000 && end_of(1) == 56000);
    last_sample();
    CHECK("  once", s_ns == 2);

    static BYTE pl[4096];
    static int ages[8] = { 0, 0, 3, 0, 5, 0, 6, 300000 };
    memset(pl, 0, sizeof pl);
    BYTE *r = pl + EE_STATS + 24 * 12 + 0x18;
    *(int **)(r + 4) = ages; *(int **)(r + 8) = ages + 8;
    int v[NV] = { 0 };
    score(pl, 600000, v);
    CHECK("ages a scenario gives at its start are no advances", v[V_AGESC] == 200);
}

/* nothing overlaps or leaves its panel: the names beside a graph, the line beside the title */
static void places(void)
{
    float y[8] = { 100, 450, 460, 466, 466, 466, 466, 466 };
    push_apart(y, 8, 90, 466);
    int apart = y[0] >= 90;
    for (int i = 1; i < 8; i++) apart &= y[i] - y[i - 1] >= NAME_STEP;
    CHECK("8 players' names at the bottom of a graph stay inside it, one under the other", apart && y[7] <= 466 && y[0] == 100);
    HDC dc = CreateCompatibleDC(NULL);
    for (int s = 1; s <= 2; s++) {
        HFONT f = look_font(62.0f * s, 1, 1);
        HGDIOBJ before = SelectObject(dc, f);
        SIZE z = { 0, 0 };
        GetTextExtentPoint32W(dc, L"Match report", 12, &z);
        SelectObject(dc, before);
        CHECK("the line beside the title starts after it", after_title(dc, f, (float)s) >= 64 + (float)z.cx / s + 30);
        DeleteObject(f);
    }
    DeleteDC(dc);
}

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);         /* the log's lock, as in the game */
    s_samp = calloc(MAXS, sizeof(Sample));
    s_ns = 100; s_present = 6;
    for (int i = 0; i < s_ns; i++) {
        s_samp[i].t = i * 10000.0f; s_samp[i].full = 1;
        s_samp[i].v[1][V_ARMY] = 5;
        s_samp[i].v[2][V_CITIZENS] = i < 40 ? 3 : 0;
        s_samp[i].v[2][V_SCORE] = i;
    }
    CHECK("a player with units is not out", out_time(1) == -1 && end_of(1) == 990000);
    CHECK("a defeated player's end is the first sample without units", out_time(2) == 400000 && end_of(2) == 400000);
    CHECK("  and the score is the one of that moment", final_score(2) == 40);
    s_samp[60].v[2][V_ARMY] = 1;
    CHECK("the search runs once, not for every point", out_time(2) == 400000);
    s_ns = 101; s_samp[100].t = 1000000; s_samp[100].v[1][V_ARMY] = 5;
    CHECK("  and again with a new sample", out_time(2) == 610000);
    campaign();
    places();
    return g_failed;
}
