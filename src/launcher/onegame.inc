/* onegame.inc - EE+ 3.13.0 (#104): the one game, The Art of Conquest with Empire Earth's campaigns (Setup makes it).
 *
 * EE-AOC.exe finds Empire Earth's data through two values of Empire Earth's own key: the drive ("C:") and the folder
 * without the drive, with a backslash at both ends; it joins them and "data\". They are set only while the one game
 * runs. What was there is kept in the launcher's own key and put back afterwards, or at the launcher's next start after
 * a crash, and only where the value is still the one written here. */
#define ONE_GAME_KEY L"Software\\SSSI\\Empire Earth"
#define ONE_SAVED_KEY EEP_W(EEP_REG_KEY) L"\\OneGame"
static const wchar_t *const one_names[2] = { L"Installed From Volume", L"Installed From Directory" };
static const wchar_t *const one_old[2] = { L"Volume", L"Directory" };
static const wchar_t *const one_set_to[2] = { L"SetVolume", L"SetDirectory" };

/* a string value; 0 when it is not there */
static int one_read(HKEY k, const wchar_t *name, wchar_t *out)
{
    DWORD t = 0, n = (MAX_PATH - 1) * sizeof(wchar_t);
    memset(out, 0, MAX_PATH * sizeof(wchar_t));
    return !RegQueryValueExW(k, name, NULL, &t, (BYTE *)out, &n) && (t == REG_SZ || t == REG_EXPAND_SZ);
}
/* is there no such value? Only then may it be noted as "none" and removed afterwards */
static int one_none(HKEY k, const wchar_t *name) { return RegQueryValueExW(k, name, NULL, NULL, NULL, NULL) == ERROR_FILE_NOT_FOUND; }
/* the old value back, or none, where the game's key still holds what was written there; 0: that failed */
static int one_put_back(HKEY game, HKEY saved, int i)
{
    wchar_t now[MAX_PATH], ours[MAX_PATH], old[MAX_PATH];
    if (one_none(saved, one_set_to[i]) || one_none(game, one_names[i])) return 1;             /* nothing was written there */
    if (!one_read(saved, one_set_to[i], ours)) return 0;
    if (!one_read(game, one_names[i], now) || wcscmp(now, ours)) return 1;                    /* another program's by now */
    if (one_read(saved, one_old[i], old)) return reg_set_str(game, one_names[i], old);
    return one_none(saved, one_old[i]) && !RegDeleteValueW(game, one_names[i]);
}
/* does the one game whose values are written still run? They stay as long as it does. */
static int one_running(HKEY saved)
{
    wchar_t volume[MAX_PATH], folder[MAX_PATH], exe[2 * MAX_PATH];
    if (!one_read(saved, one_set_to[0], volume) || !one_read(saved, one_set_to[1], folder)) return 0;
    wfmt(exe, 2 * MAX_PATH, L"%s%s..\\EE-AOC.exe", volume, folder);
    wchar_t full[MAX_PATH];
    if (!GetFullPathNameW(exe, MAX_PATH, full, NULL)) return 0;
    HANDLE p = game_running(full);
    if (p) CloseHandle(p);
    return p != NULL;
}
/* 1: nothing of the one game's is left there. The notes stay until both values are really back: the next start of the
   launcher tries again. */
static int one_restore(void)
{
    HKEY saved, game;
    LONG e = RegOpenKeyExW(HKEY_CURRENT_USER, ONE_SAVED_KEY, 0, KEY_READ, &saved);
    if (e) return e == ERROR_FILE_NOT_FOUND;
    int back = 0;
    if (!one_running(saved)) {
        e = RegOpenKeyExW(HKEY_CURRENT_USER, ONE_GAME_KEY, 0, KEY_READ | KEY_WRITE, &game);
        back = e == ERROR_FILE_NOT_FOUND;
        if (!e) {
            back = 1;
            for (int i = 0; i < 2; i++) back &= one_put_back(game, saved, i);
            RegCloseKey(game);
        }
    }
    RegCloseKey(saved);
    return back && !RegDeleteKeyW(HKEY_CURRENT_USER, ONE_SAVED_KEY);
}
/* what is there is noted, then what will be written */
static int one_note(HKEY game, HKEY saved, int i, const wchar_t *ours)
{
    wchar_t old[MAX_PATH];
    if (one_read(game, one_names[i], old)) { if (!reg_set_str(saved, one_old[i], old)) return 0; }
    else if (!one_none(game, one_names[i])) return 0;     /* there is one, and it cannot be read */
    return reg_set_str(saved, one_set_to[i], ours);
}
/* before the game starts: what is there is noted first, so that a crash at any point can be put right. 0: the values
   are not set, and the game must not start */
static int one_set(void)
{
    wchar_t ours[2][MAX_PATH];
    HKEY saved, game;
    if (!one_restore()) return 0;
    wfmt(ours[0], MAX_PATH, L"%.2s", g_dir);
    wfmt(ours[1], MAX_PATH, L"%s\\Empire Earth\\", g_dir + 2);
    if (RegCreateKeyExW(HKEY_CURRENT_USER, ONE_SAVED_KEY, 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &saved, NULL)) return 0;
    int ok = 0;
    if (!RegCreateKeyExW(HKEY_CURRENT_USER, ONE_GAME_KEY, 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &game, NULL)) {
        ok = one_note(game, saved, 0, ours[0]) && one_note(game, saved, 1, ours[1]) &&
             reg_set_str(game, one_names[0], ours[0]) && reg_set_str(game, one_names[1], ours[1]);
        RegCloseKey(game);
    }
    RegCloseKey(saved);
    if (!ok) one_restore();
    return ok;
}
