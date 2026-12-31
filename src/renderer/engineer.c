/* engineer.c - EE+ 3.13.0: the Engineer unit (the German campaign's; trained at the Barracks from World War I, it
   builds barbed wire and pillboxes) as a rule of one match. The three technologies are changed in the game's own
   tech trees in memory - the template new players copy, and every player's - and set back afterwards. No file in the
   game folder changes. Every value is written only where the other one is found. */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "game.h"
#include "engineer.h"

/* -------- the places, by Empire Earth's addresses (AT() gives The Art of Conquest's) */
#ifndef EE_TECH_FIND
#define EE_TECH_FIND 0x4019a1               /* thiscall(tree, tech ID): the node */
#endif
#define EE_TECH_TEMPLATE 0x917de8
#define EE_TECH_NODE_VT 0x83085c
/* node: +8 record, +0x14 first age, +0x18 last age, +0x1e only in scenario (The Art of Conquest's node has one field
   more before it: +0x22); record: price +0x1c + 4 * resource (2 food .. 6 iron), +0x58 build time */
typedef struct { int tech, in_record, at, size, game, engineer; } Rule;
static const Rule RULE[] = {
    { 10016, 0, 0x1e, 1, 1, 0 },            /* Engineer: not only in scenarios */
    { 10016, 0, 0x18, 4, 11, 14 },          /*   and up to the last age */
    { 10011, 0, 0x1e, 1, 1, 0 },            /* Barbed Wire */
    { 10019, 0, 0x1e, 1, 1, 0 },            /* Pillbox */
    { 10019, 1, 0x2c, 4, 150, 100 },        /*   100 stone */
    { 10019, 1, 0x34, 4, 0, 30 },           /*   and 30 iron */
    { 10019, 1, 0x58, 4, 12000, 45000 },    /*   45 seconds to build */
};
static int s_on;
/* the rule as the running program has it: The Art of Conquest has an age more, so its Engineer goes on to the Space Age */
static Rule rule_here(int i)
{
    Rule r = RULE[i];
    if (!r.in_record && r.at == 0x1e) r.at = PICK(0x1e, 0x22);
    if (r.tech == 10016 && r.at == 0x18) r.engineer = PICK(14, 15);
    return r;
}

static int s_available = -1;
int eng_available(void)
{
#ifdef EE_ENGINEER_SKIP_CHECK
    return 1;
#else
    if (s_available < 0) {
        const void *find = (const void *)(UINT_PTR)AT(EE_TECH_FIND);
        s_available = find && AT(EE_TECH_TEMPLATE) && AT(EE_TECH_NODE_VT);
        s_available = s_available && ee_readable(find, 7) && !memcmp(find, "\x56\x8b\x74\x24\x08\x85\xf6", 7);
        if (!s_available) ee_log("engineer: off (another game build)");
    }
    return s_available;
#endif
}

static BYTE *node_of(void *tree, int tech)
{
    typedef BYTE *(__attribute__((thiscall)) *find_fn)(void *, int);
    BYTE *n = ((find_fn)(UINT_PTR)AT(EE_TECH_FIND))(tree, tech);
    if (!n || !ee_readable(n, PICK(0x20, 0x24)) || *(const DWORD *)n != AT(EE_TECH_NODE_VT)) return NULL;
    return n;
}
/* one rule in one tree; 0: neither value was there */
static int set_rule(void *tree, const Rule *r, int on)
{
    BYTE *n = node_of(tree, r->tech), *at;
    if (!n) return 0;
    at = r->in_record ? *(BYTE **)(n + 8) : n;
    if (!at || !ee_readable(at + r->at, r->size)) return 0;
    at += r->at;
    int now = 0, want = on ? r->engineer : r->game, other = on ? r->game : r->engineer;
    memcpy(&now, at, r->size);
    if (now == other) memcpy(at, &want, r->size);
    return now == other || now == want;
}
static int set_tree(void *tree, int on)
{
    int missed = 0;
    for (int i = 0; i < (int)(sizeof RULE / sizeof RULE[0]); i++) {
        Rule r = rule_here(i);
        missed += !set_rule(tree, &r, on);
    }
    return missed;
}
static void *tree_of(int player)
{
    BYTE *pl = ee_readable((void *)(EE_PLAYERS + 4 * player), 4) ? *(BYTE **)(EE_PLAYERS + 4 * player) : NULL;
    if (!pl || !ee_readable(pl + EE_TECHTREE, 4)) return NULL;
    void *tree = *(void **)(pl + EE_TECHTREE);
    return tree && ee_readable(tree, 4) ? tree : NULL;
}
static void apply(int on, int players)
{
    int missed = set_tree((void *)(UINT_PTR)AT(EE_TECH_TEMPLATE), on), trees = 1;
    for (int p = 0; players && p < 16; p++) {
        void *tree = tree_of(p);
        if (tree) { missed += set_tree(tree, on); trees++; }
    }
    ee_log("engineer: %s in %d tech tree(s)%s", on ? "on" : "the game's own rules", trees, missed ? ", some values are not the game's: left as they are" : "");
}

int eng_on(void) { return s_on; }
/* also with the tick off: a rules file left in the game folder by an earlier EE+ is undone in memory */
void eng_start(int on)
{
    // cppcheck-suppress knownConditionTrueFalse ; misread: the running game's bytes decide it
    if (!eng_available()) return;
    s_on = on;
    apply(on, 0);
}
void eng_match(void) { if (s_on) apply(1, 1); }
void eng_end(void)
{
    if (!s_on) return;
    s_on = 0;
    apply(0, 1);
}

static void ini_path(char *ini, size_t n) { snprintf(ini, n, "%s\\" EEP_INI, g_dir); }
static int s_wanted = -1;
int eng_wanted(void)
{
    char ini[MAX_PATH], neo[MAX_PATH];
    if (s_wanted >= 0) return s_wanted;
    ini_path(ini, sizeof ini);
    snprintf(neo, sizeof neo, "%s\\neoee.dll", g_dir);      /* NeoEE: off unless asked for, its online players' rules */
    s_wanted = GetPrivateProfileIntA("Rules", "Engineer", GetFileAttributesA(neo) == INVALID_FILE_ATTRIBUTES, ini) != 0;
    return s_wanted;
}
void eng_set_wanted(int on)
{
    char ini[MAX_PATH];
    s_wanted = on;
    ini_path(ini, sizeof ini);
    WritePrivateProfileStringA("Rules", "Engineer", on ? "1" : "0", ini);
}
