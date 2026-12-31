/* ------------------------------------------------------------------ 3.9.9: the game picker */
/* Every copy has its own launcher next to its game (Setup and eeplus_aoc.ps1 put it there) and its own settings.
   Each launcher writes its folder to HKCU\Software\EE Plus\Copies (one value for each kind_key); the picker reads
   them, with the copies Setup registered in Windows' Apps list and the folders next to them (The Art of Conquest
   sits beside Empire Earth). Picking another copy saves these settings and opens that copy's launcher in the
   same place; HKCU\Software\EE Plus "Last" is the copy picked last, which the shortcut opens next time. */
#define COPIES_KEY EEP_W(EEP_REG_KEY)
#define LAUNCHER_EXE EEP_W(EEP_LAUNCHER_EXE)
static const wchar_t *const kind_key[NK] = { L"EE", L"Steam", L"AoC", L"SteamAoC", L"NeoEE", L"NeoAoC", L"OneGame" };
static const wchar_t *const kind_name[NK] = { L"Empire Earth", L"Empire Earth", L"The Art of Conquest", L"The Art of Conquest", L"Empire Earth", L"The Art of Conquest", L"The one game" };
static const wchar_t *const kind_src[NK] = { EEP_W(EEP_EDITION_GOG), EEP_W(EEP_EDITION_STEAM), EEP_W(EEP_EDITION_GOG), EEP_W(EEP_EDITION_STEAM), L"NeoEE \x00b7 online", L"NeoEE", L"eight campaigns" };
static int is_aoc(int k) { return k == K_AOC || k == K_STEAMAOC || k == K_NEOAOC || k == K_ONE; }
static wchar_t g_cp[NK][MAX_PATH];  /* the folder of each copy found, or "" */
static int g_cp_ours[NK];             /* its launcher is there (EE+ installed) */
static int row_hidden(int r)
{
    static const char needs_menus[NROWS] = { [R_SCREEN] = 1, [R_HUD] = 1 };
    return g_aoc && needs_menus[r] && !screen_set(1, 100, NULL);    /* Setup gives The Art of Conquest its own menus */
}
static void reg_str(HKEY root, const wchar_t *key, const wchar_t *name, wchar_t *out, DWORD n, REGSAM extra)
{
    HKEY k;
    out[0] = 0;
    if (RegOpenKeyExW(root, key, 0, KEY_READ | extra, &k)) return;
    DWORD t = 0, sz = (n - 1) * sizeof(wchar_t);
    if (RegQueryValueExW(k, name, NULL, &t, (BYTE *)out, &sz) || (t != REG_SZ && t != REG_EXPAND_SZ)) out[0] = 0;
    else out[sz / sizeof(wchar_t) < n ? sz / sizeof(wchar_t) : n - 1] = 0;
    RegCloseKey(k);
}
/* Setup, its scripts and the launcher tell the copies apart in the same way: neoee.dll in the folder is NeoEE's, a
   folder below one named steamapps is Steam's, any other is GOG's or from a CD */
static int in_steam(const wchar_t *d)
{
    wchar_t t[MAX_PATH + 1];
    wfmt(t, MAX_PATH + 1, L"%s\\", d);
    for (wchar_t *c = t; *c; c++) *c = *c == L'/' ? L'\\' : towlower(*c);
    return wcsstr(t, L"\\steamapps\\") != NULL;
}
static int edition(int aoc, int neo, const wchar_t *d)
{
    if (neo) return aoc ? K_NEOAOC : K_NEO;
    if (in_steam(d)) return aoc ? K_STEAMAOC : K_STEAM;
    return aoc ? K_AOC : K_EE;
}
static int folder_kind(const wchar_t *d)
{
    wchar_t p[MAX_PATH];
    if (!d || !d[0]) return -1;
    wfmt(p, MAX_PATH, L"%s\\neoee.dll", d);
    int neo = exists(p);
    wfmt(p, MAX_PATH, L"%s\\Empire Earth.exe", d);
    if (exists(p)) return edition(0, neo, d);
    wfmt(p, MAX_PATH, L"%s\\EE-AOC.exe", d);
    if (!exists(p)) return -1;
    wfmt(p, MAX_PATH, L"%s\\" EEP_W(EEP_DIR) L"-onegame.txt", d);              /* 3.13.0: Setup's list of its files */
    return exists(p) ? K_ONE : edition(1, neo, d);
}
/* a game that was not found has a card too, except where another of its edition stands for it, and the one game */
static int card_when_missing(int k)
{
    if (k == K_STEAM || k == K_STEAMAOC || k == K_ONE) return 0;
    if (k == K_EE) return !g_cp[K_STEAM][0];
    return k != K_AOC || !g_cp[K_STEAMAOC][0];
}
/* the cards of the picker: the copies found, and one for each game that was not. The place of copy k among the n
   cards, or -1 */
static int copies_slot(int k, int *n)
{
    int at = -1;
    *n = 0;
    for (int i = 0; i < NK; i++) {
        if (!g_cp[i][0] && !card_when_missing(i)) continue;
        if (i == k) at = *n;
        ++*n;
    }
    return at;
}
/* Steam's and the GOG or CD copy keep their settings under the same registry key (the game's own). "Settings" is the
   copy that wrote them last: 1 when that was the other one, and this copy's size comes from its own screen.txt */
static int twin_settings(void)
{
    wchar_t v[32];
    if (g_kind != K_EE && g_kind != K_STEAM) return 0;
    reg_str(HKEY_CURRENT_USER, COPIES_KEY, L"Settings", v, 32, 0);
    return !_wcsicmp(v, kind_key[g_kind == K_EE ? K_STEAM : K_EE]);
}
static void twin_mine(void)
{
    HKEY k;
    if ((g_kind != K_EE && g_kind != K_STEAM) || RegCreateKeyExW(HKEY_CURRENT_USER, COPIES_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL)) return;
    reg_set_str(k, L"Settings", kind_key[g_kind]);
    RegCloseKey(k);
}
static void cp_offer(const wchar_t *d)
{
    int k = folder_kind(d);
    if (k < 0 || g_cp[k][0]) return;
    wcsncpy(g_cp[k], d, MAX_PATH - 1); g_cp[k][MAX_PATH - 1] = 0;
    size_t n = wcslen(g_cp[k]);
    while (n > 3 && g_cp[k][n - 1] == L'\\') g_cp[k][--n] = 0;
}
static void cp_neighbours(const wchar_t *d)
{
    static const wchar_t *const next[3] = { L"Empire Earth - The Art of Conquest", L"The Art of Conquest", L"Empire Earth" };
    wchar_t up[MAX_PATH], q[MAX_PATH];
    wcsncpy(up, d, MAX_PATH - 1); up[MAX_PATH - 1] = 0;
    wchar_t *s = wcsrchr(up, L'\\');
    if (!s || s == up) return;
    *s = 0;
    for (int i = 0; i < 3; i++) { wfmt(q, MAX_PATH, L"%s\\%s", up, next[i]); cp_offer(q); }
}
/* the list the launchers keep */
static void copies_saved(void)
{
    wchar_t v[MAX_PATH];
    HKEY k;
    for (int i = 0; i < NK; i++) {
        reg_str(HKEY_CURRENT_USER, COPIES_KEY L"\\Copies", kind_key[i], v, MAX_PATH, 0);
        cp_offer(v);                             /* (before 3.11 a Steam copy was listed as EE) */
    }
    if (RegCreateKeyExW(HKEY_CURRENT_USER, COPIES_KEY L"\\Copies", 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &k, NULL)) return;
    for (int i = 0; i < NK; i++) {                    /* each under its own name now */
        if (g_cp[i][0]) { reg_set_str(k, kind_key[i], g_cp[i]); continue; }
        reg_str(HKEY_CURRENT_USER, COPIES_KEY L"\\Copies", kind_key[i], v, MAX_PATH, 0);
        if (folder_kind(v) >= 0) RegDeleteValueW(k, kind_key[i]);
    }
    RegCloseKey(k);
}
/* the copies Setup installed into (Windows Settings > Apps): EEPlus, EEPlusSteam, EEPlusNeoEE, EEPlusAoC, EEPlusAoCSteam, EEPlusAoCNeoEE */
static void copies_installed(void)
{
    static const wchar_t uninstall[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
    static const wchar_t ours[] = EEP_W(EEP_UNINSTALL_ID);
    wchar_t v[MAX_PATH], id[64], key[160];
    HKEY k;
    LONG e = 0;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, uninstall, 0, KEY_READ | KEY_WOW64_32KEY, &k)) return;
    for (DWORD i = 0; !e || e == ERROR_MORE_DATA; i++) {
        DWORD n = 64;
        e = RegEnumKeyExW(k, i, id, &n, NULL, NULL, NULL, NULL);
        if (e || _wcsnicmp(id, ours, wcslen(ours))) continue;
        wfmt(key, 160, L"%s\\%s", uninstall, id);
        reg_str(HKEY_LOCAL_MACHINE, key, L"InstallLocation", v, MAX_PATH, KEY_WOW64_32KEY);
        cp_offer(v);
    }
    RegCloseKey(k);
}
/* NeoEE's usual folders */
static void copies_neo(void)
{
    static const wchar_t *const neo[4] = { L"%ProgramFiles(x86)%\\Neo Empire Earth\\Empire Earth", L"%ProgramFiles%\\Neo Empire Earth\\Empire Earth",
                                           L"C:\\Neo Empire Earth\\Empire Earth", L"D:\\Neo Empire Earth\\Empire Earth" };
    wchar_t v[MAX_PATH];
    for (int i = 0; i < 4 && !g_cp[K_NEO][0]; i++)
        if (ExpandEnvironmentStringsW(neo[i], v, MAX_PATH) && !wcschr(v, L'%')) cp_offer(v);
}
static void copies_scan(void)
{
    wchar_t v[MAX_PATH];
    memset(g_cp, 0, sizeof g_cp);
    wcsncpy(g_cp[g_kind], g_dir, MAX_PATH - 1);
    copies_saved();
    copies_installed();
    copies_neo();
    /* The Art of Conquest next to Empire Earth (and the other way round) */
    for (int i = 0; i < 2 * NK; i++) if (g_cp[i % NK][0]) cp_neighbours(g_cp[i % NK]);
    for (int i = 0; i < NK; i++) {
        wfmt(v, MAX_PATH, L"%s\\" LAUNCHER_EXE, g_cp[i]);
        g_cp_ours[i] = g_cp[i][0] && exists(v);
    }
    g_cp_ours[g_kind] = 1;
}
static void last_set(int kind)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, COPIES_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL)) return;
    RegSetValueExW(k, L"Last", 0, REG_SZ, (const BYTE *)kind_key[kind], (DWORD)((wcslen(kind_key[kind]) + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
}
static int last_get(void)
{
    wchar_t v[32];
    reg_str(HKEY_CURRENT_USER, COPIES_KEY, L"Last", v, 32, 0);
    for (int i = 0; i < NK; i++) if (!_wcsicmp(v, kind_key[i])) return i;
    return -1;
}
/* start the launcher of copy k (at x, y: where this window is), 1 when it started */
static int copies_open(int k, int at, int x, int y)
{
    wchar_t exe[MAX_PATH], cmd[MAX_PATH + 64];
    wfmt(exe, MAX_PATH, L"%s\\" LAUNCHER_EXE, g_cp[k]);
    if (at) wfmt(cmd, MAX_PATH + 64, L"\"%s\" --here --at %d %d", exe, x, y);
    else wfmt(cmd, MAX_PATH + 64, L"\"%s\" --here", exe);
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    AllowSetForegroundWindow(ASFW_ANY);
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, g_cp[k], &si, &pi)) return 0;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return 1;
}
static void copies_click(int k)
{
    if (k < 0 || k >= NK || k == g_kind || g_from_game) return;
    if (!g_cp[k][0]) {
        if (k == K_NEO) ShellExecuteW(g_wnd, L"open", L"https://www.neoee.net/", NULL, NULL, SW_SHOWNORMAL);
        return;
    }
    if (!g_cp_ours[k]) {
        wfmt(g_status, 256, EEP_W(EEP_NAME) L" is not installed in that copy yet: run " EEP_W(EEP_NAME) L" Setup, it installs into every copy.");
        InvalidateRect(g_wnd, NULL, FALSE);
        return;
    }
    if (!save_state()) return;                  /* this copy's settings are kept */
    RECT r;
    GetWindowRect(g_wnd, &r);
    if (!copies_open(k, 1, r.left, r.top)) {
        wfmt(g_status, 256, L"Could not open the launcher of that copy (error %lu).", GetLastError());
        InvalidateRect(g_wnd, NULL, FALSE);
        return;
    }
    last_set(k);
    DestroyWindow(g_wnd);
}
static const wchar_t *card_status(int k, int ours)
{
    if (!g_cp[k][0]) return L"not found";
    return !ours ? L"no " EEP_W(EEP_NAME) : EEP_W(EEP_NAME);
}
static void card_paint(int k, int narrow_card)
{
    float x, y, w, h;
    btn_rect(20 + k, &x, &y, &w, &h);
    int ours = g_cp[k][0] && g_cp_ours[k];
    const wchar_t *name = kind_name[k], *src = kind_src[k];
    if (narrow_card && is_aoc(k) && k != K_ONE) name += 4;               /* no "The" */
    if (narrow_card && k == K_NEO) src = L"NeoEE";
    Look l = frame();
    DWORD ink = look_button(&l, (Place){ x, y, w, h }, k == g_kind ? LOOK_ON : !g_cp[k][0] ? LOOK_OFF : g_hover_btn == 20 + k && !g_from_game ? LOOK_HOVER : LOOK_NORMAL);
    text(f_pillb, ink, x + 12, y + 7, w - 20, 20, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, name);
    text(f_small, ink, x + 12, y + 28, w - 24, 18, DT_LEFT | DT_SINGLELINE, src);
    text(f_small, ink, x + 12, y + 28, w - 24, 18, DT_RIGHT | DT_SINGLELINE, card_status(k, ours));
}
static void copies_paint(void)
{
    for (int k = 0; k < NK; k++) {
        int cards;
        if (copies_slot(k, &cards) >= 0) card_paint(k, cards > 4);
    }
}
static void copies_hint(int k, wchar_t *h, int n)
{
    int aoc = is_aoc(k);
    if (k == g_kind)
        wfmt(h, n, L"The copy these settings are for (%s, %s): Play starts it. Click another copy to switch - the "
                   L"settings of each copy are kept, and the desktop shortcut opens the copy you picked last.", kind_name[k], kind_src[k]);
    else if (g_from_game)
        wfmt(h, n, L"The game is waiting for these settings, so the copy can't be changed now. To play another copy, "
                   L"close this one and open the launcher from the desktop shortcut.");
    else if (!g_cp[k][0] && k == K_NEO)
        wfmt(h, n, L"NeoEE (neoee.net) brings back the game's online lobby, so players find each other without typing "
                   L"an IP address. Click to open its website; install it, then run " EEP_W(EEP_NAME) L" Setup again.");
    else if (!g_cp[k][0])
        wfmt(h, n, aoc ? L"The Art of Conquest was not found next to this Empire Earth. If it is somewhere else, run "
                   EEP_W(EEP_NAME) L" Setup and choose its folder." : L"This copy of Empire Earth was not found on this PC. If it is "
                   L"installed, run " EEP_W(EEP_NAME) L" Setup and choose its folder.");
    else if (!g_cp_ours[k])
        wfmt(h, n, L"Found in %s, without " EEP_W(EEP_NAME) L". Run " EEP_W(EEP_NAME) L" Setup again: it installs into every copy it finds.", g_cp[k]);
    else if (k == K_ONE)
        wfmt(h, n, L"Switch to the one game: Empire Earth's campaigns and The Art of Conquest's in one, under Campaigns. "
                   L"These settings are saved first.");
    else if (aoc)
        wfmt(h, n, L"Switch to The Art of Conquest (%s): it has " EEP_W(EEP_NAME) L"'s graphics, pages, wiki and match "
                   L"tools too. Play then starts EE-AOC.exe. These settings are saved first.", kind_src[k]);
    else
        wfmt(h, n, L"Switch to Empire Earth (%s), in %s. Its own settings open here; Play then starts that copy. "
                   L"These settings are saved first.", kind_src[k], g_cp[k]);
}
