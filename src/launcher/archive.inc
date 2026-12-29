/* archive.inc - EE+ 3.11: one file out of the game's Data\data.ssa (the Python tools' src/ssa.py reads the same).
 *
 * Layout: "rass", version 1, 0, the size of the directory; then for each file the length of its name, the name (with
 * its zero), the first and the last byte of its data and its size. Data that starts with "PK01" has the unpacked size
 * and four zero bytes next, then a PKWARE DCL "implode" stream (third_party/blast.c unpacks it).
 * Every number is checked against the file before it is used, and nothing is written anywhere.
 */
#include "../third_party/blast.h"

#define SSA_DIR_MAX (4u << 20)              /* the game's is 160 KB */

typedef struct { const BYTE *in; DWORD in_n; BYTE *out; DWORD out_n, out_max; } SsaCopy;
static unsigned ssa_in(void *p, unsigned char **buf)
{
    SsaCopy *c = p;
    unsigned n = c->in_n;
    *buf = (unsigned char *)c->in;
    c->in_n = 0;
    return n;
}
/* cppcheck-suppress constParameterCallback ; blast.h says so */
static int ssa_out(void *p, unsigned char *buf, unsigned n)
{
    SsaCopy *c = p;
    if (n > c->out_max - c->out_n) return 1;                  /* more than the size it stated: stop */
    memcpy(c->out + c->out_n, buf, n);
    c->out_n += n;
    return 0;
}
static DWORD ssa_u32(const BYTE *p) { return p[0] | p[1] << 8 | p[2] << 16 | (DWORD)p[3] << 24; }
static int ssa_read_at(HANDLE f, DWORD at, void *b, DWORD n)
{
    LARGE_INTEGER o;
    DWORD got = 0;
    o.QuadPart = at;
    return SetFilePointerEx(f, o, NULL, FILE_BEGIN) && ReadFile(f, b, n, &got, NULL) && got == n;
}
/* the file `name` (as in the archive: db\dbbuttons.dat, any letter case), at most max bytes, or NULL */
static BYTE *ssa_file(const wchar_t *archive, const char *name, DWORD max, DWORD *size)
{
    HANDLE f = CreateFileW(archive, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    BYTE head[16], *dir = NULL, *raw = NULL, *out = NULL;
    LARGE_INTEGER fs = { { 0, 0 } };
    DWORD first = 0, n = 0, dn;
    GetFileSizeEx(f, &fs);
    if (!ssa_read_at(f, 0, head, 16) || memcmp(head, "rass\1\0\0\0\0\0\0\0", 12)) goto done;
    dn = ssa_u32(head + 12);
    if (dn > SSA_DIR_MAX || 16 + (LONGLONG)dn > fs.QuadPart || !(dir = malloc(dn + 1)) || !ssa_read_at(f, 16, dir, dn)) goto done;
    for (DWORD o = 0; o < dn; ) {
        if (dn - o < 4) goto done;
        DWORD k = ssa_u32(dir + o);
        o += 4;
        if (k < 2 || k > 260 || dn - o < k + 12 || dir[o + k - 1]) goto done;
        const BYTE *r = dir + o + k;
        DWORD a = ssa_u32(r), z = ssa_u32(r + 4), s = ssa_u32(r + 8);
        if (a < 16 + dn || (LONGLONG)a + s > fs.QuadPart || (LONGLONG)z + 1 - a != s) goto done;
        if (!_stricmp((const char *)dir + o, name)) { first = a; n = s; break; }
        o += k + 12;
    }
    if (!n || n > max || !(raw = malloc(n)) || !ssa_read_at(f, first, raw, n)) goto done;
    if (n < 14 || memcmp(raw, "PK01", 4)) { out = raw; raw = NULL; *size = n; goto done; }
    {
        SsaCopy c = { raw + 12, n - 12, NULL, 0, ssa_u32(raw + 4) };
        if (!c.out_max || c.out_max > max || !(c.out = malloc(c.out_max))) goto done;
        if (blast(ssa_in, &c, ssa_out, &c, NULL, NULL) || c.out_n != c.out_max) { free(c.out); goto done; }
        out = c.out;
        *size = c.out_n;
    }
done:
    free(raw);
    free(dir);
    CloseHandle(f);
    return out;
}
