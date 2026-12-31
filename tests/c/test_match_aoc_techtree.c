/* The tech tree in The Art of Conquest: its own list, with the Space Age. */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
#include "../../src/renderer/techtree.c"
#include <stdio.h>
#include "check.h"

int main(void)
{
    build_test(BUILD_AOC);
    Tree t = tree();
    int space = 0, inside = 1;
    for (int i = 0; i < t.items; i++) {
        space += t.item[i].age == 14;
        inside &= t.item[i].age < EE_AGES && t.item[i].place < t.places;
    }
    CHECK("The Art of Conquest has its own list", t.item == tt_aoc_item && t.places == TT_AOC_NPLACE);
    CHECK("with 15 ages, the Space Age among them", EE_AGES == 15 && space > 0 && inside);
    s_age = 13;
    techtree_key(0xcd);
    CHECK("the arrows reach the Space Age", s_age == 14);
    techtree_key(0xcd);
    CHECK("  and end there", s_age == 14);
    build_test(BUILD_EE);
    s_age = 13;
    techtree_key(0xcd);
    CHECK("Empire Earth ends with the Nano Age, with its own list", s_age == 13 && tree().item == tt_item);
    return g_failed;
}
