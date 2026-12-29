/* The computer players' settings and chat lines on a made-up game (computer.c included as it is; this program's own
   memory lies at the game's addresses). */
#define net_role t_net_role
#include "../../src/renderer/computer.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
static BYTE t_game[0x5c0000];
static BYTE t_player[0x1000], t_type[0x500], t_unit[0x100], t_node[2][0x40];
static int t_role;
int t_net_role(void) { return t_role; }

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);         /* the log's lock, as in the game */
    if (&t_game[0] > (BYTE *)0x8cfa00 || &t_game[sizeof t_game] < (BYTE *)0x942900) { printf("FAIL  the made-up game memory is at %p\n", (void *)t_game); return 1; }
    cp_match_starts(1, 0);
    CHECK("before the game has read its file nothing is changed", !s_on);
    for (int i = 0; i < CP_N; i++) {
        int *r = (int *)(CP_TABLE + CP_REC * i);
        r[1] = i; r[4] = 1000 + i; r[7] = 2000 + i;
    }
    cp_match_starts(1, 0);
    CHECK("and once it has, the match gets EE+'s values", s_on && *slot(0) == 20);
    put_back();
    CHECK("the game's own values come back", !s_on && *slot(0) == 1028 && *slot(1) == 2028);
    cp_match_starts(1, 0);
    t_role = 1;
    cp_frame(0);
    CHECK("  also at once when it is a network game", !s_on && *slot(0) == 1028);
    t_role = -1;
    CHECK("a role that is not known is not single player", !single());
    t_role = 0;

    /* a computer player with a Capitol, that spoke a moment ago */
    *(int *)0x918e84 = 1;
    *(BYTE **)(0x918374 + 8) = t_player;
    *(int *)(t_player + 0xd58) = 60; *(int *)(t_player + 0xd5c) = 50; *(int *)(t_player + 0xe04) = 100;
    *(int *)(t_type + 0x4b8) = 41;
    *(BYTE **)(t_player + 0x450) = t_node[0];
    for (int i = 0; i < 2; i++) {
        *(DWORD *)(t_node[i] + 0x14) = 1;
        *(BYTE **)(t_node[i] + 0x2c) = t_type; *(BYTE **)(t_node[i] + 0x30) = t_unit;
    }
    *(BYTE **)(t_node[0] + 0x0c) = t_node[1];
    chat_events(100000);
    CHECK("the computer player is seen with its Capitols", s_cp[2].seen && s_cp[2].capitol == 2);
    *(BYTE **)(t_node[0] + 0x0c) = NULL;
    chat_events(110000);
    CHECK("a lost Capitol is said, also soon after another line", s_cp[2].t_line == 110000);
    return g_failed;
}
