/* EE+ Renderer - the Scenario Editor on the whole screen.
 *
 * The game switches to 800x600 for its editor (the call in 0x6601d9, and 0x65fd21 back from a test of the
 * scenario) and builds one form for that size in code: the map above y 438, the tools under it, and whole pages
 * (players, instructions) over all of it. With EditorFit=1 the editor gets a picture of the screen's own shape
 * instead, 720 to 1080 lines high (the text and buttons keep a readable size on any screen), which the renderer
 * stretches to the screen:
 *   - the tools go to the bottom, the minimap and the file buttons to the bottom right,
 *   - the whole pages stay as they are, in the middle,
 *   - the map, and the numbers that say 800 and 600 where it is drawn, get the new size.
 * The tools' ground is the game's own panel, which it lays in tiles of 256, so it runs on over any width.
 * Every place is checked for the expected bytes first; where one differs, the editor is left as it is.
 * The editor is never open in a match or online. */
#include "editor.h"
#include <stdio.h>
#include <string.h>

#define SET_MODE      AT(0x65f314)      /* thiscall(app, width, height, again, show) */
#define VIEW_SLOT     AT(0x823824)      /* the exe's import of GEViewport::SetViewRectangle */
#define MAP_VIEW      AT(0x919470)      /* the viewport of the 3D map */
#define UI_MANAGER    AT(0x9197a0)      /* the editor's form is at +0x130 */
#define GAME_W        AT(0x9193fc)      /* the size chosen for matches */
#define GAME_H        AT(0x9193f8)
#define PANEL_TEXTURE AT(0x58e492)      /* push "textures\scenpart" */
#define SCENPART      PICK(0x8ae604, 0x8c4d34)
#define EDITOR_GROUND EEP_TEX_PREFIX "edstone"       /* made by src/build_mod.py */

EditorScreen g_editor;
static int s_on;                                 /* switched on */

/* ------------------------------------------------------------------ the 3D view */
typedef void (__fastcall *view_fn)(void *viewport, void *edx, const float *r);
static view_fn o_view;

static void __fastcall on_view(void *viewport, void *edx, const float *r)
{
    float v[4];
    memcpy(v, r, sizeof v);
    if (g_editor.up && viewport == (void *)MAP_VIEW) editor_view(v, g_editor.w, g_editor.h);
    o_view(viewport, edx, v);
}

/* ------------------------------------------------------------------ the numbers that say 800 and 600 */
static float s_square_w, s_square_h, s_wide, s_column;
/* a number in the code: where, the two bytes in front of it, what kind of value it is (Empire Earth's addresses) */
enum { IS_WIDTH, IS_HEIGHT, IS_FOOT, IS_CONSTANT };
static struct { DWORD at; BYTE before[2]; int kind; DWORD constant; } NUMBERS[] = {
    { 0x4ff465, { 0x45, 0xcc }, IS_WIDTH },                    /* the camera's picture */
    { 0x4ff46c, { 0x45, 0xe8 }, IS_HEIGHT },
    { 0x50ecee, { 0xd9, 0x05 }, IS_CONSTANT, 0x82c49c },       /* fld [the width as a float] */
    { 0x58c006, { 0xc7, 0x00 }, IS_FOOT },                     /* the foot of the triggers' column */
    { 0x65e01d, { 0xd8, 0x0d }, IS_CONSTANT, 0x8358a8 },       /* one square of the minimap, of the screen's width: drawing */
    { 0x65e8a3, { 0xd8, 0x0d }, IS_CONSTANT, 0x8358a8 },       /* and two clicks on it */
    { 0x65eb3e, { 0xd8, 0x0d }, IS_CONSTANT, 0x8358a8 },
    { 0x65e032, { 0xd8, 0x0d }, IS_CONSTANT, 0x82cbcc },       /* and of its height */
    { 0x65e8ce, { 0xd8, 0x0d }, IS_CONSTANT, 0x82cbcc },
    { 0x65eb68, { 0xd8, 0x0d }, IS_CONSTANT, 0x82cbcc },
};
enum { NNUMBERS = sizeof NUMBERS / sizeof NUMBERS[0] };
/* the game's value there */
static DWORD number_was(int i)
{
    switch (NUMBERS[i].kind) {
    case IS_WIDTH:  return (DWORD)DESIGN_W;
    case IS_HEIGHT: return (DWORD)DESIGN_H;
    case IS_FOOT:   return PICK(0x43da8000, 0x44174000);       /* 437.0 and 605.0 */
    default:        return AT(NUMBERS[i].constant);
    }
}
static DWORD s_was[NNUMBERS];

static int write_code(DWORD at, const void *bytes, size_t n)
{
    DWORD old;
    if (!VirtualProtect((void *)at, n, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy((void *)at, bytes, n);
    VirtualProtect((void *)at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, n);
    return 1;
}
static int number_there(int i)
{
    const BYTE *p = (const BYTE *)AT(NUMBERS[i].at) - 2;
    return AT(NUMBERS[i].at) && ee_readable(p, 6) && !memcmp(p, NUMBERS[i].before, 2) && *(const DWORD *)(p + 2) == number_was(i);
}
static void numbers_on(void)
{
    s_square_w = (float)DESIGN_W / 800.0f / (float)g_editor.w;   /* a square keeps the pixels it has on the game's own screen */
    s_square_h = (float)DESIGN_H / 600.0f / (float)g_editor.h;
    s_wide = (float)g_editor.w;
    s_column = (float)(g_editor.h - (DESIGN_H - MAP_H) - 1);
    DWORD column;
    memcpy(&column, &s_column, sizeof column);
    const DWORD now[NNUMBERS] = { (DWORD)g_editor.w, (DWORD)g_editor.h, (DWORD)&s_wide, column,
        (DWORD)&s_square_w, (DWORD)&s_square_w, (DWORD)&s_square_w, (DWORD)&s_square_h, (DWORD)&s_square_h, (DWORD)&s_square_h };
    for (int i = 0; i < NNUMBERS; i++)
        if (number_there(i) && write_code(AT(NUMBERS[i].at), &now[i], 4)) s_was[i] = number_was(i);
}
static void numbers_off(void)
{
    for (int i = 0; i < NNUMBERS; i++)
        if (s_was[i] && write_code(AT(NUMBERS[i].at), &s_was[i], 4)) s_was[i] = 0;
}

/* ------------------------------------------------------------------ the change of the screen */
static const DWORD MODE_CALLS[] = { 0x65f30a, 0x65f61b, 0x65f945, 0x65fad4, 0x65fd6d, 0x6601f1, 0x660cd3, 0x661329, 0x661363 };
enum { NCALLS = sizeof MODE_CALLS / sizeof MODE_CALLS[0] };

typedef void (__fastcall *mode_fn)(void *app, void *edx, int w, int h, long long flags);

static void leave(void)
{
    if (!g_editor.up) return;
    g_editor.up = 0;
    numbers_off();
}
/* the calls that switch to the editor: a test of the scenario ends, and the editor starts. The Art of Conquest's editor
   has the size of its menus, so the size alone does not tell */
static int for_the_editor(DWORD from)
{
    return from == AT(MODE_CALLS[4]) + 5 || from == AT(MODE_CALLS[5]) + 5;
}
static int (*from_editor)(DWORD) = for_the_editor;       /* a test names its own callers */
/* whether this call gets the whole screen; g_editor takes its size */
static int widens(DWORD from, int w, int h)
{
    if (!from_editor(from) || w != DESIGN_W || h != DESIGN_H) return 0;
    return s_on && editor_size(*(int *)GAME_W, *(int *)GAME_H, &g_editor.w, &g_editor.h);
}
static void __fastcall on_mode(void *app, void *edx, int w, int h, long long flags)     /* flags: the game's last two arguments */
{
    int editor = widens((DWORD)__builtin_return_address(0), w, h);
    leave();
    if (editor) {
        w = g_editor.w;
        h = g_editor.h;
        numbers_on();
        g_editor.up = 1;
        ee_log("scenario editor: %dx%d", w, h);
    }
    ((mode_fn)SET_MODE)(app, edx, w, h, flags);
    if (!editor) return;
    const BYTE *ui = *(const BYTE **)UI_MANAGER;
    if (ee_readable(ui, 0x134)) editor_fit_form(*(BYTE **)(ui + 0x130));
}

/* ------------------------------------------------------------------ into the game */
static int slots_expected(void)
{
    HMODULE engine = GetModuleHandleA("Low-Level Engine.dll");
    FARPROC view = engine ? GetProcAddress(engine, "?SetViewRectangle@GEViewport@@QAEXABVGERectangle@@@Z") : NULL;
    if (!view || !ee_readable((void *)VIEW_SLOT, 4) || *(FARPROC *)VIEW_SLOT != view) return 0;
    return ee_readable((void *)(FORM_VT + 24), 4) && *(DWORD *)(FORM_VT + 24) == FORM_DRAW;
}
static int as_expected(void)
{
    for (int i = 0; i < NCALLS; i++) {
        const BYTE *p = (const BYTE *)AT(MODE_CALLS[i]);
        if (!ee_readable(p, 5) || p[0] != 0xe8 || AT(MODE_CALLS[i]) + 5 + *(const DWORD *)(p + 1) != SET_MODE) return 0;
    }
    for (int i = 0; i < NNUMBERS; i++)
        if (!number_there(i)) return 0;
    return slots_expected();
}
/* the tools' stone ground, where the interface data has it: else the game's own parchment */
static void stone_ground(void)
{
    static const char name[] = "textures\\" EDITOR_GROUND;
    char file[MAX_PATH + 64];
    snprintf(file, sizeof file, "%s\\Data\\Textures\\" EDITOR_GROUND ".sst", g_dir);
    const DWORD now = (DWORD)name;
    if (GetFileAttributesA(file) == INVALID_FILE_ATTRIBUTES) return;
    if (ee_readable((void *)(PANEL_TEXTURE - 1), 5) && *(BYTE *)(PANEL_TEXTURE - 1) == 0x68 && *(DWORD *)PANEL_TEXTURE == SCENPART)
        write_code(PANEL_TEXTURE, &now, 4);
}
/* once, when the plugin is loaded */
void editor_early(void)
{
    static int done;
    if (done++) return;
    char ini[MAX_PATH + 32];
    snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
    if (!GetPrivateProfileIntA("Renderer", "EditorFit", 1, ini)) return;
    if (!as_expected()) { ee_log("scenario editor: left as it is (another game build)"); return; }
    o_view = *(view_fn *)VIEW_SLOT;
    const DWORD view = (DWORD)on_view, draw = (DWORD)editor_on_draw;
    if (!write_code(VIEW_SLOT, &view, 4) || !write_code(FORM_VT + 24, &draw, 4)) return;
    for (int i = 0; i < NCALLS; i++) {
        DWORD rel = (DWORD)on_mode - (AT(MODE_CALLS[i]) + 5);
        write_code(AT(MODE_CALLS[i]) + 1, &rel, 4);
    }
    stone_ground();
    s_on = 1;
    ee_log("scenario editor: the whole screen");
}
