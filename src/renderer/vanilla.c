/* EE+ Renderer - the mouse cursor's speed, the camera's angle and the minimap's shape in a match.
 *
 * The cursor. The game (0x510e5d, on its cursor thread) moves its cursor by
 *     counts * 4 * (slider * screen / desktop + 0.0625) / the smallest movement seen so far
 * so its speed depends on the screen's size, the desktop's size when the game started and on how the first
 * movements were cut into steps, and at the lowest setting it still is 0.29 of a pixel for every count of the mouse.
 * Here one count is always the same distance, set by the slider alone: 0.1 pixel at zero, 1 in the middle, 4 at the
 * end. The place the game keeps the cursor at is a fraction, so slow movements add up. Its borders, the buttons and
 * the wheel stay the game's.
 *
 * The camera. The game tilts it from 5 to 35 degrees with the zoom, as a share of the whole way out. EE+ makes that
 * way twice as long (Setup writes -42 over -20.5 at 0x82c700), so at every height the camera looked flatter than
 * the game's. The share is taken of the game's own way here; further out the camera stays at 35 degrees.
 *
 * The minimap. The engine draws its 128 squares over 0.16 of the screen's width, which is a square on a 4:3 screen
 * only, and keeps the 3D view off the rightmost 0.1725 of it. Both become what this screen's interface has; a click
 * on the map is worked out with the same number.
 *
 * All are the same code in GOG's, Steam's and NeoEE's exe; where a byte differs, the place is left alone. The Art of
 * Conquest has the same code at other places (build.h). Setup writes the wider zoom and the sound's longer reach into
 * Empire Earth's exe; The Art of Conquest gets both here, in memory. */
#include "d3d11_backend.h"
#include "game.h"

#define CURSOR_AT  AT(0x510f05)  /* edi: counts to the right, eax: down, esi: the mouse; then the pixels are worked out */
#define CURSOR_ON  AT(0x510fba)  /* the cursor is kept on the screen, the buttons and the wheel follow */
#define CAMERA_AT  AT(0x51da2d)  /* float angle(float share of the way out, int way of moving) */
#define CAMERA_ON  AT(0x51da33)
#define ZOOM_NEAR  AT(0x82c6e4)
#define ZOOM_FAR   AT(0x82c700)
#define VANILLA_FAR (-20.5f)
#define WIDE_A     AT(0x91986c)  /* with one of these set (0x51dee4) the game uses its own long way (0x82c708) */
#define WIDE_B     AT(0x919452)
#define EE_MOUSE   AT(0x9197a8)
#define MAP_SQUARE AT(0x8358a8)  /* the width of one of the minimap's 128 squares, of the screen's */
#define MAP_EDGE   AT(0x82c478)  /* where the 3D view ends beside the minimap */
#define SOUND_FADE AT(0x833afc)  /* from where a sound fades, to where it is gone, and how much each step */

enum { CURSOR = 1, CAMERA = 2, MAP = 4 };
/* what has to stand in the exe, by Empire Earth's addresses; the first of each part is written over. holds: the
   instruction's last four bytes are the address of this number. */
static const struct { DWORD at; BYTE part, n, bytes[8]; DWORD holds; } PLACES[] = {
    { 0x510f05, CURSOR, 7, { 0x85, 0xff, 0x8b, 0xd8, 0x89, 0x5d, 0xe8 } },        /* test edi, edi; mov ebx, eax; mov [ebp-18h], ebx */
    { 0x510e69, CURSOR, 3, { 0x56, 0x8b, 0xf1 } },                                /* push esi; mov esi, ecx */
    { 0x510efb, CURSOR, 7, { 0x8b, 0xf8, 0x8b, 0x01, 0x89, 0x7d, 0xf0 } },        /* mov edi, eax; mov eax, [ecx]; mov [ebp-10h], edi */
    { 0x510fa9, CURSOR, 5, { 0x8b, 0xce, 0xd8, 0x46, 0x04 } },                    /* mov ecx, esi; fadd [esi+4] */
    { 0x510fb4, CURSOR, 6, { 0xd8, 0x46, 0x08, 0xd9, 0x5e, 0x08 } },              /* fadd [esi+8]; fstp [esi+8] */
    { 0x51da2d, CAMERA, 6, { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x18 } },              /* push ebp; mov ebp, esp; sub esp, 18h */
    { 0x51da33, CAMERA, 3, { 0x8b, 0x45, 0x0c } },                                /* mov eax, [ebp+0ch] */
    { 0x51def0, CAMERA, 6, { 0xd9, 0x05 }, 0x82c700 },                            /* fld [ZOOM_FAR] */
    { 0x65e01b, MAP, 6, { 0xd8, 0x0d }, 0x8358a8 },                               /* fmul [MAP_SQUARE]: drawing it, and two clicks on it */
    { 0x65e8a1, MAP, 6, { 0xd8, 0x0d }, 0x8358a8 },
    { 0x65eb3c, MAP, 6, { 0xd8, 0x0d }, 0x8358a8 },
    { 0x50df84, MAP, 6, { 0xd8, 0x0d }, 0x82c478 },                               /* fmul [MAP_EDGE] */
    { 0x51df07, CAMERA, 6, { 0xd9, 0x05 }, 0x82c6e4 },                            /* fld [ZOOM_NEAR] */
};
enum { NPLACES = sizeof PLACES / sizeof PLACES[0] };

/* one place in this program, and the bytes that have to be there */
static DWORD place(int i, BYTE bytes[8])
{
    memcpy(bytes, PLACES[i].bytes, 8);
    if (PLACES[i].holds) {
        DWORD number = AT(PLACES[i].holds);
        memcpy(bytes + PLACES[i].n - 4, &number, 4);
    }
    return AT(PLACES[i].at);
}

/* ------------------------------------------------------------------ the cursor */
/* where the two pieces of code below go on in the game */
DWORD vanilla_cursor_on __asm__("vanilla_cursor_on");
DWORD vanilla_camera_on __asm__("vanilla_camera_on");
static LONG s_counts;
static float s_pixels;

/* pixels for one count of the mouse; the game's slider gives 0.01 (its zero) to 1 */
static float cursor_gain(float s)
{
    if (s <= 0.01f) return 0.1f;
    return s <= 0.5f ? 0.1f * powf(10.0f, 2.0f * s) : powf(4.0f, 2.0f * (s < 1 ? s : 1.0f) - 1.0f);
}
void __cdecl vanilla_move(float *mouse, int dx, int dy) __asm__("vanilla_move");
void __cdecl vanilla_move(float *mouse, int dx, int dy)
{
    float k = cursor_gain(mouse[0x88 / 4]);
    mouse[1] += (float)dx * k;
    mouse[2] += (float)dy * k;
    s_counts += abs(dx) + abs(dy);
    s_pixels += (float)(abs(dx) + abs(dy)) * k;
}
__attribute__((naked)) static void cursor_stub(void)
{
    __asm__ volatile("pushl %eax\n\tpushl %edi\n\tpushl %esi\n\t"
                     "call vanilla_move\n\t"
                     "addl $12, %esp\n\t"
                     "movl %esi, %ecx\n\t"                 /* as the game has it there */
                     "pushl vanilla_cursor_on\n\tret");
}

/* ------------------------------------------------------------------ the camera */
float __cdecl vanilla_fraction(float share, int way) __asm__("vanilla_fraction");
float __cdecl vanilla_fraction(float share, int way)
{
    float near_ = *(float *)ZOOM_NEAR, far_ = *(float *)ZOOM_FAR;
    int own_way = *(BYTE *)WIDE_A || *(BYTE *)WIDE_B, known = way == 0 || way == 1;
    if (own_way || !known) return share;
    if (share <= 0 || far_ >= VANILLA_FAR) return share;
    share *= (far_ - near_) / (VANILLA_FAR - near_);
    return share < 0.99999f ? share : 1.0f;       /* the angle is steep there: a rounding error would show */
}
__attribute__((naked)) static void camera_stub(void)
{
    __asm__ volatile("pushl %ecx\n\tpushl %edx\n\t"
                     "pushl 16(%esp)\n\tpushl 16(%esp)\n\t"    /* both arguments again */
                     "call vanilla_fraction\n\t"
                     "addl $8, %esp\n\t"
                     "fstps 12(%esp)\n\t"
                     "popl %edx\n\tpopl %ecx\n\t"
                     "pushl %ebp\n\tmovl %esp, %ebp\n\tsubl $0x18, %esp\n\t"
                     "pushl vanilla_camera_on\n\tret");
}

/* ------------------------------------------------------------------ into the game's code */
static int as_expected(int part)
{
    for (int i = 0; i < NPLACES; i++) {
        BYTE bytes[8];
        if (PLACES[i].part != part) continue;
        DWORD at = place(i, bytes);
        if (!at || !ee_readable((void *)at, PLACES[i].n) || memcmp((void *)at, bytes, PLACES[i].n)) return 0;
    }
    return 1;
}
static int jump_to(DWORD at, int n, void (*stub)(void))
{
    BYTE *p = (BYTE *)at;
    DWORD old;
    if (!VirtualProtect(p, (SIZE_T)n, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memset(p, 0x90, (size_t)n);
    p[0] = 0xe9;
    *(DWORD *)(p + 1) = (DWORD)stub - (DWORD)(p + 5);
    VirtualProtect(p, (SIZE_T)n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, (SIZE_T)n);
    return 1;
}
static int put_in(void)
{
    int on = 0;
    vanilla_cursor_on = CURSOR_ON;
    vanilla_camera_on = CAMERA_ON;
    if (as_expected(CURSOR) && jump_to(CURSOR_AT, 7, cursor_stub)) on |= CURSOR;
    if (as_expected(CAMERA) && jump_to(CAMERA_AT, 6, camera_stub)) on |= CAMERA;
    return on;
}
/* ------------------------------------------------------------------ the minimap */
static int put_float(DWORD at, float was, float now)
{
    DWORD old;
    if (!ee_readable((void *)at, 4) || *(float *)at != was || !VirtualProtect((void *)at, 4, PAGE_READWRITE, &old)) return 0;
    *(float *)at = now;
    VirtualProtect((void *)at, 4, old, &old);
    return 1;
}
static int square_map(const HudLayout *l)
{
    if (!l || !as_expected(MAP)) return 0;
    return put_float(MAP_SQUARE, 0.00125f, (l->map_x1 - l->map_x0) / 128) && put_float(MAP_EDGE, 0.8275f, l->map_left);
}
/* ------------------------------------------------------------------ The Art of Conquest: further out */
/* what Setup writes into Empire Earth's exe: the zoom (-20.5 to -42, seen 35 to 58) and the sound's reach */
static int wider_view(void)
{
    if (!put_float(ZOOM_FAR, VANILLA_FAR, -42.0f)) return 0;
    if (!put_float(ZOOM_FAR + 4, 35.0f, 58.0f)) { put_float(ZOOM_FAR, -42.0f, VANILLA_FAR); return 0; }
    if (put_float(SOUND_FADE + 4, 35.0f, 58.0f)) {
        put_float(SOUND_FADE, 27.0f, 44.7f);
        put_float(SOUND_FADE + 8, 0.125f, 0.0754f);
    }
    return 1;
}
/* when the plugin is loaded: before the game's cursor thread runs */
void vanilla_early(void)
{
    static int done;
    if (done++) return;
    int on = put_in();
    ee_log("mouse cursor: %s", on & CURSOR ? "the same speed on every screen" : "left as it is (another game build)");
    ee_log("camera: %s", on & CAMERA ? "the angle of the original game" : "left as it is (another game build)");
    ee_log("minimap: %s", square_map(hud_layout()) ? "square" : "left as it is");
    if (ON_AOC) ee_log("zoom: %s", wider_view() ? "further out, as in Empire Earth" : "left as it is (another game build)");
}
/* every frame: once a match, a minute into it, how the cursor moved */
void vanilla_frame(void)
{
    static int said;
    const BYTE *w = *(const BYTE **)EE_WORLD;
    float ms = ee_readable(w, 0x98) ? *(const float *)(w + 0x94) : 0;
    if (ms < 60000) { said = 0; return; }
    if (said) return;
    said = 1;
    const float *m = *(const float **)EE_MOUSE;
    if (ee_readable(m, 0x98)) ee_log("mouse cursor: slider %.2f, %ld counts moved it %.0f pixels", m[0x88 / 4], s_counts, s_pixels);
}
