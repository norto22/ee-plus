/* The launcher's private functions, with its source included as it is (run in Wine by tools/ci/run_c_tests.py): the
   update check and what may run, the settings it saves, the copies of the game, the repair and the problem report. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
/* every request and every program start goes through these */
static int t_requests, t_started;
static wchar_t t_saved[24];
static void t_on_start(void);
static HINTERNET WINAPI t_open(LPCWSTR a, DWORD b, LPCWSTR c, LPCWSTR d, DWORD e) { t_requests++; return NULL; }
static HINSTANCE WINAPI t_shell(HWND h, LPCWSTR v, LPCWSTR f, LPCWSTR a, LPCWSTR d, INT s) { t_started++; t_on_start(); return (HINSTANCE)(INT_PTR)42; }
#undef WinHttpOpen
#undef ShellExecuteW
#define WinHttpOpen t_open
#define ShellExecuteW t_shell
#define EEP_UPDATE_KEY
/* made with tools/release/sign_setup.py and two throw-away keys, for the 18 bytes "MZ a made-up Setup" */
static const BYTE update_key[64] = {
    0xbc, 0xa3, 0xa8, 0xe9, 0x52, 0xe0, 0xed, 0x08, 0x9c, 0xe6, 0x70, 0x1a, 0xfc, 0x17, 0x5b, 0x9e, 0x86, 0x3c, 0xd3, 0xf5, 0xa4, 0xeb,
    0x47, 0xae, 0x5b, 0x62, 0x25, 0xd3, 0xd7, 0x18, 0x95, 0x32, 0x64, 0xa1, 0x03, 0xa3, 0x67, 0x34, 0x66, 0x05, 0x44, 0xf2, 0xd3, 0xb7,
    0xc3, 0x91, 0x0f, 0x99, 0x69, 0x3c, 0x9d, 0x97, 0x84, 0x25, 0xfe, 0x61, 0x28, 0x91, 0xc5, 0xbb, 0xbd, 0x0a, 0x3d, 0xbc };
#define SHA_LINE "sha256=57a4b3d51cecce3a218eec92f29615a60d42aed5ec765571f1936b1218a3f874\n"
static const char sig_new[] = "version=9.1.0\n" SHA_LINE
    "signature=3f9332fb899836bb81de9bad6592fb1ba4e2d30e06f0a6135489ea1557f23cd43b823b0f0db030253e0ae04eaf14af472de24b0e8e479d4bf8e068d1405478d0\n";
static const char sig_old[] = "version=2.0.0\n" SHA_LINE
    "signature=63ecb0c5dee360a8e153dfd282dc7825f668fcefe6f34e462b096de8c30b997287d829584d6899b3ceb6f3db999cdc62988a97f3f0fb15eea46334a687685ca9\n";
static const char sig_other_key[] = "version=9.1.0\n" SHA_LINE
    "signature=bff9be1c8284999666a75f0cdde7865bf419c5161dc710d40306ecdd84bee18ff298596603eb036a592ea358bc85f25049cae8ef15843eed11f777383c98d13e\n";
#define SETUP "MZ a made-up Setup"

#define wWinMain launcher_main
#include "../../src/launcher/launcher.c"
#undef wWinMain
#include "check.h"

static void put(const wchar_t *file, const char *text)
{
    wchar_t p[MAX_PATH];
    wfmt(p, MAX_PATH, L"%s\\%s", g_dir, file);
    for (wchar_t *s = p + 3; *s; s++) if (*s == L'\\') { *s = 0; CreateDirectoryW(p, NULL); *s = L'\\'; }
    FILE *f = _wfopen(p, L"wb");
    if (!f) { printf("cannot write %ls\n", p); exit(99); }
    char pad[64] = { 1 };
    fwrite(pad, 1, sizeof pad, f); fwrite(text, 1, strlen(text), f); fwrite(pad, 1, sizeof pad, f);
    fclose(f);
}
/* a game folder whose menus and HUD tables name their backgrounds `texture` */
static int is_ours(const wchar_t *name, const char *texture)
{
    static const wchar_t *db[4] = { L"dbuiback.dat", L"dbuicontrols.dat", L"dbuifonts.dat", L"dbuiforms.dat" };
    wchar_t base[MAX_PATH], f[MAX_PATH];
    GetTempPathW(MAX_PATH, base);
    wfmt(g_dir, MAX_PATH, L"%seep-test-%lu\\%s", base, GetCurrentProcessId(), name);
    for (int i = 0; i < 4; i++) {
        wfmt(f, MAX_PATH, L"Data\\db\\%s", db[i]);
        put(f, i < 2 ? texture : "same");
        wfmt(f, MAX_PATH, EEP_W(EEP_DIR) L"\\screen\\2560x1440\\100\\%s", db[i]);
        put(f, i < 2 ? "textures\\" EEP_TEX_PREFIX "mainmenuback" : "same");
    }
    rows[R_SCREEN].sel = 1;
    rows[R_HUD].sel = 0;
    return ui_is_ours();
}

/* a file with exactly this text, in g_dir */
static void write_text(const wchar_t *file, const char *text)
{
    wchar_t p[MAX_PATH];
    path(p, file);
    for (wchar_t *s = p + 3; *s; s++) if (*s == L'\\') { *s = 0; CreateDirectoryW(p, NULL); *s = L'\\'; }
    FILE *f = _wfopen(p, L"wb");
    if (!f) { printf("cannot write %ls\n", p); exit(99); }
    fwrite(text, 1, strlen(text), f);
    fclose(f);
}
static int text_is(const wchar_t *file, const char *text)
{
    char t[256] = "";
    wchar_t p[MAX_PATH];
    path(p, file);
    FILE *f = _wfopen(p, L"rb");
    if (!f) return 0;
    t[fread(t, 1, sizeof t - 1, f)] = 0;
    fclose(f);
    return !strcmp(t, text);
}
static int reg_size(const wchar_t *key)
{
    HKEY k;
    int w = 0;
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ, &k)) { w = reg_dword(k, L"Game Window Width"); RegCloseKey(k); }
    return w;
}
static void reg_put(const wchar_t *key, const wchar_t *name, const wchar_t *v)
{
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL)) return;
    reg_set_str(k, name, v);
    RegCloseKey(k);
}
static void game_folder(const wchar_t *name, int kind)
{
    static const wchar_t *db[4] = { L"dbuiback.dat", L"dbuicontrols.dat", L"dbuifonts.dat", L"dbuiforms.dat" };
    static const wchar_t *size[4] = { L"1920x1080", L"2560x1440", L"3440x1440", L"3840x2160" };
    wchar_t base[MAX_PATH], f[MAX_PATH];
    GetTempPathW(MAX_PATH, base);
    wfmt(g_dir, MAX_PATH, L"%seep-test-%lu\\%s", base, GetCurrentProcessId(), name);
    g_kind = kind;
    g_aoc = is_aoc(kind);
    g_game_neo = kind == K_NEO;
    path(g_ini, EEP_W(EEP_INI));
    write_text(EEP_W(EEP_INI), "[Renderer]\r\nBackend=d3d11\r\n[Update]\r\nRepo=somebody/else\r\nCheck=1\r\n");
    write_text(g_aoc ? L"EE-AOC.exe" : L"Empire Earth.exe", "MZ");
    write_text(EEP_W(EEP_DLL), "MZ");
    write_text(EEP_W(EEP_BACKUP_DIR) L"\\manifest.txt", "");
    if (g_aoc) return;
    for (int s = 0; s < 4; s++) for (int i = 0; i < 4; i++) {
        wfmt(f, MAX_PATH, EEP_W(EEP_DIR) L"\\screen\\%s\\100\\%s", size[s], db[i]);
        write_text(f, i < 2 ? "textures\\" EEP_TEX_PREFIX "mainmenuback" : "same");
        wfmt(f, MAX_PATH, L"Data\\db\\%s", db[i]);
        write_text(f, "x");
    }
}
static void t_on_start(void)
{
    wchar_t p[MAX_PATH];
    path(p, EEP_W(EEP_BACKUP_DIR) L"\\screen.txt");
    t_saved[0] = 0;
    FILE *f = _wfopen(p, L"rb");
    char t[24] = "";
    if (f) { t[fread(t, 1, 23, f)] = 0; fclose(f); }
    widen(CP_UTF8, t, t_saved, 24);
}

/* ---- updates */
static wchar_t setup_exe[MAX_PATH];
static int allowed(const char *sig, const wchar_t *offered, const wchar_t *have)
{
    HANDLE h;
    int r = update_allow(setup_exe, sig, update_key, offered, have, &h);
    if ((r == UPD_OK) != (h != INVALID_HANDLE_VALUE)) return -1;
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    return r;
}
static void updates(void)
{
    char json[600], text[600];
    snprintf(json, sizeof json, "{\"tag_name\":\"v9.%061d\",\"assets\":[{\"browser_download_url\":\"https://x/EE.Plus.Setup.exe\"}]}", 1);
    CHECK("a release with a 64-character name is read", update_release(json));
    CHECK("... its name is cut off and ended", wcsnlen(g_upd_tag, 32) == 31 && !wcsncmp(g_upd_tag, L"v9.000", 6));
    CHECK("... and nothing beside it is written over", !wcscmp(g_upd_url, L"https://x/EE.Plus.Setup.exe"));
    CHECK("a release without a Setup is no update", !update_release("{\"tag_name\":\"v9.1.0\",\"assets\":[]}"));

    game_folder(L"updates", K_EE);
    wchar_t b5[5];
    CHECK("a text too long for its place is cut off and ended", wfmt(b5, 5, L"%s", L"abcdefgh") == 4 && !wcscmp(b5, L"abcd"));
    CHECK("a text that just does not fit too", wfmt(b5, 5, L"%s", L"abcde") == 4 && !wcscmp(b5, L"abcd"));

    write_text(L"setup.exe", SETUP);
    path(setup_exe, L"setup.exe");
    CHECK("the right Setup may run", allowed(sig_new, L"v9.1.0", L"3.11.0") == UPD_OK);
    CHECK("no signature: refused", allowed(NULL, L"v9.1.0", L"3.11.0") == UPD_NO_SIGNATURE && allowed("", L"v9.1.0", L"3.11.0") == UPD_NO_SIGNATURE);
    CHECK("another key's signature: refused", allowed(sig_other_key, L"v9.1.0", L"3.11.0") == UPD_WRONG_SIGNATURE);
    CHECK("an older version, rightly signed: refused", allowed(sig_old, L"v2.0.0", L"3.11.0") == UPD_NOT_NEWER);
    CHECK("an older version under a new name: refused", allowed(sig_old, L"v9.1.0", L"3.11.0") == UPD_WRONG_VERSION);
    CHECK("the version that runs already: refused", allowed(sig_new, L"v9.1.0", L"9.1.0") == UPD_NOT_NEWER);
    snprintf(text, sizeof text, "%s", sig_old);
    memcpy(text, "version=9.1.0", 13);
    CHECK("an older signature with the version changed: refused", allowed(text, L"v9.1.0", L"3.11.0") == UPD_WRONG_SIGNATURE);
    snprintf(text, sizeof text, "%sx", sig_new);
    CHECK("a signature with something behind it: refused", allowed(text, L"v9.1.0", L"3.11.0") == UPD_NO_SIGNATURE);
    snprintf(text, sizeof text, "%.150s", sig_new);
    CHECK("a cut-off signature: refused", allowed(text, L"v9.1.0", L"3.11.0") == UPD_NO_SIGNATURE);
    write_text(L"setup.exe", "MZ a made-up setup");
    CHECK("one changed byte: refused", allowed(sig_new, L"v9.1.0", L"3.11.0") == UPD_WRONG_FILE);
    DeleteFileW(setup_exe);
    CHECK("no file: refused", allowed(sig_new, L"v9.1.0", L"3.11.0") == UPD_NO_FILE);

    /* between the check and the start */
    write_text(L"setup.exe", SETUP);
    write_text(L"other.exe", "MZ something else");
    wchar_t other[MAX_PATH], moved[MAX_PATH];
    HANDLE held;
    path(other, L"other.exe");
    path(moved, L"moved.exe");
    CHECK("the checked file is held", update_allow(setup_exe, sig_new, update_key, L"9.1.0", L"3.11.0", &held) == UPD_OK);
    HANDLE w = CreateFileW(setup_exe, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    CHECK("... it cannot be written to", w == INVALID_HANDLE_VALUE);
    if (w != INVALID_HANDLE_VALUE) CloseHandle(w);
    CHECK("... nor swapped for another", !MoveFileExW(setup_exe, moved, 0) && !MoveFileExW(other, setup_exe, MOVEFILE_REPLACE_EXISTING) && !CopyFileW(other, setup_exe, FALSE));
    CHECK("... it is still the same", text_is(L"setup.exe", SETUP));
    CloseHandle(held);

    /* from the finished download on */
    wcscpy(g_upd_file, setup_exe);
    wcscpy(g_upd_tag, L"v9.1.0");
    read_state();
    rows[R_SCREEN].sel = 2;
    strcpy(g_upd_sig, sig_other_key);
    g_update = 4; t_started = 0;
    update_message(NULL);
    CHECK("a wrongly signed download is not started", t_started == 0 && g_update == 3);
    strcpy(g_upd_sig, sig_new);
    g_update = 4;
    update_message(NULL);
    CHECK("a rightly signed one is", t_started == 1);
    CHECK("... after this window's changes were saved", !wcscmp(t_saved, L"3440x1440\r\n"));

    /* at the start: one look at GitHub, unless the settings say no */
    t_requests = 0; g_from_game = 0; g_update = 0;
    CHECK("the settings file says Check=1", ini_int(L"Update", L"Check", 0) == 1);
    update_check();
    Sleep(700);
    CHECK("... and the launcher asks for the latest release", t_requests > 0);
    t_requests = 0;
    ini_load(); ini_set(L"Update", L"Check", L"0"); ini_save();
    update_check();
    Sleep(700);
    CHECK("... and does not with Check=0", !t_requests);
    ini_load(); ini_set(L"Update", L"Check", L"1"); ini_save();

    /* what earlier downloads left */
    wchar_t tmp[MAX_PATH], d[MAX_PATH], f1[MAX_PATH], f2[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    wfmt(d, MAX_PATH, L"%s" UPD_TEMP L"12-34", tmp);
    CreateDirectoryW(d, NULL);
    wfmt(f1, MAX_PATH, L"%s\\" EEP_W(EEP_FILE_NAME) L" Setup.exe", d);
    wfmt(f2, MAX_PATH, L"%s" EEP_W(EEP_FILE_NAME) L" Setup 3.12.0.exe", tmp);
    CopyFileW(other, f1, FALSE); CopyFileW(other, f2, FALSE);
    CHECK("(two old downloads are there)", exists(f1) && exists(f2));
    update_cleanup();
    CHECK("old and unfinished downloads are deleted", !exists(f1) && !exists(f2) && !exists(d));

    float x, y, bw, bh;
    g_repair = RP_UI; g_update = 1;
    btn_rect(6, &x, &y, &bw, &bh);
    CHECK("an update can be clicked while a repair is due", bw > 0);
    g_repair = 0;
    btn_rect(6, &x, &y, &bw, &bh);
    CHECK("... and has no second button otherwise", bw == 0);
    g_update = 0;
}

/* ---- settings and copies */
#define EEK L"Software\\SSSI\\Empire Earth"
#define AOCK L"Software\\SSSI\\Art of Conquest"
static void settings(void)
{
    wchar_t v[64], args[4096];
    RegDeleteKeyW(HKEY_CURRENT_USER, EEK);
    RegDeleteKeyW(HKEY_CURRENT_USER, AOCK);
    RegDeleteTreeW(HKEY_CURRENT_USER, COPIES_KEY);
    game_folder(L"gog", K_EE);
    g_renderer_other = 0;
    read_state();
    CHECK("nothing saved yet: the monitor's own size", g_mon_w > 0 && g_scr_w == g_mon_w && g_scr_h == g_mon_h);
    rows[R_SCREEN].sel = 2;
    CHECK("a size chosen in the launcher is saved", save_state() && reg_size(EEK) == 3440);
    CHECK("... for Setup too, as it writes it itself", text_is(EEP_W(EEP_BACKUP_DIR) L"\\screen.txt", "3440x1440\r\n"));

    /* Steam's copy: the same registry key, its own size */
    game_folder(L"steamapps\\common\\Empire Earth", K_STEAM);
    write_text(EEP_W(EEP_BACKUP_DIR) L"\\screen.txt", "1920x1080\r\n");
    CHECK("Steam's folder is Steam's copy", folder_kind(g_dir) == K_STEAM);
    read_state();
    CHECK("Steam's copy keeps its own size beside the GOG one", rows[R_SCREEN].sel == 0);
    CHECK("... and knows that the game has the other", rows[R_SCREEN].initial == 2);
    save_state();
    CHECK("... which it then sets", reg_size(EEK) == 1920);
    wchar_t steam[MAX_PATH], gog[MAX_PATH];
    wcscpy(steam, g_dir);
    copies_scan();
    game_folder(L"gog", K_EE);
    CHECK("another folder is the GOG or CD copy", folder_kind(g_dir) == K_EE);
    wcscpy(gog, g_dir);
    copies_scan();
    int n;
    CHECK("both are found", !wcscmp(g_cp[K_EE], gog) && !wcscmp(g_cp[K_STEAM], steam));
    CHECK("... and each has its card", copies_slot(K_EE, &n) >= 0 && copies_slot(K_STEAM, &n) > copies_slot(K_EE, &n));
    RegDeleteTreeW(HKEY_CURRENT_USER, COPIES_KEY);
    reg_put(COPIES_KEY L"\\Copies", L"EE", steam);
    wcscpy(g_dir, gog);
    copies_scan();
    CHECK("a Steam copy listed as EE by an earlier version is found as Steam's", !wcscmp(g_cp[K_STEAM], steam));
    g_cp[K_EE][0] = 0;
    CHECK("without a GOG copy there is no empty card for it", copies_slot(K_EE, &n) < 0 && copies_slot(K_STEAM, &n) == 0);

    /* how the copies are told apart, as in Setup */
    static const struct { const wchar_t *folder; int neo, aoc, kind; } ed[] = {
        { L"a\\Empire Earth", 0, 0, K_EE }, { L"b\\SteamApps\\common\\Empire Earth", 0, 0, K_STEAM }, { L"c\\steamapps\\common\\Empire Earth", 1, 0, K_NEO },
        { L"d\\Conquest", 0, 1, K_AOC }, { L"e\\steamapps\\common\\Conquest", 0, 1, K_STEAMAOC }, { L"f\\Conquest", 1, 1, K_NEOAOC }, { L"g\\steamapps old\\Empire Earth", 0, 0, K_EE } };
    static const wchar_t *const app[] = { L"EEPlus", L"EEPlusSteam", L"EEPlusNeoEE", L"EEPlusAoC", L"EEPlusAoCSteam", L"EEPlusAoCNeoEE" };
    int right = 1;
    for (size_t i = 0; i < sizeof ed / sizeof ed[0]; i++) {
        game_folder(ed[i].folder, ed[i].aoc ? K_AOC : K_EE);
        if (ed[i].neo) write_text(L"neoee.dll", "x");
        if (folder_kind(g_dir) != ed[i].kind) { printf("%ls: %d\n", g_dir, folder_kind(g_dir)); right = 0; }
        if (i < 6) {
            wchar_t key[160];
            HKEY k;
            wfmt(key, 160, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\%s", app[i]);
            if (!RegCreateKeyExW(HKEY_LOCAL_MACHINE, key, 0, NULL, 0, KEY_WRITE | KEY_WOW64_32KEY, NULL, &k, NULL)) { reg_set_str(k, L"InstallLocation", g_dir); RegCloseKey(k); }
        }
    }
    CHECK("neoee.dll is NeoEE's, steamapps in the path Steam's, any other GOG's or a CD's", right);
    CHECK("the names in the list of copies are Setup's", !wcscmp(kind_key[K_EE], L"EE") && !wcscmp(kind_key[K_STEAM], L"Steam") && !wcscmp(kind_key[K_NEO], L"NeoEE") &&
          !wcscmp(kind_key[K_AOC], L"AoC") && !wcscmp(kind_key[K_STEAMAOC], L"SteamAoC") && !wcscmp(kind_key[K_NEOAOC], L"NeoAoC"));
    RegDeleteTreeW(HKEY_CURRENT_USER, COPIES_KEY);
    game_folder(L"g\\steamapps old\\Empire Earth", K_EE);
    copies_scan();
    right = 1;
    for (int i = 0; i < 6; i++) {
        const wchar_t *f = ed[i].kind == K_EE ? g_dir : g_cp[ed[i].kind], *want = ed[i].folder;
        if (ed[i].kind != K_EE && (wcslen(f) < wcslen(want) || wcscmp(f + wcslen(f) - wcslen(want), want))) { printf("%ls: \"%ls\"\n", app[i], f); right = 0; }
    }
    CHECK("every copy in Windows' list of apps is found", right);
    for (int i = 0; i < 6; i++) {
        wchar_t key[160];
        wfmt(key, 160, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\%s", app[i]);
        RegDeleteKeyExW(HKEY_LOCAL_MACHINE, key, KEY_WOW64_32KEY, 0);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, COPIES_KEY);

    /* The Art of Conquest */
    game_folder(L"aoc", K_AOC);
    read_state();
    rows[R_SCREEN].sel = 1;
    save_state();
    CHECK("The Art of Conquest's size is left alone", reg_size(AOCK) == 0);
    write_text(EEP_W(EEP_BACKUP_DIR) L"\\screen.txt", "1920x1080\r\n");
    first_start();
    reg_str(HKEY_CURRENT_USER, AOCK, L"Rasterizer Name", v, 64, 0);
    CHECK("... also at the first start, which sets its renderer", reg_size(AOCK) == 0 && !wcscmp(v, REN_NAME));

    /* the first start for a user */
    RegDeleteKeyW(HKEY_CURRENT_USER, EEK);
    RegDeleteTreeW(HKEY_CURRENT_USER, COPIES_KEY);
    game_folder(L"first", K_EE);
    first_start();
    HKEY k;
    RegOpenKeyExW(HKEY_CURRENT_USER, EEK, 0, KEY_READ, &k);
    CHECK("first start: the monitor's own size", reg_dword(k, L"Game Window Width") == g_mon_w && reg_dword(k, L"Game Window Height") == g_mon_h);
    CHECK("... 32-bit colour", reg_dword(k, L"Game Bit Depth") == 32 && reg_dword(k, L"Texture Bit Depth") == 32);
    RegCloseKey(k);
    reg_str(HKEY_CURRENT_USER, EEK, L"Rasterizer Name", v, 64, 0);
    CHECK("... the EE+ Renderer", !wcscmp(v, REN_NAME));
    reg_put(EEK, L"Rasterizer Name", L"Direct3D Hardware TnL");
    first_start();
    reg_str(HKEY_CURRENT_USER, EEK, L"Rasterizer Name", v, 64, 0);
    CHECK("a second start changes nothing", !wcscmp(v, L"Direct3D Hardware TnL"));
    read_state(); repair_check();
    CHECK("the game's own renderer is a thing to repair", g_repair & RP_RAST);
    reg_put(EEK, L"Rasterizer Name", SAFE_RENDERER);
    g_renderer_other = g_renderer_safe = 0;
    read_state(); repair_check();
    CHECK("... but not the one Safe Renderer.bat sets", !(g_repair & RP_RAST) && g_renderer_other);
    g_renderer_other = g_renderer_safe = g_repair = 0;
    reg_put(COPIES_KEY L"\\Started", g_dir, L"an earlier Setup");
    first_start();
    reg_str(HKEY_CURRENT_USER, EEK, L"Rasterizer Name", v, 64, 0);
    CHECK("an update keeps that choice", !wcscmp(v, SAFE_RENDERER));
    RegDeleteTreeW(HKEY_CURRENT_USER, COPIES_KEY);
    write_text(EEP_W(EEP_BACKUP_DIR) L"\\screen.txt", "3840x2160\r\n");
    first_start();
    CHECK("the size chosen in Setup comes before the monitor's", reg_size(EEK) == 3840);

    as_user_line(L"C:\\G\\L.exe", L"--here --as-user", args, 4096);
    CHECK("the launcher starts itself again without --as-user", !wcscmp(args, L"\"C:\\G\\L.exe\" --here "));
    grant_args(args, 4096);
    static const wchar_t *const four[] = { L"hudsize.txt", L"screen.txt", L"session.txt", L"session-reported.txt" };
    int each = 1;
    for (int i = 0; i < 4; i++) {
        wfmt(v, 64, L"\"EEPlus-backup\\%s\" /grant *S-1-5-11:(M) /C", four[i]);
        if (!wcsstr(args, v)) each = 0;
    }
    CHECK("rights are given on the four files in EEPlus-backup, by the full path of icacls", each && wcsstr(args, L"& %windir%\\System32\\icacls.exe \"Data\" /grant *S-1-5-11:(OI)(CI)(M) /T"));
    CHECK("... on its lobby folder", wcsstr(args, L"\"EEPlus-backup\\lobby\" /grant *S-1-5-11:(OI)(CI)(M) /T") != NULL);
    CHECK("... on EEPlus-backup itself only to add files, and an earlier right to change all is taken away", wcsstr(args, L"\"EEPlus-backup\" /grant:r *S-1-5-11:(WD) /C /Q") != NULL);
    int backup = 0;
    for (const wchar_t *q = args; (q = wcsstr(q, L"\"EEPlus-backup\" /grant")); q++) backup++;
    CHECK("... nothing else on it, on the saved originals or on Setup's lists", backup == 1 && !wcsstr(args, L"manifest") && !wcsstr(args, L"original") && !wcsstr(args, L"\\files"));
    CHECK("... and the command is whole", !wcscmp(args + wcslen(args) - 6, L"/C /Q)"));
}

/* ---- the settings file, line by line */
static int ini_after(const char *before, const wchar_t *sec, const wchar_t *key, const wchar_t *v, const char *want)
{
    g_ib = realloc(g_ib, 4096);
    g_icap = 4096; g_in = strlen(before); g_idirty = 0;
    memcpy(g_ib, before, g_in);
    ini_set(sec, key, v);
    int ok = g_in == strlen(want) && !memcmp(g_ib, want, g_in);
    if (!ok) printf("ini_set gave: %.*s\n", (int)g_in, g_ib);
    return ok;
}
static void ini(void)
{
#define INI "; about\r\n[A]\r\n; Key=0\r\nKey = 1 \r\nOther=2\r\n\r\n[B]\r\nKey=3\r\n"
    CHECK("ini: a value is changed, and nothing else", ini_after(INI, L"A", L"Key", L"10", "; about\r\n[A]\r\n; Key=0\r\nKey =10\r\nOther=2\r\n\r\n[B]\r\nKey=3\r\n"));
    CHECK("... in its own section", ini_after(INI, L"B", L"Key", L"", "; about\r\n[A]\r\n; Key=0\r\nKey = 1 \r\nOther=2\r\n\r\n[B]\r\nKey=\r\n"));
    CHECK("... whatever the letter case", ini_after("[Renderer]\r\nfps=1\r\n", L"RENDERER", L"FPS", L"2", "[Renderer]\r\nfps=2\r\n"));
    CHECK("... not a longer key or section that starts the same", ini_after("[AB]\r\nKey=1\r\n[A]\r\nKeys=1\r\n", L"A", L"Key", L"2", "[AB]\r\nKey=1\r\n[A]\r\nKeys=1\r\nKey=2\r\n"));
    CHECK("ini: a new key goes to the end of its section", ini_after(INI, L"A", L"New", L"5", "; about\r\n[A]\r\n; Key=0\r\nKey = 1 \r\nOther=2\r\nNew=5\r\n\r\n[B]\r\nKey=3\r\n"));
    CHECK("ini: a new section goes to the end of the file", ini_after("[A]\r\nKey=1", L"C", L"New", L"5", "[A]\r\nKey=1\r\n\r\n[C]\r\nNew=5\r\n"));
    CHECK("ini: an empty file", ini_after("", L"C", L"New", L"5", "[C]\r\nNew=5\r\n"));
    CHECK("ini: a last line without its end", ini_after("[A]\r\nKey=1", L"A", L"New", L"5", "[A]\r\nKey=1\r\nNew=5\r\n"));
    wchar_t much[300];
    for (int i = 0; i < 299; i++) much[i] = L'x';
    much[299] = 0;
    CHECK("ini: a value that is too long changes nothing", ini_after(INI, L"A", L"Key", much, INI));
}

/* ---- names taken out of a text */
static int scrubbed(const char *text, const char *word, const char *want)
{
    Buf b = { 0 };
    bput(&b, text, strlen(text));
    scrub(&b, word, "<x>");
    int ok = b.n == strlen(want) && !memcmp(b.p, want, b.n);
    if (!ok) printf("scrub gave: %.*s\n", (int)b.n, b.p);
    free(b.p);
    return ok;
}
static void scrubs(void)
{
    CHECK("scrub: every place, whatever the letter case", scrubbed("Anna, ANNA and annabel", "anna", "<x>, <x> and <x>bel"));
    CHECK("scrub: a name of two letters only where it stands alone", scrubbed("Al: already (al)", "Al", "<x>: already (<x>)"));
    CHECK("scrub: at the end, also cut off", scrubbed("hello Bob Bo", "Bob", "hello <x> Bo"));
    CHECK("scrub: no name, no change", scrubbed("hello", "", "hello"));
    Buf none = { 0 };
    scrub(&none, "x", "y");
    CHECK("scrub: an empty text", !none.p && !none.n);
}

/* ---- the game's text file and its saved original */
static void language(const wchar_t *file, const wchar_t *text)
{
    wchar_t self[MAX_PATH], p[MAX_PATH];
    WORD block[200];
    int n = 0, len = (int)wcslen(text);
    memset(block, 0, sizeof block);
    block[n++] = (WORD)len;
    memcpy(block + n, text, (size_t)len * 2);
    n += len + 15;                                          /* and 15 empty ones */
    path(p, file);
    GetModuleFileNameW(NULL, self, MAX_PATH);
    CopyFileW(self, p, FALSE);
    HANDLE u = BeginUpdateResourceW(p, FALSE);
    if (!u || !UpdateResourceW(u, (LPCWSTR)RT_STRING, MAKEINTRESOURCEW(1), 0x409, block, (DWORD)n * 2) || !EndUpdateResourceW(u, FALSE)) CHECK("(a text file is made)", 0);
}
static int says(const wchar_t *file, const wchar_t *text)
{
    wchar_t p[MAX_PATH], t[100] = L"";
    path(p, file);
    HMODULE m = LoadLibraryExW(p, NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (m) { LoadStringW(m, 0, t, 100); FreeLibrary(m); }
    return !wcscmp(t, text);
}
static int files_same(const wchar_t *a, const wchar_t *b)
{
    wchar_t x[MAX_PATH], y[MAX_PATH];
    path(x, a); path(y, b);
    return same_file(x, y);
}
static void age(void)
{
#define LANG L"Language.dll"
#define SAVED EEP_W(EEP_BACKUP_DIR) L"\\Language.dll.original"
    game_folder(L"age", K_EE);
    language(L"steam.dll", L"Starting Epoch");
    language(L"other.dll", L"Another Epoch");
    wchar_t dll[MAX_PATH], steam[MAX_PATH], other[MAX_PATH];
    path(dll, LANG); path(steam, L"steam.dll"); path(other, L"other.dll");
    CopyFileW(steam, dll, FALSE);
    g_setup_run = 1;
    CHECK("\"Epoch\" becomes \"Age\"", age_text_file(1) == 1 && says(LANG, L"Starting Age"));
    CHECK("... and the file as it was is saved", files_same(SAVED, L"steam.dll"));
    g_setup_run = 0;
    CHECK("a second start changes nothing", age_text_file(1) == 0 && files_same(SAVED, L"steam.dll"));
    CopyFileW(steam, dll, FALSE);
    CHECK("the game's own file put back by the shop is changed again", age_text_file(1) == 1 && says(LANG, L"Starting Age") && files_same(SAVED, L"steam.dll"));
    CopyFileW(other, dll, FALSE);
    CHECK("another text file is left alone at a normal start", age_text_file(1) == 0 && files_same(LANG, L"other.dll"));
    CHECK("... and the saved original stays the one the installer noted", files_same(SAVED, L"steam.dll"));
    g_setup_run = 1;
    CHECK("the next Setup saves and changes it", age_text_file(1) == 1 && says(LANG, L"Another Age") && files_same(SAVED, L"other.dll"));
    g_setup_run = 0;
    CHECK("AgeNotEpoch=0 brings it back", age_text_file(0) == 1 && files_same(LANG, L"other.dll"));
}

/* ---- a wait that lets the window go on */
static int t_ticks;
static LRESULT CALLBACK t_proc(HWND h, UINT m, WPARAM w, LPARAM l) { if (m == WM_TIMER) t_ticks++; return DefWindowProcW(h, m, w, l); }
static void waiting(void)
{
    wchar_t self[MAX_PATH], cmd[MAX_PATH + 16];
    WNDCLASSW c = { .lpfnWndProc = t_proc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"eep-test" };
    STARTUPINFOW si = { .cb = sizeof si };
    PROCESS_INFORMATION pi;
    RegisterClassW(&c);
    HWND h = CreateWindowExW(0, L"eep-test", L"", WS_POPUP, 0, 0, 10, 10, HWND_MESSAGE, NULL, c.hInstance, NULL);
    SetTimer(h, 1, 50, NULL);
    GetModuleFileNameW(NULL, self, MAX_PATH);
    wfmt(cmd, MAX_PATH + 16, L"\"%s\" sleep", self);
    if (!CreateProcessW(self, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { CHECK("a program starts", 0); return; }
    CHECK("a wait that is too short says so", !wait_process(pi.hProcess, 300));
    t_ticks = 0;
    CHECK("the end of the program ends the wait", wait_process(pi.hProcess, 60000));
    CHECK("... and the window was served meanwhile", t_ticks >= 3);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    DestroyWindow(h);
}

/* ---- the problem report */
static void report(void)
{
    static const char *const secret[] = {
        "Trillian", "trill_000", "Tricia", "McMillan", "Zaphod", "Prefect", "Marvin", "192.168.1.77", "203.0.113.9", "10.1.2.3", "2001:db8::17", "fe80::",
        "4c:1b:2a", "myrouter", "example.org", "attack at dawn", "send gold", "hunter2", "letters.exe", "MailWindow", "My Secret", "Betelgeuse",
        "123456789012345678", "dawn", "Slartibartfast", "Magrathea", "Hotblack", "isn't", "Agrajag", "Vogon", "Jeltz", "kwaltz" };
    SetEnvironmentVariableW(L"USERNAME", L"Trillian");
    SetEnvironmentVariableW(L"USERPROFILE", L"C:\\Us" L"ers\\trill_000");
    game_folder(L"My Secret games of Tricia McMillan", K_NEO);
    reg_put(L"Software\\Neo\\Empire Earth", L"Player Name", L"Prefect");
    char dir[MAX_PATH * 3], t[6000];
    utf8(g_dir, dir, sizeof dir);
    write_text(EEP_W(EEP_INI), "; hunter2\r\n[Network]\r\nAutoOpenPort=1\r\nUPnPGateway=http://myrouter:5000/x\r\n[Discord]\r\nClientId=123456789012345678\r\n"
                               "[Text]\r\nFontReplace=Betelgeuse\r\n[Renderer]\r\nBackend=d3d11\r\nAntiAliasing=4\r\n[Computer]\r\nChat=1\r\n");
    write_text(EEP_W(EEP_BACKUP_DIR) L"\\session.txt", "running 4 2026-12-28 20:00:00 Zaphod\ncrashed 2026-12-28 20:30:00 at Magrathea\n");
    snprintf(t, sizeof t,
             "12:00:01 Direct3D 11 backend ready: Some Card (feature level b000, 8000 MB)\r\n"
             "12:00:02 cannot copy %s\\x.dll (error 5) failed\r\n"
             "12:00:03 network: the game connects to 203.0.113.9:33334\r\n"
             "12:00:04 network: router found at http://192.168.1.77:49152/desc.xml\r\n"
             "12:00:05 network: router control myrouter:5000/ctl (WANIP), this PC 10.1.2.3\r\n"
             "12:00:06 network: router port TCP 33334 -> 10.1.2.3: open (0)\r\n"
             "12:00:07 address 2001:db8::17 and fe80::1%%eth0 and 4c:1b:2a:00:11:22, mail zaphod@example.org\r\n"
             "12:00:08 computer players: chat \"attack at dawn\"\r\n"
             "12:00:09 computer players: player 2 says \"send gold\"\r\n"
             "12:00:10 notice: Marvin has joined / your address is 203.0.113.9\r\n"
             "12:00:11 match report: final Marvin: score 120 (military 1, economy 2, age 3, society 4) lost 0; recorded 1 (1 1 1 1)\r\n"
             "12:00:12 Marvin left the game\r\n"
             "12:00:13   over the game: letters.exe, window class MailWindow, 10x10 at 0,0, style 00000000/00000000\r\n"
             "12:00:14 check: window in front now another program: letters.exe\r\n"
             "12:00:15 series: player 2 +010 -> \"Pre\"Agrajag\"fect\"\r\n"
             "12:00:16 text file C:\\Us" "ers\\trill_000\\a.txt, D:\\Us" "ers\\Vogon Jeltz\\b.txt, Z:/ho" "me/kwaltz/c.txt\r\n"
             "12:00:17 CRASH: exception c0000005 at EEPlusDisplay.dll+1234, thread 7\r\n"
             "12:00:18 [1] f2 text 'it's Hotblack, isn't it' at 1,2 opts 0\r\n", dir);
    write_text(EEP_W(EEP_LOG), t);
    write_text(L"Data\\dxm\\logs\\drexmod.txt", "[20:00] ERROR could not load texture 12\r\n[20:01] Slartibartfast joined from 203.0.113.9\r\n[20:02] <Marvin> attack at dawn\r\n");
    g_game_pid = 0; g_last_bad = 0; g_last_session[0] = 0;
    last_session_check();
    SYSTEMTIME st = { 2026, 12, 1, 28, 20, 0, 0, 0 };
    Buf b = report_text(&st);
    CHECK("the report is made", b.p && b.n > 500);
    if (!b.p) return;
    _strlwr(b.p);
    for (size_t i = 0; i < sizeof secret / sizeof secret[0]; i++) {
        char low[64], what[128];
        strcpy(low, secret[i]);
        snprintf(what, sizeof what, "the report does not have \"%s\"", secret[i]);
        CHECK(what, !strstr(b.p, _strlwr(low)));
    }
    static const char *const wanted[] = { "direct3d 11 backend ready", "crash: exception c0000005 at eeplusdisplay.dll+1234", "could not load texture 12", "antialiasing=4",
                                          "backend=d3d11", "chat=1", "score 120", "router port tcp 33334", "crashed 2026", "names, internet addresses and chat are taken out",
                                          "upnpgateway=<hidden>", "error 5" };
    for (size_t i = 0; i < sizeof wanted / sizeof wanted[0]; i++) {
        char what[160];
        snprintf(what, sizeof what, "the report still has \"%s\"", wanted[i]);
        CHECK(what, strstr(b.p, wanted[i]));
    }
    if (g_failed) printf("%s\n", b.p);
    free(b.p);
}

int wmain(int argc, wchar_t **argv)
{
    if (argc > 1) { Sleep(1500); return 0; }
    char v[64], tiny[4];
    CHECK("v4.0.1 is newer than 3.10.0", newer(L"v4.0.1", L"3.10.0"));
    CHECK("3.10.0 is newer than 3.9.9", newer(L"3.10.0", L"3.9.9"));
    CHECK("3.10.0 is not newer than itself", !newer(L"v3.10.0", L"3.10.0"));
    CHECK("3.9 is not newer than 3.10.0", !newer(L"3.9", L"3.10.0"));
    CHECK("a tag without a number is not newer", !newer(L"latest", L"3.10.0"));
    CHECK("an empty tag is not newer", !newer(L"", L"3.10.0"));

    const char *reply = "{\"tag_name\": \"v4.0\", \"assets\":[{\"browser_download_url\":\"https://x/EE.Plus.Setup.exe\"}]}";
    CHECK("the tag is read", json_str(reply, "tag_name", v, sizeof v) && !strcmp(v, "v4.0"));
    CHECK("the address is read", json_str(reply, "browser_download_url", v, sizeof v) && !strcmp(v, "https://x/EE.Plus.Setup.exe"));
    CHECK("a missing key gives nothing", !json_str(reply, "body", v, sizeof v));
    CHECK("a number is not text", !json_str("{\"tag_name\": 4}", "tag_name", v, sizeof v));
    CHECK("a cut-off reply does not run on", json_str("{\"tag_name\":\"v4", "tag_name", v, sizeof v) && !strcmp(v, "v4"));
    CHECK("a long value is cut to the space there is", json_str(reply, "tag_name", tiny, sizeof tiny) && !strcmp(tiny, "v4."));

    CHECK("tables with EE+'s textures are ours", is_ours(L"ours", "textures\\" EEP_TEX_PREFIX "mainmenuback"));
    CHECK("tables with Re-Vision's textures are not", !is_ours(L"foreign", "textures\\ee2k_mainmenuback"));
    CHECK("the game's own tables are not", !is_ours(L"game", "textures\\mainmenuback"));
    CHECK("a game texture that only looks alike is not", !is_ours(L"sheep", "textures\\sheep_walk"));
    ini();
    scrubs();
    age();
    updates();
    settings();
    waiting();
    report();
    return g_failed;
}
