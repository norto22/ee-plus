/* The match report's end times (graphs.c included as it is). */
#include "../../src/renderer/graphs.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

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
    return g_failed;
}
