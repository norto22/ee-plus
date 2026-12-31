/* net.c in The Art of Conquest: the three events that tell single player from a network game, and the data check
   number at the game's start. One changed byte turns off only the part that reads it. */
#define CINTERFACE
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
static IMAGE_NT_HEADERS32 t_nt;
static struct { IMAGE_DOS_HEADER dos; } t_dos;
static HMODULE t_module(const char *name);
#define GetModuleHandleA t_module
#include "../../src/renderer/net.c"
#undef GetModuleHandleA
#include "../../src/renderer/limits.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
/* the program's header, as the game's: at 0x400000 and large */
static HMODULE t_module(const char *name) { return name ? GetModuleHandleA(name) : (HMODULE)(void *)&t_dos; }

#define SLOTS_OK() (mode_places(slot, fn) && watch_modes(slot, fn))
static void tables(void)
{
    aoc_dw(0x846ab8, A(0x5df9e8)); aoc_dw(0x838c1c, A(0x5df1cc)); aoc_dw(0x838c30, A(0x5df874));
}
static void number_code(void)
{
    aoc_put(0x5434c1, "a3 00 00 00 00 c3");
    aoc_dw(0x5434c2, A(0x9319e4));
    aoc_dw(0x9319e4, 0);
}
/* the game's "mov [number], eax" as a function: what lands where the number is kept */
static DWORD made(DWORD raw)
{
    DWORD left;
    __asm__ volatile("call *%1" : "=a"(left) : "r"((void *)(UINT_PTR)A(0x5434c1)), "a"(raw) : "ecx", "edx", "memory", "cc");
    (void)left;
    return aoc_read(0x9319e4);
}

int main(void)
{
    char t[MAX_PATH], p[MAX_PATH];
    DllMain(GetModuleHandleW(NULL), DLL_PROCESS_ATTACH, NULL);
    CHECK("The Art of Conquest's addresses can be made up", aoc_image());
    t_dos.dos.e_lfanew = (LONG)((BYTE *)&t_nt - (BYTE *)&t_dos);
    t_nt.OptionalHeader.ImageBase = 0x400000;
    t_nt.OptionalHeader.SizeOfImage = 0x5fe000;
    GetTempPathA(sizeof t, t);
    snprintf(g_dir, sizeof g_dir, "%seep_test_aocnet_%lu", t, GetCurrentProcessId());
    CreateDirectoryA(g_dir, NULL);
    snprintf(p, sizeof p, "%s\\Data", g_dir); CreateDirectoryA(p, NULL);
    snprintf(p, sizeof p, "%s\\Data\\Db", g_dir); CreateDirectoryA(p, NULL);
    snprintf(p, sizeof p, "%s\\Data\\Db\\dbuiforms.dat", g_dir);
    FILE *f = fopen(p, "wb");
    if (f) { fwrite("\x01\x02\x04", 1, 3, f); fclose(f); }

    DWORD slot[3], fn[3];
    tables();
    aoc_dw(0x838c30, A(0x5df875));
    CHECK("another function in one entry: none of the three is taken", !SLOTS_OK() && aoc_read(0x846ab8) == A(0x5df9e8));
    tables();
    CHECK("single player, host and join are found and watched", SLOTS_OK() && aoc_read(0x846ab8) != A(0x5df9e8) && aoc_read(0x838c30) != A(0x5df874));

    number_code();
    aoc_flip(0x5434c2);
    net_early();
    CHECK("another byte where the number is made: left alone", !cs_build_ok() && *(BYTE *)(UINT_PTR)A(0x5434c1) == 0xa3 && !net_can_mark());
    aoc_flip(0x5434c2);
    CHECK("the number can be marked again with the byte back", net_can_mark());
    eep_cs_delta = 7; eep_cs_place = A(0x9319e4);
    *(BYTE *)(UINT_PTR)A(0x5434c1) = 0xe8;
    CHECK("a call that is not EE+'s own is another program's: no mark", !net_can_mark());
    aoc_dw(0x5434c2, (DWORD)(UINT_PTR)cs_stub - A(0x5434c6));
    CHECK("  EE+'s own is known", net_can_mark());
    CHECK("the game's own instruction puts the number there, less EE+'s menu files", made(1000) == 993 && eep_cs_hits == 1);
    build_test(-1);
    DeleteFileA(p);
    return g_failed;
}
