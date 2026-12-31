/* campaign_file.c - reading a campaign's file (campaign_file.h).
   Layout (little endian): "rass", 1, 0, the size of the directory; for each file the length of its name, the name, the
   first and the last byte of its data and its size. Packed data starts with "PK01", its real size and four zero bytes.
   The missions are in campaigns\..._scenariolist.txt: for each the length of its name and the name. */
#include "campaign_file.h"
#include "../third_party/blast.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ unpacking (blast.c) */
typedef struct { const BYTE *in; BYTE *out; unsigned n, done, max; } Flow;
static unsigned flow_in(void *how, unsigned char **buf)
{
    Flow *f = how;
    unsigned n = f->n;
    *buf = (unsigned char *)f->in;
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

/* ------------------------------------------------------------------ the file */
static BYTE *part_of(FILE *f, DWORD at, DWORD size)       /* NULL: not all of it is there */
{
    BYTE *b = size && size <= 16u << 20 ? malloc(size) : NULL;
    if (b && (fseek(f, (long)at, SEEK_SET) || fread(b, 1, size, f) != size)) { free(b); b = NULL; }
    return b;
}
static DWORD word_at(const BYTE *p) { DWORD v; memcpy(&v, p, 4); return v; }
/* a file's data as it was before it was packed */
static BYTE *unpacked(BYTE *data, DWORD *size)
{
    if (!data || *size < 12 || memcmp(data, "PK01", 4)) return data;
    DWORD real = word_at(data + 4);
    BYTE *out = real && real <= 16u << 20 ? malloc(real) : NULL;
    Flow flow = { data + 12, out, *size - 12, 0, real };
    int whole = out && !blast(flow_in, &flow, flow_out, &flow, NULL, NULL) && flow.done == real;
    free(data);
    if (!whole) { free(out); return NULL; }
    *size = real;
    return out;
}
static int ends_with(const char *t, const char *end)
{
    size_t n = strlen(t), k = strlen(end);
    return n >= k && !_stricmp(t + n - k, end);
}
static void read_missions(const BYTE *list, DWORD size, Campaign *out)
{
    DWORD at = 0;
    while (at + 4 <= size && out->missions < CAMPAIGN_MISSIONS) {
        DWORD n = word_at(list + at);
        at += 4;
        if (!n || n > 260 || n > size - at) return;
        char *to = out->mission[out->missions];
        DWORD keep = min(n, sizeof out->mission[0] - 1);
        memcpy(to, list + at, keep);
        to[keep] = 0;
        char *dot = strrchr(to, '.');
        if (dot && !_stricmp(dot, ".scn")) *dot = 0;
        if (*to) out->missions++;
        at += n;
    }
}
typedef struct { char name[260]; DWORD at, size; } Entry;
/* the next file of the directory; 0 after the last, or when the rest is not a directory */
static int next_entry(const BYTE *dir, DWORD size, DWORD *at, Entry *e)
{
    if (*at + 4 > size) return 0;
    DWORD n = word_at(dir + *at);
    if (!n || n > 259 || n + 16 > size - *at) return 0;
    memcpy(e->name, dir + *at + 4, n);
    e->name[n] = 0;
    e->at = word_at(dir + *at + 4 + n);
    e->size = word_at(dir + *at + 12 + n);
    *at += 16 + n;
    return 1;
}
int campaign_read(const char *path, Campaign *out)
{
    memset(out, 0, sizeof *out);
    FILE *f = fopen(path, "rb");
    BYTE head[16];
    if (!f) return 0;
    BYTE *dir = fread(head, 1, 16, f) == 16 && !memcmp(head, "rass", 4) ? part_of(f, 16, word_at(head + 12)) : NULL;
    DWORD at = 0, list_size = 0, end = 0;
    BYTE *list = NULL;
    Entry e;
    while (dir && next_entry(dir, word_at(head + 12), &at, &e)) {
        if (e.at < 0x7fffffff && e.size < 0x7fffffff - e.at) end = max(end, e.at + e.size);
        if (!list && ends_with(e.name, "scenariolist.txt")) list = unpacked(part_of(f, e.at, list_size = e.size), &list_size);
        if (strstr(e.name, "background_") && ends_with(e.name, ".jpg")) { out->painting = e.at; out->painting_size = e.size; }
    }
    if (list) read_missions(list, list_size, out);
    if (fseek(f, 0, SEEK_END) || (DWORD)ftell(f) < end) out->missions = 0;          /* cut off: the game would stop in it */
    free(list);
    free(dir);
    fclose(f);
    return out->missions > 0;
}
BYTE *campaign_painting(const char *path, const Campaign *c, DWORD *size)
{
    FILE *f = c->painting_size ? fopen(path, "rb") : NULL;
    if (!f) return NULL;
    *size = c->painting_size;
    BYTE *b = unpacked(part_of(f, c->painting, c->painting_size), size);
    fclose(f);
    return b;
}
