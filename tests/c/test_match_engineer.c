/* The Engineer as a rule of one match: set in the tech trees in memory and put back (engineer.c included as it is). */
#include <windows.h>
#include <stdio.h>
typedef struct { unsigned char *node[3]; } Tree;                     /* 10016, 10011, 10019 */
static unsigned char *__attribute__((thiscall)) t_find(void *tree, int tech);
#define EE_TECH_FIND t_find
#define EE_ENGINEER_SKIP_CHECK
#include "../../src/renderer/engineer.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);

static BYTE t_game[0x5c0000], t_pl[0x1000];
static BYTE t_node[2][3][0x20], t_rec[3][0x80];                      /* template's and the player's; records shared */
static Tree t_tree[2];
static unsigned char *__attribute__((thiscall)) t_find(void *tree, int tech)
{
    int i = tech == 10016 ? 0 : tech == 10011 ? 1 : 2;
    return tree == (void *)EE_TECH_TEMPLATE ? t_node[0][i] : ((Tree *)tree)->node[i];
}
static void game_values(void)
{
    for (int t = 0; t < 2; t++)
        for (int i = 0; i < 3; i++) {
            BYTE *n = t_node[t][i];
            *(DWORD *)n = EE_TECH_NODE_VT; *(BYTE **)(n + 8) = t_rec[i];
            n[0x1e] = 1; *(int *)(n + 0x18) = i == 0 ? 11 : 14;
        }
    *(int *)(t_rec[2] + 0x2c) = 150; *(int *)(t_rec[2] + 0x34) = 0; *(int *)(t_rec[2] + 0x58) = 12000;
}
static int is(int t, int on)
{
    return t_node[t][0][0x1e] == !on && *(int *)(t_node[t][0] + 0x18) == (on ? 14 : 11) && t_node[t][1][0x1e] == !on && t_node[t][2][0x1e] == !on &&
           *(int *)(t_rec[2] + 0x2c) == (on ? 100 : 150) && *(int *)(t_rec[2] + 0x34) == (on ? 30 : 0) && *(int *)(t_rec[2] + 0x58) == (on ? 45000 : 12000);
}

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    if (&t_game[0] > (BYTE *)0x917de8 || &t_game[sizeof t_game] < (BYTE *)0x91a000) { printf("FAIL  the made-up game memory is at %p\n", (void *)t_game); return 1; }
    game_values();
    for (int i = 0; i < 3; i++) t_tree[1].node[i] = t_node[1][i];
    *(void **)(t_pl + EE_TECHTREE) = &t_tree[1];
    *(BYTE **)(EE_PLAYERS + 4) = t_pl;
    eng_start(1);
    CHECK("Start: the template has the Engineer", eng_on() && is(0, 1) && t_node[1][0][0x1e] == 1);
    eng_match();
    CHECK("the match begins: every player's tree too", is(1, 1));
    eng_end();
    CHECK("the match is over: the game's own values", !eng_on() && is(0, 0) && is(1, 0));
    eng_start(0); eng_match();
    CHECK("off: nothing is changed", !eng_on() && is(0, 0) && is(1, 0));
    eng_start(1); eng_match(); eng_end(); eng_start(1);
    *(int *)(t_node[0][0] + 0x18) = 14;
    eng_end();
    eng_start(0);
    CHECK("a rules file left in the game folder is undone by a match without it", is(0, 0));
    *(int *)(t_rec[2] + 0x58) = 999;
    eng_start(1);
    CHECK("a value that is neither is left alone", *(int *)(t_rec[2] + 0x58) == 999 && *(int *)(t_rec[2] + 0x2c) == 100);
    return 0;
}
