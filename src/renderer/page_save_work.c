/* page_save_work.c - what the Saved Games page does: reads and renames the saved games in the folder, and loads,
   saves and deletes through the game's own controls. A save starts with its own length, so one that was cut off
   is listed as unreadable and not loaded. */
#include "page_saves.h"
#include "page_ctl.h"
#include "editor.h"
#include <stdlib.h>
#include <wchar.h>

struct Saves sv;

static void path_of(const wchar_t *name, wchar_t *out)
{
    _snwprintf(out, MAX_PATH - 1, L"%hs\\Data\\Saved Games\\%ls.ees", g_dir, name);
    out[MAX_PATH - 1] = 0;
}
static int cut_off(const wchar_t *name, ULONGLONG size)
{
    wchar_t path[MAX_PATH];
    DWORD length = 0, got = 0;
    path_of(name, path);
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 1;
    int ok = ReadFile(f, &length, 4, &got, NULL) && got == 4 && (ULONGLONG)length + 4 == size;
    CloseHandle(f);
    return !ok;
}
static void add_save(const WIN32_FIND_DATAW *f)
{
    if (sv.saves >= MAX_SAVES || f->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return;
    size_t len = wcslen(f->cFileName);
    if (len < 5 || len - 4 >= 128) return;
    Save *s = &sv.save[sv.saves++];
    wmemcpy(s->name, f->cFileName, len - 4);
    s->name[len - 4] = 0;
    s->at = (ULONGLONG)f->ftLastWriteTime.dwHighDateTime << 32 | f->ftLastWriteTime.dwLowDateTime;
    s->bad = cut_off(s->name, (ULONGLONG)f->nFileSizeHigh << 32 | f->nFileSizeLow);
}
static int order(const void *a, const void *b)
{
    const Save *x = a, *y = b;
    if (sv.by_name || x->at == y->at) return _wcsicmp(x->name, y->name);
    return x->at < y->at ? 1 : -1;
}
void sv_folder_read(void)
{
    wchar_t find[MAX_PATH];
    WIN32_FIND_DATAW f;
    path_of(L"*", find);
    HANDLE h = FindFirstFileW(find, &f);
    sv.saves = 0;
    if (h == INVALID_HANDLE_VALUE) return;
    do add_save(&f); while (FindNextFileW(h, &f));
    FindClose(h);
    qsort(sv.save, (size_t)sv.saves, sizeof sv.save[0], order);
}
static int folder_has(const wchar_t *name)
{
    wchar_t path[MAX_PATH];
    WIN32_FIND_DATAW f;
    path_of(name, path);
    HANDLE h = FindFirstFileW(path, &f);
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
    return h != INVALID_HANDLE_VALUE;
}
/* The game lists scenarios in these same forms: for Play Scenario, and for Load and Save in the Scenario Editor.
   Those stay the game's: the page stands in only for a list of saved games. */
int sv_lists_saves(void *form, int list)
{
    void *c = page_game->control(form, list);
    int n = c ? ctl_game->rows(c, 0) : 0;
    if (g_editor.up) return 0;
    for (int i = 0; i < n && i < 8; i++) {
        wchar_t row[128];
        row[0] = 0;
        ctl_game->row(c, 0, i, row, 128);
        if (!folder_has(row)) return 0;
    }
    return n || !folder_has(L"*");
}
static int found_in(const wchar_t *text, const wchar_t *part)
{
    size_t n = wcslen(part);
    for (; *text; text++) if (!_wcsnicmp(text, part, n)) return 1;
    return !n;
}
/* the saves the search leaves, and where the chosen one is among them (the first when it is gone) */
void sv_view_make(void)
{
    sv.views = 0;
    sv.row = -1;
    for (int i = 0; i < sv.saves; i++) {
        if (!found_in(sv.save[i].name, sv.find)) continue;
        if (!_wcsicmp(sv.save[i].name, sv.chosen)) sv.row = sv.views;
        sv.view[sv.views++] = i;
    }
    if (sv.row < 0 && sv.views && !sv.at->edit) sv.row = 0;
    if (sv.row >= 0) wcscpy(sv.chosen, sv.save[sv.view[sv.row]].name);
}
const Save *sv_chosen(void) { return sv.row >= 0 && sv.row < sv.views ? &sv.save[sv.view[sv.row]] : NULL; }

static int name_fits(const wchar_t *name)
{
    size_t n = wcslen(name);
    return n && !wcspbrk(name, L"\\/:*?\"<>|") && name[n - 1] != L' ' && name[n - 1] != L'.';
}
void sv_rename_chosen(void)
{
    const Save *s = sv_chosen();
    wchar_t from[MAX_PATH], to[MAX_PATH];
    sv.rename = 0;
    if (!s || !wcscmp(s->name, sv.new_name)) return;
    if (!name_fits(sv.new_name)) { sv.note = L"A name cannot end in a dot or a space, or hold \\ / : * ? \" < > |"; return; }
    path_of(s->name, from);
    path_of(sv.new_name, to);
    if (!MoveFileW(from, to)) { sv.note = L"Not renamed: there may be a saved game of this name already."; return; }
    wcscpy(sv.chosen, sv.new_name);
    ctl_reread(sv.at->list);
    sv_folder_read();
}

void sv_when(const Save *s, wchar_t *out)
{
    static const wchar_t *const month[12] = { L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec" };
    FILETIME at = { (DWORD)s->at, (DWORD)(s->at >> 32) }, local;
    SYSTEMTIME t = { 0 };
    FileTimeToLocalFileTime(&at, &local);
    FileTimeToSystemTime(&local, &t);
    _snwprintf(out, 40, L"%d %ls %d, %02d:%02d", t.wDay, month[(t.wMonth + 11) % 12], t.wYear, t.wHour, t.wMinute);
}

/* the chosen save, chosen in the game's list too; 0 when the game does not list it */
static int choose_in_game(const wchar_t *name)
{
    int n = ctl_rows(sv.at->list, 0);
    for (int i = 0; i < n; i++) {
        wchar_t row[128];
        ctl_row(sv.at->list, 0, i, row, 128);
        if (_wcsicmp(row, name)) continue;
        ctl_choose(sv.at->list, 0, i);
        return 1;
    }
    ee_log("pages: the game does not list the saved game %ls", name);
    return 0;
}
void sv_name_to_game(void)
{
    char text[128];
    if (!WideCharToMultiByte(CP_ACP, 0, sv.typed_name, -1, text, sizeof text, NULL, NULL)) text[0] = 0;
    page_set_text(sv.at->edit, text);
}
/* a row was taken: in Save Game its name goes into the name box */
void sv_take_row(void)
{
    const Save *s = sv_chosen();
    if (!s) return;
    wcscpy(sv.chosen, s->name);
    sv.rename = 0;
    sv.note = NULL;
    if (!sv.at->edit) return;
    wcscpy(sv.typed_name, s->name);
    sv_name_to_game();
}
int sv_can_go(void)
{
    if (sv.at->edit) return *sv.typed_name != 0;
    const Save *s = sv_chosen();
    return s && !s->bad;
}
void sv_go(void)
{
    if (!sv_can_go()) return;
    if (sv.at->edit) sv_name_to_game();
    else if (!choose_in_game(sv_chosen()->name)) return;
    if (page_press(sv.at->go) && !sv.at->edit) _snwprintf(page_loading_line, 127, L"%ls", sv_chosen()->name);
}
/* The game asks "Delete selected file?" itself (its question box: page_game.c shows it as a card) and deletes on
   Yes; this page is then opened again and reads the folder anew. Nothing is taken from the list here. */
void sv_delete_chosen(void)
{
    const Save *s = sv_chosen();
    if (s && choose_in_game(s->name)) page_press(sv.at->del);
}
