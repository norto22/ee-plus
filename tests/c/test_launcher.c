/* The launcher's private functions, with its source included as it is: version comparison, the reader of GitHub's
   answer, and "is this our interface data?" (run in Wine by tools/ci/run_c_tests.py). */
#define wWinMain launcher_main
#include "../../src/launcher/launcher.c"
#undef wWinMain
#include "check.h"

static void put(const wchar_t *file, const char *text)
{
    wchar_t p[MAX_PATH];
    _snwprintf(p, MAX_PATH, L"%s\\%s", g_dir, file);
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
    _snwprintf(g_dir, MAX_PATH, L"%seep-test\\%s", base, name);
    for (int i = 0; i < 4; i++) {
        _snwprintf(f, MAX_PATH, L"Data\\db\\%s", db[i]);
        put(f, i < 2 ? texture : "same");
        _snwprintf(f, MAX_PATH, EEP_W(EEP_DIR) L"\\screen\\2560x1440\\100\\%s", db[i]);
        put(f, i < 2 ? "textures\\" EEP_TEX_PREFIX "mainmenuback" : "same");
    }
    rows[R_SCREEN].sel = 1;
    rows[R_HUD].sel = 0;
    return ui_is_ours();
}

int wmain(void)
{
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
    return g_failed;
}
