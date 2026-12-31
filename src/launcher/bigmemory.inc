/* bigmemory.inc - EE+ 3.13.0 (#109): The Art of Conquest's program can use 2 GB of memory, which a few matches fill
 * (the match report then has no picture). Empire Earth's own exe is already marked for 4 GB. The mark is one bit in the
 * program's header: it goes on before a start when it is missing, and comes off again when the game does not stay open
 * with it. EEPlus-backup\bigmemory.txt remembers who set it: "set" for the uninstaller, "no" to leave this game as it is.
 */
enum { BIG_AWARE = 0x0020 };

/* where the header's characteristics are, 0: this is no program of the expected kind */
static long big_place(FILE *f, WORD *now)
{
    DWORD pe = 0;
    char sign[4] = { 0 };
    if (fseek(f, 0x3c, SEEK_SET) || fread(&pe, 4, 1, f) != 1 || pe > 0x10000) return 0;
    if (fseek(f, (long)pe, SEEK_SET) || fread(sign, 1, 4, f) != 4 || memcmp(sign, "PE\0\0", 4)) return 0;
    if (fseek(f, (long)pe + 22, SEEK_SET) || fread(now, 2, 1, f) != 1) return 0;
    return (long)pe + 22;
}
/* 1: the mark was changed now. A program that cannot be written (it runs, or the folder is protected) stays. */
static int big_mark(const wchar_t *exe, int on)
{
    FILE *f = _wfopen(exe, L"r+b");
    if (!f) return 0;
    WORD now = 0;
    const long at = big_place(f, &now);
    const WORD want = (WORD)(on ? now | BIG_AWARE : now & ~BIG_AWARE);
    const int done = at && want != now && !fseek(f, at, SEEK_SET) && fwrite(&want, 2, 1, f) == 1;
    return !fclose(f) && done;
}
static void big_note_path(const wchar_t *dir, wchar_t *out) { _snwprintf(out, MAX_PATH - 1, L"%ls\\" EEP_W(EEP_BACKUP_DIR) L"\\bigmemory.txt", dir); out[MAX_PATH - 1] = 0; }
/* what was noted: 's' set by EE+, 'n' the game did not stay open with it, 0 nothing */
static char big_noted(const wchar_t *dir)
{
    wchar_t p[MAX_PATH];
    big_note_path(dir, p);
    FILE *f = _wfopen(p, L"rb");
    if (!f) return 0;
    const int c = fgetc(f);
    fclose(f);
    return c == 's' || c == 'n' ? (char)c : 0;
}
static void big_note(const wchar_t *dir, const char *word)
{
    wchar_t p[MAX_PATH];
    big_note_path(dir, p);
    if (!word) { DeleteFileW(p); return; }
    FILE *f = _wfopen(p, L"wb");
    if (f) { fprintf(f, "%s\r\n", word); fclose(f); }
}
/* before a start: 1 when the mark was put on for it */
static int big_before(const wchar_t *dir, const wchar_t *exe)
{
    if (big_noted(dir) == 'n' || !big_mark(exe, 1)) return 0;
    big_note(dir, "set");
    return 1;
}
/* after it: ran 1 = the game stayed open. marked: this start's mark, which comes off when it did not. */
static void big_after(const wchar_t *dir, const wchar_t *exe, int marked, int ran)
{
    if (ran || !marked || !big_mark(exe, 0)) return;
    big_note(dir, "no");
}
/* the game was not started at all: that says nothing about the mark, so the program and the note are as before */
static void big_undo(const wchar_t *dir, const wchar_t *exe) { if (big_mark(exe, 0)) big_note(dir, NULL); }
/* the second try, without the mark, failed too: the mark was not the reason */
static void big_not_the_reason(const wchar_t *dir) { if (big_noted(dir) == 'n') big_note(dir, NULL); }
