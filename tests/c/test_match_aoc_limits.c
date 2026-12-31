/* limits.c in The Art of Conquest: its readers of the two numbers and its parameter table are found; one changed byte
   turns the larger limits off and writes nothing. */
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
#include "../../src/renderer/limits.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static DWORD t_table[84][7];
static int t_can_mark(void) { return 1; }
static void program(void)
{
    aoc_put(0x52fa7d, "a1 a8 fc 92 00 8b 8f f0 03 00 00 3b 88 ec 02 00 00");
    aoc_put(0x5df6a7, "8b 0d a8 fc 92 00 3b 81 ec 02 00 00");
    aoc_put(0x565b12, "a1 a8 fc 92 00 8b 80 78 02 00 00 d9 9e 38 0a 00 00 89 86 e4 0a 00 00");
    aoc_put(0x484d7b, "8b 54 24 08 8b 44 24 04 6b d2 1c 03 11 89 10 c2 08 00");
    memset(t_table, 0, sizeof t_table);
    for (int i = 0; i < 84; i++) t_table[i][2] = i + 1;
    t_table[22][4] = 6; t_table[26][4] = 50; t_table[26][5] = 1200;
    aoc_dw(0x92fca8, (DWORD)(UINT_PTR)t_table);
    aoc_dw(0x92fcac, (DWORD)(UINT_PTR)t_table + sizeof t_table);
}

int main(void)
{
    char t[MAX_PATH], ini[MAX_PATH];
    DllMain(GetModuleHandleW(NULL), DLL_PROCESS_ATTACH, NULL);
    CHECK("made-up program", aoc_image());
    GetTempPathA(sizeof t, t);
    snprintf(g_dir, sizeof g_dir, "%seep_test_aoclimits_%lu", t, GetCurrentProcessId());
    CreateDirectoryA(g_dir, NULL);
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    WritePrivateProfileStringA("Rules", "LargerLimits", "1", ini);
    s_can_mark = t_can_mark;
    program();
    CHECK("both are set", limits_settle(0) == LIM_ON && t_table[26][5] == 2000 && t_table[22][4] == 10);
    program(); limits_reset();
    aoc_flip(0x565b17);
    CHECK("another byte where a player takes its citizens per resource: off, nothing written",
          limits_settle(0) == LIM_NONE && t_table[26][5] == 1200 && t_table[22][4] == 6);
    build_test(-1);
    DeleteFileA(ini);
    return g_failed;
}
