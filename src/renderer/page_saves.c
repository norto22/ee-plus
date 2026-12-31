/* page_saves.c - EE+'s Saved Games page, over the game's three screens for it: Play Saved Game from the menu
   (form 13) and, in a match, Play Saved Game (form 4) and Save Game (form 3). The list on the page is read from
   the folder (the game's list has names only); what is chosen is chosen in the game's list too, and the game's
   own Load, Save, Delete and Cancel are pressed. A save that was cut off or damaged is listed as unreadable and not
   loaded (page_save_work.c). */
#include "page_saves.h"
#include "page_ctl.h"
#include <wchar.h>

static const Screen from_menu = { 394, 393, 392, 390, 0, L"Saved Games", L"Load" };
static const Screen in_match = { 141, 143, 142, 144, 0, L"Play Saved Game", L"Load" };
static const Screen to_save = { 133, 137, 136, 138, 134, L"Save Game", L"Save" };

static void save_row(Page *p, int i, Place r, int on, void *ctx)
{
    (void)ctx;
    const Save *s = &sv.save[sv.view[i]];
    wchar_t at[40];
    sv_when(s, at);
    float side = r.w < 700 ? 250.0f : 290.0f;
    page_text(p, (Place){ r.x + 16, r.y, r.w - side - 40, r.h }, on ? PT_INK : PT_TEXT, PF_LEFT | PF_CUT, s->name);
    page_text(p, (Place){ r.x + r.w - side - 16, r.y, side, r.h }, on ? PT_SMALL_INK : PT_SMALL_SOFT, PF_RIGHT, s->bad ? L"Unreadable" : at);
}
static void list(Page *p, Place r)
{
    if (!sv.views) {
        page_text(p, r, PT_SOFT, PF_CENTER | PF_WRAP, sv.saves ? L"No saved game has this in its name." : L"No saved games yet.");
        return;
    }
    int did = page_list(p, 2, r, (PageRows){ sv.views, 60, save_row, NULL }, &sv.row);
    if (did) sv_take_row();
    if (did == 2) sv_go();
}
static void footer_buttons(Page *p, int rename)
{
    const Save *s = sv_chosen();
    if (rename && page_button(p, 3, page_foot(p, 0, 220), L"Rename", s ? 0 : PB_OFF)) {
        sv.rename = 1;
        sv.note = NULL;
        wcscpy(sv.new_name, s->name);
    }
    if (page_button(p, 4, page_foot(p, 0, 220), L"Delete", s && page_shows(sv.at->del) ? 0 : PB_OFF)) sv_delete_chosen();
}
/* what is known of the chosen save */
static void details(Page *p, Place r)
{
    Place in = page_parch(p, r, NULL);
    const Save *s = sv_chosen();
    if (!s) return;
    page_text(p, (Place){ in.x, in.y, in.w, 84 }, PT_HEADING_INK, PF_LEFT | PF_CUT, s->name);
    wchar_t at[40];
    sv_when(s, at);
    page_text(p, (Place){ in.x, in.y + 104, 130, 40 }, PT_INK, PF_LEFT, L"Saved");
    page_text(p, (Place){ in.x + 140, in.y + 104, in.w - 140, 40 }, PT_INK, PF_RIGHT, at);
    if (s->ms / 3600000 < 1000 && s->ms) {
        unsigned sec = s->ms / 1000;
        wchar_t time[24];
        _snwprintf(time, 24, L"%u:%02u:%02u", sec / 3600, sec / 60 % 60, sec % 60);
        page_text(p, (Place){ in.x, in.y + 150, 200, 40 }, PT_INK, PF_LEFT, L"Match time");
        page_text(p, (Place){ in.x + 210, in.y + 150, in.w - 210, 40 }, PT_INK, PF_RIGHT, time);
    }
    if (s->bad || s->doubt)
        page_text(p, (Place){ in.x, in.y + 206, in.w, 120 }, PT_INK, PF_LEFT | PF_TOP | PF_WRAP,
                  s->bad ? L"This file is unreadable: a part of it is missing or damaged, so it cannot be loaded."
                         : L"This file is not built like a saved game: it may be damaged.");
    if (sv.note) page_text(p, (Place){ in.x, in.y + 340, in.w, 120 }, PT_INK, PF_LEFT | PF_TOP | PF_WRAP, sv.note);
    if (!sv.rename) return;
    page_text(p, (Place){ in.x, in.y + in.h - 180, in.w, 40 }, PT_INK, PF_LEFT, L"New name");
    page_field(p, 8, (Place){ in.x, in.y + in.h - 136, in.w, 60 }, (PageTyped){ sv.new_name, 100, NULL });
    if (page_button(p, 9, (Place){ in.x, in.y + in.h - 62, in.w, 62 }, L"Use this name", PB_DEFAULT)) sv_rename_chosen();
}

/* from the menu: the whole screen */
static void full_build(Page *p)
{
    Place body = page_ground(p, sv.at->title), col[2];
    static const float weights[2] = { 1.6f, 1 };
    page_field(p, 1, (Place){ p->w - 48 - 460, 40, 460, 62 }, (PageTyped){ sv.find, 48, L"Type to find" });
    sv_view_make();
    page_columns(body, weights, 2, 19, col);
    Place in = page_pan(p, col[0], NULL);
    if (page_button(p, 7, (Place){ in.x + in.w - 260, in.y, 260, 56 }, sv.by_name ? L"By name" : L"Newest first", 0)) {
        sv.by_name = !sv.by_name;
        sv_folder_read();
        sv_view_make();
        page_redraw();
    }
    list(p, (Place){ in.x, in.y + 70, in.w, in.h - 70 });
    details(p, col[1]);
    footer_buttons(p, 1);
    if (page_oval(p, 6, page_foot(p, 1, 240), sv.at->go_word, sv_can_go() ? PB_DEFAULT : PB_OFF)) sv_go();
    if (page_oval(p, 5, page_foot(p, 1, 240), L"Back", 0) || page_escape(p)) {
        if (sv.rename) sv.rename = 0, page_redraw();
        else page_press(sv.at->cancel);
    }
}
/* in a match: the game's silver frame in the middle, the match behind */
static void match_build(Page *p)
{
    /* wide enough to cover the game's own frame, which is painted with its screen and is no control to hide */
    Place in = page_silver(p, (Place){ p->w * 0.11f, 70, p->w * 0.78f, 940 });
    page_text(p, (Place){ in.x, in.y, in.w, 60 }, PT_TITLE, PF_LEFT, sv.at->title);
    sv_view_make();
    float below = sv.at->edit ? 172.0f : 90.0f;
    list(p, (Place){ in.x, in.y + 78, in.w, in.h - 78 - below });
    float y = in.y + in.h - 70;
    if (sv.at->edit && page_field(p, 8, (Place){ in.x, y - 82, in.w, 62 }, (PageTyped){ sv.typed_name, 100, L"Name of the saved game" })) {
        wcscpy(sv.chosen, sv.typed_name);
        sv_name_to_game();
    }
    if (page_button(p, 4, (Place){ in.x, y, 220, 70 }, L"Delete", sv_chosen() && page_shows(sv.at->del) ? 0 : PB_OFF)) sv_delete_chosen();
    if (page_oval(p, 5, (Place){ in.x + in.w - 499, y, 240, 70 }, L"Cancel", 0) || page_escape(p))
        page_press(sv.at->cancel);
    if (page_oval(p, 6, (Place){ in.x + in.w - 240, y, 240, 70 }, sv.at->go_word, sv_can_go() ? PB_DEFAULT : PB_OFF)) sv_go();
}

static void start(const Screen *screen)
{
    sv.at = screen;
    sv.rename = 0;
    sv.note = NULL;
    sv.find[0] = sv.chosen[0] = sv.typed_name[0] = 0;
    sv_folder_read();
}
static void menu_opened(void)
{
    start(&from_menu);
    if (!MultiByteToWideChar(CP_ACP, 0, page_wanted_save, -1, sv.chosen, 128)) sv.chosen[0] = 0;
    sv.chosen[127] = 0;
    wchar_t *dot = wcsrchr(sv.chosen, L'.');
    if (dot) *dot = 0;
    page_wanted_save[0] = 0;
}
static void load_opened(void) { start(&in_match); }
static void save_opened(void)
{
    start(&to_save);
    char text[128];
    page_get_text(sv.at->edit, text, sizeof text);         /* the game's own offer of a name */
    if (!MultiByteToWideChar(CP_ACP, 0, text, -1, sv.typed_name, 100)) sv.typed_name[0] = 0;
    sv.typed_name[99] = 0;
    wcscpy(sv.chosen, sv.typed_name);
}

static int menu_fits(void *form) { return sv_lists_saves(form, from_menu.list); }
static int load_fits(void *form) { return sv_lists_saves(form, in_match.list); }
static int save_fits(void *form) { return sv_lists_saves(form, to_save.list); }

static const int menu_need[] = { 394, 393, 392, 390 };
static const int load_need[] = { 141, 143, 142, 144 };
static const int save_need[] = { 133, 137, 136, 138, 134 };
static PageDef menu_page = { .name = "SavedGames", .form = 13, .need = menu_need, .needs = 4, .build = full_build, .opened = menu_opened,
                             .fits = menu_fits };
static PageDef load_page = { .name = "SavedGames", .form = 4, .need = load_need, .needs = 4, .flags = PAGE_OVER_GAME,
                             .build = match_build, .opened = load_opened, .fits = load_fits };
static PageDef save_page = { .name = "SavedGames", .form = 3, .need = save_need, .needs = 5, .flags = PAGE_OVER_GAME,
                             .build = match_build, .opened = save_opened, .fits = save_fits };
PAGE_REGISTER(menu_page)
PAGE_REGISTER(load_page)
PAGE_REGISTER(save_page)
