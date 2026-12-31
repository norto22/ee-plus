/* Whom a computer player attacks: the choice on made-up wars, and that only the calls of this game are changed
   (computer_war.c included as it is). */
#include "../../src/renderer/computer_war.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

/* n players, all at war with each other; player 1 is the human; everybody as far and as strong */
static War war(int n)
{
    War w;
    memset(&w, 0, sizeof w);
    for (int p = 1; p <= n; p++) {
        w.alive[p] = 1; w.cp[p] = p > 1; w.strength[p] = 50;
        for (int q = 1; q <= n; q++) w.enemy[p][q] = p != q;
    }
    return w;
}
static float chance[9];
static void roll(void) { for (int p = 0; p < 9; p++) chance[p] = (float)(rand() & 0x7fff) / 32768.0f; }
static void allies(War *w, int a, int b) { w->enemy[a][b] = w->enemy[b][a] = 0; }
static int on(const War *w, int v) { int n = 0; for (int p = 2; p < 9; p++) n += w->target[p] == v; return n; }

static void one_human(void)
{
    int worst = 0, on_human = 0, turns = 0, bad = 0;
    War w = war(8);
    for (int i = 0; i < 2000; i++) {
        int me = 2 + i % 7;
        roll();
        int v = war_choose(&w, me, chance);
        bad += v < 1 || v > 8 || v == me;
        w.target[me] = v;
        if (i < 100) continue;
        turns++;
        on_human += on(&w, 1);
        if (on(&w, 1) > worst) worst = on(&w, 1);
    }
    CHECK("1 human and 7 computers: every choice is an enemy", !bad);
    CHECK("  never more than two go for the human at once", worst <= 2);
    CHECK("  and they still come for him now and then", on_human > turns / 3 && on_human < turns * 3 / 2);
}
static void teams(void)
{
    int bad = 0, worst = 0, on_human = 0;
    War w = war(8);                                             /* two teams of four: 1-4 and 5-8 */
    for (int a = 1; a <= 4; a++) for (int b = 1; b <= 4; b++) { allies(&w, a, b); allies(&w, a + 4, b + 4); }
    for (int i = 0; i < 800; i++) {
        int me = 5 + i % 4;
        roll();
        int v = war_choose(&w, me, chance);
        bad += v < 1 || v > 4;
        w.target[me] = v;
        if (i >= 8 && on(&w, v) > worst) worst = on(&w, v);
        on_human += v == 1;
    }
    CHECK("teams: an ally is never attacked", !bad);
    CHECK("  the enemy team's computer players spread over our members", worst <= 2);
    CHECK("  the human among them gets his share", on_human > 100 && on_human < 350);
}
static void few_left(void)
{
    int bad = 0;
    War w = war(8);
    for (int a = 2; a <= 8; a++) for (int b = 2; b <= 8; b++) allies(&w, a, b);
    for (int p = 2; p <= 7; p++) w.target[p] = 1;
    roll();
    CHECK("a single enemy is attacked however many go for him already", war_choose(&w, 8, chance) == 1);

    w = war(3);
    w.alive[1] = 0; w.target[3] = 0;
    for (int i = 0; i < 50; i++) { roll(); bad += war_choose(&w, 2, chance) != 3; }
    CHECK("a dead player is never chosen", !bad);
    w.alive[3] = 0;
    CHECK("nobody left: nobody", war_choose(&w, 2, chance) == 0);
}
static void near_and_grudge(void)
{
    War w = war(4);
    w.x[2] = 0; w.x[3] = 10; w.x[4] = 200; w.x[1] = 200;
    int near3 = 0, other = 0;
    for (int i = 0; i < 400; i++) { roll(); int v = war_choose(&w, 2, chance); near3 += v == 3; other += v != 3; }
    CHECK("the near one is chosen most, the others too", near3 > 200 && other > 0);
    w.grudge[1] = 500;
    int back = 0;
    for (int i = 0; i < 400; i++) { roll(); back += war_choose(&w, 2, chance) == 1; }
    CHECK("who attacked counts", back > 40);
}
int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    srand(1);
    one_human();
    teams();
    few_left();
    near_and_grudge();
    cp_war_hooks();                                         /* no such game here */
    CHECK("another game build is left alone", s_hooked && !o_attack);
    return g_failed;
}
