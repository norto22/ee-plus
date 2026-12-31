/* The Civilization Builder: every bonus once and in its tab, bought and given back through the game's own lists, names
   and costs that cannot touch, and in a match nothing that changes anything. */
#include "../../src/renderer/page_civ.c"
#include "../../src/renderer/page_civ_files.c"
#include "../../src/renderer/page_civ_look.c"
#include "../../src/renderer/civ_bonus.c"
#include "page_fake.h"
#include "../../src/renderer/page_kit.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static Form elsewhere = { .id = 500 }, civ = { .id = 7 }, save = { .id = 16 }, load = { .id = 17 };
static Ctl *ctl(Form *f, int id) { return f_control(f, id); }
static void visit(Form *f) { g_form = &elsewhere; page_frame(); g_form = f; page_frame(); }

/* a builder like the game's: two lists of lines, 100 points */
/* the game's own words for them, string 31500 on */
#define CATEGORIES 25
static const char *const CATEGORY[CATEGORIES] = { "Civ - General", "Archers - Foot", "Aircraft - Fighters", "Civ - Bldgs, Walls, & Towers",
    "Citizens & Fishing Boats", "Cavalry - Sword", "Heroes", "Aircraft - Bombers", "Aircraft - Helicopters", "Infantry - Ranged",
    "Infantry - Sword", "Cybers - Combat", "Cavalry - Ranged", "Religion - Priests", "Religion - Prophets",
    "Ships - Battleships & Carriers", "Siege Weapons & Mobile AA", "Ships - Frigates & Cruisers", "Tanks", "Cybers - Ultra",
    "Ships - Galleys, Transports & Subs", "Infantry - Spear (Melee)", "Cavalry - Spear (Melee)", "Field Cannon & Anti-Tank Guns", "Civ - Economy" };
static const char *const STAT[6] = { "Conversion Resistance", "Build Time Decrease", "Cost Reduction", "Hunting and Foraging", "Attack", "Area Effect Conversion" };
static struct { char line[128]; int id, cost; } g_line[2][200];
static int g_n[2], g_pick[2], g_look, g_said, g_spent;
static char g_name[96] = "My civilization", g_files[3][32] = { "Rome", "The longest name a player gave", "Greeks" };
static int g_file_n = 3, g_file = -1;

static int which(int control) { return control == CB_CHOSEN; }
static const char *t_line(int control, int i)
{
    if (control == SV_LIST || control == LD_LIST) return i < g_file_n ? g_files[i] : NULL;
    int l = which(control);
    return i < g_n[l] ? g_line[l][i].line : NULL;
}
static void t_choose(int control, int i, int say)
{
    if (control == SV_LIST || control == LD_LIST) {
        g_file = i;
        if (say && control == SV_LIST) snprintf(ctl(&save, SV_NAME)->text, 64, "%s", g_files[i]);
    } else g_pick[which(control)] = i;
    g_said += say;
}
static int t_look(void) { return g_look; }
static void t_label(int control, char *out, int cap)
{
    if (control == CB_NAME) snprintf(out, cap, "%s", g_name);
    else snprintf(out, cap, "%d", control == CB_SPENT ? g_spent : 100 - g_spent);
}
static void t_set_label(int control, const char *name) { (void)control; snprintf(g_name, sizeof g_name, "%s", name); }
static void t_word(int id, wchar_t *out, int cap)
{
    civ_wide(id >= 31500 && id < 31500 + CATEGORIES ? CATEGORY[id - 31500] : "", out, cap);
}
static const CivGame game = { t_line, t_choose, t_look, t_label, t_set_label, t_word };

static void put(int l, int id, const char *group, const char *stat, int cost)
{
    snprintf(g_line[l][g_n[l]].line, 128, "%s/%s/20/%d/0/%d/%6.2g%%", group, stat, id, cost, 20.0);
    g_line[l][g_n[l]].id = id;
    g_line[l][g_n[l]++].cost = cost;
}
static void take_out(int l, int at) { memmove(&g_line[l][at], &g_line[l][at + 1], (size_t)(--g_n[l] - at) * sizeof g_line[0][0]); }
/* what the game does at a double-click on a line */
static void double_click(int l)
{
    int at = g_pick[l], cost = g_line[l][at].cost;
    if (!l && g_spent + cost > 100) return;
    g_line[!l][g_n[!l]] = g_line[l][at];
    g_n[!l]++;
    take_out(l, at);
    g_spent += l ? -cost : cost;
}
static void t_fire(void *c, int event)
{
    int id = ((Ctl *)c)->id;
    f_fire(c, event);
    if (event == EV_DOUBLE && (id == CB_FREE || id == CB_CHOSEN)) double_click(which(id));
}
static void start(int look)
{
    g_n[0] = g_n[1] = g_spent = 0;
    g_look = look;
    for (int c = 0; c < CATEGORIES; c++) {
        snprintf(g_line[0][g_n[0]].line, 128, "%s/20/Category", CATEGORY[c]);
        g_line[0][g_n[0]].id = -1; g_line[0][g_n[0]++].cost = 0;
        for (int s = 0; s < 6; s++) put(0, c * 10 + s, CATEGORY[c], STAT[s], 5 + s * 4);
    }
    put(0, 1, CATEGORY[0], STAT[1], 9);                   /* the game's own fault: listed twice */
    visit(&civ);
}
static int with_id(int l, int id) { for (int i = 0; i < g_n[l]; i++) if (g_line[l][i].id == id) return i; return -1; }
/* the pointer onto a row of a list, at this place across it */
static void at_row(int part, int row, float across)
{
    const PagePart *a = part_with(part);
    float s = page_shown_page()->look.s;
    g_mx = (a->r.x + a->r.w * across) * s;
    g_my = (a->r.y + ROW_H * (row + 0.4f)) * s;
    page_frame();
}
static void sizes(const char *what, const char *file, Form *f)
{
    static const int more[5][2] = { { 1280, 720 }, { 1920, 1080 }, { 2560, 1440 }, { 3440, 1440 }, { 3840, 2160 } };
    for (int i = 0; i < 5; i++) {
        g_w = more[i][0]; g_h = more[i][1];
        visit(f);
        layout_fine(what);
        if (i == 1 || i == 3) picture(file);
    }
    g_w = 1920; g_h = 1080;
    visit(f);
}

static void builder(void)
{
    start(0);
    CHECK("the builder opens, and each bonus is there once", page_capture() && s_free.n == CATEGORIES * 6);
    int tabs[TABS] = { 0 };
    for (int i = 0; i < s_free.n; i++) tabs[s_free.b[i].tab]++;
    CHECK("  every one in its tab", tabs[TAB_ECONOMY] == 18 && tabs[TAB_BUILDINGS] == 6 && tabs[TAB_MILITARY] == 126);
    CHECK("  with its percent and its name", !wcscmp(s_free.b[1].name, L"20% Build Time Decrease") && s_free.b[1].cost == 9);
    at_row(6, 2, 0.3f); page_click(); page_frame();
    CHECK("a click buys a bonus: the game moves it and counts its points", with_id(1, 1) >= 0 && g_spent == 9 && s_chosen.n == 1);
    CHECK("  it is gone from the other list, the double one too", !has(&s_free, 1));
    pk.click_t = ee_now();                                 /* at once after the first, however slow this machine is */
    page_click(); page_frame();
    CHECK("the second click of a double-click buys nothing more", s_chosen.n == 1);
    at_row(2, 1, 0.2f); page_click(); page_frame();
    CHECK("a click on a chosen one's name leaves it", s_chosen.n == 1);
    at_row(2, 0, 0.92f); Sleep(600); page_click(); page_frame();
    CHECK("a click beside a category's name gives nothing back", s_chosen.n == 1);
    at_row(2, 1, 0.92f); Sleep(600); page_click(); page_frame();
    CHECK("its Remove gives it back", !s_chosen.n && !g_spent);
    point_at(6, 0.05f); Sleep(600); page_click(); page_frame();
    CHECK("a click on a category's name buys nothing", !s_chosen.n);
    click(4);
    CHECK("the tab Military shows its bonuses", s_tab == TAB_MILITARY && s_rows.n == 21 * 7);
    for (int i = 0; i < 3; i++) { Sleep(600); at_row(7, 1, 0.3f); page_click(); page_frame(); }
    CHECK("three bonuses chosen", s_chosen.n == 3);
    sizes("builder", "civ", &civ);
    click(21); page_frame();
    key(0x01);
    CHECK("Clear asks first, and Esc keeps all", s_chosen.n == 3 && !ctl(&civ, CB_BACK)->fired);
    click(21); page_frame(); key(0x1c);
    CHECK("  yes takes all back", !s_chosen.n && !g_spent);
    click(20); CHECK("Load presses the game's", ctl(&civ, CB_LOAD)->fired == 1);
    visit(&civ); click(22); CHECK("Save presses the game's", ctl(&civ, CB_SAVE)->fired == 1);
    visit(&civ); click(1); key(0x1e); key(0x30);
    CHECK("the name goes to the game's label", !strcmp(g_name, "My civilizationab"));
    visit(&civ); key(0x01);
    CHECK("Esc goes back", ctl(&civ, CB_BACK)->fired == 1);
}
static void in_a_match(void)
{
    ctl(&civ, CB_BACK)->mode = 0; ctl(&civ, CB_SAVE)->mode = 0; ctl(&civ, CB_ACCEPT)->mode = 1;
    start(0);
    int back = ctl(&civ, CB_BACK)->fired, use = ctl(&civ, CB_ACCEPT)->fired;
    key(0x01);
    CHECK("choosing in a match: Esc does not take the civilization", ctl(&civ, CB_ACCEPT)->fired == use && ctl(&civ, CB_BACK)->fired == back);
    click(23);
    CHECK("  its button does", ctl(&civ, CB_ACCEPT)->fired == use + 1);
    layout_fine("choosing in a match");
    ctl(&civ, CB_BACK)->mode = 1; ctl(&civ, CB_LOAD)->mode = 0; ctl(&civ, CB_ACCEPT)->mode = 0;
    start(1);
    for (int id = 0; id < 40; id += 3) put(1, 1000 + id, CATEGORY[id / 10], STAT[id % 6], 7);
    visit(&civ);
    int before = g_n[0] * 1000 + g_n[1];
    CHECK("a civilization to look at has no buttons that change it", !part_with(20) && !part_with(21) && !part_with(22) && !part_with(1));
    for (int row = 0; row < 8; row++) { at_row(30, row, 0.4f); page_click(); page_frame(); at_row(31, row, 0.9f); page_click(); page_frame(); }
    key(0xd0); key(0x1c);
    CHECK("  and no click or key changes it", g_n[0] * 1000 + g_n[1] == before);
    int shown = 0;
    civ_rows(&s_free, -1, &s_rows);
    Pair pair = { &s_rows, middle(&s_rows) };
    for (int i = 0; i < s_rows.n; i++) shown += !s_rows.r[i].heading;
    CHECK("  every bonus is in one of the two columns", shown == s_free.n && pair.split > 0 && pair.split < s_rows.n && s_rows.r[pair.split].heading);
    sizes("civilization in a match", "civ_match", &civ);
    visit(&civ);
    int was = ctl(&civ, CB_BACK)->fired;
    key(0x01);
    CHECK("  Esc goes back to the match", ctl(&civ, CB_BACK)->fired == was + 1);
}
static void files_pages(void)
{
    snprintf(ctl(&save, SV_NAME)->text, 64, "My civilization");
    visit(&save);
    click(4);
    CHECK("Save saves under the name in the box", ctl(&save, SV_SAVE)->fired == 1 && !strcmp(ctl(&save, SV_NAME)->text, "My civilization"));
    visit(&save); at_row(1, 0, 0.5f); page_click(); page_frame();
    CHECK("a click on a file takes its name", !strcmp(ctl(&save, SV_NAME)->text, "Rome") && !wcscmp(s_save_name, L"Rome"));
    click(2);
    CHECK("Delete presses the game's, which asks", ctl(&save, SV_DELETE)->fired == 1 && g_file == 0);
    visit(&save); key(0x01);
    CHECK("Esc saves nothing", ctl(&save, SV_CANCEL)->fired == 1 && ctl(&save, SV_SAVE)->fired == 1);
    sizes("save", "civ_save", &save);
    visit(&load); Sleep(600); at_row(1, 2, 0.5f); page_click(); page_frame();
    click(4);
    CHECK("Load loads the chosen file", ctl(&load, LD_LOAD)->fired == 1 && g_file == 2);
    visit(&load); key(0x01);
    CHECK("  and Esc none", ctl(&load, LD_CANCEL)->fired == 1 && ctl(&load, LD_LOAD)->fired == 1);
    sizes("load", "civ_load", &load);
    g_file_n = 0;
    visit(&load); click(4); click(2);
    CHECK("without files there is nothing to load or delete", ctl(&load, LD_LOAD)->fired == 1 && !ctl(&load, LD_DELETE)->fired);
    layout_fine("load without files");
}
/* The Art of Conquest writes 1% behind its special powers, which are had or not */
static void its_special_powers(void)
{
    Bonus power, share;
    build_test(BUILD_AOC);
    int ok = read_line("Special Powers/Cloaking/20/523/0/25/   1%", &power) && read_line("Tanks/Attack/20/524/0/4/  20%", &share);
    build_test(BUILD_EE);
    CHECK("The Art of Conquest's special power has no percent, its other bonuses have one",
          ok && !wcscmp(power.name, L"Cloaking") && power.cost == 25 && !wcscmp(share.name, L"20% Attack"));
}

int main(void)
{
    static const int in_civ[] = { CB_NAME, CB_LOAD, CB_FREE, CB_CHOSEN, CB_SPENT, CB_LEFT, CB_SAVE, CB_BACK, CB_ACCEPT };
    static PageGame with_lists;
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    with_lists = fake; with_lists.fire = t_fire;
    page_game = &with_lists; civ_game = &game;
    for (int i = 0; i < 9; i++) add(&civ, in_civ[i], L"");
    ctl(&civ, CB_FREE)->event = ctl(&civ, CB_CHOSEN)->event = EV_DOUBLE;
    ctl(&civ, CB_ACCEPT)->mode = 0;
    for (int i = 0; i < 5; i++) add(&save, save_need[i], L"");
    for (int i = 0; i < 4; i++) add(&load, load_need[i], L"");
    builder();
    its_special_powers();
    in_a_match();
    files_pages();
    return g_failed;
}
