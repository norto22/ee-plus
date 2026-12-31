/* page_words.c - a control's words, sound and text; the pointer, keys and screen; the game the kit talks to. */
#include "page_kit.h"

/* the game's own button: what it does when the mouse button comes up (its sound), if it is one */
static void ge_sound(void *c)
{
    if (pk_is_of(c, (const void *)pk_ue.button_up)) pk_ue.button_up(c);
}
/* a UWideString of the game's after what is there, a space between */
static void add_words(void *wide, wchar_t *out, int cap)
{
    const char *t = ee_readable(wide, 8) ? pk_ue.narrow(wide) : NULL;
    int at = (int)wcslen(out);
    if (!t || !ee_readable(t, 1) || at + 3 >= cap) return;
    if (!*t) {                                            /* an empty line parts two paragraphs */
        if (at && out[at - 1] != L'\n') { out[at++] = L'\n'; out[at++] = L'\n'; out[at] = 0; }
        return;
    }
    if (at && out[at - 1] != L'\n') out[at++] = L' ';
    if (!MultiByteToWideChar(CP_ACP, 0, t, -1, out + at, cap - at)) out[at] = 0;
    out[cap - 1] = 0;
}
/* the words the control shows, in the game's language. The string number a control hands out is its tooltip. */
static void ge_name(void *c, wchar_t *out, int cap)
{
    out[0] = 0;
    if (pk_is_of(c, (const void *)pk_ue.button_up) || pk_is_of(c, pk_ue.button_draw)) {
        void *ge = pk_ue.button_text(c);
        if (ee_readable(ge, 4)) add_words(pk_ue.text_of(ge), out, cap);
    } else if (pk_is_of(c, pk_ue.label_draw)) {
        unsigned n = pk_ue.label_lines(c);
        for (unsigned i = 0; i < n && i < 400; i++) add_words(pk_ue.label_line(c, i), out, cap);
    }
}
static void ge_get_text(void *c, char *out, int cap)
{
    /* The Art of Conquest has labels where an edit box's text is asked for: an edit box's functions on one read
       stray memory and end the game */
    if (pk_is_of(c, pk_ue.label_draw)) {
        wchar_t words[1200];
        ge_name(c, words, 1200);
        if (!WideCharToMultiByte(CP_ACP, 0, words, -1, out, cap, NULL, NULL)) out[0] = 0;
        return;
    }
    const char *t = pk_ue.lines(c) ? pk_ue.text_at(c, 0) : NULL;
    snprintf(out, cap, "%s", t && ee_readable(t, 1) ? t : "");
}
static void ge_set_text(void *c, const char *text)
{
    pk_ue.delete_text(c);
    pk_ue.add_chars(c, text);
    pk_ue.caret(c, 0, 0);
    pk_ue.set_dirty(c, 1);
}
static int ge_pointer(float *x, float *y)
{
    int w = g_game_dst.right - g_game_dst.left, h = g_game_dst.bottom - g_game_dst.top;
    if (w <= 0 || h <= 0 || !G.rt_w || !G.rt_h) return 0;
    *x = g_game_dst.left + g_cursor_x * (float)w / G.rt_w;
    *y = g_game_dst.top + g_cursor_y * (float)h / G.rt_h;
    return 1;
}
static wchar_t ge_key_char(int dik)
{
    BYTE state[256] = { 0 };
    UINT sc = (UINT)(dik & 0x7f) | (dik & 0x80 ? 0xe000u : 0);
    UINT vk = MapVirtualKeyW(sc, 3);                      /* MAPVK_VSC_TO_VK_EX */
    if (!vk) return 0;
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) state[VK_SHIFT] = 0x80;
    if (GetKeyState(VK_CAPITAL) & 1) state[VK_CAPITAL] = 1;
    if (GetAsyncKeyState(VK_RMENU) & 0x8000) state[VK_CONTROL] = state[VK_MENU] = 0x80;
    wchar_t out[4];
    return ToUnicode(vk, sc, state, out, 4, 0) == 1 && out[0] >= 32 ? out[0] : 0;
}
static int ge_screen(int *w, int *h)
{
    *w = G.sc_w; *h = G.sc_h;
    return *w > 0 && *h > 0;
}
static int ge_enabled(const char *name)
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    return GetPrivateProfileIntA("Pages", name, 1, ini) != 0;
}
static const PageGame the_game = { pk_ge_form, pk_ge_form_id, pk_ge_control, pk_ge_controls, pk_ge_control_id, pk_ge_shown, pk_ge_set_shown,
                                   pk_ge_has_event, pk_ge_fire, ge_sound, ge_name, ge_get_text, ge_set_text, ge_pointer,
                                   ge_key_char, ge_screen, ge_enabled };
const PageGame *page_game = &the_game;

/* [Debug] PagesTrace=1: the forms' controls, the clicks and the keys go into the log */
int pk_tracing(void)
{
    static int on = -1;
    if (on < 0) {
        char ini[MAX_PATH];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        on = GetPrivateProfileIntA("Debug", "PagesTrace", 0, ini);
    }
    return on;
}
void pk_trace_form(void *form)
{
    if (!pk_tracing()) return;
    void *all[128];
    int n = page_game->controls(form, all, 128);
    typedef const float *(__attribute__((thiscall)) *rect_fn)(void *);
    rect_fn rect = page_game == &the_game ? (rect_fn)page_ui("?GetRectangle@UIControl@@QBEABVGERectangle@@XZ") : NULL;
    for (int i = 0; i < n; i++) {
        wchar_t name[64];
        const float *r = rect ? rect(all[i]) : NULL;
        page_game->name(all[i], name, 64);
        ee_log("pages:   control %d shown %d clicks %d at %.0f,%.0f,%.0f,%.0f \"%ls\"", page_game->control_id(all[i]), page_game->shown(all[i]),
               page_game->has_event(all[i], CLICK), r ? r[0] : 0, r ? r[1] : 0, r ? r[2] : 0, r ? r[3] : 0, name);
    }
}
