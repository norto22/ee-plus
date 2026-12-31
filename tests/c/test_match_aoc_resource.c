/* resource.c in The Art of Conquest: the gathering goal's place and the unit type's offsets. */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
#include "../../src/renderer/resource.c"
#define readable source_readable
#include "../../src/renderer/resource_source.c"
#undef readable
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static BYTE t_pl[0x1000], t_e[0x50], t_u[0x200], t_goal[0x40], t_target[0x40], t_type[0x200], t_ttype[0x200];

int main(void)
{
    DllMain(GetModuleHandleW(NULL), DLL_PROCESS_ATTACH, NULL);
    CHECK("The Art of Conquest's addresses can be made up", aoc_image());
    CHECK("the goal of a unit that gathers is this program's", EE_GATHER_VT == A(0x8475a8));
    *(DWORD *)(t_e + 0x14) = 1; *(int *)(t_e + 0x3c) = 20;
    *(BYTE **)(t_e + 0x2c) = t_type; *(BYTE **)(t_e + 0x30) = t_u;
    *(int *)(t_type + 0x1b8) = 6;
    *(BYTE **)(t_u + 0x1ec) = t_goal; *(DWORD *)t_goal = EE_GATHER_VT; *(BYTE **)(t_goal + 0x38) = t_target;
    *(BYTE **)(t_target + 0x2c) = t_ttype; *(int *)(t_ttype + 0x1bc) = 42;       /* a farm */
    *(BYTE **)(t_pl + 0x450) = t_e;
    int total[5] = { 0 };
    ResRow row[3];
    res_sample(t_pl, 1000, total);
    CHECK("the citizen on the farm is counted", res_rows(0, row) == 3 && row[0].workers == 1);
    *(DWORD *)t_goal = 0x831b80;                             /* not this program's goal */
    res_reset();
    res_sample(t_pl, 1000, total);
    CHECK("another goal: nobody is counted", res_rows(0, row) == 3 && !row[0].workers);
    return g_failed;
}
