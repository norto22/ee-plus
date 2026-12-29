/* In place of build/gen/shaders.h for programs that draw nothing and need their own memory at the game's addresses: with
   the real shaders the program is so large that this memory starts too high. */
static const struct { const char *name; int samples; const unsigned char *code; unsigned size; } shader_code[] = { { "", 0, 0, 0 } };
