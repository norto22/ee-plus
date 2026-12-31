/* page_civ.c - the Civilization Builder (#115), and a civilization that is only looked at in a
   match. Control ids from dbuicontrols.dat, forms 7, 16 and 17.
   The game keeps both lists of bonuses as lines of "Category/Name/order/id/level/cost/percent"; a line without an id is
   a category's name. A bonus is bought or given back by its line's double-click: the game counts the points. */
#include "civ.h"
#include <stdio.h>

static const int civ_need[] = { CB_NAME, CB_LOAD, CB_FREE, CB_CHOSEN, CB_SPENT, CB_LEFT, CB_SAVE, CB_BACK, CB_ACCEPT };
static Bonuses s_chosen, s_free;
static Rows s_rows, s_mine;
static int s_tab, s_pick = -1, s_mine_pick = -1, s_ask_clear;
static wchar_t s_civ_name[48];
#define REMOVE_W 132.0f

static void name_read(void)
{
    char t[96];
    civ_game->label(CB_NAME, t, sizeof t);
    civ_wide(t, s_civ_name, 48);
}
static void name_write(void)
{
    char t[96];
    if (WideCharToMultiByte(CP_ACP, 0, s_civ_name, -1, t, sizeof t, NULL, NULL)) civ_game->set_label(CB_NAME, t);
}
static void civ_opened(void)
{
    name_read();
    s_pick = s_mine_pick = -1;
    s_ask_clear = 0;
}
static void chosen_row(Page *p, int row, Place r, int chosen, void *ctx)
{
    const Row *one = &((Rows *)ctx)->r[row];
    civ_draw(p, one, r, chosen && !one->heading ? PT_SMALL_INK : PT_SMALL, REMOVE_W);
    if (one->heading) return;
    Place slab = { r.x + r.w - REMOVE_W, r.y + 3, REMOVE_W - 4, r.h - 6 };
    look_button(&p->look, slab, LOOK_NORMAL);
    page_text(p, slab, PT_SMALL_INK, PF_CENTER, L"Remove");
}
static void free_row(Page *p, int row, Place r, int chosen, void *ctx)
{
    const Row *one = &((Rows *)ctx)->r[row];
    int dear = !one->heading && one->b->cost > civ_number(CB_LEFT);
    civ_draw(p, one, r, chosen && !one->heading ? PT_SMALL_INK : dear ? PT_SMALL_SOFT : PT_SMALL, 0);
}
static void chosen_panel(Page *p, Place r)
{
    Place in = page_pan(p, r, L"Chosen");
    if (!s_chosen.n) {
        page_text(p, (Place){ in.x, in.y, in.w, 90 }, PT_SMALL_SOFT, PF_LEFT | PF_TOP | PF_WRAP, L"No bonuses yet. Choose them on the right.");
        return;
    }
    civ_rows(&s_chosen, -1, &s_mine);
    int used = page_list(p, 2, in, (PageRows){ s_mine.n, ROW_H, chosen_row, &s_mine }, &s_mine_pick);
    int by_key = used == 2 && page_list_x < 0, by_mouse = used && page_list_x > in.w - REMOVE_W - 14;
    const Row *picked = s_mine_pick >= 0 && s_mine_pick < s_mine.n ? &s_mine.r[s_mine_pick] : NULL;
    if (picked && !picked->heading && (by_key || by_mouse)) civ_move(CB_CHOSEN, picked->b->line);
}
static void free_panel(Page *p, Place r)
{
    static const wchar_t *const tab[TABS] = { L"Economy", L"Military", L"Buildings" };
    static const float weights[TABS] = { 1, 1, 1 };
    Place in = page_pan(p, r, NULL), t[TABS];
    page_columns((Place){ in.x, in.y, in.w, 61 }, weights, TABS, 10, t);
    for (int i = 0; i < TABS; i++)
        if (page_button(p, 3 + i, t[i], tab[i], i == s_tab ? PB_ON : 0)) { s_tab = i; s_pick = -1; civ_rows(&s_free, s_tab, &s_rows); }
    in.y += 76; in.h -= 76;
    if (!s_rows.n) return;
    int used = page_list(p, 6 + s_tab, in, (PageRows){ s_rows.n, ROW_H, free_row, &s_rows }, &s_pick);
    /* one click takes a bonus; the second click of a double-click is not for the one that moved up */
    if (used == (page_list_x < 0 ? 2 : 1) && s_pick >= 0 && s_pick < s_rows.n && !s_rows.r[s_pick].heading)
        civ_move(CB_FREE, s_rows.r[s_pick].b->line);
}
static void give_all_back(void)
{
    for (int left = MANY; left > 0 && s_chosen.n; left--) {
        int before = s_chosen.n;
        civ_move(CB_CHOSEN, s_chosen.b[0].line);
        civ_read(CB_CHOSEN, NULL, &s_chosen);
        if (s_chosen.n >= before) break;                  /* the game keeps it: so do we */
    }
}
static void clear_question(Page *p)
{
    static const wchar_t *const answer[2] = { L"Clear", L"Cancel" };
    if (!s_ask_clear) return;
    int said = page_ask(p, 40, L"Take back all bonuses of this civilization?", answer, 2);
    if (said < 0) return;
    s_ask_clear = 0;
    if (!said) give_all_back();
    page_redraw();
}
static void edit_foot(Page *p)
{
    if (page_shows(CB_LOAD) && page_button(p, 20, page_foot(p, 0, 240), L"Load", 0)) page_press(CB_LOAD);
    if (page_button(p, 21, page_foot(p, 0, 240), L"Clear", s_chosen.n ? 0 : PB_OFF)) s_ask_clear = 1;
    if (page_shows(CB_SAVE) && page_oval(p, 22, page_foot(p, 1, 260), L"Save", 0)) page_press(CB_SAVE);
    if (page_shows(CB_ACCEPT) && page_oval(p, 23, page_foot(p, 1, 420), L"Use this civilization", 0)) page_press(CB_ACCEPT);
    if (page_shows(CB_BACK) && (page_oval(p, 24, page_foot(p, 1, 260), L"Back", 0) || (!s_ask_clear && page_escape(p)))) page_press(CB_BACK);
}
static void edit_build(Page *p)
{
    static const float weights[3] = { 0.62f, 1.1f, 1.35f };
    Place body = page_ground(p, L"Civilization Builder"), col[3];
    civ_rows(&s_free, s_tab, &s_rows);
    if (page_field(p, 1, (Place){ p->w - 48 - 460, 40, 460, 62 }, (PageTyped){ s_civ_name, 32, L"Name of the civilization" })) name_write();
    page_columns(body, weights, 3, 19, col);
    civ_points(p, col[0]);
    chosen_panel(p, col[1]);
    free_panel(p, col[2]);
    edit_foot(p);
    clear_question(p);
}
static void civ_build(Page *p)
{
    civ_read(CB_CHOSEN, NULL, &s_chosen);
    civ_read(CB_FREE, &s_chosen, &s_free);
    if (civ_game->to_look_at()) civ_look(p, s_civ_name, &s_chosen, &s_free);
    else edit_build(p);
}
static PageDef civ_page = { .name = "Civilization", .form = 7, .need = civ_need, .needs = 9, .build = civ_build, .opened = civ_opened };
PAGE_REGISTER(civ_page)
