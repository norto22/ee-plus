/* a made-up game for the larger limits: the parameter table (84 records of 28 bytes), the instructions that read it,
   and a write that can be made to fail; shared by test_match_limits.c and test_net.c */
static DWORD t_table[84][7];
static UINT_PTR t_begin, t_end;
static BYTE t_code[NREAD][24];
static int t_len[NREAD];
static DWORD *t_stuck, *t_once;          /* t_stuck keeps its value; t_once takes one write and no more */
static int t_markable = 1, t_once_done;
static DWORD *rec(int i) { return t_table[i]; }
static void t_write(DWORD *at, DWORD v)
{
    if (at == t_stuck) return;
    if (at == t_once && t_once_done++) return;
    *at = v;
}
static int t_can_mark(void) { return t_markable; }
static void note_path(char *p, size_t n) { snprintf(p, n, "%s\\" EEP_DIR "\\limits_off.txt", g_dir); }
static int note_there(void) { char p[MAX_PATH]; note_path(p, sizeof p); return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
static void fake_game(int on)
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    WritePrivateProfileStringA("Rules", "LargerLimits", on ? "1" : "0", ini);
    memset(t_table, 0, sizeof t_table);
    for (int i = 0; i < 84; i++) { rec(i)[2] = i + 1; rec(i)[3] = i; }
    rec(22)[4] = 6; rec(23)[4] = 1; rec(26)[4] = 50; rec(26)[5] = 1200;
    t_begin = (UINT_PTR)t_table; t_end = t_begin + sizeof t_table;
    for (int i = 0; i < NREAD; i++) {
        t_len[i] = s_readers[i].n;
        memcpy(t_code[i], s_readers[i].bytes, t_len[i]);
        s_read_at[i] = t_code[i];
    }
    s_table_begin = &t_begin; s_table_end = &t_end;
    s_write = t_write; s_can_mark = t_can_mark;
    t_stuck = t_once = NULL; t_once_done = 0; t_markable = 1;
    limits_reset();
}
static char t_dir[MAX_PATH];
static void test_folder(void)
{
    char t[MAX_PATH], p[MAX_PATH];
    GetTempPathA(sizeof t, t);
    snprintf(g_dir, sizeof g_dir, "%seep_test_limits_%lu", t, GetCurrentProcessId());
    strcpy(t_dir, g_dir);
    CreateDirectoryA(g_dir, NULL);
    snprintf(p, sizeof p, "%s\\" EEP_DIR, g_dir);
    CreateDirectoryA(p, NULL);
}
static void test_folder_gone(void)
{
    static const char *const f[] = { EEP_INI, EEP_LOG, EEP_DIR "\\limits_off.txt" };
    char p[MAX_PATH];
    for (int i = 0; i < 3; i++) { snprintf(p, sizeof p, "%s\\%s", t_dir, f[i]); DeleteFileA(p); }
    snprintf(p, sizeof p, "%s\\" EEP_DIR, t_dir);
    RemoveDirectoryA(p);
    RemoveDirectoryA(t_dir);
}
