/* campaign_way.c - which campaign the game shows, and the way from one to another over its own buttons (campaigns.h). */
#include "campaigns.h"
#include <stdio.h>
#include <string.h>

CampAt camp_at = { .open = NOWHERE, .mission = -1, .list = CS_LIST, .to = NOWHERE };

static void mission_name(int row, char *out, int cap)
{
    wchar_t w[128];
    ctl_row(camp_at.list, 0, row, w, 128);
    if (!WideCharToMultiByte(CP_ACP, 0, w, -1, out, cap, NULL, NULL)) out[0] = 0;
    char *dot = strrchr(out, '.');
    if (dot && !_stricmp(dot, ".scn")) *dot = 0;
}
/* the campaign the game shows: the one whose first mission is the first in the game's list */
int camp_shown(void)
{
    char first[128];
    if (!ctl_rows(camp_at.list, 0)) return NOWHERE;
    mission_name(0, first, sizeof first);
    for (int i = 0; i < camp_n && *first; i++) if (camp_card[i].readable && !_stricmp(camp_card[i].file.mission[0], first)) return i;
    return NOWHERE;
}
/* the button of Play Campaign that leads to where the player wants to go; 0: there is no way */
static int way_on(int to)
{
    if (to == TO_LEAVE) return PC_BACK;
    if (to == TO_SAVED) return PC_SAVED;
    if (to == TO_CUSTOM) return PC_CUSTOM;
    if (!camp_card[to].readable) return 0;
    int button = camp_known[to].button;
    return !button ? PC_CUSTOM : button == SP_LEARNING ? PC_BACK : page_shows(button) ? button : 0;
}
/* on Play Campaign: straight on to where the player wants to go, else to the campaign seen last. 0: nowhere to go */
int camp_go_on(void)
{
    int to = camp_at.to == NOWHERE ? camp_at.last : camp_at.to, button = way_on(to);
    if (!button) { camp_at.to = NOWHERE; return 0; }
    if (to >= 0) camp_at.last = to;
    /* the rest of the way is another screen's: the list of custom campaigns, or Single Player */
    camp_at.to = to >= 0 && (button == PC_CUSTOM || button == PC_BACK) ? to : NOWHERE;
    return page_press(button);
}
void camp_take(int press(int))
{
    if (!camp_at.taken) camp_at.taken = ee_now();
    press(CC_OK);
}
int camp_coming(void) { return camp_at.taken && ee_now() - camp_at.taken < 20000.0; }
void camp_want(int to)
{
    camp_at.to = to;
    camp_at.taken = 0;
    if (page_has(CS_BACK)) page_press(CS_BACK);
    else if (page_has(CC_CANCEL)) page_press(CC_CANCEL);
    else camp_go_on();
}

/* the row of the custom campaigns that is this file */
int camp_row_of_file(const char *file)
{
    wchar_t t[128], name[64];
    _snwprintf(name, 64, L"%.*hs", (int)strcspn(file, "."), file);
    for (int i = 0; i < ctl_rows(CC_LIST, 0); i++) {
        ctl_row(CC_LIST, 0, i, t, 128);
        if (!_wcsnicmp(t, name, wcslen(name))) return i;
    }
    return NOWHERE;
}
