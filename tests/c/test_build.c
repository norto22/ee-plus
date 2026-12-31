/* the two programs' addresses: build.c, aoc_map.h */
#include "../../src/renderer/build.c"
#include <stdio.h>
#include "check.h"

int main(void)
{
    int rising = 1, inside = 1, n = (int)(sizeof MAP / sizeof MAP[0]);
    for (int i = 0; i < n; i++) {
        rising &= !i || MAP[i][0] > MAP[i - 1][0];
        inside &= MAP[i][0] >= 0x401000 && MAP[i][0] < 0x946000 && MAP[i][1] >= 0x401000 && MAP[i][1] < 0x968000;
    }
    CHECK("the table is in order, each place once", rising);
    CHECK("every place is in its program", inside);
    CHECK("this is neither game: Empire Earth's addresses", build_game() == BUILD_EE && AT(0x918300) == 0x918300 && AT(0x123456) == 0x123456);
    build_test(BUILD_AOC);
    CHECK("The Art of Conquest: its own", AT(0x918300) == 0x930d40 && AT(MAP[0][0]) == MAP[0][1] && AT(MAP[n - 1][0]) == MAP[n - 1][1]);
    CHECK("a place that is not known there is none", AT(0x918301) == 0);
    CHECK("a number that differs is picked", PICK(14, 15) == 15);
    build_test(-1);
    return g_failed;
}
