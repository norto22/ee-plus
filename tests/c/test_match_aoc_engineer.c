/* engineer.c in The Art of Conquest: its tech tree nodes have a field more, and it has the Space Age; one changed
   byte at the tree's finder turns the Engineer off. */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
#include "../../src/renderer/engineer.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static BYTE t_node[3][0x24], t_rec[3][0x80];
static unsigned char *__attribute__((thiscall)) t_find(void *tree, int tech) { return t_node[tech == 10016 ? 0 : tech == 10011 ? 1 : 2]; }
static void program(void)
{
    aoc_put(0x4018a4, "56 8b 74 24 08 85 f6 5e e9");                  /* the finder's first bytes, then on to the test's */
    aoc_dw(0x4018ad, (DWORD)(UINT_PTR)t_find - A(0x4018b1));
    for (int i = 0; i < 3; i++) {
        memset(t_node[i], 0, sizeof t_node[i]);
        *(DWORD *)t_node[i] = A(0x846150); *(BYTE **)(t_node[i] + 8) = t_rec[i];
        t_node[i][0x22] = 1; *(int *)(t_node[i] + 0x18) = i == 0 ? 11 : 15;
        t_node[i][0x1e] = 1;                                          /* Empire Earth's place for it: not to be touched */
    }
    *(int *)(t_rec[2] + 0x2c) = 150; *(int *)(t_rec[2] + 0x34) = 0; *(int *)(t_rec[2] + 0x58) = 12000;
}

int main(void)
{
    DllMain(GetModuleHandleW(NULL), DLL_PROCESS_ATTACH, NULL);
    CHECK("made-up program", aoc_image());
    program();
    CHECK("the tree's finder is found", eng_available());
    eng_start(1);
    CHECK("its own field says: not only in scenarios", !t_node[0][0x22] && !t_node[1][0x22] && !t_node[2][0x22] && t_node[0][0x1e] == 1);
    CHECK("up to the Space Age", *(int *)(t_node[0] + 0x18) == 15);
    eng_end();
    CHECK("and back", t_node[0][0x22] == 1 && *(int *)(t_node[0] + 0x18) == 11);
    program(); s_available = -1;
    aoc_flip(0x4018a5);
    eng_start(1);
    CHECK("another byte at the finder: off, nothing written", !eng_available() && !eng_on() && t_node[0][0x22] == 1);
    build_test(-1);
    return g_failed;
}
