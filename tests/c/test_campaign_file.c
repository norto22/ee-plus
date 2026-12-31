/* A campaign's file: its missions, its painting, and files that are cut off or damaged (campaign_file.c). */
#include "check.h"
#include "../../src/renderer/campaign_file.c"

static BYTE g_file[4096];
static int g_size;
static void put(const void *p, int n) { memcpy(g_file + g_size, p, (size_t)n); g_size += n; }
static void number(DWORD v) { put(&v, 4); }
/* the packing's simplest stream: every byte on its own, then the end */
static int pack(const BYTE *in, int n, BYTE *out)
{
    int bit = 0;
    memset(out, 0, (size_t)n * 2 + 64);
#define PUT(v, k) for (int i_ = 0; i_ < (k); i_++, bit++) out[bit / 8] |= (BYTE)(((v) >> i_ & 1) << bit % 8)
    PUT(0, 8); PUT(4, 8);
    for (int i = 0; i < n; i++) { PUT(0, 1); PUT(in[i], 8); }
    PUT(1, 1); PUT(0, 7); PUT(255, 8);
    return bit / 8 + 1;
}
static const char LIST[] = "\x13\0\0\0The First Day.scn\0\0\x10\0\0\0And another.scn";
static void make_file(const char *path, int cut, int breaks_at, BYTE with)
{
    BYTE list[256] = "PK01";
    int real = sizeof LIST, n = 12 + pack((const BYTE *)LIST, real, list + 12);
    memcpy(list + 4, &real, 4);
    const char *name[2] = { "campaigns\\x_scenariolist.txt", "scenarios\\x_background_test.jpg" };
    int len[2] = { 29, 32 }, size[2] = { n, 6 }, dir = 2 * 16 + 29 + 32, at = 16 + dir;
    g_size = 0;
    put("rass", 4); number(1); number(0); number((DWORD)dir);
    for (int i = 0; i < 2; i++) {
        number((DWORD)len[i]); put(name[i], len[i]); number((DWORD)at); number((DWORD)(at + size[i] - 1)); number((DWORD)size[i]);
        at += size[i];
    }
    put(list, n); put("\xff\xd8JPEG", 6);
    if (breaks_at >= 0) g_file[breaks_at] = with;
    FILE *f = fopen(path, "wb");
    if (f) { fwrite(g_file, 1, (size_t)(g_size - cut), f); fclose(f); }
}
int main(void)
{
    static const char *const P = "campaign.tmp";
    Campaign c;
    make_file(P, 0, -1, 0);
    CHECK("the missions in their order", campaign_read(P, &c) && c.missions == 2 && !strcmp(c.mission[0], "The First Day") && !strcmp(c.mission[1], "And another"));
    DWORD n = 0;
    BYTE *jpg = campaign_painting(P, &c, &n);
    CHECK("its painting", jpg && n == 6 && !memcmp(jpg, "\xff\xd8JPEG", 6));
    free(jpg);
    make_file(P, 1, -1, 0);
    CHECK("one byte cut off: unreadable", !campaign_read(P, &c));
    int bad = 0, whole = 16 + 2 * 16 + 29 + 32;
    for (int cut = 1; cut < g_size; cut += 5) { make_file(P, cut, -1, 0); bad += campaign_read(P, &c); }
    CHECK("cut off anywhere: unreadable, no crash", !bad);
    for (int at = 0; at < g_size; at += at < whole ? 1 : 7)
        for (int k = 0; k < 2; k++) {
            make_file(P, 0, at, (BYTE)(k ? 0xff : 0));
            if (campaign_read(P, &c)) { DWORD size; free(campaign_painting(P, &c, &size)); }
            bad += c.missions > CAMPAIGN_MISSIONS;
        }
    CHECK("any byte damaged: no crash", !bad && whole < g_size);
    make_file(P, 0, 0, 'x');
    CHECK("another kind of file", !campaign_read(P, &c));
    remove(P);
    CHECK("no file", !campaign_read(P, &c));
    return g_failed;
}
