/* music.c - EE+ 3.13.0: no crash when a match is loaded or restarted with the music on.
 *
 * The game's music thread (Low-Level Engine.dll, SEConductor::EventHandler) asks DirectMusic for a notification:
 *
 *     hr = performance->GetNotificationPMsg(&msg);
 *     if (FAILED(hr) || !msg) wait again;          ... else handle msg, then performance->FreePMsg(msg);
 *
 * "Nothing there" is S_FALSE, which is no failure, and msg still holds the message of the call before (Wine leaves it
 * as it is). That message is handled and freed a second time. Each free releases the references the message holds, one
 * of them on the performance itself, so the performance is destroyed while the game goes on calling it: PlaySegment
 * or Stop then jumps into freed memory. Seen with a log of every call: GetNotificationPMsg -> S_FALSE, the same pointer,
 * Release -> 0.
 *
 * The fix is one byte: go on only when the call said S_OK (jl becomes jnz). That is what the interface says, so it is
 * right on Windows too: with S_OK there is a message, with anything else there is none. With the music off the thread
 * never starts and the byte is never run. Both games have this code; it is found by the function's exported name. */
#define WIN32_LEAN_AND_MEAN
#include "d3d11_backend.h"
#include "music.h"

#define THREAD_NAME "?EventHandler@SEConductor@@CAKPAX@Z"
#define SCAN 0x140                          /* the place is 0x86 into the function */

/* call [ecx+0x54] (GetNotificationPMsg); test eax,eax; jl/jnz xx; cmp [ebp-4],ebx; je */
static int is_place(const BYTE *p)
{
    static const BYTE before[5] = { 0xff, 0x51, 0x54, 0x85, 0xc0 }, after[4] = { 0x39, 0x5d, 0xfc, 0x74 };
    return !memcmp(p, before, sizeof before) && (p[5] == 0x7c || p[5] == 0x75) && !memcmp(p + 7, after, sizeof after);
}
/* the jump in the thread's function, or NULL if the code is not there exactly once */
static BYTE *jump_in(BYTE *fn)
{
    BYTE *found = NULL;
    if (!ee_readable(fn, SCAN)) return NULL;
    for (int i = 0; i + 11 <= SCAN; i++) {
        if (!is_place(fn + i)) continue;
        if (found) return NULL;
        found = fn + i + 5;
    }
    return found;
}
/* 1: the thread now goes on only with S_OK; 0: other code, nothing changed */
static int music_patch(BYTE *fn)
{
    DWORD old;
    if (ee_readable(fn, 5) && fn[0] == 0xe9) fn += 5 + *(const LONG *)(fn + 1);    /* the linker's jump to it */
    BYTE *at = jump_in(fn);
    if (!at || !VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old)) return 0;
    *at = 0x75;
    VirtualProtect(at, 1, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, 1);
    return 1;
}
void music_fix(void)
{
    HMODULE engine = GetModuleHandleA("Low-Level Engine.dll");
    BYTE *fn = engine ? (BYTE *)(UINT_PTR)GetProcAddress(engine, THREAD_NAME) : NULL;
    ee_log(fn && music_patch(fn) ? "music: a notification is handled and freed once" : "music: left as it is (another game build)");
}
