/* page_campaigns.c - Campaigns (3.13): every campaign with its painting, its own words, its missions and how far the
   player is, on one page. The game has three screens for it, Play Campaign (form 8), the list of custom campaigns
   (form 34) and the missions of one campaign (form 33); this page stands in for all and goes from one to the other
   with the game's own buttons. In the one game Empire Earth's campaigns are reached by the list of custom campaigns
   and the learning scenarios by their button on Single Player (campaigns_pass).
   [Pages] Campaigns=0 turns it off. */
#include "campaigns.h"

static void all_opened(void) { camp_at.passed = 0; }
static void all_build(Page *p)
{
    camp_read();
    Place r = camp_frame(p, NOWHERE);
    Place in = page_parch(p, r, NULL);
    if (page_oval(p, ID_BACK, page_foot(p, 1, 255), L"Back", 0) || page_escape(p)) { camp_at.to = NOWHERE; camp_at.taken = 0; page_press(PC_BACK); return; }
    if (camp_at.passed) return;
    if (camp_coming()) { page_redraw(); return; }
    camp_at.taken = 0;
    camp_at.passed = 1;
    if (!camp_go_on()) page_text(p, (Place){ in.x, in.y, in.w, 120 }, PT_INK, PF_LEFT | PF_TOP | PF_WRAP,
                            camp_card[camp_at.last].readable ? L"Choose a campaign." : L"This campaign's file cannot be read. In Steam: right-click the game, Properties, Installed Files, Verify.");
}
static void one_opened(void)
{
    camp_read();
    camp_at.list = ctl_rows(CS_LIST, 0) || !page_has(CS_CUSTOM_LIST) ? CS_LIST : CS_CUSTOM_LIST;
    camp_at.open = camp_shown();
    if (camp_at.open != NOWHERE) camp_at.last = camp_at.open;
    camp_at.to = NOWHERE;
    camp_at.taken = 0;
    camp_at.mission = ctl_rows(camp_at.list, 0) - 1;                  /* the next one to play */
    if (camp_at.open != NOWHERE && camp_at.mission >= 0) ctl_choose(camp_at.list, 0, camp_at.mission);
}
static void one_build(Page *p)
{
    Place r = camp_frame(p, camp_at.open);
    int start = camp_at.open == NOWHERE ? camp_own_details(p, r) : camp_details(p, r);
    if (page_oval(p, ID_START, page_foot(p, 1, 255), L"Start", PB_DEFAULT) || start) page_press(CS_START);
    if (page_oval(p, ID_BACK, page_foot(p, 1, 255), L"Back", 0) || page_escape(p)) camp_want(TO_LEAVE);
}
/* on the way to one of Empire Earth's: its row and OK, once the game has filled its list; one_opened ends the way */
static void list_pass(void)
{
    if (!ctl_rows(CC_LIST, 0)) { page_redraw(); return; }
    int row = camp_row_of_file(camp_known[camp_at.to].file);
    if (row != NOWHERE) {
        ctl_choose(CC_LIST, 0, row);
        camp_take(page_pass);
        return;
    }
    camp_card[camp_at.to].readable = 0;
    camp_at.last = 0;
    camp_at.to = NOWHERE;
    page_press(CC_CANCEL);
}
/* the list of custom campaigns: passed through, or shown when the player asked for it */
static void list_build(Page *p)
{
    static const int list = CC_LIST;
    wchar_t words[1200];
    camp_read();
    Place in = page_parch(p, camp_frame(p, NOWHERE), camp_at.to >= 0 ? NULL : L"Custom campaigns");
    int start = page_oval(p, ID_START, page_foot(p, 1, 255), L"Choose", ctl_rows(CC_LIST, 0) ? PB_DEFAULT : PB_OFF);
    int back = page_oval(p, ID_BACK, page_foot(p, 1, 255), L"Back", 0) || page_escape(p);
    if (camp_at.to >= 0 && !back) { list_pass(); return; }
    if (!ctl_rows(CC_LIST, 0)) page_text(p, (Place){ in.x, in.y, in.w, 90 }, PT_SMALL_INK, PF_LEFT | PF_TOP | PF_WRAP, L"There are none. The Campaign Editor in Game Tools makes them.");
    int pick = ctl_chosen(CC_LIST, 0), used = page_list(p, ID_MISSIONS, (Place){ in.x, in.y, in.w, in.h - 230 }, (PageRows){ ctl_rows(CC_LIST, 0), 50, camp_plain_row, (void *)&list }, &pick);
    if (used && pick >= 0) ctl_choose(CC_LIST, 0, pick);
    camp_text(CC_TEXT, words, 1200);
    page_scroll_text(p, ID_MISSIONS + 100, (Place){ in.x, in.y + in.h - 214, in.w, 214 }, PT_SMALL_INK, words);
    if (back) { camp_at.to = TO_LEAVE; page_press(CC_CANCEL); }
    else if (start || used == 2) camp_take(page_press);
}
/* on Single Player, first thing: on the way from one campaign to another? Then this page goes on instead. */
int campaigns_pass(Page *p)
{
    if (camp_at.to == NOWHERE || !camp_known) return 0;
    int to = camp_at.to, learning = to >= 0 && camp_known[to].button == SP_LEARNING;
    if (to == TO_LEAVE || learning) camp_at.to = NOWHERE;
    if (to == TO_LEAVE) return 0;                         /* here is where the player wanted to be */
    camp_frame(p, NOWHERE);
    return page_pass(learning ? SP_LEARNING : SP_CAMPAIGNS);
}
static const int all_need[] = { 398, 399, 400, PC_CUSTOM, PC_SAVED, PC_BACK };
static const int one_need[] = { CS_LIST, CS_LEVEL, CS_START, CS_BACK };
static PageDef all_page = { .name = "Campaigns", .form = FORM_ALL, .need = all_need, .needs = 6, .build = all_build, .opened = all_opened };
static const int list_need[] = { CC_LIST, CC_CANCEL, CC_OK };
static PageDef list_page = { .name = "Campaigns", .form = FORM_LIST, .need = list_need, .needs = 3, .build = list_build };
static PageDef one_page = { .name = "Campaigns", .form = FORM_ONE, .need = one_need, .needs = 4, .build = one_build, .opened = one_opened };
PAGE_REGISTER(all_page)
PAGE_REGISTER(one_page)
PAGE_REGISTER(list_page)
