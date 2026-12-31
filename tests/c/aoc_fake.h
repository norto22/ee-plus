/* The Art of Conquest's program made up for a test. Included before the file under test: there AT() gives a place in
   a made-up image that stands for the program's, so A(0x5434c1) is that program's address 0x5434c1. */
#ifndef EEP_AOC_FAKE_H
#define EEP_AOC_FAKE_H
#include <stdlib.h>
#include <string.h>
#include "../../src/renderer/build.h"

static BYTE *t_image;                   /* stands for 0x400000 .. 0x990000 */
static DWORD A(DWORD aoc) { return (DWORD)(UINT_PTR)t_image + (aoc - 0x400000); }
static DWORD t_build_at(DWORD ee) { DWORD at = build_at(ee); return at ? A(at) : 0; }
#define build_at t_build_at

static int aoc_image(void)
{
    build_test(BUILD_AOC);
    t_image = VirtualAlloc(NULL, 0x590000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    return t_image != NULL;
}
/* bytes as they are read in the program: "a3 e4 19 93 00" */
static void aoc_put(DWORD aoc, const char *hex)
{
    BYTE *to = (BYTE *)(UINT_PTR)A(aoc);
    for (char *end; *hex; hex = end) {
        unsigned long v = strtoul(hex, &end, 16);
        if (end == hex) return;
        *to++ = (BYTE)v;
    }
}
static void aoc_dw(DWORD aoc, DWORD v) { memcpy((void *)(UINT_PTR)A(aoc), &v, 4); }
static DWORD aoc_read(DWORD aoc) { DWORD v; memcpy(&v, (const void *)(UINT_PTR)A(aoc), 4); return v; }
static void aoc_flip(DWORD aoc) { *(BYTE *)(UINT_PTR)A(aoc) ^= 0xff; }
#endif
