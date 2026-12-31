/* start.inc - EE+ 3.13.0 (#130): the game is started and watched.
 *
 * A start that fails looked like nothing: the launcher closed and no game came. It now stays, hidden, until the game has
 * ended. A game that did not stay open is started once more, and after the second time one message says so. A game whose
 * window is gone but that still runs hangs (Exit Game can do that): it is ended. So is one whose window is still there
 * but that does not respond any more after Exit Game: the renderer says that the game is ending (exit_note.c), so a game
 * that is only busy loading is never taken for one. Never two games at a time.
 * A game started from its own shortcut has the launcher leave a watcher behind ("--watch <process>") for the hang.
 */
#include <tlhelp32.h>

#define EARLY_MS 15000      /* a game that ends sooner, by a fault, did not stay open */
#define QUICK_MS 5000       /* sooner than this nobody can have chosen Exit */
#define HANG_MS 15000       /* its window is gone this long (at the next start: it has none) and it still runs: it hangs */
#define CLOSE_MS 5000       /* for Windows to end it */

typedef struct { DWORD pid; int shown; } Shown;
static BOOL CALLBACK shown_one(HWND w, LPARAM lp)
{
    Shown *s = (Shown *)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid == s->pid && IsWindowVisible(w)) s->shown = 1;
    return !s->shown;
}
/* has this program a window on the screen (a minimized one counts)? */
static int has_window(DWORD pid)
{
    Shown s = { pid, 0 };
    EnumWindows(shown_one, (LPARAM)&s);
    return s.shown;
}
/* does a window of this program not respond (Windows says so after 5 seconds)? */
static BOOL CALLBACK hung_one(HWND w, LPARAM lp)
{
    Shown *s = (Shown *)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid == s->pid && IsWindowVisible(w) && IsHungAppWindow(w)) s->shown = 1;
    return !s->shown;
}
static int has_hung(DWORD pid)
{
    Shown s = { pid, 0 };
    EnumWindows(hung_one, (LPARAM)&s);
    return s.shown;
}
#ifndef GAME_HUNG
#define GAME_HUNG has_hung
#endif
#ifndef GAME_WINDOW                         /* the tests run without a display: they answer this themselves */
#define GAME_WINDOW has_window
#endif

/* wait for the game to end, at most ms, serving the hidden window's messages; 1 = it ended */
static int game_wait(HANDLE p, DWORD ms)
{
    DWORD t0 = GetTickCount();
    for (DWORD gone; (gone = GetTickCount() - t0) < ms; ) {
        if (MsgWaitForMultipleObjects(1, &p, FALSE, ms - gone, QS_ALLINPUT) != WAIT_OBJECT_0 + 1) break;
        MSG m;
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    return WaitForSingleObject(p, 0) == WAIT_OBJECT_0;
}

/* until the game is gone; 0 when it did not stay open. One that hangs without its window, or after Exit, is ended here. */
static int watch_game(HANDLE p)
{
    DWORD pid = GetProcessId(p), t0 = GetTickCount(), lost = 0, stuck = 0, code = 0;
    int shown = 0;
    wchar_t name[64];
    HANDLE ending = NULL;                                 /* set while the game is ending (exit_note.c) */
    wfmt(name, 64, L"Local\\%s-exit-%lu", EEP_W(EEP_DIR), pid);
    while (!game_wait(p, 250)) {
        if (!ending) ending = OpenEventW(SYNCHRONIZE, FALSE, name);
        if (!ending || WaitForSingleObject(ending, 0) != WAIT_OBJECT_0 || !GAME_HUNG(pid)) stuck = 0;
        else if (!stuck) stuck = GetTickCount();
        else if (GetTickCount() - stuck >= HANG_MS && TerminateProcess(p, 1)) { CloseHandle(ending); game_wait(p, CLOSE_MS); return 1; }
        if (GAME_WINDOW(pid)) { shown = 1; lost = 0; }
        else if (shown) {
            if (!lost) lost = GetTickCount();
            else if (GetTickCount() - lost >= HANG_MS && TerminateProcess(p, 1)) { if (ending) CloseHandle(ending); game_wait(p, CLOSE_MS); return 1; }
        }
    }
    if (ending) CloseHandle(ending);
    DWORD lived = GetTickCount() - t0;
    GetExitCodeProcess(p, &code);
    return !(lived < EARLY_MS && (code || lived < QUICK_MS));
}

/* the game of this folder, if it runs: its handle, or NULL */
static HANDLE game_running(const wchar_t *exe)
{
    HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0), found = NULL;
    if (list == INVALID_HANDLE_VALUE) return NULL;
    const wchar_t *name = wcsrchr(exe, L'\\') + 1;
    PROCESSENTRY32W e = { .dwSize = sizeof e };
    for (BOOL more = Process32FirstW(list, &e); more && !found; more = Process32NextW(list, &e)) {
        if (_wcsicmp(e.szExeFile, name)) continue;
        /* a game that runs with more rights than ours can be seen, not ended */
        HANDLE p = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE, FALSE, e.th32ProcessID);
        if (!p) p = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID);
        if (!p) continue;
        wchar_t path_of[MAX_PATH];
        DWORD n = MAX_PATH;
        if (WaitForSingleObject(p, 0) == WAIT_TIMEOUT && QueryFullProcessImageNameW(p, 0, path_of, &n) && !_wcsicmp(path_of, exe)) found = p;
        else CloseHandle(p);
    }
    CloseHandle(list);
    return found;
}

static void game_exe(wchar_t *exe) { path(exe, g_aoc ? L"EE-AOC.exe" : L"Empire Earth.exe"); }          /* 3.9.9 */

/* 1 when no earlier game is in the way. One that still runs without a window is left over: it gets the time a slow one
   needs, then it is ended. */
static int old_game_gone(void)
{
    wchar_t exe[MAX_PATH];
    game_exe(exe);
    HANDLE old = game_running(exe);
    if (!old) return 1;
    DWORD t0 = GetTickCount(), pid = GetProcessId(old);
    int gone = 0, open = 0;
    while (!(gone = game_wait(old, 250)) && !(open = GAME_WINDOW(pid)) && GetTickCount() - t0 < HANG_MS) { }
    if (!gone && !open) gone = TerminateProcess(old, 1) && game_wait(old, CLOSE_MS);
    CloseHandle(old);
    if (!gone) MessageBoxW(g_wnd, open ? L"The game is already running." :
                           L"An earlier game is still running and will not close. Restart the PC, then press Play again.", APP, MB_ICONINFORMATION);
    return gone;
}

static HANDLE start_game(void)
{
    SetEnvironmentVariableW(EEP_W(EEP_LAUNCHED_ENV), L"1");                 /* so the game does not open us again */
    wchar_t exe[MAX_PATH], cmd[MAX_PATH + 4];
    game_exe(exe);
    last_set(g_kind);
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    wfmt(cmd, MAX_PATH + 4, L"\"%s\"", exe);
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, g_dir, &si, &pi)) {
        wchar_t m[400];
        wfmt(m, 400, L"Could not start the game (error %lu):\n%s", GetLastError(), exe);
        MessageBoxW(g_wnd, m, APP, MB_ICONERROR);
        return NULL;
    }
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

/* start the game and see it through; 1 when it ran (the launcher can go), 0 when the player needs the launcher again */
static int run_game(void)
{
    wchar_t exe[MAX_PATH];
    game_exe(exe);
    for (int try = 0; try < 2; try++) {
        const int marked = g_aoc && big_before(g_dir, exe);            /* #109: The Art of Conquest gets 4 GB */
        HANDLE p = start_game();
        if (!p) { if (marked) big_undo(g_dir, exe); break; }
        if (g_wnd) ShowWindow(g_wnd, SW_HIDE);                              /* out of the way while the game runs */
        int ran = watch_game(p);
        CloseHandle(p);
        if (g_aoc) big_after(g_dir, exe, marked, ran);
        if (ran) return 1;
        HANDLE other = game_running(exe);              /* it handed over to another process of its own: watch that */
        if (other) { watch_game(other); CloseHandle(other); return 1; }
        if (try) {
            if (g_aoc) big_not_the_reason(g_dir);
            if (g_wnd) ShowWindow(g_wnd, SW_SHOW);
            MessageBoxW(g_wnd, L"The game closed right after it started, also at the second try.\n\nPick another Renderer "
                        L"and press Play again, or click \"Report a problem\".", APP, MB_ICONWARNING);
        }
    }
    if (g_wnd) ShowWindow(g_wnd, SW_SHOW);
    return 0;
}

/* the launcher goes and the game stays: a second one, without a window, watches it */
static void leave_watcher(DWORD game)
{
    wchar_t self[MAX_PATH], cmd[MAX_PATH + 64];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    wfmt(cmd, MAX_PATH + 64, L"\"%s\" --watch %lu", self, game);
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (CreateProcessW(self, cmd, NULL, NULL, FALSE, 0, NULL, g_dir, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
}
static void watch_only(DWORD game)
{
    HANDLE p = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE, FALSE, game);
    if (p) { watch_game(p); CloseHandle(p); }
}
