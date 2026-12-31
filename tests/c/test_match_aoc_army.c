/* The army commands in The Art of Conquest: the game's functions and tables are found at their places; a changed byte
   in a function turns the commands off, one in the save's instruction only Hold Fire. */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
#include "../../src/renderer/army_game.c"
#include "../../src/renderer/army_hooks.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

/* the unit panel's four reads of a unit's stance */
static const DWORD t_panel[] = { 0x66833a, 0x66838b, 0x6683d7, 0x668420 };

static void program(void)
{
    aoc_put(0x4032a6, "8b c1 8a 4c 24 04");                /* the message's constructor */
    aoc_put(0x65adcd, "55 8b ec 8a 45 0b");                /* "select these units" */
    aoc_put(0x54804f, "8b 44 24 04 c1 e8");                /* a unit by its ID */
    aoc_put(0x69d178, "ff 25");                            /* operator new */
    aoc_dw(0x838d5c + 40, A(0x4c281c));                    /* slot 10 of the two order tables */
    aoc_dw(0x838f18 + 40, A(0x4bb869));
    aoc_put(0x5f4f9f, "8b 8f 08 02 00 00");                /* a save's "mov ecx,[edi+208h]" */
    for (int i = 0; i < 3; i++) aoc_put(t_panel[i], "8b 85 08 02 00 00");     /* "mov eax,[ebp+208h]" */
    aoc_put(t_panel[3], "8b ad 08 02 00 00");                                 /* "mov ebp,[ebp+208h]" */
    aoc_dw(0x838dd4, A(0x403350));                         /* the right click's table entry */
    aoc_dw(0x83d054 + 24, A(0x69d43c));                    /* the message server's two "send" */
    aoc_dw(0x83e384 + 24, A(0x69d622));
}

int main(void)
{
    DllMain(GetModuleHandleW(NULL), DLL_PROCESS_ATTACH, NULL);
    CHECK("made-up program", aoc_image());
    program();
    CHECK("the game's functions and tables are found", build_matches());
    aoc_flip(0x65adce);
    CHECK("one other byte: the commands are off", !build_matches());
    aoc_flip(0x65adce);

    for (int i = 0; i < 4; i++) {
        aoc_flip(t_panel[i] + 1);
        CHECK("another byte in one of the panel's places: Hold Fire is off", !hook_stance());
        CHECK("  and neither the save nor the panel is changed", *(BYTE *)(UINT_PTR)A(0x5f4f9f) == 0x8b && *(BYTE *)(UINT_PTR)A(t_panel[(i + 1) % 4]) == 0x8b);
        aoc_flip(t_panel[i] + 1);
    }
    CHECK("the panel's places and the save are found", hook_stance());
    int called = *(BYTE *)(UINT_PTR)A(0x5f4f9f) == 0xe8;
    for (int i = 0; i < 4; i++) called &= *(BYTE *)(UINT_PTR)A(t_panel[i]) == 0xe8;
    CHECK("all five call EE+", called);
    program();

    static BYTE entry[0x40], type[0x600];
    *(BYTE **)(entry + 0x2c) = type;
    *(int *)(type + EE_TYPE_ID) = ARMY_AOC_FIRST + 2;      /* one of its own archers */
    CHECK("a unit only The Art of Conquest has is army", ar_is_army(entry));
    *(int *)(type + EE_TYPE_ID) = ARMY_AOC_FIRST + 1;
    CHECK("  a building of its own is not", !ar_is_army(entry));

    aoc_flip(0x5f4fa0);
    ar_install();
    CHECK("another byte in the save: Hold Fire is off, the orders are not", !ar_can_hold && ar_can_target);
    CHECK("the save is left as it was", *(BYTE *)(UINT_PTR)A(0x5f4f9f) == 0x8b);
    CHECK("the right click and both sends are hooked", aoc_read(0x838dd4) == (DWORD)right_hook &&
          aoc_read(0x83d054 + 24) == (DWORD)send_hook1 && aoc_read(0x83e384 + 24) == (DWORD)send_hook2);
    build_test(-1);
    return g_failed;
}
