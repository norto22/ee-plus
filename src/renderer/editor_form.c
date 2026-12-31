/* EE+ Renderer - the Scenario Editor: its form's controls go to their places. */
#include "editor.h"
#include <string.h>

#define TAB_VT        AT(0x82d6ec)  /* a page's tab: its caption's rectangle (+0xa0) is its own */
#define TRIGGER_VT    AT(0x82deec)  /* the triggers' tool: the ground over the panel is its rectangle (+0x18) */
#define RADIO_PLACE   PICK(0x823d78, 0x837d7c)   /* the exe's import of UIRadioButton::SetLocation */
#define TICK_PLACE    PICK(0x823e30, 0x837e38)   /* and of UICheckBox::SetLocation */

enum { GROUPS = 15, CONTROLS = 1000 };
enum { TRIGGERS = 4 };                                  /* the tool's number in MODES */

/* ------------------------------------------------------------------ the form's controls */
typedef void (__fastcall *set_rect_fn)(void *control, void *edx, const ERect *r);
typedef void (__fastcall *set_place_fn)(void *control, void *edx, const float *at);
static struct { BYTE *control; ERect at; } s_placed[CONTROLS];

static int group_of(const BYTE *form, const BYTE *control)
{
    BYTE *const *groups = *(BYTE *const **)(form + 0xf4);
    for (int g = 0; g < GROUPS && ee_readable(groups + g, 4); g++) {
        if (!ee_readable(groups[g], 12)) continue;
        BYTE *const *from = *(BYTE *const **)(groups[g] + 4), *const *to = *(BYTE *const **)(groups[g] + 8);
        if (!from || to < from || to - from > CONTROLS || !ee_readable(from, (size_t)(to - from) * 4)) continue;
        for (; from < to; from++)
            if (*from == control) return g;
    }
    return 0;
}
/* the game gave it a place in the 800x600 form (one of ours is lower or wider than that) */
static int in_design(const ERect *r) { return r->b <= DESIGN_H && r->r <= DESIGN_W + 32; }

/* what the game does not move along: the tab's caption */
static void move_caption(BYTE *c, const ERect *from, const ERect *to)
{
    ERect text;
    if (*(const DWORD *)c != TAB_VT) return;
    memcpy(&text, c + 0xa0, sizeof text);
    text = shifted(text, to->l - from->l, to->t - from->t);
    memcpy(c + 0xa0, &text, sizeof text);
}
/* A radio button's or tick box's caption is a control of its own, and moving the button puts it beside the round
   mark. The triggers' tabs are radio buttons whose caption the game put elsewhere: it keeps its place. */
static BYTE *caption_of(const BYTE *c)
{
    const BYTE *const *vt = *(const BYTE *const *const *)c;
    if (!ee_readable(vt + 27, 4) || !ee_readable(vt[27], 6) || memcmp(vt[27], "\xff\x25", 2)) return NULL;   /* jmp [import] */
    DWORD import;
    memcpy(&import, vt[27] + 2, sizeof import);
    int at = import == RADIO_PLACE ? 0x10c : import == TICK_PLACE ? 0x104 : 0;
    if (!at || !ee_readable(c + at, 4)) return NULL;
    BYTE *caption = *(BYTE *const *)(c + at);
    return ee_readable(caption, 0x28) ? caption : NULL;
}
static void move_control(BYTE *c, const ERect *from, const ERect *to)
{
    BYTE *caption = caption_of(c);
    ERect was = { 0 };
    if (caption) memcpy(&was, caption + 0x18, sizeof was);
    (*(set_rect_fn *)(*(DWORD *)c + 28 * 4))(c, NULL, to);        /* the minimap's takes its corner along */
    move_caption(c, from, to);
    if (!caption) return;
    const float at[2] = { was.l + to->l - from->l, was.t + to->t - from->t };
    (*(set_place_fn *)(*(DWORD *)caption + 27 * 4))(caption, NULL, at);
}
/* the triggers' ground, over the panel: down with their controls, and across the screen */
static void fit_triggers(const BYTE *form)
{
    BYTE *const *panels = *(BYTE *const **)(form + 0x20c);
    DWORD which = *(const DWORD *)(MODES + 32 * TRIGGERS);
    if (which >= 7 || !ee_readable(panels, 7 * 4) || !ee_readable(panels[which], 0x28)) return;
    BYTE *tool = panels[which];
    ERect *ground = (ERect *)(tool + 0x18);
    if (*(const DWORD *)tool != TRIGGER_VT || ground->b != MAP_H || ground->r != DESIGN_W - 1) return;
    float down = (float)(g_editor.h - DESIGN_H);
    *ground = (ERect){ ground->b + down, 0, (float)(g_editor.w - 1), ground->t + down };
}
static void place_control(const BYTE *form, BYTE *c, int i)
{
    ERect cur;
    memcpy(&cur, c + 0x18, sizeof cur);
    if (s_placed[i].control == c && !memcmp(&s_placed[i].at, &cur, sizeof cur)) return;
    s_placed[i].control = c;
    s_placed[i].at = cur;
    if (!in_design(&cur)) return;
    ERect to = editor_place(group_of(form, c), cur, g_editor.w, g_editor.h);
    if (!memcmp(&to, &cur, sizeof to)) return;
    move_control(c, &cur, &to);
    memcpy(&s_placed[i].at, c + 0x18, sizeof s_placed[i].at);
}
/* at the editor's start and before every drawing: the game moves some controls again while it runs */
void editor_fit_form(BYTE *form)
{
    if (!ee_readable(form, 0x2b8) || *(DWORD *)form != FORM_VT) return;
    ERect *panel = (ERect *)(form + 0x1f0);
    if (panel->r == DESIGN_W - 1) {                  /* a new form: as the game built it */
        memset(s_placed, 0, sizeof s_placed);
        *panel = (ERect){ (float)(g_editor.h - 1), 0, (float)(g_editor.w - 1), (float)(g_editor.h - (DESIGN_H - MAP_H)) };
    }
    fit_triggers(form);
    BYTE *const *list = *(BYTE *const **)(form + 0xf8);
    int n = *(int *)(form + 0x170);
    if (n > CONTROLS || n < 0 || !ee_readable(list, (size_t)n * 4)) return;
    for (int i = 0; i < n; i++)
        if (ee_readable(list[i], 0xb0)) place_control(form, list[i], i);
}
