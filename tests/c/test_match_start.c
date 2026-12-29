/* The start of the game with the launcher (eeplus_renderer.c included as it is): the launcher changes a HUD file, and the
   data check must take off the new file's amount. This program is its own launcher: a copy of it under the launcher's
   name. This program's own memory lies at the game's addresses. Then: the size of the log. */
#include "../../src/renderer/eeplus_renderer.c"
#include "check.h"
static BYTE t_game[0x5c0000];
extern DWORD t_delta __asm__("eep_cs_delta");
extern volatile LONG t_hits __asm__("eep_cs_hits");

static void put(const char *name, const char *text)
{
    char p[MAX_PATH];
    snprintf(p, sizeof p, "%s\\%s", g_dir, name);
    FILE *f = fopen(p, "wb");
    if (f) { fputs(text, f); fclose(f); }
}
static void folder(const char *name) { char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\%s", g_dir, name); CreateDirectoryA(p, NULL); }
static void gone(const char *name) { char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\%s", g_dir, name); if (!DeleteFileA(p)) RemoveDirectoryA(p); }

int main(void)
{
    char me[MAX_PATH], p[MAX_PATH], t[MAX_PATH];
    GetModuleFileNameA(NULL, me, sizeof me);
    InitializeCriticalSection(&g_logcs);
    if (!_stricmp(strrchr(me, '\\') + 1, LAUNCHER)) {
        snprintf(g_dir, sizeof g_dir, "%s", me);
        *strrchr(g_dir, '\\') = 0;
        put("Data\\Db\\dbuitest.dat", "BBBBBBBB");
        return 0;
    }
    if (&t_game[0] > (BYTE *)0x538200 || &t_game[sizeof t_game] < (BYTE *)0x942900) { printf("FAIL  the made-up game memory is at %p\n", (void *)t_game); return 1; }
    GetTempPathA(sizeof t, t);
    snprintf(g_dir, sizeof g_dir, "%seep_test_start_%lu", t, GetCurrentProcessId());
    CreateDirectoryA(g_dir, NULL);
    folder("Data"); folder("Data\\Db"); folder(EEP_BACKUP_DIR);
    put("Data\\Db\\dbuitest.dat", "A");
    snprintf(p, sizeof p, "%s\\" LAUNCHER, g_dir);
    CHECK("the made-up launcher is there", CopyFileA(me, p, FALSE));
    static const BYTE made[6] = { 0xa3, 0x68, 0x98, 0x91, 0x00, 0xc3 };      /* mov [0x919868], eax; ret */
    DWORD old, v = 1000000;
    memcpy((void *)0x5382ca, made, 6);
    startup_once();
    CHECK("the launcher's new HUD file is the one taken off", t_delta == 8 * 'B');
    VirtualProtect((void *)0x5382ca, 6, PAGE_EXECUTE_READWRITE, &old);
    __asm__ volatile("call *%1" : "+a"(v) : "r"(0x5382ca) : "ecx", "edx", "memory", "cc");
    CHECK("  from the number the game makes", t_hits == 1 && *(DWORD *)0x919868 == 1000000 - 8 * 'B');

    snprintf(p, sizeof p, "%s\\" EEP_LOG, g_dir);
    FILE *f = fopen(p, "wb");
    for (int i = 0; i < 70000; i++) fprintf(f, "line %06d of an old and long log\r\n", i);
    fclose(f);
    ee_log("the newest line");
    f = fopen(p, "rb");
    static char b[LOG_KEEP + 4096];
    size_t n = fread(b, 1, sizeof b - 1, f);
    fclose(f);
    CHECK("a log that is too long is cut to its last part", n > LOG_KEEP / 2 && n < LOG_KEEP + 200);
    CHECK("  from a whole line on, with the newest line", strstr(b, "removed)\r\nline 0") && strstr(b, "the newest line"));

    gone("Data\\Db\\dbuitest.dat"); gone("Data\\Db"); gone("Data"); gone(EEP_BACKUP_DIR "\\session.txt"); gone(EEP_BACKUP_DIR);
    gone(LAUNCHER); gone(EEP_LOG); gone(EEP_INI);
    RemoveDirectoryA(g_dir);
    return g_failed;
}
