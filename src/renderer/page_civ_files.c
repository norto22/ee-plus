/* page_civ_files.c - the Civilization Builder's Save (form 16) and Load (form 17). */
#include "civ.h"

static int s_file;
static wchar_t s_save_name[48];

static int files(int control)
{
    int n = 0;
    while (n < 4096 && civ_game->line(control, n)) n++;
    return n;
}
static void file_row(Page *p, int row, Place r, int chosen, void *ctx)
{
    wchar_t t[128];
    const char *line = civ_game->line(*(const int *)ctx, row);
    civ_wide(line ? line : "", t, 128);
    page_text(p, (Place){ r.x + 14, r.y, r.w - 28, r.h }, chosen ? PT_INK : PT_TEXT, PF_LEFT | PF_CUT, t);
}
/* the list of saved civilizations; the game's list has the same one chosen. 2: double-clicked or Enter */
static int file_list(Page *p, Place in, int list)
{
    int n = files(list), used;
    if (s_file >= n) s_file = n - 1;
    if (!n) {
        page_text(p, (Place){ in.x, in.y, in.w, 40 }, PT_SMALL_SOFT, PF_LEFT, L"No saved civilizations yet.");
        return 0;
    }
    used = page_list(p, 1, in, (PageRows){ n, ROW_H, file_row, &list }, &s_file);
    if (used && s_file >= 0) civ_game->choose(list, s_file, 1);
    return used;
}
static Place file_box(Page *p, const wchar_t *title)
{
    Place body = page_ground(p, title);
    return page_pan(p, (Place){ (p->w - 1000) / 2, body.y, 1000, body.h }, NULL);
}
static void delete_button(Page *p, int list, int control)
{
    if (!page_button(p, 2, page_foot(p, 0, 240), L"Delete", files(list) && s_file >= 0 ? 0 : PB_OFF)) return;
    civ_game->choose(list, s_file, 1);
    page_press(control);                                  /* the game asks first */
}
static void save_name_read(void)
{
    char t[96];
    page_get_text(SV_NAME, t, sizeof t);
    civ_wide(t, s_save_name, 48);
}
static void save_opened(void) { s_file = -1; save_name_read(); }
static void save_press(void)
{
    char t[96];
    if (!WideCharToMultiByte(CP_ACP, 0, s_save_name, -1, t, sizeof t, NULL, NULL)) return;
    page_set_text(SV_NAME, t);
    page_press(SV_SAVE);
}
static void save_build(Page *p)
{
    Place in = file_box(p, L"Save civilization");
    page_text(p, (Place){ in.x, in.y, 160, 61 }, PT_TEXT, PF_LEFT, L"Name");
    page_field(p, 3, (Place){ in.x + 170, in.y, in.w - 170, 61 }, (PageTyped){ s_save_name, 32, NULL });
    if (file_list(p, (Place){ in.x, in.y + 84, in.w, in.h - 84 }, SV_LIST)) { save_name_read(); page_redraw(); }
    delete_button(p, SV_LIST, SV_DELETE);
    if (page_oval(p, 4, page_foot(p, 1, 260), L"Save", (*s_save_name ? 0 : PB_OFF) | PB_DEFAULT)) save_press();
    if (page_oval(p, 5, page_foot(p, 1, 260), L"Cancel", 0) || page_escape(p)) page_press(SV_CANCEL);
}
static const int save_need[] = { SV_LIST, SV_DELETE, SV_SAVE, SV_CANCEL, SV_NAME };
static PageDef save_page = { .name = "Civilization", .form = 16, .need = save_need, .needs = 5, .build = save_build, .opened = save_opened };
PAGE_REGISTER(save_page)

static void load_opened(void) { s_file = 0; }
static void load_build(Page *p)
{
    int twice = file_list(p, file_box(p, L"Load civilization"), LD_LIST) == 2, any = files(LD_LIST) > 0;
    delete_button(p, LD_LIST, LD_DELETE);
    if (page_oval(p, 4, page_foot(p, 1, 260), L"Load", (any ? 0 : PB_OFF) | PB_DEFAULT) || twice) {
        civ_game->choose(LD_LIST, s_file, 1);
        page_press(LD_LOAD);
    }
    if (page_oval(p, 5, page_foot(p, 1, 260), L"Cancel", 0) || page_escape(p)) page_press(LD_CANCEL);
}
static const int load_need[] = { LD_LIST, LD_DELETE, LD_LOAD, LD_CANCEL };
static PageDef load_page = { .name = "Civilization", .form = 17, .need = load_need, .needs = 4, .build = load_build, .opened = load_opened };
PAGE_REGISTER(load_page)
