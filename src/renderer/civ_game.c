/* civ_game.c - the lists and labels of the game's Civilization Builder (civ.h). */
#include "civ.h"
#include <stdio.h>
#include <stdlib.h>

/* UIListBox of UWideString: its lines, and whether a line can be chosen (not in a match, when the page is to look at) */
enum { LIST_FIRST = 0xa4, LIST_END = 0xa8, LIST_USED = 0x154, STRING_SIZE = 0x14, STRING_TEXT = 4, CHANGE_SELECTION = 36 };
static BYTE *list_of(int control, int *lines)
{
    BYTE *l = page_control(control);
    *lines = 0;
    if (!ee_readable(l, 0x158)) return NULL;
    const BYTE *first = *(BYTE **)(l + LIST_FIRST), *end = *(BYTE **)(l + LIST_END);
    if (first && end > first && end - first < 0x40000) *lines = (int)((end - first) / STRING_SIZE);
    return l;
}
static const char *ge_line(int control, int i)
{
    int n;
    BYTE *l = list_of(control, &n);
    if (!l || i < 0 || i >= n) return NULL;
    BYTE *s = *(BYTE **)(l + LIST_FIRST) + i * STRING_SIZE;
    const char *t = ee_readable(s, STRING_SIZE) ? *(const char **)(s + STRING_TEXT) : NULL;
    return t && ee_readable(t, 1) ? t : "";
}
static void ge_choose(int control, int i, int say)       /* say: the list tells its page (a file's name goes to the box) */
{
    typedef void (__attribute__((thiscall)) *Change)(void *, unsigned, int, int);
    int n;
    BYTE *l = list_of(control, &n);
    if (l && i >= 0 && i < n) ((Change)(*(void ***)l)[CHANGE_SELECTION])(l, (unsigned)i, say, 1);
}
static int ge_to_look_at(void)
{
    int n;
    const BYTE *l = list_of(CB_CHOSEN, &n);
    return l && !l[LIST_USED];
}
static void ge_label(int control, char *out, int cap)
{
    typedef const BYTE *(__attribute__((thiscall)) *Text)(void *, unsigned);
    typedef unsigned (__attribute__((thiscall)) *Lines)(void *);
    Text text = (Text)page_ui("?GetText@UITextLabel@@QBEABVUWideString@@K@Z");
    Lines lines = (Lines)page_ui("?GetLineCount@UITextLabel@@QBEKXZ");
    void *c = page_control(control);
    out[0] = 0;
    if (!text || !lines || !c || !lines(c)) return;
    const BYTE *s = text(c, 0);
    const char *t = ee_readable(s, STRING_SIZE) ? *(const char *const *)(s + STRING_TEXT) : NULL;
    if (t && ee_readable(t, 1)) snprintf(out, cap, "%s", t);
}
static void ge_set_label(int control, const char *name)
{
    typedef void (__attribute__((thiscall)) *Make)(void *, const char *);
    typedef void (__attribute__((thiscall)) *Set)(void *, const void *);
    typedef void (__attribute__((thiscall)) *End)(void *);
    Make make = (Make)page_ui("??0UWideString@@QAE@PBD@Z");
    Set set = (Set)page_ui("?SetText@UITextLabel@@QAEXABVUWideString@@@Z");
    End end = (End)page_ui("??1UWideString@@UAE@XZ");
    void *c = page_control(control);
    BYTE s[32];
    if (!make || !set || !end || !c) return;
    make(s, name);
    set(c, s);
    end(s);
}
static void ge_word(int id, wchar_t *out, int cap)
{
    HMODULE lang = GetModuleHandleA("Language.dll");
    out[0] = 0;
    if (lang) LoadStringW(lang, (UINT)id, out, cap);
}
static const CivGame civ_real = { ge_line, ge_choose, ge_to_look_at, ge_label, ge_set_label, ge_word };
const CivGame *civ_game = &civ_real;

void civ_wide(const char *t, wchar_t *out, int cap)
{
    if (!MultiByteToWideChar(CP_ACP, 0, t, -1, out, cap)) out[0] = 0;
    out[cap - 1] = 0;
}
int civ_number(int control)
{
    char t[32];
    civ_game->label(control, t, sizeof t);
    return atoi(t);
}
