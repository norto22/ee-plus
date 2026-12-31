/* data_packed.c - reads a table out of the game's archive: "rass", 1, 0, the directory's size; per file the length of
   its name, the name, its first and last byte and its size. Packed data is "PK01", the real size, four zero bytes and
   the stream. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "data_packed.h"
#include "../third_party/blast.h"

#define MOST (16u << 20)                     /* no table is this long */
typedef struct { BYTE *in, *out; unsigned n, done, max; } Flow;
static unsigned flow_in(void *how, unsigned char **buf)
{
    Flow *f = how;
    unsigned n = f->n;
    *buf = f->in;
    f->n = 0;
    return n;
}
/* cppcheck-suppress constParameterCallback */
static int flow_out(void *how, unsigned char *buf, unsigned n)
{
    Flow *f = how;
    if (n > f->max - f->done) return 1;
    memcpy(f->out + f->done, buf, n);
    f->done += n;
    return 0;
}
static BYTE *part_of(FILE *f, DWORD at, DWORD size)        /* NULL: not all of it is there */
{
    BYTE *b = size && size <= MOST ? malloc(size) : NULL;
    if (b && (fseek(f, (long)at, SEEK_SET) || fread(b, 1, size, f) != size)) { free(b); b = NULL; }
    return b;
}
static DWORD word_at(const BYTE *p) { DWORD v; memcpy(&v, p, 4); return v; }
/* data unpacked (or itself, when it was not packed); NULL: broken */
static BYTE *unpacked(BYTE *data, DWORD size, long *n)
{
    *n = (long)size;
    if (!data || size < 12 || memcmp(data, "PK01", 4)) return data;
    DWORD real = word_at(data + 4);
    Flow flow = { data + 12, real && real <= MOST ? malloc(real) : NULL, size - 12, 0, real };
    if (!flow.out || blast(flow_in, &flow, flow_out, &flow, NULL, NULL) || flow.done != real) { free(flow.out); flow.out = NULL; }
    free(data);
    *n = (long)real;
    return flow.out;
}
/* where the directory says the file of this name is; 0: not listed */
static int listed(const BYTE *dir, DWORD size, const char *name, DWORD *at, DWORD *len)
{
    size_t want = strlen(name) + 1;
    for (DWORD i = 0; i + 4 <= size;) {
        DWORD n = word_at(dir + i);
        if (!n || n > 260 || n + 16 > size - i) return 0;
        if (n == want && !_strnicmp((const char *)dir + i + 4, name, n)) {
            *at = word_at(dir + i + 4 + n);
            *len = word_at(dir + i + 12 + n);
            return 1;
        }
        i += n + 16;
    }
    return 0;
}
BYTE *data_packed(const char *game, const char *name, long *size)
{
    char p[MAX_PATH], in[64];
    BYTE head[16], *out = NULL;
    snprintf(p, sizeof p, "%s\\Data\\data.ssa", game);
    snprintf(in, sizeof in, "db\\%s", name);
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    BYTE *dir = fread(head, 1, 16, f) == 16 && !memcmp(head, "rass", 4) ? part_of(f, 16, word_at(head + 12)) : NULL;
    DWORD at, len;
    if (dir && listed(dir, word_at(head + 12), in, &at, &len)) out = unpacked(part_of(f, at, len), len, size);
    free(dir);
    fclose(f);
    return out;
}
