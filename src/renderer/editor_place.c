/* EE+ Renderer - the Scenario Editor: the size of its screen, and where things go on it (no game needed). */
#include "editor.h"
#include <math.h>
#include <stdlib.h>

#define RIGHT_FROM  PICK(480, 704)       /* left of it a button of the panel stays where it is */
#define TRIGGER_TOP PICK(280, 448)       /* where the triggers' ground starts */

/* ------------------------------------------------------------------ where things go (no game needed) */
/* of the sizes the renderer offers the game (dd_main.c, std_modes; any other ends the game): the one of the
   screen's shape whose lines are nearest to three quarters of it, between 720 and 1080 */
static const struct { int w, h; } LISTED[] = { { 1024, 768 }, { 1280, 720 }, { 1280, 960 }, { 1280, 1024 }, { 1366, 768 },
    { 1600, 900 }, { 1680, 1050 }, { 1920, 1080 }, { 2560, 1080 },
    { 2580, 1080 } };                                     /* the shape of 3440x1440 */

int editor_size(int w, int h, int *out_w, int *out_h)
{
    int target = h * 3 / 4, best = -1;
    if (target < 720) target = 720;
    if (target > 1080) target = 1080;
    float least = 0;
    for (int i = 0; i < (int)(sizeof LISTED / sizeof LISTED[0]); i++) {
        if (LISTED[i].w > w || LISTED[i].h > h || LISTED[i].w < DESIGN_W || LISTED[i].h < DESIGN_H) continue;
        float off = fabsf((float)LISTED[i].w * (float)h / ((float)LISTED[i].h * (float)w) - 1.0f);
        float score = off * 100000 + (float)abs(LISTED[i].h - target) - (LISTED[i].h > target ? 0.5f : 0);
        if (best < 0 || score < least) { best = i; least = score; }
    }
    if (best < 0) return 0;
    *out_w = LISTED[best].w;
    *out_h = LISTED[best].h;
    return 1;
}
ERect shifted(ERect r, float dx, float dy)
{
    r.l += dx; r.r += dx; r.t += dy; r.b += dy;
    return r;
}
/* group: which of the form's sets of controls this one is in. 4, 5, 7, 8 are whole pages, 9 to 14 the
   triggers (one block above and in the tools' panel), 0 is there with every tool */
ERect editor_place(int group, ERect d, int w, int h)
{
    float wide = (float)(w - DESIGN_W), down = (float)(h - DESIGN_H);
    if (d.t == 0 && d.l == 0 && d.r == DESIGN_W - 1 && d.b == MAP_H - 1)           /* where the map is painted */
        return (ERect){ d.b + down, 0, d.r + wide, 0 };
    if (group == 4 || group == 5 || group == 7 || group == 8) return shifted(d, (float)((w - DESIGN_W) / 2), (float)((h - DESIGN_H) / 2));
    if (group >= 9) return shifted(d, 0, down);
    if (group == 6 && d.t > 0 && d.b == MAP_H - 1) return (ERect){ d.b + down, d.l, d.r, d.t };   /* the list of units */
    float dy = d.t >= MAP_H - PICK(0, 40) ? down : 0;   /* The Art of Conquest's minimap starts a little above the tools */
    float dx = group == 0 && d.l >= RIGHT_FROM ? wide : 0;
    return shifted(d, dx, dy);
}
/* a viewport the editor asks for in its own numbers: the map over the tools, or beside the triggers' column */
void editor_view(float *v, int w, int h)
{
    if (v[2] != DESIGN_W || (v[0] != MAP_H && v[3] != 0)) return;
    /* with the triggers up the game ends the view a line short of their ground (279 and 280 of 600 lines), and
       what was there before, the list of units, would stay visible in that line */
    v[0] += (float)(v[0] == TRIGGER_TOP - 1 ? h - DESIGN_H + 1 : h - DESIGN_H);
    v[2] = (float)w;
}
