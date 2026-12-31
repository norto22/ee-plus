/* computer_war.c in The Art of Conquest: its calls are found and changed; one changed byte leaves them all. */
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
#include "../../src/renderer/computer_war.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

/* where the program calls, and whom */
static const DWORD CALLS[11][2] = {
    { 0x4751c8, 0x47219a }, { 0x472a1d, 0x451bb9 }, { 0x472604, 0x451bb9 }, { 0x473e43, 0x481e30 }, { 0x4741b3, 0x481e30 },
    { 0x475976, 0x481e30 }, { 0x477cc3, 0x481e30 }, { 0x477dc9, 0x481e30 }, { 0x47830b, 0x481e30 }, { 0x478906, 0x481e30 },
    { 0x47b649, 0x481e30 },
};
static void program(void)
{
    for (int i = 0; i < 11; i++) {
        aoc_put(CALLS[i][0], "e8");
        aoc_dw(CALLS[i][0] + 1, CALLS[i][1] - (CALLS[i][0] + 5));
    }
}
static int changed(void)
{
    int n = 0;
    for (int i = 0; i < 11; i++) n += aoc_read(CALLS[i][0] + 1) != CALLS[i][1] - (CALLS[i][0] + 5);
    return n;
}

int main(void)
{
    DllMain(GetModuleHandleW(NULL), DLL_PROCESS_ATTACH, NULL);
    CHECK("made-up program", aoc_image());
    program();
    cp_war_hooks();
    CHECK("the attack, its two orders and all eight strikes are found", changed() == 11);
    program(); s_hooked = 0;
    int half = 0;
    for (int i = 0; i < 11; i++) {
        program(); s_hooked = 0;
        aoc_flip(CALLS[i][0]);
        cp_war_hooks();
        aoc_flip(CALLS[i][0]);
        half += changed();
    }
    CHECK("another byte at any one of the eleven calls: all of them stay the game's", !half);
    build_test(-1);
    return g_failed;
}
