/* The settings panel's file and the "Age" texts (panel.c and lang.c included as they are). */
#include "../../src/renderer/panel.c"
#include "../../src/renderer/lang.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static char *text(const char *p)
{
    static char b[4096];
    FILE *f = fopen(p, "rb");
    size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0;
    if (f) fclose(f);
    b[n] = 0;
    return b;
}
static void put(const char *p, const char *t) { FILE *f = fopen(p, "wb"); fputs(t, f); fclose(f); }

int main(void)
{
    char t[MAX_PATH], p[MAX_PATH], q[MAX_PATH + 8];
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);         /* the log's lock, as in the game */
    GetTempPathA(sizeof t, t);
    snprintf(p, sizeof p, "%seep_test_panel_%lu.ini", t, GetCurrentProcessId());
    snprintf(q, sizeof q, "%s.new", p);
    put(p, "; mine\r\n[A]\r\nx=1\r\ny=2\r\n[B]\r\nz=3\r\n");
    ini_load(p);
    ini_set("A", "x", "10"); ini_set("A", "w", "5"); ini_set("C", "n", "7");
    CHECK("the settings are written", ini_store(p));
    CHECK("  with the rest as it was", !strcmp(text(p), "; mine\r\n[A]\r\nx=10\r\ny=2\r\nw=5\r\n[B]\r\nz=3\r\n\r\n[C]\r\nn=7\r\n"));
    CHECK("  and no temporary file is left", GetFileAttributesA(q) == INVALID_FILE_ATTRIBUTES);
    HANDLE h = CreateFileA(p, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);      /* another program has it open */
    ini_load(p);
    ini_set("A", "x", "99");
    CloseHandle(h);                                       /* free again, but its settings were never read */
    int stored = ini_store(p);
    CHECK("a file that cannot be read is not replaced", !stored && strstr(text(p), "x=10") && strstr(text(p), "z=3"));
    DeleteFileA(p);

    BYTE k[256] = { 0 };
    k[DIK_RETURN] = k[DIK_LSHIFT] = 0x80; held_keys(k, 1);
    CHECK("keys pressed while a page is up are not the game's", !k[DIK_RETURN] && !k[DIK_LSHIFT]);
    k[DIK_RETURN] = k[DIK_A] = 0x80; held_keys(k, 0);
    CHECK("  nor the Enter that closed it, while it is held", !k[DIK_RETURN] && k[DIK_A]);
    k[DIK_RETURN] = 0; held_keys(k, 0);
    k[DIK_RETURN] = 0x80; held_keys(k, 0);
    CHECK("  pressed anew it is the game's", k[DIK_RETURN]);

    /* the lobby: a window of its own, while the game stands still with something of EE+'s up (here the panel) */
    HWND was_game = g_panel_hwnd, game = (HWND)(UINT_PTR)0x10, lobby = (HWND)(UINT_PTR)0x20;
    MSG click_in = { .hwnd = lobby, .message = WM_LBUTTONDOWN }, key_in = { .hwnd = lobby, .message = WM_KEYDOWN, .wParam = VK_ESCAPE, .lParam = 1 << 16 };
    g_panel_hwnd = game; s_open = 1;
    msg_hook(HC_ACTION, PM_REMOVE, (LPARAM)&click_in);
    msg_hook(HC_ACTION, PM_REMOVE, (LPARAM)&key_in);
    CHECK("the lobby's window keeps its clicks and keys", click_in.message == WM_LBUTTONDOWN && key_in.message == WM_KEYDOWN);
    click_in.hwnd = key_in.hwnd = game;
    msg_hook(HC_ACTION, PM_REMOVE, (LPARAM)&click_in);
    msg_hook(HC_ACTION, PM_REMOVE, (LPARAM)&key_in);
    CHECK("  the game's own window gives them to what is up", click_in.message == WM_NULL && key_in.message == WM_NULL);
    g_panel_hwnd = was_game; s_open = 0;

    cfg.shadows = 1; cfg.shadow_map = 3072; cfg.shadow_soft = 0; cfg.post = 1;
    sync_from_cfg();
    s_sel[P_COUNTER] ^= 1;
    apply_to_cfg();
    CHECK("another setting keeps the player's own shadow values", cfg.shadow_map == 3072 && cfg.shadow_soft == 0);
    s_sel[P_SHADOWS] = 2;
    apply_to_cfg();
    CHECK("another shadow choice sets them", cfg.shadow_map == 4096 && cfg.shadow_soft == 2);

    eeplus_cfg_t was;
    cfg.vsync = -1; cfg.fps_limit = 77; cfg.shadow_map = 3072; cfg.bloom = 0.123f; cfg.epoch_look = 0; cfg.pixel_light = 1; cfg.haze = 0.7f;
    memcpy(&was, &cfg, sizeof cfg);
    panel_settings_open();
    for (int r = 0; r < P_ROWS; r++) panel_option_choose(r, 0);
    panel_settings_default();
    panel_settings_drop();
    CHECK("Cancel puts every setting back as it was, VSync=game and the player's own numbers too", !memcmp(&was, &cfg, sizeof cfg));

    static WORD blk[40000];
    const wchar_t *s = L"Epoch Bronze";
    blk[0] = 12; memcpy(blk + 1, s, 24);
    CHECK("a text block gets the new words", patch_block((BYTE *)blk, 2 * 40) == 1 && blk[0] == 10 && !memcmp(blk + 1, L"Bronze Age", 20));
    memset(blk, 0, sizeof blk);
    blk[0] = 12; memcpy(blk + 1, s, 24);
    blk[13] = 39000 - 14;
    CHECK("a block larger than the buffer stays as it is", patch_block((BYTE *)blk, sizeof blk) == 0 && blk[0] == 12);
    return g_failed;
}
