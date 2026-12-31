/* build.c - EE+ 3.13.0: Empire Earth's program or The Art of Conquest's (build.h) */
#include "build.h"

static const DWORD MAP[][2] = {
#include "aoc_map.h"
};
static int s_game = -1;

/* the second part of the program (.rdata) begins at another place in each */
int build_game(void)
{
    if (s_game >= 0) return s_game;
    const BYTE *image = (const BYTE *)GetModuleHandleW(NULL);
    const IMAGE_NT_HEADERS32 *nt = (const IMAGE_NT_HEADERS32 *)(image + ((const IMAGE_DOS_HEADER *)image)->e_lfanew);
    const IMAGE_SECTION_HEADER *part = IMAGE_FIRST_SECTION(nt);
    s_game = image == (const BYTE *)0x400000 && nt->FileHeader.NumberOfSections > 1 && part[1].VirtualAddress == 0x437000 ? BUILD_AOC : BUILD_EE;
    return s_game;
}
DWORD build_at(DWORD ee)
{
    int lo = 0, hi = (int)(sizeof MAP / sizeof MAP[0]) - 1;
    if (build_game() == BUILD_EE) return ee;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (MAP[mid][0] == ee) return MAP[mid][1];
        if (MAP[mid][0] < ee) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}
void build_test(int game) { s_game = game; }
