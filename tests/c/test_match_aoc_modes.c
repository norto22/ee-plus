/* gamemodes.c in The Art of Conquest: the setup screen's events and Regicide's two ways to resign are found; one
   changed byte turns off only the part that reads it. */
#define CINTERFACE
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
#include "../../src/renderer/gamemodes.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static void program(void)
{
    aoc_dw(0x8466fc, A(0x5da6b3)); aoc_dw(0x846710, A(0x5da4db));                 /* Start, Cancel */
    aoc_put(0x5e0e7f, "6a 10 e8"); aoc_put(0x5e0e8d, "e8"); aoc_put(0x5e0e96, "8b"); aoc_dw(0x5e0e98, A(0x9319c8));
    aoc_put(0x5e0eb5, "8b");
    aoc_put(0x4c4512, "ff b6 5c 04 00 00 8b cf 6a 00 e8 d1 4c 07 00 6a 02 8b ce e8 32 6a 0a 00");
    aoc_put(0x4c4505, "80");
}

int main(void)
{
    DllMain(GetModuleHandleW(NULL), DLL_PROCESS_ATTACH, NULL);
    CHECK("made-up program", aoc_image());
    program();
    modes_ui_init();
    CHECK("the setup screen's Start and Cancel are watched", s_ui && aoc_read(0x8466fc) != A(0x5da6b3) && aoc_read(0x846710) != A(0x5da4db));
    CHECK("Regicide: the resign message and the computer player's steps are found", resign_ok() && resign_steps_ok());

    program(); s_resign = s_steps = -1;
    aoc_flip(0x5e0eb5);
    CHECK("another byte in the resign message: that is off, the computer player's steps are not", !resign_ok() && resign_steps_ok());
    program(); s_resign = s_steps = -1;
    aoc_flip(0x4c4505);
    CHECK("another byte in the steps: those are off, this player's resign is not", resign_ok() && !resign_steps_ok());

    program(); s_ui = 0;
    aoc_dw(0x846710, A(0x5da4dc));
    modes_ui_init();
    CHECK("another Cancel in the table: the setup screen is not used", !s_ui && aoc_read(0x846710) == A(0x5da4dc));
    build_test(-1);
    return g_failed;
}
