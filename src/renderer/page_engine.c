/* page_engine.c - the game's forms and controls, reached through Low-Level Engine.dll, which exports its interface
   classes (UIManager, UIForm, UIControl) by name; the one address of the program that is used is where it keeps
   its UIManager. */
#include "page_kit.h"

/* where the program keeps its UIManager: "mov ecx,[9197a0]" in front of one of its uses */
#define EE_UI_USE AT(0x4affa0)
#define EE_UI     AT(0x9197a0)

struct PkEngine pk_ue;

void *page_ui(const char *mangled)
{
    HMODULE m = GetModuleHandleA("Low-Level Engine.dll");
    return m ? (void *)GetProcAddress(m, mangled) : NULL;
}

static int ue_ready(void)
{
    static int ok = -1;
    if (ok >= 0) return ok;
    if (!GetModuleHandleA("Low-Level Engine.dll")) return 0;
    BYTE use[6] = { 0x8b, 0x0d };                      /* mov ecx, [the UIManager] */
    const DWORD manager = EE_UI;
    memcpy(use + 2, &manager, 4);
    const struct { void *to; const char *name; } want[] = {
        { &pk_ue.current, "?GetCurrentForm@UIManager@@QBEPAVUIForm@@XZ" }, { &pk_ue.form_id, "?GetFormID@UIForm@@QBEKXZ" },
        { &pk_ue.control_at, "?GetControl@UIForm@@QBEPAVUIControl@@K@Z" }, { &pk_ue.count, "?GetControlCount@UIForm@@QBEKXZ" },
        { &pk_ue.id, "?GetId@UIControl@@QBEKXZ" }, { &pk_ue.shown, "?GetDisplayMode@UIControl@@QBEKXZ" },
        { &pk_ue.set_shown, "?SetDisplayMode@UIControl@@UAEXK@Z" }, { &pk_ue.trigger, "?GetTriggerEvent@UIControl@@QAEPAVUIEvent@@K@Z" },
        { &pk_ue.fire, "?FireTriggerEvent@UIControl@@QAEXK@Z" }, { &pk_ue.table_id, "?GetStringTableID@UIControl@@QBEKXZ" },
        { &pk_ue.lines, "?GetLineCount@UIEditBox@@QBEKXZ" }, { &pk_ue.text_at, "?GetText@UIEditBox@@QBEPBDK@Z" },
        { &pk_ue.add_chars, "?AddChar@UIEditBox@@AAEPBDPBD@Z" }, { &pk_ue.delete_text, "?DeleteText@UIEditBox@@QAEXXZ" },
        { &pk_ue.caret, "?SetCaretLocation@UIEditBox@@QAEXKK@Z" }, { &pk_ue.set_dirty, "?SetDirty@UIControl@@UAEX_N@Z" },
        { &pk_ue.button_up, "?ButtonUp@UIButton@@MAEXXZ" }, { &pk_ue.button_down, "?ButtonDown@UIButton@@MAEXXZ" }, { &pk_ue.button_text, "?GetGEText@UIButton@@QAEPAVGEText@@XZ" },
        { &pk_ue.text_of, "?GetText@GEText@@QBEABVUWideString@@XZ" }, { &pk_ue.label_line, "?GetText@UITextLabel@@QBEABVUWideString@@K@Z" },
        { &pk_ue.label_lines, "?GetLineCount@UITextLabel@@QBEKXZ" }, { &pk_ue.narrow, "??BUWideString@@QBEPBDXZ" },
        { &pk_ue.label_draw, "?DrawTextA@UITextLabel@@UAEJXZ" }, { &pk_ue.button_draw, "?DrawTextA@UIButton@@UAEJXZ" },
    };
    ok = manager && ee_readable((void *)EE_UI_USE, sizeof use) && !memcmp((void *)EE_UI_USE, use, sizeof use);
    for (size_t i = 0; ok && i < sizeof want / sizeof want[0]; i++) {
        void *f = page_ui(want[i].name);
        if (f) memcpy(want[i].to, &f, sizeof f);
        else ok = 0;
    }
    ee_log(ok ? "pages: the game's interface is found" : "pages: this is not the expected program: the game's own pages stay");
    return ok;
}

void *pk_ge_form(void)
{
    if (!ue_ready()) return NULL;
    void *m = *(void **)EE_UI;
    if (!ee_readable(m, 0x60)) return NULL;
    void *f = pk_ue.current(m);
    return ee_readable(f, 0x184) ? f : NULL;
}
int pk_ge_form_id(void *f) { return (int)pk_ue.form_id(f); }
int pk_ge_controls(void *form, void **out, int max)
{
    int n = 0, count = (int)pk_ue.count(form);
    for (int i = 0; i < count && n < max; i++) {
        void *c = pk_ue.control_at(form, (unsigned)i);
        if (ee_readable(c, 0x100)) out[n++] = c;
    }
    return n;
}
int pk_ge_control_id(void *c) { return (int)pk_ue.id(c); }
void *pk_ge_control(void *form, int id)
{
    int count = (int)pk_ue.count(form);
    for (int i = 0; i < count; i++) {
        void *c = pk_ue.control_at(form, (unsigned)i);
        if (ee_readable(c, 0x100) && (int)pk_ue.id(c) == id) return c;
    }
    return NULL;
}
int pk_ge_shown(void *c) { return (int)pk_ue.shown(c); }
void pk_ge_set_shown(void *c, int mode) { pk_ue.set_shown(c, (unsigned)mode); }
static void *own_release(void *c);
/* a click is the control's click event, or the release a button of the game's own class does itself */
int pk_ge_has_event(void *c, int event) { return pk_ue.trigger(c, (unsigned)event) != NULL || (event == CLICK && own_release(c)); }
void pk_ge_fire(void *c, int event)
{
    void *release = event == CLICK && !pk_ue.trigger(c, (unsigned)event) ? own_release(c) : NULL;
    if (release) ((v_p)release)(c);
    else pk_ue.fire(c, (unsigned)event);
}
/* which class a control is of: one of the class's own functions is in its table */
/* a table's entry is this method: itself, or the jump through which a class of the game's own takes it from the engine */
static int is_method(const void *entry, const void *fn)
{
    if (entry == fn) return 1;
    const BYTE *at = entry;
    if (!ee_readable(at, 6) || at[0] != 0xff || at[1] != 0x25) return 0;
    void *const *slot;
    memcpy(&slot, at + 2, sizeof slot);
    return ee_readable(slot, 4) && *slot == fn;
}
int pk_is_of(void *c, const void *fn)
{
    void **vt = *(void ***)c;
    for (int i = 0; i < 48 && ee_readable(vt + i, 4); i++)
        if (is_method(vt[i], fn)) return 1;
    return 0;
}
/* The question box's Yes and No have no click event: their classes override the button's ButtonUp, which is the
   entry after ButtonDown in a button's table. NULL: not a button, or one with the engine's own release. */
static void *own_release(void *c)
{
    void **vt = *(void ***)c;
    for (int i = 0; i < 47 && ee_readable(vt + i, 8); i++)
        if (is_method(vt[i], pk_ue.button_down)) return is_method(vt[i + 1], (const void *)pk_ue.button_up) ? NULL : vt[i + 1];
    return NULL;
}
