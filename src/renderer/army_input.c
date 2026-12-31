/* army_input.c - Esc and the army commands' keys and clicks (army.c) in each way the game reads them: the polled
   keyboard and mouse, their events, and the window's messages. panel.c asks them while no window of EE+ is up. */
#include "army_input.h"
#include "army_cmd.h"

void army_keys_state(BYTE *k)                   /* the polled keyboard */
{
    static const BYTE keys[] = { DIK_ESCAPE, DIK_RETURN, DIK_A, DIK_G, DIK_F, DIK_H };
    int f10 = 0;
    for (int i = 0; i < (int)sizeof keys; i++) {
        if (!(k[keys[i]] & 0x80)) continue;
        int r = army_key(keys[i], 1);
        if (r) k[keys[i]] = 0;
        if (r == 2) f10 = 1;
    }
    if (f10) k[DIK_F10] = 0x80;
}
void army_mouse_state(DIMOUSESTATE *m, int pressed)   /* a command waits for its target: the left button is the right one */
{
    static int as_right;
    if (pressed && army_armed()) as_right = 1;
    if (!(m->rgbButtons[0] & 0x80)) as_right = 0;
    if (as_right) { m->rgbButtons[1] = m->rgbButtons[0]; m->rgbButtons[0] = 0; }
}
int army_key_event(DIDEVICEOBJECTDATA *e, int keep)
{
    int r = army_key((int)e->dwOfs, (e->dwData & 0x80) != 0);
    if (r == 2) e->dwOfs = DIK_F10;
    return r == 1 ? 0 : keep;
}
void army_button_event(DIDEVICEOBJECTDATA *e)   /* the click that gives a command its target */
{
    static int as_right;
    int down = (e->dwData & 0x80) != 0;
    if (down ? !army_armed() : !as_right) return;
    as_right = down;
    e->dwOfs = DIMOFS_BUTTON1;
}
void army_message(MSG *m, int sc, int down)     /* the window's messages: keys and the left button */
{
    if (m->message == WM_LBUTTONDOWN || m->message == WM_LBUTTONUP) {
        if (army_armed()) m->message += WM_RBUTTONDOWN - WM_LBUTTONDOWN;
        return;
    }
    if (!sc || m->message == WM_CHAR) return;
    int r = army_key(sc, down);
    if (r == 1) m->message = WM_NULL;
    if (r != 2) return;                                /* F10, the game's menu */
    m->wParam = VK_F10;
    m->lParam = (m->lParam & ~(LPARAM)0x01ff0000) | ((LPARAM)DIK_F10 << 16);
}
