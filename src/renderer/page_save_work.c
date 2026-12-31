/* page_save_work.c - what the Saved Games page does: reads and renames the saved games in the folder, and loads,
   saves and deletes through the game's own controls. What is known of a saved game's file: its own length less these
   four bytes; a head with names and settings, the match time (ms) last; then parts up to the very end, each with 0,
   0xe7, its kind, its size and that many bytes. A part that begins with "PK01" is packed: its real size, 0, and the
   packed bytes. A file that is not as long as it says is unreadable; so is one with a part that does not unpack,
   which is tried for the save that is chosen. */
#include "page_saves.h"
#include "page_ctl.h"
#include "editor.h"
#include "../third_party/blast.h"
#include <stdlib.h>
#include <wchar.h>

struct Saves sv;

static void path_of(const wchar_t *name, wchar_t *out)
{
    _snwprintf(out, MAX_PATH - 1, L"%hs\\Data\\Saved Games\\%ls.ees", g_dir, name);
    out[MAX_PATH - 1] = 0;
}
#define HEAD 16384                                        /* the first part begins within this */
#define PART_MOST (64u << 20)
static DWORD word_at(const BYTE *b) { DWORD v; memcpy(&v, b, 4); return v; }
static int read_at(HANDLE f, DWORD at, void *to, DWORD n)
{
    DWORD got = 0;
    return SetFilePointer(f, (LONG)at, NULL, FILE_BEGIN) == at && ReadFile(f, to, n, &got, NULL) && got == n;
}
typedef struct { const BYTE *in; unsigned n, out, most; } Flow;
static unsigned flow_in(void *how, unsigned char **buf)
{
    Flow *f = how;
    unsigned n = f->n;
    *buf = (unsigned char *)f->in;
    f->n = 0;
    return n;
}
/* cppcheck-suppress constParameterCallback */
static int flow_out(void *how, unsigned char *buf, unsigned n)
{
    Flow *f = how;
    (void)buf;
    if (n > f->most - f->out) return 1;
    f->out += n;
    return 0;
}
/* a part's data: 1 when it is not packed, or unpacks to the size it says */
static int part_whole(HANDLE f, DWORD at, DWORD size)
{
    BYTE head[12];
    if (size < 12 || !read_at(f, at, head, 12) || memcmp(head, "PK01", 4)) return 1;
    BYTE *data = size <= PART_MOST ? malloc(size) : NULL;
    if (!data) return 1;                                  /* no room to try it: the game may */
    Flow flow = { data + 12, size - 12, 0, word_at(head + 4) };
    int ok = read_at(f, at, data, size) && !blast(flow_in, &flow, flow_out, &flow, NULL, NULL) && flow.out == flow.most;
    free(data);
    return ok;
}
/* the parts from here on end exactly where the file does; whole (may be 0): do they unpack? */
static int parts_fit(HANDLE f, DWORD at, DWORD size, int *whole)
{
    DWORD part[4];
    while (at < size) {
        if (size - at < 16 || !read_at(f, at, part, 16) || part[0] || part[1] != 0xe7 || part[3] > size - at - 16) return 0;
        if (whole && !part_whole(f, at + 16, part[3])) *whole = 0;
        at += 16 + part[3];
    }
    return 1;
}
/* what the file is; unpack: also try its packed parts */
static void look_at(Save *s, DWORD size, int unpack)
{
    static const BYTE first[12] = { 0, 0, 0, 0, 0xe7, 0, 0, 0, 1, 0, 0, 0 };
    static BYTE head[HEAD];
    wchar_t path[MAX_PATH];
    DWORD length = 0, n = size < HEAD ? size : HEAD;
    path_of(s->name, path);
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    s->bad = 1;
    if (f == INVALID_HANDLE_VALUE) return;
    if (read_at(f, 0, &length, 4) && length + 4 == size && read_at(f, 0, head, n)) {
        s->bad = 0;
        s->doubt = 1;
        for (DWORD i = 8; s->doubt && i + 12 <= n; i++) {
            int whole = 1;
            if (memcmp(head + i, first, 12) || !parts_fit(f, i, size, unpack ? &whole : NULL)) continue;
            s->doubt = 0;
            s->bad = !whole;
            s->ms = word_at(head + i - 4);
        }
    }
    CloseHandle(f);
}
/* the save that may be loaded next, once */
static void look_closely(Save *s)
{
    wchar_t path[MAX_PATH];
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (s->looked || s->bad) return;
    s->looked = 1;
    path_of(s->name, path);
    if (GetFileAttributesExW(path, GetFileExInfoStandard, &a) && !a.nFileSizeHigh) look_at(s, a.nFileSizeLow, 1);
    if (s->bad) ee_log("pages: the saved game %ls is damaged: a part of it does not unpack", s->name);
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
    s->bad = f->nFileSizeHigh != 0;
    s->doubt = s->looked = 0;
    s->ms = 0;
    if (!s->bad) look_at(s, f->nFileSizeLow, 0);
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
    if (sv.row < 0) return;
    wcscpy(sv.chosen, sv.save[sv.view[sv.row]].name);
    if (!sv.at->edit) look_closely(&sv.save[sv.view[sv.row]]);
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
