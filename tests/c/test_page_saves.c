/* The Saved Games page on a made-up game: what it lists, a save that was cut off, and that Load, Save, Delete
   (only after Yes), Rename and Cancel do what they say, in the menu and in a match. */
#include "../../src/renderer/page_saves.c"
#include "../../src/renderer/page_save_work.c"
#include "page_fake.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

#define FOLDER "build/tests/saves/Data/Saved Games"
#define ASK_ID 30000                                      /* the kit's ids of a question's answers: none here */

/* the game's list: the folder's names in order, as it lists them */
static const char *g_listed[8] = { "Cut off", "Greek 2", "Highlands", "My island" };
static int g_rows = 4, g_picked = -1, g_reread;
static int l_rows(void *c, int combo) { (void)c; (void)combo; return g_rows; }
static void l_row(void *c, int combo, int i, wchar_t *out, int cap) { (void)c; (void)combo; _snwprintf(out, cap, L"%hs", g_listed[i]); }
static int l_chosen(void *c, int combo) { (void)c; (void)combo; return g_picked; }
static void l_choose(void *c, int combo, int i) { (void)c; (void)combo; g_picked = i; }
static void l_reread(void *c)
{
    (void)c;
    g_reread++;
    for (int i = 0; i < 4; i++) if (!strcmp(g_listed[i], "My island")) g_listed[i] = "Renamed";
}
static const CtlGame fake_ctl = { l_rows, l_row, l_chosen, l_choose, l_reread, NULL, NULL, NULL, NULL };

static Form menu = { .id = 13 }, load = { .id = 4 }, save = { .id = 3 }, other = { .id = 500 };

/* a save begins with its length less those four bytes; short: what a save cut off looks like */
static void make(const char *name, int day, int shorter)
{
    char path[MAX_PATH];
    snprintf(path, sizeof path, FOLDER "/%s.ees", name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    DWORD length = 96;
    char body[96] = { 0 };
    fwrite(&length, 4, 1, f);
    fwrite(body, 1, sizeof body - shorter, f);
    fclose(f);
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    SYSTEMTIME t = { 2026, 12, 0, (WORD)day, 21, 14, 0, 0 };
    FILETIME ft;
    SystemTimeToFileTime(&t, &ft);
    SetFileTime(h, NULL, NULL, &ft);
    CloseHandle(h);
}
static int there(const char *name)
{
    char path[MAX_PATH];
    snprintf(path, sizeof path, FOLDER "/%s.ees", name);
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}
static void folder_new(void)
{
    static const char *const old[] = { "Renamed", "Cut off", "Greek 2", "Highlands", "My island" };
    char path[MAX_PATH];
    CreateDirectoryA("build/tests/saves", NULL);
    CreateDirectoryA("build/tests/saves/Data", NULL);
    CreateDirectoryA(FOLDER, NULL);
    for (int i = 0; i < 5; i++) { snprintf(path, sizeof path, FOLDER "/%s.ees", old[i]); DeleteFileA(path); }
    make("Cut off", 28, 30);
    make("Highlands", 27, 0);
    make("Greek 2", 26, 0);
    make("My island", 25, 0);
    g_listed[3] = "My island";
}
static void visit(Form *f)
{
    g_form = &other; page_frame();
    for (int i = 0; i < f->n; i++) f->c[i].fired = 0;
    g_picked = -1;
    g_form = f; page_frame();
}
static int fired(Form *f, int id) { return ((Ctl *)f_control(f, id))->fired; }
/* the row of the list at this place from its top */
static void click_row(int i)
{
    const PagePart *a = part_with(2);
    if (!a) return;
    float s = page_shown_page()->look.s;
    g_mx = (a->r.x + a->r.w / 2) * s;
    g_my = (a->r.y + 60 * i + 25) * s;
    Sleep(510);                                           /* not a second click */
    page_frame(); page_click(); page_frame();
}

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    page_game = &fake;
    ctl_game = &fake_ctl;
    snprintf(g_dir, sizeof g_dir, "build/tests/saves");
    add(&menu, 394, L""); add(&menu, 393, L"Load"); add(&menu, 392, L"Delete"); add(&menu, 390, L"Cancel");
    add(&load, 141, L""); add(&load, 143, L"Load"); add(&load, 142, L"Delete"); add(&load, 144, L"Cancel");
    add(&save, 133, L""); add(&save, 137, L"Save"); add(&save, 136, L"Delete"); add(&save, 138, L"Cancel"); add(&save, 134, L"");
    folder_new();

    const char *const first = g_listed[0];
    g_listed[0] = "The Battle of Hastings";
    visit(&load);
    CHECK("a list of scenarios in the same form stays the game's", !*page_open_name());
    g_listed[0] = first;
    g_rows = 0; visit(&menu);
    CHECK("  and so does an empty one while there are saved games", !*page_open_name());
    g_rows = 4; page_frame();
    CHECK("  until the game has filled it", !strcmp(page_open_name(), "SavedGames"));
    g_editor.up = 1; visit(&load);
    CHECK("the Scenario Editor keeps its own Load", !*page_open_name());
    g_editor.up = 0;

    visit(&menu);
    CHECK("the page opens on Play Saved Game", !strcmp(page_open_name(), "SavedGames"));
    CHECK("every saved game is listed, newest first", sv.saves == 4 && !wcscmp(sv.save[0].name, L"Cut off") && !wcscmp(sv.save[3].name, L"My island"));
    CHECK("a save that was cut off is unreadable", sv.save[0].bad && !sv.save[1].bad);
    click(6);
    CHECK("  and cannot be loaded", !fired(&menu, 393));
    click_row(1);
    click(6);
    CHECK("Load presses the game's Load with the save chosen in the game's list", fired(&menu, 393) == 1 && g_picked == 2);

    visit(&menu);
    click_row(2);
    click(4);
    CHECK("Delete presses the game's Delete on that save", fired(&menu, 392) == 1 && g_picked == 1);
    CHECK("  and leaves the question to the game, the row staying until the file has gone", !part_with(ASK_ID) && sv.saves == 4);

    visit(&menu);
    click(5);
    CHECK("Back presses the game's Cancel", fired(&menu, 390) == 1);
    visit(&menu); key(0x01);
    CHECK("  and so does Esc", fired(&menu, 390) == 1);

    visit(&menu);
    click(1); key(0x1e);
    CHECK("typing in the search leaves the saves that have it", sv.views == 0 || sv.views < sv.saves);

    visit(&menu);
    click_row(3);
    click(3);
    CHECK("Rename asks for a name, the old one in it", !wcscmp(sv.new_name, L"My island"));
    wcscpy(sv.new_name, L"a/b");
    click(9);
    CHECK("  a name a file cannot have changes nothing", there("My island") && sv.note);
    click(3);
    wcscpy(sv.new_name, L"Highlands");
    click(9);
    CHECK("  nor does the name of another save", there("My island") && there("Highlands"));
    click(3);
    wcscpy(sv.new_name, L"Renamed");
    click(9);
    CHECK("  a new name renames the file and the game reads its list again", !there("My island") && there("Renamed") && g_reread == 1);
    visit(&menu);
    click(3); key(0x01);
    CHECK("  Esc leaves the renaming, not the page", !fired(&menu, 390) && !sv.rename);

    snprintf(page_wanted_save, sizeof page_wanted_save, "Greek 2.ees");
    visit(&menu);
    CHECK("a save chosen on Single Player is chosen here", sv_chosen() && !wcscmp(sv_chosen()->name, L"Greek 2") && !*page_wanted_save);

    folder_new();
    visit(&load);
    click_row(1); click(6);
    CHECK("in a match, Load presses the game's Load", fired(&load, 143) == 1 && g_picked == 2);
    visit(&load); click(5);
    CHECK("  Cancel the game's Cancel", fired(&load, 144) == 1);
    visit(&load); click_row(1); click(4);
    CHECK("  Delete presses the game's Delete", fired(&load, 142) == 1 && !part_with(ASK_ID));

    folder_new();
    snprintf(save.c[4].text, 64, "Offered");
    visit(&save);
    CHECK("Save Game starts with the game's own name", !wcscmp(sv.typed_name, L"Offered") && sv.row == -1);
    click_row(1);
    CHECK("  a row puts its name into the game's name box", !strcmp(save.c[4].text, "Highlands"));
    click(8); key(0x1e);
    CHECK("  what is typed goes into it", !strcmp(save.c[4].text, "Highlandsa"));
    click(6);
    CHECK("  Save presses the game's Save", fired(&save, 137) == 1);
    visit(&save); click(5);
    CHECK("  Cancel the game's Cancel", fired(&save, 138) == 1);
    visit(&save); click_row(1); click(4);
    CHECK("  Delete presses the game's Delete", fired(&save, 136) == 1 && !part_with(ASK_ID));

    folder_new();
    Form *const forms[3] = { &menu, &load, &save };
    static const char *const what[3] = { "saves", "loadgame", "savegame" };
    static const int sizes[3][2] = { { 1280, 720 }, { 1920, 1080 }, { 3440, 1440 } };
    for (int s = 0; s < 3; s++) {
        g_w = sizes[s][0]; g_h = sizes[s][1];
        for (int i = 0; i < 3; i++) {
            visit(forms[i]);
            g_mx = g_my = 0; page_frame();
            layout_fine(what[i]);
            picture(what[i]);
        }
    }
    return g_failed;
}
