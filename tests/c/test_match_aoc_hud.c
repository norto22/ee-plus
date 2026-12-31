/* The Art of Conquest's interface tables are only in Data\data.ssa: the panels of a match are read from there
   (hud.c), and its minimap's code is checked before it is looked for (minimap.c). */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include "aoc_fake.h"
#include "../../src/renderer/hud.c"
#include "../../src/renderer/rings.c"
#include "../../src/renderer/minimap.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

/* a table with one record: its name, and four shares at the given place */
static DWORD record(BYTE *to, const char *name, int at, float a, float b, float c, float d)
{
    float v[4] = { a, b, c, d };
    memset(to, 0, 700);
    strcpy((char *)to, name);
    memcpy(to + at, v, sizeof v);
    return 700;
}
static void put32(FILE *f, DWORD v) { fwrite(&v, 1, 4, f); }
static void archive(const char *path)
{
    static BYTE back[2100], ctrl[2800];
    record(back, "SRM Unit Info Translucent BG", 200, 0.72f, 0.94f, 0, 0.17f);
    record(back + 700, "SRM Minimap Top Book End Left Edge", 200, 0.715f, 0.85f, 0.81f, 0.84f);
    record(back + 1400, "SRM No-Unit-Info Background", 200, 0.90f, 0.94f, 0, 0.175f);
    record(ctrl, "SRMMiniMap*", 632, 0.84f, 0.99f, 0.94f, 0.73f);
    record(ctrl + 700, "SRMSB: Civ Unit Name*", 632, 0, 0.16f, 0.77f, 0.75f);
    record(ctrl + 1400, "SRMTitle*", 632, 0.31f, 0.69f, 0.028f, 0);
    record(ctrl + 2100, "SRMCiv Selector/Builder*", 632, 0.09f, 0.126f, 0.028f, 0);
    const char *name[2] = { "db\\dbuiback.dat", "db\\dbuicontrols.dat" };
    const BYTE *data[2] = { back, ctrl };
    const DWORD size[2] = { sizeof back, sizeof ctrl };
    DWORD dir = 0, at;
    for (int i = 0; i < 2; i++) dir += (DWORD)strlen(name[i]) + 1 + 16;
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite("rass", 1, 4, f); put32(f, 1); put32(f, 0); put32(f, dir);
    at = 16 + dir;
    for (int i = 0; i < 2; i++) {
        DWORD n = (DWORD)strlen(name[i]) + 1;
        put32(f, n); fwrite(name[i], 1, n, f); put32(f, at); put32(f, at + size[i] - 1); put32(f, size[i]);
        at += size[i];
    }
    for (int i = 0; i < 2; i++) fwrite(data[i], 1, size[i], f);
    fclose(f);
}

int main(void)
{
    char t[MAX_PATH], p[MAX_PATH];
    DllMain(GetModuleHandleW(NULL), DLL_PROCESS_ATTACH, NULL);
    CHECK("The Art of Conquest's addresses can be made up", aoc_image());
    GetTempPathA(sizeof t, t);
    snprintf(g_dir, sizeof g_dir, "%seep_test_aochud_%lu", t, GetCurrentProcessId());
    CreateDirectoryA(g_dir, NULL);
    snprintf(p, sizeof p, "%s\\Data", g_dir); CreateDirectoryA(p, NULL);
    snprintf(p, sizeof p, "%s\\Data\\data.ssa", g_dir);
    archive(p);
    const HudLayout *l = hud_layout();
    CHECK("the panels are read out of the archive", l && l->unit_right > 0.16f && l->unit_right < 0.18f && l->title_left > 0.3f && l->info_right == 0);
    DeleteFileA(p);

    CHECK("the minimap's code is this program's", EE_MINIMAP == A(0x5240b3) && EE_MINIMAP_END == A(0x524418));
    aoc_dw(0x5240b3, 0x83ec8b55); aoc_dw(0x524418, 0xe8f18b56);
    CHECK("  its bytes are there", minimap_code_ok());
    aoc_flip(0x5240b4);
    DWORD stack[4] = { A(0x5240c0), 0, 0, 0 };
    CHECK("another byte there: no minimap is taken for the game's", !minimap_code_ok() && !minimap_is_games(stack));
    return g_failed;
}
