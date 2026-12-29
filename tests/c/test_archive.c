/* The game's archive and the Hotkeys page that reads its button list from there (src/launcher/archive.inc, hotkeys.inc).
   All data is made up; when the build server lends the Steam copy (Z:\work\game), its real archive is read too. */
#define wWinMain launcher_main
#include "../../src/launcher/launcher.c"
#undef wWinMain
#include "check.h"
#include "pack.h"

static Pack pk;
static BYTE ar[500000], buttons[4 + 5 * HK_REC];

static void button(int i, const char *name, int pos, int key)
{
    BYTE *r = buttons + 4 + i * HK_REC;
    strcpy((char *)r, name);
    put32(r + HK_POS, (DWORD)pos); put32(r + HK_KEY, (DWORD)key);
}
static wchar_t ssa[MAX_PATH];
static BYTE *get(DWORD n, DWORD max, DWORD *size)
{
    file_put(ssa, ar, n);
    return ssa_file(ssa, "db\\dbbuttons.dat", max, size);
}
static int refused(DWORD n) { DWORD s; BYTE *b = get(n, 1 << 20, &s); free(b); return !b; }
static int same_bytes(const wchar_t *file, const void *d, DWORD n)
{
    DWORD k = 0;
    BYTE *b = hk_read(file, &k);
    int ok = b && k == n && !memcmp(b, d, n);
    free(b);
    return ok;
}

int wmain(void)
{
    wchar_t t[MAX_PATH], cur[MAX_PATH], p[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    wfmt(g_dir, MAX_PATH, L"%seep-archive-%lu", t, GetCurrentProcessId());
    CreateDirectoryW(g_dir, NULL);
    path(p, L"Data"); CreateDirectoryW(p, NULL);
    path(p, L"Data\\db"); CreateDirectoryW(p, NULL);
    path(ssa, L"Data\\data.ssa");
    path(cur, L"Data\\db\\dbButtons.dat");

    put32(buttons, 5);
    button(0, "Stop", 46, 19); button(1, "Patrol (populate)", 46, 26); button(2, "House", 3, 8);
    button(3, "A command with a name of more than forty characters", 46, 1); button(4, "No key", 46, 0);

    /* the reader */
    static const BYTE known[] = { 'P', 'K', '0', '1', 13, 0, 0, 0, 0, 0, 0, 0, 0x00, 0x04, 0x82, 0x24, 0x25, 0x8f, 0x80, 0x7f };
    DWORD s = 0, n = archive(ar, "db\\dbbuttons.dat", known, sizeof known);
    BYTE *b = get(n, 1 << 20, &s);
    CHECK("a packed file with repeats is unpacked", b && s == 13 && !memcmp(b, "AIAIAIAIAIAIA", 13));
    free(b);
    CHECK("a file above the limit is refused", !get(n, 12, &s));
    pack(&pk, buttons, sizeof buttons, sizeof buttons);
    n = archive(ar, "DB\\DbButtons.dat", pk.b, pk.n);
    b = get(n, 1 << 20, &s);
    CHECK("the button list is unpacked, whatever the letter case of its name", b && s == sizeof buttons && !memcmp(b, buttons, s));
    free(b);
    CHECK("a cut-off archive is refused", refused(n - 1));
    CHECK("an archive cut off inside its directory is refused", refused(40));
    CHECK("an empty file is refused", refused(0));
    {
        DWORD e = 20 + (DWORD)sizeof "DB\\DbButtons.dat";
        BYTE keep[64];
        memcpy(keep, ar, 64);
        put32(ar + 12, 0xfffffff0u);      CHECK("a directory longer than the file is refused", refused(n)); memcpy(ar, keep, 64);
        put32(ar + 16, 0xffffffffu);      CHECK("a name longer than the directory is refused", refused(n)); memcpy(ar, keep, 64);
        put32(ar + e, 0xfffffff0u);       CHECK("data that starts outside the file is refused", refused(n)); memcpy(ar, keep, 64);
        put32(ar + e + 8, 0x7fffffffu);   CHECK("data larger than the file is refused", refused(n)); memcpy(ar, keep, 64);
        put32(ar + e, 0);                 CHECK("data inside the directory is refused", refused(n)); memcpy(ar, keep, 64);
        ar[0] = 'x';                      CHECK("another kind of file is refused", refused(n)); memcpy(ar, keep, 64);
    }
    pack(&pk, buttons, sizeof buttons, sizeof buttons - 1);
    CHECK("more data than the size stated is refused", refused(archive(ar, "db\\dbbuttons.dat", pk.b, pk.n)));
    pack(&pk, buttons, sizeof buttons, sizeof buttons + 1);
    CHECK("less data than the size stated is refused", refused(archive(ar, "db\\dbbuttons.dat", pk.b, pk.n)));
    pack(&pk, buttons, sizeof buttons, sizeof buttons);
    CHECK("packed data that ends too early is refused", refused(archive(ar, "db\\dbbuttons.dat", pk.b, pk.n - 40)));

    /* the page, on a game that has only its archive */
    file_put(ssa, ar, archive(ar, "db\\dbbuttons.dat", pk.b, pk.n));
    hk_check();
    CHECK("the page finds its commands in the game's archive", g_hk_there && g_hk_n == 3);
    CHECK("... with their names and keys", g_hk_n == 3 && !wcscmp(g_hk_name[1], L"Patrol") && g_hk_key[0] == 19 && g_hk_key[1] == 26);
    CHECK("... a long name is cut off and ended", g_hk_n == 3 && wcslen(g_hk_name[2]) == 39);
    path(p, EEP_W(EEP_DIR) L"\\hotkeys\\dbbuttons.original.dat");
    CHECK("the game's own list is kept beside it", same_bytes(p, buttons, sizeof buttons));
    float x, y, w, h;
    btn_rect(9, &x, &y, &w, &h);
    CHECK("the Hotkeys link is there", w > 0);

    BYTE want[sizeof buttons];
    memcpy(want, buttons, sizeof want);
    want[4 + HK_KEY] = 20;
    g_hk_key[0] = 20;
    CHECK("a new key is saved", hk_save() && same_bytes(cur, want, sizeof want));
    hk_load();
    CHECK("... and shown again", g_hk_key[0] == 20 && g_hk_def[0] == 19);
    g_hk_key[0] = 19;
    CHECK("back to the game's keys: the file is gone", hk_save() && !exists(cur));

    /* another mod's button file is there already */
    buttons[4 + 3 * HK_REC + HK_KEY] = 5;
    file_put(cur, buttons, sizeof buttons);
    hk_load();
    CHECK("another mod's file is read instead", g_hk_ok && g_hk_def[2] == 5);
    g_hk_key[0] = 21;
    CHECK("... it can be changed", hk_save() && !same_bytes(cur, buttons, sizeof buttons));
    hk_load();
    for (int i = 0; i < g_hk_n; i++) g_hk_key[i] = g_hk_def[i];
    CHECK("... and comes back as it was", hk_save() && same_bytes(cur, buttons, sizeof buttons));

    DeleteFileW(cur); DeleteFileW(p);
    file_put(ssa, "rass", 4);
    hk_check();
    btn_rect(9, &x, &y, &w, &h);
    CHECK("no list to read: the link is not shown", !g_hk_there && w == 0);

    /* the real one, where the build server lends it; the number is what src/ssa.py gives too (tests/python/test_ssa.py) */
    const wchar_t *real = L"Z:\\work\\game\\Empire Earth\\Data\\data.ssa";
    if (exists(real)) {
        static const char sha[] = "129055010318a8eb216bd95d595aa1666c18d18fa33b78d26755ddbcaa274aba";
        BYTE is[32], must[32];
        b = ssa_file(real, "db\\dbbuttons.dat", 16u << 20, &s);
        CHECK("the Steam copy's button list is the one the Python tool unpacks", b && hk_valid(b, s) && sha256(NULL, b, s, is) && hex_bytes(sha, must, 32) && !memcmp(is, must, 32));
        free(b);
        CopyFileW(real, ssa, FALSE);
        hk_check();
        CHECK("the Hotkeys page lists the Steam copy's commands", g_hk_there && g_hk_n >= 10);
        printf("      %d commands, the first: %ls\n", g_hk_n, g_hk_name[0]);
    }
    return g_failed;
}
