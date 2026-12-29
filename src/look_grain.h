/* look_grain.h - the grain of look.h's stone. It is there once in a program: in the file that defines LOOK_GRAIN_HERE
   before it includes look.h (canvas.c, launcher.c). */
#ifndef EEPLUS_LOOK_GRAIN_H
#define EEPLUS_LOOK_GRAIN_H
#include <math.h>

/* the grain of the stone: soft clouds and fine specks, -128..127, the same at every edge of its 256 x 256 tile */
const signed char *look_grain(void);

#ifdef LOOK_GRAIN_HERE
static void look_clouds(float *sum, int cells, float weight, unsigned *seed)     /* one layer: a random value at every knot, smooth between them */
{
    static float knot[256 * 256];
    for (int i = 0; i < cells * cells; i++) { *seed = *seed * 1664525u + 1013904223u; knot[i] = (float)(*seed >> 16 & 0xffff) / 32768.0f - 1; }
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) {
            float fx = x * cells / 256.0f, fy = y * cells / 256.0f;
            int x0 = (int)fx, y0 = (int)fy, x1 = (x0 + 1) % cells, y1 = (y0 + 1) % cells;
            float u = fx - x0, v = fy - y0;
            u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
            float a = knot[y0 * cells + x0] * (1 - u) + knot[y0 * cells + x1] * u, b = knot[y1 * cells + x0] * (1 - u) + knot[y1 * cells + x1] * u;
            sum[y * 256 + x] += weight * (a * (1 - v) + b * v);
        }
}
const signed char *look_grain(void)
{
    static signed char tile[256 * 256];
    static float sum[256 * 256];
    static int made;
    if (made) return tile;
    unsigned seed = 1999;
    float weight = 0.5f;
    for (int cells = 4; cells <= 256; cells *= 2) {
        look_clouds(sum, cells, weight, &seed);
        weight *= cells <= 16 ? 0.72f : 0.62f;
    }
    for (int i = 0; i < 256 * 256; i++) tile[i] = (signed char)fmaxf(-127, fminf(127, sum[i] * 110));
    made = 1;
    return tile;
}
#endif
#endif
