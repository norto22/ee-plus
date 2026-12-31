/* army_keys.c - EE+ 3.13.0: the keys of the army commands, and what Esc does in a match */
#define COBJMACROS
#include <windows.h>
#include <dinput.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "game.h"
#include "army_int.h"
#include "page.h"                 /* page_game: the game's forms and controls */
#include "../look.h"

static double s_chat_text, s_menu_text;
static int s_cancel;                                        /* Esc came while Alliances & Tributes was up */

static void *cancel_button(void)                             /* NULL: that window is not the one on top */
{
    void *f = page_game->form();
    if (!f || page_game->form_id(f) != EE_ALLIANCES_FORM) return NULL;
    void *c = page_game->control(f, EE_ALLIANCES_CANCEL);
    return c && page_game->has_event(c, EE_CLICK_EVENT) ? c : NULL;
}
/* on the next frame: a control is not pressed from inside the game's own reading of the keys */
void ar_cancel_window(void)
{
    void *c = s_cancel ? cancel_button() : NULL;
    s_cancel = 0;
    if (!c) return;
    page_game->sound(c);
    page_game->fire(c, EE_CLICK_EVENT);
    ee_log("army commands: Esc pressed Cancel of Alliances & Tributes");
}

/* -------- keys */
void army_note_text(const char *s)
{
    if (!s) return;
    if (!strcmp(s, "Allies") || !strcmp(s, "Enemies")) s_chat_text = ee_now();
    if (!strcmp(s, "Return to Game")) s_menu_text = ee_now();
}
static int chat_open(void) { return ar_chat_open || (s_chat_text && ee_now() - s_chat_text < 400.0); }
/* the game's menu is up: single player stops the clock under it; online only its text tells */
static int menu_open(void) { return ee_now() - ar_moved_at > 600.0 || (s_menu_text && ee_now() - s_menu_text < 400.0); }
static int esc_key(void)                                     /* the first of: a waiting command, the chat line, an open window, the selection, the menu */
{
    if (ar_armed) { ar_armed = CMD_NONE; return 1; }
    if (chat_open()) { ar_chat_open = 0; s_chat_text = 0; return 0; }
    if (ar_esc_menu() && cancel_button()) { s_cancel = 1; return 1; }
    if (ar_anything_selected()) { ar_clear_at = ee_now() + 150.0; return 0; }
    return ar_esc_menu() && !menu_open() ? 2 : 0;       /* in the open menu Esc stays the game's */
}
static int command_of(int dik)
{
    static const int KEY_OF[4] = { DIK_A, DIK_G, DIK_F, DIK_H };
    for (int i = 0; i < 4; i++) if (dik == KEY_OF[i]) return i + 1;
    return CMD_NONE;
}
static int command_key(int dik)                              /* 1: taken */
{
    DWORD ids[MAX_UNITS];
    int cmd = command_of(dik);
    if (!cmd || chat_open() || !ar_enabled() || !(GetAsyncKeyState(VK_CONTROL) & 0x8000)) return 0;
    // cppcheck-suppress knownConditionTrueFalse ; misread: the running game's bytes decide it
    if (!ar_game_ok() || ar_selected(ids, MAX_UNITS, 1) <= 0) return 0;
    ar_choose(cmd);
    return 1;
}
static int decide(int dik)
{
    if (!mi_in_match()) { ar_chat_open = 0; return 0; }
    if (dik == DIK_ESCAPE) return esc_key();
    if (dik != DIK_RETURN && dik != DIK_NUMPADENTER) return command_key(dik);
    ar_chat_open = !chat_open();                              /* Enter opens and closes the chat line */
    return 0;
}
/* the input paths see one press several times (and held keys again and again): one decision for it */
int army_key(int dik, int down)
{
    static BYTE d[256];
    if (dik <= 0 || dik > 255) return 0;
    if (down) {
        static double t[256];
        double now = ee_now();
        if (!t[dik] || now - t[dik] > 200.0) d[dik] = (BYTE)decide(dik);
        t[dik] = now;
    }
    return d[dik];
}
