/* army_panel.c - EE+ 3.13.0: the four buttons over the unit panel */
#define COBJMACROS
#include <windows.h>
#include <dinput.h>
#include <stdio.h>
#include <string.h>
#include "d3d11_backend.h"
#include "game.h"
#include "army_int.h"
#include "../look.h"

static RECT s_btn[4];
static Shown s_panel;
static unsigned s_hash;

/* -------- the buttons */
static const wchar_t *const NAME[4] = { L"Attack Move", L"Guard", L"Follow", L"Hold Fire" };
static const wchar_t *const HOTKEY[4] = { L"Ctrl+A", L"Ctrl+G", L"Ctrl+F", L"Ctrl+H" };
#define PW 420
#define PH 134
static int s_state[4];
static void paint_panel(const Look *l, float w, float h)
{
    HFONT head = look_font(20 * l->s, 1, 1), lab = look_font(17 * l->s, 1, 0), key = look_font(14 * l->s, 0, 0);
    look_raised(l, (Place){ 0, 0, w, h }, LOOK_DARK, 26);
    look_text(l, (Ink){ head, LOOK_TITLE }, (Place){ 12, 6, w - 24, 26 }, DT_LEFT | DT_SINGLELINE | DT_VCENTER, L"Army commands");
    for (int i = 0; i < 4; i++) {
        Place p = { 8.0f + (i & 1) * 206, 36.0f + (i / 2) * 46, 198, 40 };
        DWORD ink = look_button(l, p, s_state[i]);
        look_text(l, (Ink){ lab, ink }, (Place){ p.x + 10, p.y, p.w - 20, p.h }, DT_LEFT | DT_SINGLELINE | DT_VCENTER, NAME[i]);
        look_text(l, (Ink){ key, ink }, (Place){ p.x + 10, p.y, p.w - 20, p.h }, DT_RIGHT | DT_SINGLELINE | DT_VCENTER, HOTKEY[i]);
    }
    DeleteObject(head); DeleteObject(lab); DeleteObject(key);
}
static void paint(const Look *l) { paint_panel(l, PW, PH); }
static int under(const RECT *r) { return g_cursor_x >= r->left && g_cursor_x < r->right && g_cursor_y >= r->top && g_cursor_y < r->bottom; }

static int button_state(int cmd, int all_held, const RECT *at)
{
    if (cmd == CMD_HOLD ? !ar_can_hold || net_role() != 0 : !ar_can_target) return LOOK_OFF;
    if (ar_armed == cmd || (cmd == CMD_HOLD && all_held)) return LOOK_ON;
    return under(at) ? LOOK_HOVER : LOOK_NORMAL;
}
static void show_panel(const RECT *up, int all_held)
{
    float k = G.rt_h / 1440.0f * mi_hud_size();
    if (k < 0.5f) k = 0.5f;
    /* over the unit panel: beside it the game has its own buttons, as many rows as the unit needs */
    int w = (int)(PW * k + 0.5f), h = (int)(PH * k + 0.5f), x0 = up->left + (int)(8 * k), y0 = up->top - h - (int)(8 * k);
    unsigned hs = 2166136261u;
    for (int i = 0; i < 4; i++) {
        float bx = 8.0f + (i & 1) * 206, by = 36.0f + (i / 2) * 46;
        SetRect(&s_btn[i], x0 + (int)(bx * k), y0 + (int)(by * k), x0 + (int)((bx + 198) * k), y0 + (int)((by + 40) * k));
        s_state[i] = button_state(i + 1, all_held, &s_btn[i]);
        hs = (hs ^ (unsigned)s_state[i]) * 16777619u;
    }
    hs = (hs ^ (unsigned)(w * 8192 + h)) * 16777619u;
    if (!s_panel.tex || hs != s_hash) { canvas_over((SIZE){ w, h }, k, paint, 0, &s_panel); s_hash = hs; }
    mi_over_add(&s_panel, x0, y0);
}
// cppcheck-suppress knownConditionTrueFalse ; misread: the running game's bytes decide it
static int usable(void) { return ar_enabled() && ar_game_ok() && mi_in_match(); }
void army_frame(void)
{
    const RECT *up = hud_unit_panel();
    DWORD ids[MAX_UNITS];
    int n = 0;
    if (up && usable()) n = ar_selected(ids, MAX_UNITS, 1);
    if (n <= 0) { memset(s_btn, 0, sizeof s_btn); return; }
    show_panel(up, ar_all_holding(ids, n));
}
int army_click(int gx, int gy)
{
    for (int i = 0; i < 4; i++)
        if (gx >= s_btn[i].left && gx < s_btn[i].right && gy >= s_btn[i].top && gy < s_btn[i].bottom) {
            if (i + 1 == CMD_HOLD && net_role() != 0) toast_show(L"Hold Fire is for single player", NULL, 3000);
            else InterlockedExchange(&ar_click, i + 1);
            return 1;
        }
    return 0;
}
void army_release(void) { SAFE_RELEASE(s_panel.srv); SAFE_RELEASE(s_panel.tex); s_panel.w = s_panel.h = 0; s_hash = 0; }
