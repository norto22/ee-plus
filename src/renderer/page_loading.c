/* page_loading.c - EE+'s card on the game's loading screen (form 23): "Prepare for battle" and what is being
   loaded, above the game's own bar. The picture, the bar and its words stay the game's (it alone knows how far it
   is). Online the screen lists the players with a button to remove each: that one stays untouched. */
#include "page.h"

enum { SS_BAR = 802, SS_LABEL = 803, SS_BOOT = 865 };
#define PLAYERS 16
static const int ss_need[] = { SS_BAR, SS_LABEL };
wchar_t page_loading_line[128], page_loading_facts[160];  /* said by the page that started the loading */
static wchar_t s_line[128], s_facts[160];

static void card_build(Page *p)
{
    for (int i = 0; i < PLAYERS; i++)
        if (page_shows(SS_BOOT + i)) { page_give_way(); return; }
    Place in = page_silver(p, (Place){ p->w / 2 - 440, *s_facts ? 670.0f : 720.0f, 880, *s_facts ? 250.0f : *s_line ? 200.0f : 140.0f });
    page_text(p, (Place){ in.x, in.y, in.w, 90 }, PT_TITLE, PF_CENTER, L"Prepare for battle");
    if (*s_line) page_text(p, (Place){ in.x, in.y + 96, in.w, 50 }, PT_TEXT, PF_CENTER | PF_CUT, s_line);
    if (*s_facts) page_text(p, (Place){ in.x, in.y + 146, in.w, 44 }, PT_SMALL_SOFT, PF_CENTER | PF_CUT, s_facts);
}
/* what was said counts for this one loading */
static void card_opened(void)
{
    wcscpy(s_line, page_loading_line);
    wcscpy(s_facts, page_loading_facts);
    page_loading_line[0] = page_loading_facts[0] = 0;
}
static PageDef loading_page = { .name = "Loading", .form = 23, .need = ss_need, .needs = 2, .flags = PAGE_OVER_GAME, .build = card_build,
                       .opened = card_opened, .keeps = -1 };
PAGE_REGISTER(loading_page)
