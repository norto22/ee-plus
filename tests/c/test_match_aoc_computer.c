/* computer.c in The Art of Conquest: the settings table and the flare are found at their places; one changed byte
   turns off only the part that reads it. */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
#include "../../src/renderer/computer.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static int *value(int id, int at) { return (int *)(UINT_PTR)(A(0x8e6118) + 0x38 * id + at); }
static void program(void)
{
    static const int ids[] = { 1, 6, 14, 15, 26, 27, 28, 43, 97, 100 };
    for (int i = 0; i < 10; i++) *value(ids[i], 4) = ids[i];
    *value(28, 0x10) = 50; *value(28, 0x1c) = 70;
    aoc_put(0x67048e, "8b c1");                             /* the flare's constructor */
    aoc_put(0x4c63e8, "55 8b ec");                          /* and its handler */
}

int main(void)
{
    DllMain(GetModuleHandleW(NULL), DLL_PROCESS_ATTACH, NULL);
    CHECK("made-up program", aoc_image());
    program();
    cp_match_starts(1, 0);
    CHECK("the settings table is found and EE+'s values are in it", s_ok == 1 && *value(28, 0x10) == 20 && *value(28, 0x1c) == 30);
    put_back();
    CHECK("and the game's are back", *value(28, 0x10) == 50 && *value(28, 0x1c) == 70);
    CHECK("the flare is found", allies_build_ok());

    aoc_flip(0x4c63e9);
    CHECK("another byte in the flare's handler: allies off, the settings not", !allies_build_ok() && table_ok());
    aoc_flip(0x4c63e9);
    s_ok = -1;
    *value(43, 4) = 44;
    cp_match_starts(1, 0);
    CHECK("another record in the table: the settings are left alone, allies not", !table_ok() && *value(28, 0x10) == 50 && allies_build_ok());
    build_test(-1);
    return g_failed;
}
