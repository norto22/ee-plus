/* campaign_view.c - the Campaigns page drawn: the cards, the missions of the open campaign, the levels (campaigns.h). */
#include "campaigns.h"
#include <stdio.h>

/* the painting as large as fills the place, the rest of it cut off */
static void painting(Page *p, Place r, int i)
{
    const DWORD *px = camp_painting(i);
    if (!px) {
        if (!camp_card[i].readable) page_text(p, look_inside(r, 20), PT_SMALL_SOFT, PF_CENTER | PF_WRAP, L"This campaign's file is missing or damaged");
        return;
    }
    float shape = r.w / r.h, rows = min((float)PIC_W / shape, (float)PIC_H), columns = min((float)PIC_H * shape, (float)PIC_W);
    int x = (int)((PIC_W - columns) / 2), y = (int)((PIC_H - rows) / 2);
    page_image(p, r, (PagePicture){ px + y * PIC_W + x, (int)columns, (int)rows, PIC_W });
}
static void card(Page *p, Place c, int i, int open)
{
    int id = ID_CARD + i, there = camp_card[i].readable, look = i == open ? LOOK_ON : page_state(id);
    look_sunk(&p->look, c, LOOK_SUNK, 14);
    Place in = look_inside(c, 4), label = { in.x, in.y + in.h - 64, in.w, 64 };
    painting(p, (Place){ in.x, in.y, in.w, in.h - 64 }, i);
    look_button(&p->look, label, there ? look : LOOK_OFF);
    page_text(p, look_inside(label, 8), PT_INK, PF_CENTER, camp_card[i].name);
    if (i == open) look_edges(&p->look, c, 4, LOOK_TITLE, LOOK_TITLE);
    if (page_area(p, id, c, there ? 0 : PB_OFF) && i != open) camp_want(i);
}
static void cards(Page *p, Place r, int open)
{
    const int columns = camp_n > 4 ? 4 : 2;
    const float gap = 19, wide = (r.w - gap * (float)(columns - 1)) / (float)columns, high = (r.h - gap) / 2;
    for (int i = 0; i < camp_n; i++)
        card(p, (Place){ r.x + (float)(i % columns) * (wide + gap), r.y + (float)(i / columns) * (high + gap), wide, high }, i, open);
}
void camp_text(int control, wchar_t *out, int cap)
{
    char t[1200];
    page_get_text(control, t, sizeof t);
    if (!MultiByteToWideChar(CP_ACP, 0, t, -1, out, cap)) out[0] = 0;
}
typedef struct { const Card *card; int open; } Missions;
static void mission_row(Page *p, int row, Place r, int chosen, void *ctx)
{
    const Missions *m = ctx;
    wchar_t t[80], n[8];
    int shut = row >= m->open;
    int ink = chosen ? PT_SMALL_INK : shut ? PT_SMALL_SOFT : PT_SMALL;
    if (!MultiByteToWideChar(CP_ACP, 0, m->card->file.mission[row], -1, t, 80)) t[0] = 0;
    _snwprintf(n, 8, L"%d", row + 1);
    page_text(p, (Place){ r.x + 12, r.y, 34, r.h }, ink, PF_LEFT, n);
    page_text(p, (Place){ r.x + 52, r.y, r.w - 190, r.h }, ink, PF_LEFT, t);
    page_text(p, (Place){ r.x + r.w - 128, r.y, 110, r.h }, ink, PF_RIGHT, shut ? L"Locked" : row < m->open - 1 ? L"Done" : L"Play");
}
void camp_plain_row(Page *p, int row, Place r, int chosen, void *ctx)
{
    wchar_t t[128];
    ctl_row(*(const int *)ctx, 0, row, t, 128);
    page_text(p, (Place){ r.x + 12, r.y, r.w - 24, r.h }, chosen ? PT_SMALL_INK : PT_SMALL, PF_LEFT | PF_CUT, t);
}
static int levels(Page *p, Place r)
{
    int n = min(ctl_rows(CS_LEVEL, 1), 4), now = ctl_chosen(CS_LEVEL, 1);
    static const float even[4] = { 1, 1, 1, 1 };
    Place c[4];
    if (n > 0) page_columns(r, even, n, 10, c);
    for (int i = 0; i < n; i++) {
        wchar_t t[40];
        ctl_row(CS_LEVEL, 1, i, t, 40);
        if (page_button(p, ID_LEVEL + i, c[i], t, i == now ? PB_ON : 0) && i != now) { ctl_choose(CS_LEVEL, 1, i); page_redraw(); }
    }
    return n;
}
/* the campaign that is open: its words, missions and level. 1: start the chosen mission */
int camp_details(Page *p, Place r)
{
    const Card *c = &camp_card[camp_at.open];
    Missions m = { c, ctl_rows(camp_at.list, 0) };
    wchar_t own[1200];
    camp_text(CS_TEXT, own, 1200);                        /* what the campaign itself brings */
    Place in = page_parch(p, r, c->name);
    float y = in.y + page_text(p, (Place){ in.x, in.y, in.w, 210 }, PT_SMALL_INK, PF_LEFT | PF_TOP | PF_WRAP, *c->words ? c->words : own) + 14;
    int pick = camp_at.mission, used = page_list(p, ID_MISSIONS, (Place){ in.x, y, in.w, in.y + in.h - 76 - y }, (PageRows){ c->file.missions, 50, mission_row, &m }, &pick);
    if (used && pick >= 0 && pick < m.open) {
        camp_at.mission = pick;
        ctl_choose(camp_at.list, 0, pick);
    }
    levels(p, (Place){ in.x, in.y + in.h - 58, in.w, 58 });
    return used == 2 && pick == camp_at.mission;
}
/* a campaign of the player's own, as the game lists it */
int camp_own_details(Page *p, Place r)
{
    wchar_t title[128], words[1200];
    camp_text(CS_TITLE, title, 128);
    camp_text(CS_CUSTOM_TEXT, words, 1200);
    if (!*words) camp_text(CS_TEXT, words, 1200);
    Place in = page_parch(p, r, *title ? title : L"Custom campaign");
    page_scroll_text(p, ID_MISSIONS + 100, (Place){ in.x, in.y, in.w, 190 }, PT_SMALL_INK, words);
    int pick = ctl_chosen(camp_at.list, 0), used = page_list(p, ID_MISSIONS, (Place){ in.x, in.y + 204, in.w, in.h - 280 }, (PageRows){ ctl_rows(camp_at.list, 0), 50, camp_plain_row, &camp_at.list }, &pick);
    if (used && pick >= 0) ctl_choose(camp_at.list, 0, pick);
    levels(p, (Place){ in.x, in.y + in.h - 58, in.w, 58 });
    return used == 2;
}
Place camp_frame(Page *p, int open)
{
    static const float weights[2] = { 1.25f, 1 };
    Place body = page_ground(p, L"Campaigns"), col[2];
    page_columns(body, weights, 2, 19, col);
    cards(p, col[0], open);
    if (page_button(p, ID_SAVED, page_foot(p, 0, 340), L"Load saved game", 0)) camp_want(TO_SAVED);
    if (page_button(p, ID_CUSTOM, page_foot(p, 0, 340), L"Custom campaigns", 0)) camp_want(TO_CUSTOM);
    return col[1];
}
