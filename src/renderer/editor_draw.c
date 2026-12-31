/* EE+ Renderer - the Scenario Editor: the ground of its tools, and a whole page, over its own screen. */
#include "editor.h"

#define DRAW_IMPORT   AT(0x823f5c)  /* the exe's import of UIForm::DrawBackground(bitmap, part, tile, whole) */

enum { TILE = 256, JOINT = 5 };

/* ------------------------------------------------------------------ drawing */
typedef long (__fastcall *form_draw_fn)(BYTE *form, void *edx, const ERect *part);
typedef long (__fastcall *ground_fn)(BYTE *form, void *edx, const void *bitmap, const ERect *part, const ERect *tile, const ERect *whole);
typedef void (__fastcall *panel_draw_fn)(void *panel, void *edx, const ERect *part);
static int overlap(const ERect *a, const ERect *b, ERect *out)
{
    out->b = a->b < b->b ? a->b : b->b;
    out->l = a->l > b->l ? a->l : b->l;
    out->r = a->r < b->r ? a->r : b->r;
    out->t = a->t > b->t ? a->t : b->t;
    return out->r > out->l && out->b > out->t;
}
static const ERect TILE_PICTURE = { TILE, 0, TILE, 0 };
static void lay(BYTE *form, const void *bitmap, const ERect *part, const ERect *whole)
{
    if (bitmap) (*(ground_fn *)DRAW_IMPORT)(form, NULL, bitmap, part, &TILE_PICTURE, whole);
}
/* the tools' ground over the whole screen, without the joint along the panel's head */
static void lay_page_ground(BYTE *form, const void *ground, const ERect *part)
{
    for (int y = 0; y < g_editor.h; y += TILE - JOINT) {
        ERect row = { (float)(y + TILE - JOINT), 0, (float)g_editor.w, (float)y }, cut;
        ERect whole = { row.b, 0, row.r, row.t - JOINT };
        if (overlap(&row, part, &cut)) lay(form, ground, &cut, &whole);
    }
}
/* a whole page: the tools' ground everywhere, and the game's own parchment (4 by 3 pictures) in the middle,
   each at its own size */
static void draw_page(BYTE *form, const ERect *part)
{
    const BYTE *back = *(BYTE **)(form + 0x248);
    const void *ground = *(void **)(form + 0x22c);
    lay_page_ground(form, ground, part);
    if (!ee_readable(back, 0x24) || *(int *)(back + 0x1c) != 4 || *(int *)(back + 0x20) != 3) return;
    void *const *tiles = *(void *const **)(back + 0x18);
    float x = (float)((g_editor.w - DESIGN_W) / 2), y = (float)((g_editor.h - DESIGN_H) / 2);
    ERect page = { y + DESIGN_H, x, x + DESIGN_W, y }, seen;
    if (!ee_readable(tiles, 12 * 4) || !overlap(&page, part, &seen)) return;
    for (int i = 0; i < 12; i++) {
        float tx = x + (float)(i % 4 * TILE), ty = y + (float)(i / 4 * TILE);
        ERect at = { ty + TILE, tx, tx + TILE, ty }, cut;
        if (overlap(&at, &seen, &cut)) lay(form, tiles[i], &cut, &at);
    }
}
long __fastcall editor_on_draw(BYTE *form, void *edx, const ERect *part)
{
    const form_draw_fn game = (form_draw_fn)FORM_DRAW;
    if (!g_editor.up) return game(form, edx, part);
    editor_fit_form(form);
    DWORD mode = *(DWORD *)(form + 0x2a8);
    if (mode >= 7 || !*(const BYTE *)(MODES + 32 * mode + 0x1d)) return game(form, edx, part);
    draw_page(form, part);
    DWORD which = *(const DWORD *)(MODES + 32 * mode);
    void *panel = (*(void ***)(form + 0x20c))[which];
    (*(panel_draw_fn **)panel)[3](panel, NULL, part);
    return 0;
}
