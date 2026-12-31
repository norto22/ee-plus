/* The music thread's double free (music.c, included as it is) on a copy of the game's instructions. The copy is also
   run, against a performance that answers as DirectMusic does when nothing is there: S_FALSE, the pointer unchanged. */
#include "../../src/renderer/music.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

/* the game's instructions from the call to the free, between a prologue and an epilogue of our own:
   int __cdecl run(void *performance, void *message_left_from_before) -> how often the message is handled */
static const BYTE CODE[] = {
    0x55, 0x8b, 0xec, 0x83, 0xec, 0x10, 0x53, 0x56, 0x33, 0xdb,       /* push ebp ... xor ebx,ebx */
    0x8b, 0x45, 0x08,                                                 /* mov eax,[ebp+8]     the performance */
    0x8b, 0x55, 0x0c, 0x89, 0x55, 0xfc,                               /* msg = the old message */
    0x8b, 0x08, 0x8d, 0x55, 0xfc, 0x52, 0x50,                         /* mov ecx,[eax]; push &msg; push eax */
    0xff, 0x51, 0x54, 0x85, 0xc0, 0x7c, 0x0c,                         /* call [ecx+0x54]; test eax,eax; jl none */
    0x39, 0x5d, 0xfc, 0x74, 0x07,                                     /* cmp [ebp-4],ebx; je none */
    0xb8, 0x01, 0x00, 0x00, 0x00, 0xeb, 0x02,                         /* handled once; jmp out */
    0x33, 0xc0,                                                       /* none: xor eax,eax */
    0x5e, 0x5b, 0xc9, 0xc3,
};
static long s_answer;
static void *s_given;
static long __stdcall next_message(void *self, void **out)
{
    (void)self;
    if (s_answer == 0) *out = s_given;                                /* S_OK: a message; else the pointer stays */
    return s_answer;
}
static void *s_table[32], *s_performance[1] = { s_table };
static BYTE *s_copy;
static int run(long answer, void *left)
{
    s_answer = answer;
    return ((int (__cdecl *)(void *, void *))s_copy)(s_performance, left);
}
static BYTE *fresh(void)
{
    memset(s_copy, 0xcc, 0x1000);
    memcpy(s_copy, CODE, sizeof CODE);
    return s_copy;
}

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);         /* the log's lock, as in the game */
    setvbuf(stdout, NULL, _IONBF, 0);
    int message;
    s_table[0x54 / 4] = (void *)next_message;
    s_given = &message;
    s_copy = VirtualAlloc(NULL, 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    fresh();
    CHECK("as the game has it: a message is handled", run(0, NULL) == 1);
    CHECK("  and with nothing there the old one is handled again (the fault)", run(1, &message) == 1);
    CHECK("the place is found and changed", music_patch(s_copy) == 1);
    CHECK("then a message is still handled", run(0, NULL) == 1);
    CHECK("  nothing there: the old one is left alone", run(1, &message) == 0);
    CHECK("  a failure: left alone, as before", run(0x80004005L, &message) == 0);
    CHECK("patching again is harmless", music_patch(s_copy) == 1 && run(1, &message) == 0);

    fresh();
    BYTE jump[5] = { 0xe9 };
    *(LONG *)(jump + 1) = (LONG)(s_copy - (s_copy + 0x800 + 5));
    memcpy(s_copy + 0x800, jump, 5);
    CHECK("the linker's jump to the function is followed", music_patch(s_copy + 0x800) == 1 && run(1, &message) == 0);

    BYTE *p = fresh();
    p[28] = 0x50;                                                     /* another method of the performance */
    CHECK("other code: nothing is changed", music_patch(p) == 0 && p[31] == 0x7c);
    p = fresh();
    memcpy(p + 0x80, CODE + 26, 11);
    CHECK("the code twice: nothing is changed", music_patch(p) == 0 && p[31] == 0x7c && p[0x85] == 0x7c);
    CHECK("an address that cannot be read: nothing", music_patch((BYTE *)16) == 0);
    music_fix();                                                      /* no engine here: one line in the log, no fault */
    return g_failed;
}
