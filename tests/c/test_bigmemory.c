/* The Art of Conquest's 4 GB mark (bigmemory.inc): put on when missing, taken back when the game does not stay open */
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "product.h"
#include "../../src/launcher/bigmemory.inc"
#include "check.h"

static wchar_t dir[MAX_PATH], exe[MAX_PATH];

/* the header of a program: "PE" at 0x80, the characteristics 22 bytes behind it */
static void made_up_exe(WORD mark)
{
    BYTE b[0x100] = { 'M', 'Z' };
    b[0x3c] = 0x80;
    memcpy(b + 0x80, "PE\0\0", 4);
    memcpy(b + 0x80 + 22, &mark, 2);
    FILE *f = _wfopen(exe, L"wb");
    fwrite(b, 1, sizeof b, f);
    fclose(f);
}
static WORD mark_now(void)
{
    WORD m = 0;
    FILE *f = _wfopen(exe, L"rb");
    if (!f) return 0;
    fseek(f, 0x80 + 22, SEEK_SET);
    fread(&m, 2, 1, f);
    fclose(f);
    return m;
}

int main(void)
{
    wchar_t p[MAX_PATH];
    GetTempPathW(MAX_PATH, p);
    _snwprintf(dir, MAX_PATH, L"%lsbig%lu", p, GetCurrentProcessId());
    CreateDirectoryW(dir, NULL);
    _snwprintf(p, MAX_PATH, L"%ls\\" EEP_W(EEP_BACKUP_DIR), dir);
    CreateDirectoryW(p, NULL);
    _snwprintf(exe, MAX_PATH, L"%ls\\EE-AOC.exe", dir);

    made_up_exe(0x0102);
    CHECK("a program without the mark gets it", big_before(dir, exe) == 1 && mark_now() == 0x0122 && big_noted(dir) == 's');
    big_after(dir, exe, 1, 1);
    CHECK("the game stayed open: the mark stays", mark_now() == 0x0122 && big_noted(dir) == 's');
    CHECK("a program with the mark is left alone", big_before(dir, exe) == 0 && mark_now() == 0x0122);
    big_after(dir, exe, 0, 0);
    CHECK("  and keeps it, whatever happens: it was there before", mark_now() == 0x0122);

    made_up_exe(0x0102);
    big_note(dir, NULL);
    int marked = big_before(dir, exe);
    big_undo(dir, exe);
    CHECK("the game could not be started: program and note are as before", marked && mark_now() == 0x0102 && big_noted(dir) == 0);
    marked = big_before(dir, exe);
    big_after(dir, exe, marked, 0);
    CHECK("the game did not stay open: the mark is taken back", marked && mark_now() == 0x0102 && big_noted(dir) == 'n');
    CHECK("  and not put on again", big_before(dir, exe) == 0 && mark_now() == 0x0102);
    big_not_the_reason(dir);
    CHECK("it failed without the mark too: that was not the reason", big_noted(dir) == 0 && big_before(dir, exe) == 1);

    big_note(dir, NULL);
    FILE *f = _wfopen(exe, L"wb");
    fwrite("not a program", 1, 13, f);
    fclose(f);
    CHECK("another file is not written to", big_before(dir, exe) == 0 && big_noted(dir) == 0);
    DeleteFileW(exe);
    CHECK("no program: nothing happens", big_before(dir, exe) == 0);
    return g_failed;
}
