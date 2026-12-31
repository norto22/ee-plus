/* EE+: what the computer players' choice is made from, read from the game's memory (computer_war.c). */
#include "d3d11_backend.h"
#include "game.h"
#include "computer_war.h"
#include <string.h>

typedef char (__attribute__((thiscall)) *human_fn)(void *player);

BYTE *war_player(int p) { BYTE *pl = ee_readable((void *)(EE_PLAYERS + 4 * p), 4) ? *(BYTE **)(EE_PLAYERS + 4 * p) : NULL; return pl && ee_readable(pl, CPW_SIZE) ? pl : NULL; }
int war_number(const BYTE *pl)
{
    for (int p = 1; p < 9; p++) if (war_player(p) == pl) return p;
    return 0;
}

/* where its base is (its Capitol or Town Center, else the middle of what it has) and how many units it has */
static void base_of(BYTE *pl, War *w, int p)
{
    double sx = 0, sy = 0;
    int n = 0, g = 0, home = 0;
    for (BYTE *e = *(BYTE **)(pl + 0x450); e && g < 20000; e = *(BYTE **)(e + 0x0c), g++) {
        if (!ee_readable(e, 0x40)) break;
        BYTE *t = *(BYTE **)(e + 0x2c);
        int x = *(int *)(e + 0x1c), y = *(int *)(e + 0x20);
        if (!*(BYTE **)(e + 0x30) || !*(DWORD *)(e + 0x14)) continue;
        w->strength[p]++;
        if (x == -10000 || home) continue;                       /* inside a transport */
        int id = t && ee_readable(t + EE_TYPE_ID, 4) ? *(int *)(t + EE_TYPE_ID) : 0;
        if (id == 41 || id == 35) { home = 1; sx = x; sy = y; n = 1; }
        else { sx += x; sy += y; n++; }
    }
    if (n) { w->x[p] = (float)(sx / n); w->y[p] = (float)(sy / n); }
}
static int is_computer(BYTE *pl)
{
    void **vt = *(void ***)pl;
    return ee_readable(vt, 0x78) && !((human_fn)vt[0x74 / 4])(pl);
}
void war_read(War *w, const BYTE *me, const int *target)
{
    memset(w, 0, sizeof *w);
    for (int p = 1; p < 9; p++) {
        BYTE *pl = war_player(p);
        if (!pl) continue;
        w->alive[p] = !pl[0x467];
        w->cp[p] = (unsigned char)is_computer(pl);
        for (int q = 1; q < 9; q++) w->enemy[p][q] = *(int *)(pl + CPW_STANCE + 4 * q) != 0;
        w->target[p] = target[p];
        w->grudge[p] = *(int *)(pl + CPW_GRUDGE + 4 * war_number(me));    /* the game's count of its attacks on me */
        base_of(pl, w, p);
    }
}
