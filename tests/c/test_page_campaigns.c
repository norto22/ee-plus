/* The Campaigns page: one page over the game's two screens, its missions, a file that cannot be read (page_campaigns.c). */
#include "../../src/renderer/page_campaigns.c"
#include "page_fake.h"

static Form g_all = { .id = 8 }, g_one = { .id = 33 }, g_list = { .id = 34 }, g_single = { .id = 6 };
static const char *const MISSION[2][3] = { { "The Early Helladic Peoples", "Warriors from the Sea", "The Trojan War" }, { "The Drums of War", "The Black Prince", "Waterloo" } };
static int g_shown, g_done = 1, g_chosen = -1, g_level = 1;        /* the campaign the game shows, missions won */

static void words(int id, wchar_t *out, int cap)
{
    static const wchar_t *const T[4] = { L"Ancient Greece", L"England", L"Germany", L"Russia" };
    _snwprintf(out, cap, L"Campaign %d: %ls\nThe civilization of Ancient Greece was actually an assortment of peoples and cultures.  Collectively, they "
               L"established the Greek democratic, artistic, and philosophic legacy that still influences nations today.  Seize the reins of Ancient "
               L"Greece, establish mastery over the Mediterranean, and forge the foundation of all Western civilizations to come.", id - 8608, T[id - 8609]);
}
static int file(const char *name, Campaign *out)
{
    memset(out, 0, sizeof *out);
    if (strstr(name, "Future")) return 0;
    out->missions = 3;
    for (int i = 0; i < 3; i++) snprintf(out->mission[i], 64, "%s", MISSION[strstr(name, "British") != NULL][i]);
    if (strstr(name, "German")) strcpy(out->mission[0], "Cavalry of the Sky");
    return 1;
}
static int paint(const char *name, const Campaign *c, DWORD *px)
{
    (void)name; (void)c;
    for (int i = 0; i < PIC_W * PIC_H; i++) px[i] = RGB(60 + i % PIC_W / 4, 90, 70 + i / PIC_W / 3);
    return 1;
}
static int g_conquest;
static int conquest(void) { return g_conquest; }
static int there(const char *name) { (void)name; return g_conquest == 2; }
static const CampGame game = { words, file, paint, conquest, there };
static const char *const CUSTOM[4] = { "EETheBritish", "EETheGermans", "EETheGreeks", "My own" };

static int id_of(void *c) { return ((Ctl *)c)->id; }
static int g_custom, g_empty;
static int rows(void *c, int combo) { return id_of(c) == CS_LEVEL ? 3 : combo ? 0 : id_of(c) == CC_LIST ? (g_empty ? 0 : 4) : id_of(c) == CS_CUSTOM_LIST ? g_custom : g_custom ? 0 : g_done; }
static void row(void *c, int combo, int i, wchar_t *out, int cap)
{
    static const wchar_t *const LEVEL[3] = { L"Easy", L"Medium", L"Hard" };
    (void)combo;
    if (id_of(c) == CS_LEVEL) _snwprintf(out, cap, L"%ls", LEVEL[i]);
    else if (id_of(c) == CC_LIST) _snwprintf(out, cap, L"%hs", CUSTOM[i]);
    else if (id_of(c) == CS_CUSTOM_LIST && g_custom > 1) _snwprintf(out, cap, L"My mission %d", i + 1);
    else _snwprintf(out, cap, L"%hs", MISSION[g_shown][i]);
}
static int chosen(void *c, int combo) { (void)combo; return id_of(c) == CS_LEVEL ? g_level : g_chosen; }
static void choose(void *c, int combo, int i) { (void)combo; if (id_of(c) == CS_LEVEL) g_level = i; else g_chosen = i; }
static const CtlGame ctl = { .rows = rows, .row = row, .chosen = chosen, .choose = choose };

static int fired(Form *f, int id)                         /* how often since last asked */
{
    Ctl *c = f_control(f, id);
    int n = c->fired;
    c->fired = 0;
    return n;
}
static void visit(Form *f) { Sleep(520); g_form = NULL; page_frame(); g_form = f; page_frame(); page_frame(); }

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    page_game = &fake;
    ctl_game = &ctl;
    camp_game = &game;
    for (int i = 398; i <= PC_BACK; i++) add(&g_all, i, L"a button");
    for (int i = CS_TITLE; i <= CS_CUSTOM_LIST; i++) add(&g_one, i, L"a part");
    add(&g_one, CS_CUSTOM_TEXT, L"");

    visit(&g_all);
    CHECK("the page stands over Play Campaign", !strcmp(page_open_name(), "Campaigns"));
    CHECK("it goes straight to the first campaign", fired(&g_all, 398) == 1);
    layout_fine("Campaigns, on its way");
    g_done = 2;
    visit(&g_one);
    CHECK("then over its missions", !strcmp(page_open_name(), "Campaigns") && camp_at.open == 0);
    CHECK("the next mission is chosen", g_chosen == 1);
    for (int i = 0; i < 4; i++) {
        g_w = SIZES[i][0]; g_h = SIZES[i][1];
        visit(&g_one);
        layout_fine("Campaigns");
        if (i % 2 == 0) picture("campaigns");
    }
    g_w = 1920; g_h = 1080;
    visit(&g_one);
    CHECK("Start presses the game's", click(ID_START) && fired(&g_one, CS_START) == 1);
    click(ID_LEVEL + 2);
    CHECK("the level is the game's", g_level == 2);
    const PagePart *list = part_with(ID_MISSIONS);
    float unit = page_shown_page()->look.s;
    g_mx = (list->r.x + 100) * unit; g_my = (list->r.y + 125) * unit;
    page_frame(); page_click(); page_frame();
    CHECK("a locked mission cannot be chosen", g_chosen == 1);
    g_my = (list->r.y + 25) * unit;
    Sleep(600); page_frame(); page_click(); page_frame();
    CHECK("one already won can", g_chosen == 0);

    visit(&g_one);
    CHECK("another campaign: back first", click(ID_CARD + 1) && fired(&g_one, CS_BACK) == 1);
    visit(&g_all);
    CHECK("and then its button", fired(&g_all, 399) == 1 && !fired(&g_all, 398));
    g_shown = 1;
    visit(&g_one);
    CHECK("the second campaign is open", camp_at.open == 1);
    click(ID_CARD + 3);
    CHECK("a campaign whose file cannot be read stays shut", !fired(&g_one, CS_BACK));
    click(ID_SAVED);
    visit(&g_all);
    CHECK("Load saved game goes by the game's way", fired(&g_all, PC_SAVED) == 1 && !fired(&g_all, 399));
    visit(&g_all);
    CHECK("back from there: the campaign seen last", fired(&g_all, 399) == 1);
    visit(&g_one);
    fired(&g_one, CS_BACK);
    key(0x01);
    CHECK("Esc goes back", fired(&g_one, CS_BACK) == 1);
    visit(&g_all);
    CHECK("all the way", fired(&g_all, PC_BACK) == 1 && !fired(&g_all, 399));

    g_custom = 2;
    visit(&g_one);
    CHECK("a campaign of the player's own is listed as the game does", camp_at.open == NOWHERE && !strcmp(page_open_name(), "Campaigns"));
    layout_fine("a custom campaign");

    /* the one game: The Art of Conquest with Empire Earth's campaigns beside its own */
    camp_known = NULL; camp_at.last = 0; g_conquest = 2; g_custom = 0; g_shown = 0;
    for (int i = CC_TEXT; i <= CC_OK; i++) add(&g_list, i, L"a part");
    for (int i = 358; i <= 363; i++) add(&g_single, i, L"a button");
    add(&g_single, 3116, L"Player Name"); add(&g_single, 3117, L"");
    visit(&g_all);
    fired(&g_all, 398);
    CHECK("all eight campaigns", camp_n == 8 && page_parts(g_part, 256) > 8);
    for (int i = 0; i < 4; i++) {
        g_w = SIZES[i][0]; g_h = SIZES[i][1];
        visit(&g_one);
        layout_fine("all eight");
        if (i % 2 == 0) picture("campaigns8");
    }
    g_w = 1920; g_h = 1080;
    visit(&g_one);
    fired(&g_one, CS_BACK);
    CHECK("one of Empire Earth's: back", click(ID_CARD + 5) && fired(&g_one, CS_BACK) == 1);
    visit(&g_all);
    CHECK("to the list of custom campaigns", fired(&g_all, PC_CUSTOM) == 1);
    g_empty = 1; g_chosen = -1;
    visit(&g_list);
    CHECK("a slow PC's list is not filled yet: nothing is pressed", !fired(&g_list, CC_OK) && !fired(&g_list, CC_CANCEL));
    g_empty = 0;
    page_frame(); page_frame();
    CHECK("chosen there by its file", g_chosen == 0 && fired(&g_list, CC_OK) == 1);
    Sleep(3100);
    for (int i = 0; i < 12; i++) { page_redraw(); page_frame(); }
    CHECK("  and pressed once, however long the game takes for it", !fired(&g_list, CC_OK));
    visit(&g_all);
    CHECK("Play Campaign shows once more before the game opens it: nothing is pressed", !fired(&g_all, PC_CUSTOM) && !fired(&g_all, 398));
    g_custom = 1; g_shown = 1;
    visit(&g_one);
    CHECK("its missions show", camp_at.open == 5 && camp_at.list == CS_CUSTOM_LIST);
    click(ID_BACK);
    visit(&g_all);
    page_redraw(); page_frame();                          /* drawn again before the game has left */
    visit(&g_single);
    CHECK("Back leaves the campaigns", !fired(&g_single, SP_CAMPAIGNS) && fired(&g_all, PC_BACK) == 1);
    visit(&g_one);
    click(ID_CARD + 3);
    visit(&g_all);
    CHECK("the learning scenarios: back to Single Player", fired(&g_all, PC_BACK) == 1);
    visit(&g_single);
    CHECK("and by its button there", fired(&g_single, SP_LEARNING) == 1);
    g_custom = 0;
    visit(&g_list);
    CHECK("the player's own list", !fired(&g_list, CC_OK) && !strcmp(page_open_name(), "Campaigns"));
    layout_fine("the list of custom campaigns");
    click(ID_START);
    CHECK("Choose takes the row", fired(&g_list, CC_OK) == 1);
    visit(&g_all);
    CHECK("  and the page does not walk on to another campaign", !fired(&g_all, 398) && !fired(&g_all, PC_CUSTOM) && !fired(&g_all, PC_BACK));
    click(ID_BACK);
    CHECK("  until the player goes back", fired(&g_all, PC_BACK) == 1);
    g_off = 1;
    visit(&g_one);
    CHECK("turned off: the game's own page", !*page_open_name());
    return g_failed;
}
