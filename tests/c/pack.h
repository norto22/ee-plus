/* makes a small archive like the game's Data\data.ssa, and packs text the simplest way the format allows (only
   single bytes, no repeats) */
typedef struct { BYTE b[400000]; DWORD n; int bit; } Pack;
static void pack_bits(Pack *p, unsigned v, int n)
{
    for (int i = 0; i < n; i++) {
        if (!p->bit) p->b[p->n++] = 0;
        p->b[p->n - 1] |= (BYTE)((v >> i & 1) << p->bit);
        p->bit = (p->bit + 1) & 7;
    }
}
static void put32(BYTE *b, DWORD v) { memcpy(b, &v, 4); }
/* the packed file: "PK01", the size it states, the stream */
static void pack(Pack *p, const BYTE *d, DWORD n, DWORD stated)
{
    memset(p, 0, sizeof *p);
    memcpy(p->b, "PK01", 4); put32(p->b + 4, stated);
    p->b[12] = 0; p->b[13] = 4; p->n = 14;
    for (DWORD i = 0; i < n; i++) { pack_bits(p, 0, 1); pack_bits(p, d[i], 8); }
    pack_bits(p, 1, 1); pack_bits(p, 0, 7); pack_bits(p, 255, 8);          /* the end */
}
/* an archive of one file; returns its size. The directory is at 16, its one entry's numbers at 16 + 4 + name + 1 */
static DWORD archive(BYTE *o, const char *name, const BYTE *d, DWORD n)
{
    DWORD k = (DWORD)strlen(name) + 1, dir = 4 + k + 12, at = 16 + dir;
    memcpy(o, "rass\1\0\0\0\0\0\0\0", 12); put32(o + 12, dir);
    put32(o + 16, k); memcpy(o + 20, name, k);
    put32(o + 20 + k, at); put32(o + 24 + k, at + n - 1); put32(o + 28 + k, n);
    memcpy(o + at, d, n);
    return at + n;
}
static int file_put(const wchar_t *p, const void *d, DWORD n)
{
    FILE *f = _wfopen(p, L"wb");
    if (!f) return 0;
    size_t w = fwrite(d, 1, n, f);
    fclose(f);
    return w == n;
}
