/* build.h - which of the two programs EE+ runs in, and where that one keeps what Empire Earth's keeps at an address.
   The code names Empire Earth's addresses; AT() gives the running program's. Every place is still checked by its bytes
   before it is used or changed, so another version of a program only loses the feature. */
#ifndef EEP_BUILD_H
#define EEP_BUILD_H
#include <windows.h>
enum { BUILD_EE, BUILD_AOC };
int build_game(void);
DWORD build_at(DWORD ee);                   /* 0: this program has no such place that is known */
void build_test(int game);                  /* tests: be in this program (-1: look again) */
#define AT(ee) build_at(ee)
#define ON_AOC (build_game() == BUILD_AOC)
#define PICK(ee, aoc) (ON_AOC ? (aoc) : (ee)) /* an offset, a number or a row of bytes that differs */
#endif
