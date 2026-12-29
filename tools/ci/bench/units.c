/* What the walk over the player's unit list costs, per second of a match at 60 pictures a second (matchinfo.c is
   included as it is: MATCHINFO names 3.10.0's or this one's). 400 units in a made-up match, as in
   tests/c/test_match_info.c. Prints: milliseconds per second of play. */
#include MATCHINFO
#include <stdio.h>
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
#define UNITS 400
static BYTE t_game[0x5c0000];
static BYTE t_player[0x1000], t_type[3][0x500], t_unit[UNITS][0x300], t_list[UNITS][0x40], t_behave[0x40], t_world[0x100];
static void bytes(DWORD at, const char *b, int n) { memcpy((void *)(UINT_PTR)at, b, n); }

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);
    if (&t_game[0] > (BYTE *)0x556f00 || &t_game[sizeof t_game] < (BYTE *)0x942900) { printf("the made-up game memory is at %p\n", (void *)t_game); return 1; }
    bytes(EE_IDLE_FN, "\x55\x8b\xec\x83\xec\x68", 6); bytes(0x5d8c55, "\x8b\xb7\x50\x04", 4); bytes(0x5d8cc9, "\x81\x7d\xf0\x88", 4);
    *(DWORD *)(EE_IDLE_VT + 4) = EE_IDLE_FN;
    *(int *)EE_ME = 1;
    *(BYTE **)(EE_PLAYERS + 4) = t_player;
    int soldier = 0;
    for (int i = 0; i <= ARMY_MAXID; i++) if (army_cat[i] == 1) { soldier = i; break; }
    *(int *)(t_type[0] + 0x4b4) = 6;
    *(int *)(t_type[1] + 0x4b4) = 1; *(int *)(t_type[1] + 0x4b8) = soldier;
    *(int *)(t_type[2] + 0x4b4) = 2; *(int *)(t_type[2] + 0x4b8) = 35;
    *(int *)(t_behave + 0x24) = 0x1388;
    for (int i = 0; i < UNITS; i++) {
        BYTE *e = t_list[i];
        *(BYTE **)(e + 0x0c) = i < UNITS - 1 ? t_list[i + 1] : NULL;
        *(DWORD *)(e + 0x14) = 1; *(int *)(e + 0x3c) = 50;
        *(BYTE **)(e + 0x2c) = t_type[i == UNITS - 1 ? 2 : i % 2];
        *(BYTE **)(e + 0x30) = t_unit[i];
        if (i % 4 == 0) *(BYTE **)(t_unit[i] + 0x1e8) = t_behave;
    }
    *(BYTE **)(t_player + 0x450) = t_list[0];
    *(BYTE **)EE_WORLD = t_world; *(float *)EE_SPEED = 1; *(float *)(t_world + 0x94) = 5000;
    s_ok = 1;                                              /* check_build: this made-up game is the expected one */
    double spent = 0, begin = ee_now();
    int n = 0;
    while (ee_now() - begin < 4000.0) {
        G.frames++;
        *(float *)(t_world + 0x94) += 16;
        double t = ee_now();
        mi_net_frame();
        read_state();                                      /* the match information on the screen */
        spent += ee_now() - t;
        n++;
        Sleep(16);
    }
    if (!s_in_match || s_st.idle != UNITS / 4) { printf("the made-up match was not counted: in match %d, idle %d\n", s_in_match, s_st.idle); return 1; }
    printf("%.4f\n", spent / n * 60);
    return 0;
}
