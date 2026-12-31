/* The larger limits (limits.c, included as it is) against a made-up copy of the game's parameter table and of the
   instructions that read it: both values are set together or neither is, and only then is the data check number marked. */
#include "../../src/renderer/limits.c"
#include "check.h"
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r);
#include "limits_fake.h"

static DWORD max_now(void) { return rec(26)[5]; }
static DWORD cit_now(void) { return rec(22)[4]; }
static int untouched(void) { return max_now() == 1200 && cit_now() == 6 && limits_number(1000) == 1000; }

int main(void)
{
    DllMain(GetModuleHandleA(NULL), DLL_PROCESS_ATTACH, NULL);         /* the log's lock, as in the game */
    setvbuf(stdout, NULL, _IONBF, 0);
    test_folder();

    fake_game(0);
    CHECK("switch off: settled at once, nothing written", limits_settle(0) != LIM_WAIT && untouched());
    CHECK("  and no note for the launcher", !note_there());

    fake_game(1);
    CHECK("switch on: the maximum is 1200 until it is settled", max_now() == 1200 && limits_number(1000) == 1000);
    CHECK("both are set", limits_settle(0) == LIM_ON && max_now() == 2000 && cit_now() == 10);
    CHECK("  the minimum and the other records stay", rec(26)[4] == 50 && rec(23)[4] == 1);
    CHECK("  and the data check number is marked", limits_number(1000) == 1000 + LIMITS_MARK && (LIMITS_MARK & 0x1fff));
    rec(26)[5] = 1200; rec(22)[4] = 6;
    limits_tick();
    CHECK("a table read again is set again", max_now() == 2000 && cit_now() == 10);
    CHECK("settling again changes nothing", limits_settle(1) == LIM_ON && max_now() == 2000);

    fake_game(1); rec(26)[2] = 28;
    CHECK("another record ID: nothing is written", limits_settle(0) == LIM_NONE && untouched());
    CHECK("  and the launcher is told", note_there());
    fake_game(1); rec(22)[4] = 8;
    CHECK("another value of citizens: nothing is written", limits_settle(0) == LIM_NONE && max_now() == 1200 && cit_now() == 8);
    fake_game(1); rec(26)[5] = 1500;
    CHECK("another maximum: nothing is written", limits_settle(0) == LIM_NONE && max_now() == 1500 && cit_now() == 6);
    for (int i = 0; i < NREAD; i++) {
        fake_game(1); t_code[i][t_len[i] - 1] ^= 1;
        CHECK("another reader of the values: nothing is written", limits_settle(0) == LIM_NONE && untouched());
    }
    fake_game(1); t_markable = 0;
    CHECK("a data check number that cannot be marked: nothing is written", limits_settle(0) == LIM_NONE && untouched());

    fake_game(1); t_end = t_begin;
    CHECK("the table is not there yet: waits", limits_settle(0) == LIM_WAIT && limits_number(1000) == 1000 && !note_there());
    t_end = t_begin + sizeof t_table;
    CHECK("  and is set when it is there", limits_settle(0) == LIM_ON && max_now() == 2000);
    fake_game(1); t_begin = t_end = 0;
    CHECK("no table when a network game starts: no effect", limits_settle(1) == LIM_NONE && limits_number(1000) == 1000);
    fake_game(1); t_end = t_begin; limits_settle(1); t_end = t_begin + sizeof t_table; limits_tick();
    CHECK("  and it stays so", untouched());

    fake_game(1); t_stuck = &rec(22)[4];
    CHECK("the citizens cannot be set: the maximum is taken back too", limits_settle(0) == LIM_NONE && untouched());
    fake_game(1); t_stuck = &rec(26)[5];
    CHECK("the maximum cannot be set: the citizens are taken back too", limits_settle(0) == LIM_NONE && untouched());
    fake_game(1); t_stuck = &rec(22)[4]; t_once = &rec(26)[5];
    CHECK("putting back fails too: broken", limits_settle(0) == LIM_BROKEN && max_now() == 2000);
    DWORD n = limits_number(1000);
    CHECK("  and the number matches nobody", n != 1000 && n != 1000 + LIMITS_MARK && n >= 0xe0000000u && limits_number(2000) == n);

    fake_game(1); limits_settle(0); fake_game(0);
    limits_settle(0);
    CHECK("switch off removes the launcher's note", !note_there());
    test_folder_gone();
    return g_failed;
}
