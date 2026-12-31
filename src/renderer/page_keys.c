/* page_keys.c - the keys. */
#include "page_kit.h"

/* Enter in a field: the page's default button */
static void press_default(void)
{
    for (int i = 0; i < pk.nseen; i++) if (pk.seen[i].flags & PB_DEFAULT && pk_usable(&pk.seen[i])) { pk.act = pk.seen[i].id; return; }
}
static void enter(int space)
{
    const Part *a = pk_part_of(pk.focus);
    if (pk.drop) { if (pk.drop_at >= 0) pk.act = OVERLAY_ID + pk.drop_at; else pk.drop = 0; return; }
    if (!a) return;
    if (a->kind == K_LIST) pk.enter_row = 1;
    else if (a->kind == K_FIELD && space) pk.typed = L' ';
    else if (a->kind == K_FIELD) press_default();
    else { pk.act = pk.focus; pk.twice = 0; }
}
/* Esc, and the keys that move about a list or a text */
static void key_move(const Part *a, int dik)
{
    if (dik == 0x01 && pk.drop) pk.drop = 0;
    else if (dik == 0x01) pk.esc = 1;
    else if (dik == 0x0f) pk_next_part(GetAsyncKeyState(VK_SHIFT) & 0x8000 ? -1 : 1);
    else if (dik == 0xc8 || dik == 0xd0 || dik == 0xcb || dik == 0xcd) pk_arrow(dik);
    else if (a && (a->kind == K_LIST || a->kind == K_TEXT)) pk.listkey = dik;
}
static int moves(int dik)
{
    static const int key[] = { 0x01, 0x0f, 0xc8, 0xd0, 0xcb, 0xcd, 0xc9, 0xd1, 0xc7, 0xcf };
    for (int i = 0; i < (int)(sizeof key / sizeof key[0]); i++) if (key[i] == dik) return 1;
    return 0;
}
/* every other key: typed into a field, or nothing (and the pointer keeps its say) */
static void key_type(int dik, int field, int first)
{
    const Part *find = pk_part_of(pk.finder);
    int out = field || !find || pk.drop || (pk_overlay_up() && !find->overlay);
    int c = out ? 0 : page_game->key_char(dik);
    if (c > 32) { pk.focus = pk.finder; pk.typed = c; }      /* "Type to find" means it: from anywhere on the page */
    else if (field) pk.typed = dik == 0x0e ? -1 : page_game->key_char(dik);
    else if (first) pk.keys = 0;
}
void page_key(int dik)
{
    if (!pk.def) return;
    const Part *a = pk_part_of(pk.focus);
    int field = a && a->kind == K_FIELD && !pk.drop;
    int first = !pk.keys;
    pk.keys = 1;
    if (pk_tracing()) ee_log("pages: key %02x, the keyboard is on %d%s", dik, pk.focus, field ? " (a field)" : "");
    if (moves(dik)) key_move(a, dik);
    else if (dik == 0x1c || dik == 0x9c) enter(0);
    else if (dik == 0x39 && !field) enter(1);             /* a space is typed */
    else key_type(dik, field, first);
    pk_run();
}
