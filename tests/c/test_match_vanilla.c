/* The cursor's speed and the camera's angle on a made-up game (vanilla.c included as it is; this program's own
   memory lies at the game's addresses). */
#include "../../src/renderer/vanilla.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
static BYTE t_game[0x5c0000];

static float t_mouse[0x40];
#define POS_X t_mouse[1]
#define POS_Y t_mouse[2]
#define SLIDER t_mouse[0x88 / 4]

/* how far n steps of this size go to the right with the slider there */
static float travel(float slider, int n, int step)
{
    SLIDER = slider; POS_X = POS_Y = 0;
    for (int i = 0; i < n; i++) vanilla_move(t_mouse, step, 0);
    return POS_X;
}
static int near_to(float a, float b, float by) { return fabsf(a - b) <= by; }

/* vanilla's camera (0x51da2d, mode 0 and 1), in degrees */
static double pitch(double fraction, int mode) { return -5 - 30 * (1 - pow(1 - fraction, mode ? 0.3 : 1)); }

/* the game's code around the places: only the bytes that are looked at, and a return where the game goes on */
static BYTE *spot(int i)
{
    BYTE bytes[8];
    return (BYTE *)place(i, bytes);
}
static void made_up_code(void)
{
    for (int i = 0; i < NPLACES; i++) {
        BYTE bytes[8];
        DWORD at = place(i, bytes);
        memcpy((void *)at, bytes, PLACES[i].n);
    }
    *(BYTE *)CURSOR_ON = 0xc3;
}
static void enter_cursor_code(int dx, int dy)
{
    __asm__ volatile("pushl %%ebx\n\tpushl %%ebp\n\tcall *%%ecx\n\tpopl %%ebp\n\tpopl %%ebx" : "+a"(dy), "+D"(dx) : "S"(t_mouse), "c"(CURSOR_AT) : "edx", "cc", "memory");
}
/* the camera's function up to where the game goes on: that place gives its first argument back */
static float enter_camera_code(float f, int mode)
{
    static const BYTE back[] = { 0xd9, 0x45, 0x08, 0xc9, 0xc3 };                 /* fld [ebp+8]; leave; ret */
    memcpy((void *)CAMERA_ON, back, sizeof back);
    return ((float (*)(float, int))CAMERA_AT)(f, mode);
}

/* The Art of Conquest: the same code at its own places, and the wider zoom written in memory */
static void the_art_of_conquest(void)
{
    build_test(BUILD_AOC);
    made_up_code();
    CHECK("The Art of Conquest: cursor and camera are put in at its places", CURSOR_AT == 0x51b474 && put_in() == (CURSOR | CAMERA));
    SLIDER = 0.5f; POS_X = 100; POS_Y = 100;
    enter_cursor_code(7, -3);
    CHECK("  its cursor code moves the cursor", POS_X == 107 && POS_Y == 97);
    *(float *)ZOOM_NEAR = 0.1f;
    *(float *)ZOOM_FAR = -42.0f;
    CHECK("  and its camera code gets the height", near_to(enter_camera_code(0.9f, 1), 1, 0.001f));
    for (int i = 0; i < NPLACES; i++) {
        if (PLACES[i].part != CURSOR) continue;
        made_up_code();
        spot(i)[0] ^= 1;
        CHECK("  one other byte: only that part is left alone", put_in() == CAMERA);
    }
    float *far_ = (float *)ZOOM_FAR, *fade = (float *)SOUND_FADE;
    far_[0] = -20.5f; far_[1] = 35; fade[0] = 27; fade[1] = 35; fade[2] = 0.125f;
    CHECK("  the zoom goes further out, the sound with it", wider_view() && far_[0] == -42 && far_[1] == 58 && fade[0] == 44.7f && fade[1] == 58);
    far_[0] = -20.5f; far_[1] = 36;
    CHECK("  another number there: the zoom stays the game's", !wider_view() && far_[0] == -20.5f);
    build_test(-1);
}

/* the minimap's two numbers in the game */
static void made_up_map(void)
{
    made_up_code();
    *(float *)MAP_SQUARE = 0.00125f;
    *(float *)MAP_EDGE = 0.8275f;
}
static int map_untouched(void) { return *(float *)MAP_SQUARE == 0.00125f && *(float *)MAP_EDGE == 0.8275f; }
static void the_minimap(void)
{
    HudLayout l = { 0 };
    l.map_x0 = 0.82f; l.map_x1 = 0.98f; l.map_left = 0.8f;
    made_up_map();
    CHECK("the minimap: 128 squares are as wide as this screen's interface has it", square_map(&l) && near_to(*(float *)MAP_SQUARE * 128, 0.16f, 0.0001f));
    CHECK("  and the 3D view ends where the minimap begins", *(float *)MAP_EDGE == 0.8f);
    made_up_map();
    CHECK("  no interface of EE+: the game's own", !square_map(NULL) && map_untouched());
    for (int i = 0; i < NPLACES; i++) {
        if (PLACES[i].part != MAP) continue;
        made_up_map();
        spot(i)[1] ^= 1;
        CHECK("  another byte where the game reads it: left alone", !square_map(&l) && map_untouched());
    }
    made_up_map();
    *(float *)MAP_SQUARE = 0.002f;
    CHECK("  another number than the game's: left alone", !square_map(&l) && *(float *)MAP_SQUARE == 0.002f && *(float *)MAP_EDGE == 0.8275f);
}

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);         /* the log's lock, as in the game */
    if (&t_game[0] > (BYTE *)0x510000 || &t_game[sizeof t_game] < (BYTE *)0x932000) { printf("FAIL  the made-up game memory is at %p\n", (void *)t_game); return 1; }
    DWORD old;
    VirtualProtect((void *)0x510000, 0x20000, PAGE_EXECUTE_READWRITE, &old);

    /* the cursor: 0.01 is the lowest value the game's slider gives */
    CHECK("slider at zero: 1,000 steps are 100 pixels", near_to(travel(0.01f, 1000, 1), 100, 1));
    CHECK("slider in the middle: 1,000 pixels", near_to(travel(0.5f, 1000, 1), 1000, 1));
    CHECK("slider full: 4,000 pixels", near_to(travel(1, 1000, 1), 4000, 1));
    int same = 1, grows = 1;
    float last = 0;
    for (int s = 1; s <= 100; s++) {
        float one = travel(s * 0.01f, 1000, 1);
        for (int step = 2; step <= 1000; step *= 10) if (!near_to(one, travel(s * 0.01f, 1000 / step, step), 1)) same = 0;
        if (s > 1 && one <= last) grows = 0;
        last = one;
    }
    CHECK("the same distance in steps of 1, 2, 20 and 200, at every setting", same);
    CHECK("every step of the slider is a little faster than the one before", grows);
    for (int i = 0; i < 4; i++) {
        static const int w[2] = { 1920, 3440 };                        /* the screen and the desktop, as the game keeps them */
        t_mouse[0x18 / 4] = 0; t_mouse[0x1c / 4] = (float)w[i & 1]; ((int *)t_mouse)[0x90 / 4] = w[i >> 1];
        CHECK("the same distance on every screen and desktop size", near_to(travel(0.5f, 1000, 1), 1000, 1));
    }
    SLIDER = 0.01f; POS_X = POS_Y = 0;
    for (int i = 0; i < 100; i++) vanilla_move(t_mouse, 1, -1);
    CHECK("parts of a pixel are kept, both ways", near_to(POS_X, 10, 0.1f) && near_to(POS_Y, -10, 0.1f));

    /* the camera */
    *(float *)ZOOM_NEAR = 0.1f;
    *(float *)ZOOM_FAR = -42.0f;
    int as_vanilla = 1, stays = 1;
    for (int mode = 0; mode < 2; mode++) {
        for (int i = 0; i < 20; i++) {
            double h = 0.1 - 20.6 * i / 19, ours = (h - 0.1) / -42.1;
            if (fabs(pitch(vanilla_fraction((float)ours, mode), mode) - pitch(min((h - 0.1) / -20.6, 1), mode)) > 0.1) as_vanilla = 0;
        }
        for (double h = -20.5; h >= -42; h -= 0.5) if (fabs(pitch(vanilla_fraction((float)((h - 0.1) / -42.1), mode), mode) + 35) > 0.1) stays = 0;
    }
    CHECK("the camera's angle is vanilla's at 20 heights", as_vanilla);
    CHECK("and stays at 35 degrees further out", stays);
    CHECK("no change asked for stays that", vanilla_fraction(-1, 0) == -1);
    CHECK("the camera's other ways of moving are left alone", vanilla_fraction(0.3f, 2) == 0.3f && vanilla_fraction(0.3f, 3) == 0.3f);
    *(BYTE *)WIDE_A = 1;
    CHECK("  so is the scenario editor, whose zoom is the game's own", vanilla_fraction(0.3f, 0) == 0.3f);
    *(BYTE *)WIDE_A = 0;
    *(float *)ZOOM_FAR = -20.5f;
    CHECK("a game with vanilla's zoom is left alone", vanilla_fraction(0.3f, 0) == 0.3f);
    *(float *)ZOOM_FAR = -42.0f;

    /* the game's code: a game that differs anywhere keeps its own */
    for (int i = 0; i < NPLACES; i++) {
        if (PLACES[i].part == MAP) continue;
        made_up_code();
        spot(i)[PLACES[i].n - 1] ^= 1;
        BYTE cur = *(BYTE *)CURSOR_AT, cam = *(BYTE *)CAMERA_AT;
        int on = put_in();
        int kept = PLACES[i].part == CURSOR ? !(on & CURSOR) && *(BYTE *)CURSOR_AT == cur : !(on & CAMERA) && *(BYTE *)CAMERA_AT == cam;
        CHECK("another byte in the game's code: that place is left alone", kept && on == (CURSOR | CAMERA) - PLACES[i].part);
    }
    made_up_code();
    CHECK("the game's own code: both are put in", put_in() == (CURSOR | CAMERA));
    SLIDER = 0.5f; POS_X = 100; POS_Y = 100;
    enter_cursor_code(7, -3);
    CHECK("the game's cursor code moves the cursor by it", POS_X == 107 && POS_Y == 97);
    CHECK("the game's camera code gets the corrected height", near_to(enter_camera_code(0.25f, 0), 0.25f * 42.1f / 20.6f, 0.001f));
    CHECK("  and at most vanilla's furthest", enter_camera_code(0.9f, 1) == 1);
    the_minimap();
    the_art_of_conquest();
    return g_failed;
}
