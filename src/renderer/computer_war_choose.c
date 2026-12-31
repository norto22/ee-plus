/* EE+: the choice of a computer player's victim. No game memory here (computer_war.c reads it). */
#include "computer_war.h"

static int is_foe(const War *w, int a, int v) { return a != v && w->alive[a] && w->alive[v] && w->enemy[a][v]; }

/* how many computer players other than me may go for v at once: its fair share of them, one more when many */
static int fair_share(const War *w, int me, int v)
{
    int choices = 0, against = 0;
    for (int p = 1; p < 9; p++) {
        choices += is_foe(w, me, p);
        against += w->cp[p] && is_foe(w, p, v);
    }
    int share = (against + choices - 1) / (choices ? choices : 1);
    return share + (against >= 5);
}
static int going_for(const War *w, int me, int v)
{
    int n = 0;
    for (int p = 1; p < 9; p++) n += p != me && w->target[p] == v && is_foe(w, p, v);
    return n;
}
static float dist2(const War *w, int a, int b)
{
    float dx = w->x[a] - w->x[b], dy = w->y[a] - w->y[b];
    return dx * dx + dy * dy;
}

typedef struct { float far2; int strong, grudge; } Scale;   /* the largest of each among my enemies */
static Scale scale_of(const War *w, int me)
{
    Scale s = { 1.0f, 1, 1 };
    for (int v = 1; v < 9; v++) {
        if (!is_foe(w, me, v)) continue;
        if (dist2(w, me, v) > s.far2) s.far2 = dist2(w, me, v);
        if (w->strength[v] > s.strong) s.strong = w->strength[v];
        if (w->grudge[v] > s.grudge) s.grudge = w->grudge[v];
    }
    return s;
}
/* lower is better */
static float cost(const War *w, int me, int v, Scale s, float chance)
{
    return dist2(w, me, v) / s.far2                              /* near ones first */
           + 0.3f * (float)w->strength[v] / (float)s.strong      /* weak ones first */
           - 0.6f * (float)w->grudge[v] / (float)s.grudge        /* who attacked me */
           + 0.9f * (float)going_for(w, me, v)                   /* spread out */
           + (w->target[me] == v ? 0.25f : 0.0f)                 /* somebody else this time */
           + 1.2f * chance;                                      /* and no fixed order: a far one now and then */
}
int war_choose(const War *w, int me, const float *chance)
{
    Scale s = scale_of(w, me);
    int best = 0, best_over = 0;
    float best_cost = 0;
    for (int v = 1; v < 9; v++) {
        if (!is_foe(w, me, v)) continue;
        int over = going_for(w, me, v) - fair_share(w, me, v) + 1;     /* more than 0: its share is full */
        if (over < 0) over = 0;
        float c = cost(w, me, v, s, chance[v]);
        if (!best || over < best_over || (over == best_over && c < best_cost)) { best = v; best_over = over; best_cost = c; }
    }
    return best;
}
