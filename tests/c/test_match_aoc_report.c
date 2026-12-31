/* graphs.c in The Art of Conquest: its places are found, one changed byte turns the report off, and its 15th age. */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
static IMAGE_NT_HEADERS32 t_nt;
static struct { IMAGE_DOS_HEADER dos; } t_dos;
static HMODULE t_module(const char *name);
#define GetModuleHandleA t_module
#include "../../src/renderer/graphs.c"
#undef GetModuleHandleA
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
static HMODULE t_module(const char *name) { return name ? GetModuleHandleA(name) : (HMODULE)(void *)&t_dos; }

static void places(void)
{
    aoc_put(0x55263d, "d9 05"); aoc_dw(0x55263f, A(0x930e00));
    aoc_dw(0x84b034, A(0x5e3d6f)); aoc_dw(0x84b020, A(0x5e5711)); aoc_dw(0x84b6d8, A(0x5e3a88));
    aoc_dw(0x5e5d15, 0x0378c069);
    aoc_put(0x5e3a88, "55 8b ec 83 ec 7c");
}

int main(void)
{
    DllMain(GetModuleHandleW(NULL), DLL_PROCESS_ATTACH, NULL);
    CHECK("The Art of Conquest's addresses can be made up", aoc_image());
    t_dos.dos.e_lfanew = (LONG)((BYTE *)&t_nt - (BYTE *)&t_dos);
    t_nt.OptionalHeader.ImageBase = 0x400000;
    t_nt.OptionalHeader.SizeOfImage = 0x67b000;
    places();
    aoc_flip(0x84b020);
    CHECK("another function at the statistics' close: no report", !check_build() && aoc_read(0x84b034) == A(0x5e3d6f));
    aoc_flip(0x84b020);
    s_ok = -1;
    CHECK("with the byte back: on", check_build());
    graphs_init();
    CHECK("its three events are watched", aoc_read(0x84b034) != A(0x5e3d6f) && aoc_read(0x84b020) != A(0x5e5711) && aoc_read(0x84b6d8) != A(0x5e3a88));
    s_start_age = 1;
    CHECK("the Space Age is the 15th", age_of(14) == 15 && !wcscmp(AGEFULL[age_of(20)], L"Space Age"));
    return g_failed;
}
