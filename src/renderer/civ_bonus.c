/* civ_bonus.c - the bonuses of a civilization: read from the game's lines, put in tabs, drawn as rows (civ.h). */
#include "civ.h"
#include "build.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* which tab a category is in: by the game's own words for it, so in any language */
static int tab_of(const wchar_t *group)
{
    enum { GENERAL = 31500, BUILDINGS = 31503, CITIZENS = 31504, ECONOMY = 31524 };         /* dbcivilization.dat */
    static wchar_t word[ECONOMY - GENERAL + 1][64];
    if (!word[0][0]) for (int i = GENERAL; i <= ECONOMY; i++) civ_game->word(i, word[i - GENERAL], 64);
    int id = GENERAL;
    while (id < ECONOMY && wcscmp(group, word[id - GENERAL])) id++;
    if (id == BUILDINGS) return TAB_BUILDINGS;
    return id == GENERAL || id == CITIZENS || id == ECONOMY ? TAB_ECONOMY : TAB_MILITARY;
}
/* a line's parts; 0: not a bonus */
static int read_line(const char *line, Bonus *b)
{
    char copy[256], *part[7], *at = copy;
    int n = 0;
    snprintf(copy, sizeof copy, "%s", line);
    while (n < 7 && at) {
        part[n++] = at;
        at = strchr(at, '/');
        if (at) *at++ = 0;
    }
    if (n < 7) return 0;
    wchar_t name[80], much[16];
    b->id = atoi(part[3]);
    b->cost = atoi(part[5]);
    char *gain = part[6] + strspn(part[6], " ");
    gain[strcspn(gain, " %")] = 0;
    if (ON_AOC && !strcmp(gain, "1")) *gain = 0;       /* its special powers: had or not, the 1 is no percent */
    civ_wide(part[0], b->group, 64);
    civ_wide(part[1], name, 80);
    civ_wide(gain, much, 16);
    _snwprintf(b->name, 95, *much ? L"%ls%% %ls" : L"%ls%ls", much, name);
    b->name[95] = 0;
    b->tab = tab_of(b->group);
    return 1;
}
static int has(const Bonuses *l, int id)
{
    for (int i = 0; l && i < l->n; i++) if (l->b[i].id == id) return 1;
    return 0;
}
/* the bonuses of one of the game's lists, each once (the game can list one twice, and one that is chosen already) */
void civ_read(int control, const Bonuses *chosen, Bonuses *out)
{
    const char *line;
    out->n = 0;
    for (int i = 0; out->n < MANY && (line = civ_game->line(control, i)); i++) {
        Bonus *b = &out->b[out->n];
        if (!read_line(line, b) || has(out, b->id) || has(chosen, b->id)) continue;
        b->line = i;
        out->n++;
    }
}
void civ_move(int control, int line)                   /* bought, or given back */
{
    civ_game->choose(control, line, 0);
    page_fire(control, EV_DOUBLE);
    page_redraw();
}

/* ------------------------------------------------------------------ rows: a category's name, or a bonus with its cost */
void civ_rows(const Bonuses *l, int tab, Rows *out)       /* tab -1: all */
{
    const wchar_t *group = NULL;
    out->n = 0;
    for (int i = 0; i < l->n; i++) {
        const Bonus *b = &l->b[i];
        if (tab >= 0 && b->tab != tab) continue;
        if (!group || wcscmp(group, b->group)) out->r[out->n++] = (Row){ b, 1 };
        out->r[out->n++] = (Row){ b, 0 };
        group = b->group;
    }
}
/* the cost has a column of its own, and the name what is left of the row: they cannot touch */
void civ_draw(Page *p, const Row *row, Place r, int ink, float end)
{
    enum { COST_W = 36 };
    wchar_t cost[16];
    if (row->heading) {
        look_fill(&p->look, (Place){ r.x, r.y, r.w, r.h + 1 }, LOOK_SUNK, 20);
        page_text(p, (Place){ r.x + 2, r.y, r.w - 4, r.h }, PT_HEADING, PF_LEFT, row->b->group);
        return;
    }
    _snwprintf(cost, 16, L"%d", row->b->cost);
    page_text(p, (Place){ r.x + 12, r.y, r.w - 32 - COST_W - end, r.h }, ink, PF_LEFT, row->b->name);
    page_text(p, (Place){ r.x + r.w - 12 - end - COST_W, r.y, COST_W, r.h }, ink, PF_RIGHT, cost);
}
