/* resource_source.c - which objects of the map give a resource, and the one a unit works at (resource.h). */
#define COBJMACROS
#include <windows.h>
#include "resource.h"
#include "game.h"

/* -------- Empire Earth's addresses (all of this feature's are here; AT() gives the running program's) */
#define EE_GATHER_VT AT(0x831b80)            /* the goal (unit +0x1ec) of a unit that gathers; its target +0x38 */

static int readable(const void *p, size_t n) { return p && ee_readable(p, n); }

/* the objects on the map that give a resource (dbobjects.dat "ResourceType"): first ID, last ID, 0 food .. 4 iron */
static const struct { short from, to, r; } SOURCE[] = {
    { 42, 42, 0 }, { 55, 55, 0 }, { 261, 261, 0 }, { 291, 292, 0 }, { 295, 295, 0 }, { 301, 301, 0 }, { 315, 315, 0 },
    { 325, 327, 0 }, { 349, 349, 0 }, { 370, 370, 0 }, { 372, 373, 0 },
    { 238, 239, 1 }, { 282, 285, 1 }, { 337, 348, 1 }, { 350, 358, 1 }, { 439, 439, 1 }, { 509, 509, 1 }, { 686, 687, 1 }, { 691, 696, 1 },
    { 38, 38, 2 }, { 135, 135, 2 }, { 279, 281, 2 }, { 394, 394, 2 }, { 408, 408, 2 },
    { 50, 50, 3 }, { 517, 521, 3 }, { 224, 224, 4 }, { 616, 617, 4 },
};
int res_source_of(int id)
{
    for (int i = 0; i < (int)(sizeof SOURCE / sizeof SOURCE[0]); i++)
        if (id >= SOURCE[i].from && id <= SOURCE[i].to) return SOURCE[i].r;
    return -1;
}

int res_target(const BYTE *u)
{
    const BYTE *goal = *(BYTE *const *)(u + 0x1ec);
    if (!readable(goal, 0x3c) || *(const DWORD *)goal != EE_GATHER_VT) return -1;
    const BYTE *to = *(BYTE *const *)(goal + 0x38), *tt = readable(to, 0x30) ? *(BYTE *const *)(to + 0x2c) : NULL;
    return readable(tt, EE_TYPE_SIZE) ? *(const int *)(tt + EE_TYPE_ID) : 0;
}
