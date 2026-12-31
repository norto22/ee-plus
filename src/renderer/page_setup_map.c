/* page_setup_map.c - the Random Map page's picture of the map (page_setup_map.h). */
#include "page_setup_map.h"
#include <stdio.h>

static unsigned noise_at(unsigned seed, int x, int y)
{
    unsigned h = seed ^ (unsigned)x * 374761393u ^ (unsigned)y * 668265263u;
    h = (h ^ h >> 13) * 1274126177u;
    return (h ^ h >> 16) & 255;
}
static float smooth(unsigned seed, float x, float y)
{
    int ix = (int)x, iy = (int)y;
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = noise_at(seed, ix, iy), b = noise_at(seed, ix + 1, iy), c = noise_at(seed, ix, iy + 1), d = noise_at(seed, ix + 1, iy + 1);
    return ((a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy) / 255.0f;
}
/* how much of the map is water and how high the hills stand, from what the game calls it */
static void kind_of(const wchar_t *name, float *water, float *hills, int *sea_inside)
{
    *water = 0.28f; *hills = 0.72f; *sea_inside = 0;
    if (wcsstr(name, L"Island")) *water = 0.55f;
    if (wcsstr(name, L"Plains")) { *water = 0.06f; *hills = 0.92f; }
    if (wcsstr(name, L"Highland")) { *water = 0.14f; *hills = 0.55f; }
    if (wcsstr(name, L"Mediterranean")) *sea_inside = 1;
}
static DWORD ground(float h, float water, float hills, unsigned grain)
{
    DWORD c = h < water ? 0x2f5d78 : h < water + 0.04f ? 0xb3a06a : h > hills ? 0x8a7a4d : 0x5f7a35;
    int d = (int)(grain % 17) - 8, rgb[3];
    for (int i = 0; i < 3; i++) {
        int v = (int)(c >> (16 - 8 * i) & 255) + d;
        rgb[i] = v < 0 ? 0 : v > 255 ? 255 : v;
    }
    return 0xff000000u | (DWORD)rgb[0] << 16 | (DWORD)rgb[1] << 8 | (DWORD)rgb[2];
}
const DWORD *map_painting(const wchar_t *name)
{
    static DWORD px[MAP_PX * MAP_PX];
    static wchar_t of[40];
    static int painted;
    if (painted && !wcscmp(of, name)) return px;
    unsigned seed = 2166136261u;
    for (const wchar_t *c = name; *c; c++) seed = (seed ^ *c) * 16777619u;
    float water, hills;
    int inside;
    kind_of(name, &water, &hills, &inside);
    for (int y = 0; y < MAP_PX; y++)
        for (int x = 0; x < MAP_PX; x++) {
            float h = 0.65f * smooth(seed, x / 42.0f, y / 42.0f) + 0.35f * smooth(seed + 1, x / 15.0f, y / 15.0f);
            float dx = (x - MAP_PX / 2) / (float)MAP_PX, dy = (y - MAP_PX / 2) / (float)MAP_PX;
            if (inside && dx * dx + dy * dy < 0.09f) h -= (0.09f - (dx * dx + dy * dy)) * 9;
            px[y * MAP_PX + x] = ground(h, water, hills, noise_at(seed + 2, x, y));
        }
    _snwprintf(of, 39, L"%ls", name);
    painted = 1;
    return px;
}
