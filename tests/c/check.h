/* the smallest test frame: CHECK(what, condition); the program's exit code is the number of failures */
#include <stdio.h>
static int g_failed;
#define CHECK(what, ok) do { int ok_ = !!(ok); printf("%s  %s\n", ok_ ? "ok  " : "FAIL", what); g_failed += !ok_; } while (0)
