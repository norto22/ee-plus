/* update.inc - EE+ 3.9: the launcher looks for a newer EE+ on GitHub.
 *
 * At every start (in the background), and on "Check for updates", the launcher asks GitHub for the latest release of
 * EEP_UPDATE_REPO. If its version (the release's tag, "v4.0" or "4.0") is newer than this one and its own list of files
 * names both "EE Plus Setup.exe" and its signature ("....exe.sig"), the footer has an Update button. One click (3.13.1)
 * shows the version, size, date and notes (update_window.inc) and downloads the two into a new temporary folder, checks
 * them, starts Setup and closes the launcher (Setup replaces the launcher, finds every copy of the game again and
 * starts the launcher when it is done). An address is never guessed: when no list can be read, nothing is offered.
 * 3.11: only a Setup signed with the release key runs (update_allow; tools/release/sign_setup.py signs). [Update]
 * Check=0 turns the check off; a program built with EEP_UPDATE_ON 0 never looks. Nothing is sent but the request
 * itself, without a login: GitHub only answers it when the repository is public.
 */
#include <winhttp.h>
#include <bcrypt.h>
#include "update_key.h"

#ifndef EEP_UPDATE_ON
#define EEP_UPDATE_ON 1
#endif
#define EEP_UPDATE_REPO L"norto22/ee-plus"
#define UPD_TEMP EEP_W(EEP_FILE_NAME) L" Update "        /* the start of the temporary folder's name */

#define WM_EEP_UPDATE (WM_APP + 7)

static volatile LONG g_update;            /* 0 nothing, 1 a newer version, 2 downloading, 3 failed */
static wchar_t g_upd_tag[32], g_upd_url[1024];     /* the version offered, and the address of its Setup */
static volatile LONG g_upd_pct = -1;
static int g_upd_bad;                     /* the download was refused (update_allow) */
/* what the last look found: a Setup to install, a newer version without one, no newer version, no answer */
enum { LOOK_NONE, LOOK_READY, LOOK_NOT_READY, LOOK_SAME, LOOK_NO_ANSWER };
static volatile LONG g_upd_look, g_checking;
static int g_upd_asked;                   /* the player asked for this look */
#define NOTES_MAX 65536                   /* the release's notes: at most 64 KB are read */
static wchar_t g_upd_notes[NOTES_MAX], g_upd_date[11];
static unsigned long long g_upd_size;     /* of Setup, in bytes; 0: not known */
/* the two requests go through these, so the tests can answer them */
#ifndef UPD_GET
#define UPD_GET(url, out, n) https_get(url, out, n, NULL)
#define UPD_LOCATION https_location
#endif

/* one HTTPS GET (follows GitHub's redirects to its download host); into *out (malloc), or to a file */
static int https_get(const wchar_t *url, char **out, DWORD *outn, HANDLE file)
{
    int ok = 0;
    URL_COMPONENTS uc;
    wchar_t host[256], upath[2048];
    memset(&uc, 0, sizeof uc);
    uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = upath; uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) return 0;
    HINTERNET s = WinHttpOpen(EEP_W(EEP_LAUNCHER_AGENT) EEP_W(EEP_VERSION), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
    if (!s) s = WinHttpOpen(EEP_W(EEP_LAUNCHER_AGENT) EEP_W(EEP_VERSION), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
    if (!s) return 0;
    WinHttpSetTimeouts(s, 8000, 8000, 15000, 30000);
    HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0);
    HINTERNET r = NULL;
    if (c) r = WinHttpOpenRequest(c, L"GET", upath, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (r && WinHttpSendRequest(r, L"Accept: application/vnd.github+json, application/octet-stream\r\n", (DWORD)-1, NULL, 0, 0, 0) &&
        WinHttpReceiveResponse(r, NULL)) {
        DWORD code = 0, sz = sizeof code, total = 0, len = 0, lsz = sizeof len;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &sz, NULL);
        WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, NULL, &len, &lsz, NULL);
        if (code == 200) {
            char *buf = NULL;
            DWORD cap = 0, avail;
            ok = 1;
            while (WinHttpQueryDataAvailable(r, &avail) && avail) {
                char tmp[65536];
                DWORD got = 0;
                if (avail > sizeof tmp) avail = sizeof tmp;
                if (!WinHttpReadData(r, tmp, avail, &got) || !got) { ok = 0; break; }
                if (file) {
                    DWORD w = 0;
                    if (!WriteFile(file, tmp, got, &w, NULL) || w != got) { ok = 0; break; }
                    if (len) InterlockedExchange(&g_upd_pct, (LONG)((total + got) * 100.0 / len));
                } else {
                    if (total + got + 1 > cap) {
                        cap = (total + got + 1) * 2;
                        if (cap > (8u << 20)) { ok = 0; break; }
                        char *nb = realloc(buf, cap);
                        if (!nb) { ok = 0; break; }
                        buf = nb;
                    }
                    memcpy(buf + total, tmp, got);
                }
                total += got;
            }
            if (!file) {
                if (ok && buf) { buf[total] = 0; *out = buf; *outn = total; } else { free(buf); ok = 0; }
            } else if (len && total != len) ok = 0;
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}

/* where https://github.com/<repo>/releases/latest points (no redirects followed): its Location header.
   GitHub's web pages have no hourly limit per address, unlike its API */
static int https_location(const wchar_t *url, wchar_t *loc, DWORD n)
{
    int ok = 0;
    URL_COMPONENTS uc;
    wchar_t host[256], upath[2048];
    memset(&uc, 0, sizeof uc);
    uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = upath; uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) return 0;
    HINTERNET s = WinHttpOpen(EEP_W(EEP_LAUNCHER_AGENT) EEP_W(EEP_VERSION), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
    if (!s) s = WinHttpOpen(EEP_W(EEP_LAUNCHER_AGENT) EEP_W(EEP_VERSION), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
    if (!s) return 0;
    WinHttpSetTimeouts(s, 8000, 8000, 15000, 15000);
    HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0), r = NULL;
    if (c) r = WinHttpOpenRequest(c, L"HEAD", upath, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    DWORD off = WINHTTP_DISABLE_REDIRECTS;
    if (r) WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
    if (r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(r, NULL)) {
        DWORD code = 0, sz = sizeof code, ln = n * sizeof(wchar_t);
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &sz, NULL);
        ok = code >= 300 && code < 400 && WinHttpQueryHeaders(r, WINHTTP_QUERY_LOCATION, NULL, loc, &ln, NULL);
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}

/* "v4.0.1" -> 4, 0, 1; 1 if a is newer than b */
static int newer(const wchar_t *a, const wchar_t *b)
{
    while (*a && !iswdigit(*a)) a++;
    while (*b && !iswdigit(*b)) b++;
    for (int i = 0; i < 4; i++) {
        long x = wcstol(a, (wchar_t **)&a, 10), y = wcstol(b, (wchar_t **)&b, 10);
        if (x != y) return x > y;
        if (*a == L'.') a++;
        if (*b == L'.') b++;
        if (!iswdigit(*a) && !iswdigit(*b)) return 0;
    }
    return 0;
}

/* four hex digits, or -1 */
static long hex4(const char *p)
{
    long v = 0;
    for (int i = 0; i < 4; i++) {
        int c = (unsigned char)p[i];
        int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
        if (d < 0) return -1;
        v = v * 16 + d;
    }
    return v;
}
/* one character of a JSON text at *q, as UTF-8 into c (0 to 4 bytes: the ones a plain text has no use for are left out) */
static int json_char(const char **q, char c[4])
{
    const char *p = *q;
    long u = (unsigned char)*p++;
    if (u == '\\' && *p) {
        char e = *p++;
        u = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'b' || e == 'f' || e == 'r' ? 0 : (unsigned char)e;
        if (e == 'u') {
            u = hex4(p);
            if (u < 0) { *q = p; return 0; }
            p += 4;
            if (u >= 0xd800 && u < 0xe000) {                  /* two halves of one character */
                long low = u < 0xdc00 && p[0] == '\\' && p[1] == 'u' ? hex4(p + 2) : -1;
                if (low >= 0xdc00 && low < 0xe000) { u = 0x10000 + ((u - 0xd800) << 10) + (low - 0xdc00); p += 6; }
                else u = 0xfffd;
            }
        }
        *q = p;
        if (u < 32 && u != '\n' && u != '\t') return 0;
        if (u < 0x80) { c[0] = (char)u; return 1; }
        int n = u < 0x800 ? 2 : u < 0x10000 ? 3 : 4;
        for (int i = n - 1; i > 0; i--, u >>= 6) c[i] = (char)(0x80 | (u & 63));
        c[0] = (char)((0xff00 >> n & 0xff) | u);
        return n;
    }
    *q = p;
    if (u < 32) return 0;
    c[0] = (char)u;                                           /* UTF-8 as it is */
    return 1;
}
/* the value of "key":"..." after p, escapes decoded, cut to n bytes between two characters; where it ends, or NULL */
static const char *json_str(const char *p, const char *key, char *out, int n)
{
    char k[64];
    snprintf(k, sizeof k, "\"%s\"", key);
    const char *q = strstr(p, k);
    if (!q) return NULL;
    q += strlen(k);
    while (*q == ' ' || *q == ':') q++;
    if (*q != '"') return NULL;
    q++;
    int i = 0, full = 0;
    while (*q && *q != '"') {
        char c[4];
        int l = json_char(&q, c);
        if (!full && i + l < n) { memcpy(out + i, c, (size_t)l); i += l; }
        else if (l) full = 1;
    }
    if (full) {                                               /* the cut may be inside a character of UTF-8 */
        int lead = i;
        while (lead > 0 && (out[lead - 1] & 0xc0) == 0x80) lead--;
        if (lead > 0 && (unsigned char)out[lead - 1] >= 0xc0) {
            unsigned char b = (unsigned char)out[lead - 1];
            if (i - lead + 1 < (b >= 0xf0 ? 4 : b >= 0xe0 ? 3 : 2)) i = lead - 1;
        }
    }
    out[i] = 0;
    return q;
}

/* "Setup" and ".exe" in the address of a file, whatever the letter case */
static int is_setup(const char *url)
{
    char low[1024];
    size_t l = strlen(url);
    if (l < 4 || l >= sizeof low) return 0;
    for (size_t i = 0; i <= l; i++) low[i] = (char)tolower((unsigned char)url[i]);
    return !strcmp(low + l - 4, ".exe") && strstr(low, "setup") != NULL;
}
/* is this file, with ".sig" behind it, in the release's list too? */
static int has_signature(const char *body, const char *exe)
{
    char url[1024], sig[1030];
    snprintf(sig, sizeof sig, "%s.sig", exe);
    for (const char *p = body; (p = json_str(p, "browser_download_url", url, sizeof url)) != NULL; )
        if (!strcmp(url, sig)) return 1;
    return 0;
}

/* GitHub's answer: the release's version, and Setup's address when the release also has its signature */
static int update_release(const char *body)
{
    static char notes[NOTES_MAX];
    char tag[64] = "", exe[1024] = "", url[1024], date[32] = "";
    unsigned long long size = 0;
    if (!json_str(body, "tag_name", tag, sizeof tag) || !tag[0]) return LOOK_NO_ANSWER;
    widen(CP_UTF8, tag, g_upd_tag, 32);
    for (const char *p = body, *next; (next = json_str(p, "browser_download_url", url, sizeof url)) != NULL; p = next) {
        if (!is_setup(url)) continue;
        strcpy(exe, url);
        for (const char *s = p; (s = strstr(s, "\"size\":")) != NULL && s < next; s += 7) size = strtoull(s + 7, NULL, 10);
        break;
    }
    if (strncmp(exe, "https://", 8) || !has_signature(body, exe)) return LOOK_NOT_READY;
    widen(CP_UTF8, exe, g_upd_url, 1024);
    g_upd_size = size;
    if (json_str(body, "published_at", date, sizeof date)) widen(CP_UTF8, date, g_upd_date, 11);
    if (json_str(body, "body", notes, sizeof notes) && !MultiByteToWideChar(CP_UTF8, 0, notes, -1, g_upd_notes, NOTES_MAX)) g_upd_notes[0] = 0;
    return LOOK_READY;
}

/* the address of the file in the list of a release's page whose name fits, or "" */
static void page_file(const char *body, int (*fits)(const char *, const char *), const char *what, char *out, int n)
{
    out[0] = 0;
    for (const char *p = body; (p = strstr(p, "/releases/download/")) != NULL; p++) {
        const char *h = p, *e = strchr(p, '"');
        while (h > body && h[-1] != '"') h--;               /* the whole href: /owner/name/releases/download/... */
        if (!e || h[0] != '/' || e - h >= n - 20) continue;
        char url[1024];
        snprintf(url, sizeof url, "https://github.com%.*s", (int)(e - h), h);
        if (fits(url, what)) { snprintf(out, n, "%s", url); return; }
    }
}
static int fits_setup(const char *url, const char *unused) { return is_setup(url); }
static int fits_whole(const char *url, const char *want) { return !strcmp(url, want); }

/* GitHub's page of the release's files, when the API does not answer (its hourly limit) */
static int update_page(const char *body)
{
    char exe[1024], want[1030], sig[1040];
    page_file(body, fits_setup, NULL, exe, sizeof exe);
    snprintf(want, sizeof want, "%s.sig", exe);
    page_file(body, fits_whole, want, sig, sizeof sig);
    if (!exe[0] || !sig[0]) return LOOK_NOT_READY;
    widen(CP_UTF8, exe, g_upd_url, 1024);
    return LOOK_READY;
}

static int update_look(void)
{
    static const wchar_t repo[] = EEP_UPDATE_REPO;
    wchar_t url[256], loc[1024];
    char *body = NULL;
    DWORD n = 0;
    g_upd_url[0] = 0; g_upd_notes[0] = 0; g_upd_date[0] = 0; g_upd_size = 0;
    wfmt(url, 256, L"https://api.github.com/repos/%s/releases/latest", repo);
    if (UPD_GET(url, &body, &n)) {
        int r = update_release(body);
        free(body);
        if (r != LOOK_NO_ANSWER) return newer(g_upd_tag, EEP_W(EEP_VERSION)) ? r : LOOK_SAME;
    }
    /* the release page's address names the tag, and its list of files says what is there */
    wfmt(url, 256, L"https://github.com/%s/releases/latest", repo);
    if (!UPD_LOCATION(url, loc, 1024)) return LOOK_NO_ANSWER;
    const wchar_t *t = wcsstr(loc, L"/releases/tag/");
    if (!t || !wcspbrk(t + 14, L"0123456789")) return LOOK_NO_ANSWER;
    wfmt(g_upd_tag, 32, L"%s", t + 14);
    if (!newer(g_upd_tag, EEP_W(EEP_VERSION))) return LOOK_SAME;
    wfmt(url, 256, L"https://github.com/%s/releases/expanded_assets/%s", repo, g_upd_tag);
    if (!UPD_GET(url, &body, &n)) return LOOK_NO_ANSWER;
    int r = update_page(body);
    free(body);
    return r;
}

static DWORD WINAPI update_thread(void *unused)
{
    int r = update_look();
    InterlockedExchange(&g_upd_look, r);
    if (r == LOOK_READY) InterlockedExchange(&g_update, 1);   /* the window may not be there yet: it looks too once it is */
    InterlockedExchange(&g_checking, 0);
    MemoryBarrier();
    if (g_wnd) PostMessageW(g_wnd, WM_EEP_UPDATE, 0, 0);
    return 0;
}

static void up_open(void);                 /* update_window.inc */

static int g_update_click(void) { return g_update == 1 || g_update == 3; }
static int update_there(void) { return g_update != 0; }
/* does a click on the status line repair? Not while an update downloads or failed: the line then speaks of that */
static int repair_first(void) { return g_repair && g_update < 2; }

/* the folders of earlier downloads, whole or not, and what the launcher before 3.11 left in the temporary folder */
static void update_cleanup(void)
{
    wchar_t tmp[MAX_PATH], q[MAX_PATH], f[2 * MAX_PATH];
    if (!GetTempPathW(MAX_PATH, tmp)) return;
    WIN32_FIND_DATAW fd, fe;
    wfmt(q, MAX_PATH, L"%s" UPD_TEMP L"*", tmp);
    HANDLE h = FindFirstFileW(q, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
            wfmt(q, MAX_PATH, L"%s%s\\*", tmp, fd.cFileName);
            HANDLE e = FindFirstFileW(q, &fe);
            if (e != INVALID_HANDLE_VALUE) {
                do if (!(fe.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    wfmt(f, 2 * MAX_PATH, L"%s%s\\%s", tmp, fd.cFileName, fe.cFileName);
                    DeleteFileW(f);
                } while (FindNextFileW(e, &fe));
                FindClose(e);
            }
            wfmt(q, MAX_PATH, L"%s%s", tmp, fd.cFileName);
            RemoveDirectoryW(q);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    wfmt(q, MAX_PATH, L"%s" EEP_W(EEP_FILE_NAME) L" Setup *.exe", tmp);
    h = FindFirstFileW(q, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do { wfmt(f, 2 * MAX_PATH, L"%s%s", tmp, fd.cFileName); DeleteFileW(f); } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void update_check(void)
{
    if (!EEP_UPDATE_ON || !ini_int(L"Update", L"Check", 1) || g_from_game) return;
    update_cleanup();
    g_checking = 1;
    HANDLE t = CreateThread(NULL, 0, update_thread, NULL, 0, NULL);
    if (t) CloseHandle(t);
}

/* ---- may this downloaded Setup run? */
enum { UPD_OK, UPD_NO_FILE, UPD_NO_SIGNATURE, UPD_WRONG_VERSION, UPD_NOT_NEWER, UPD_WRONG_FILE, UPD_WRONG_SIGNATURE };

static int hex_bytes(const char *s, BYTE *out, int n)
{
    for (int i = 0; i < 2 * n; i++) {
        int c = s[i], v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0) return 0;
        out[i / 2] = (BYTE)(i & 1 ? out[i / 2] | v : v << 4);
    }
    return s[2 * n] == 0;
}
/* SHA-256 of a text (f NULL) or of an open file from its start */
static int sha256(HANDLE f, const void *text, DWORD n, BYTE out[32])
{
    BCRYPT_ALG_HANDLE a = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    int ok = 0;
    if (!BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, NULL, 0) && !BCryptCreateHash(a, &h, NULL, 0, NULL, 0, 0)) {
        if (!f) ok = !BCryptHashData(h, (PUCHAR)text, n, 0);
        else if (!SetFilePointer(f, 0, NULL, FILE_BEGIN)) {
            static BYTE b[65536];
            DWORD got = 0;
            while ((ok = ReadFile(f, b, sizeof b, &got, NULL)) && got) if (BCryptHashData(h, b, got, 0)) { ok = 0; break; }
        }
        ok = ok && !BCryptFinishHash(h, out, 32, 0);
    }
    if (h) BCryptDestroyHash(h);
    if (a) BCryptCloseAlgorithmProvider(a, 0);
    return ok;
}
/* ECDSA P-256: key and signature are the two 32-byte numbers each */
static int signature_ok(const BYTE key[64], const BYTE hash[32], const BYTE sig[64])
{
    struct { BCRYPT_ECCKEY_BLOB h; BYTE xy[64]; } blob = { { BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32 }, { 0 } };
    BCRYPT_ALG_HANDLE a = NULL;
    BCRYPT_KEY_HANDLE k = NULL;
    memcpy(blob.xy, key, 64);
    int ok = !BCryptOpenAlgorithmProvider(&a, BCRYPT_ECDSA_P256_ALGORITHM, NULL, 0) &&
             !BCryptImportKeyPair(a, NULL, BCRYPT_ECCPUBLIC_BLOB, &k, (PUCHAR)&blob, sizeof blob, 0) &&
             !BCryptVerifySignature(k, NULL, (PUCHAR)hash, 32, (PUCHAR)sig, 64, 0);
    if (k) BCryptDestroyKey(k);
    if (a) BCryptCloseAlgorithmProvider(a, 0);
    return ok;
}
/* the one place that decides whether a downloaded Setup may run. sig: the text of the .sig file, three lines
   "version=3.12.0", "sha256=<64 hex digits>", "signature=<128 hex digits>"; signed is the text in `msg` below.
   offered: the version the release calls itself; have: the version that runs now. UPD_OK leaves the file open in
   *held, against writing, renaming and deleting: the caller closes it when Setup runs. */
static int update_allow(const wchar_t *file, const char *sig, const BYTE key[64], const wchar_t *offered, const wchar_t *have, HANDLE *held)
{
    char ver[24], sha[65], sg[129], msg[160];
    BYTE want[32], is[32], sb[64], mh[32];
    int end = 0, dots = 0;
    *held = INVALID_HANDLE_VALUE;
    if (!sig || sscanf(sig, "version=%23[0-9.] sha256=%64[0-9a-f] signature=%128[0-9a-f] %n", ver, sha, sg, &end) != 3 || sig[end] ||
        !hex_bytes(sha, want, 32) || !hex_bytes(sg, sb, 64)) return UPD_NO_SIGNATURE;
    snprintf(msg, sizeof msg, EEP_FILE_NAME " Setup\nversion=%s\nsha256=%s\n", ver, sha);
    if (!sha256(NULL, msg, (DWORD)strlen(msg), mh) || !signature_ok(key, mh, sb)) return UPD_WRONG_SIGNATURE;
    for (const char *c = ver; *c; c++) dots += *c == '.';
    wchar_t wv[24];
    widen(CP_UTF8, ver, wv, 24);
    if (dots > 3 || newer(wv, offered) || newer(offered, wv)) return UPD_WRONG_VERSION;
    if (!newer(wv, have)) return UPD_NOT_NEWER;
    HANDLE f = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return UPD_NO_FILE;
    if (!sha256(f, NULL, 0, is) || memcmp(is, want, 32)) { CloseHandle(f); return UPD_WRONG_FILE; }
    *held = f;
    return UPD_OK;
}

static wchar_t g_upd_file[MAX_PATH];
static char g_upd_sig[512];
static DWORD WINAPI download_thread(void *arg)
{
    wchar_t tmp[MAX_PATH], url[1100];
    char *sig = NULL;
    DWORD n = 0;
    int ok = 0;
    g_upd_sig[0] = 0;
    GetTempPathW(MAX_PATH, tmp);
    /* its own new folder: nothing else lies next to the program that Windows starts */
    wfmt(g_upd_file, MAX_PATH, L"%s" UPD_TEMP L"%lu-%lu", tmp, GetCurrentProcessId(), GetTickCount());
    wfmt(url, 1100, L"%s.sig", g_upd_url);
    if (https_get(url, &sig, &n, NULL) && n < sizeof g_upd_sig && CreateDirectoryW(g_upd_file, NULL)) {
        memcpy(g_upd_sig, sig, n + 1);
        size_t l = wcslen(g_upd_file);
        wfmt(g_upd_file + l, MAX_PATH - l, L"\\" EEP_W(EEP_FILE_NAME) L" Setup.exe");
        HANDLE f = CreateFileW(g_upd_file, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        ok = f != INVALID_HANDLE_VALUE && https_get(g_upd_url, NULL, NULL, f);
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    }
    free(sig);
    if (!ok) update_cleanup();
    InterlockedExchange(&g_update, ok ? 4 : 3);
    PostMessageW(g_wnd, WM_EEP_UPDATE, 0, 0);
    return 0;
}

/* the version offered, without the tag's "v" */
static const wchar_t *update_version(void) { return g_upd_tag[0] == L'v' || g_upd_tag[0] == L'V' ? g_upd_tag + 1 : g_upd_tag; }

/* what there is to say about updates, or "" */
static void update_line(wchar_t *out, int n)
{
    const wchar_t *v = update_version();
    out[0] = 0;
    if (g_update == 1 && g_repair) wfmt(out, n, L"A repair is due: the update does that too. Click here to only repair.");
    else if (g_update == 1) wfmt(out, n, EEP_W(EEP_NAME) L" %s is out: click here to update", v);
    else if (g_update == 2) {
        LONG p = g_upd_pct;
        if (p >= 0) wfmt(out, n, L"Downloading " EEP_W(EEP_NAME) L" %s...  %ld%%", v, (long)p);
        else wfmt(out, n, L"Downloading " EEP_W(EEP_NAME) L" %s...", v);
    } else if (g_update == 3) wfmt(out, n, g_upd_bad ? L"The download is not a genuine " EEP_W(EEP_NAME) L" Setup and was deleted: click to try again" :
                                   L"The download did not work: click here to try again");
    else if (g_checking) wfmt(out, n, L"Checking for updates...");
    else if (g_upd_look == LOOK_NOT_READY) wfmt(out, n, EEP_W(EEP_NAME) L" %s is announced, but its Setup is not ready yet", v);
    else if (g_upd_look == LOOK_NO_ANSWER) wfmt(out, n, L"Could not check for updates: GitHub did not answer");
    else if (g_upd_look == LOOK_SAME && g_upd_asked) wfmt(out, n, L"You have the newest " EEP_W(EEP_NAME) L" (" EEP_W(EEP_VERSION) L")");
}
/* the footer's button, once there is an update */
static void update_button(wchar_t *out, int n)
{
    LONG p = g_upd_pct;
    if (g_update == 1) wfmt(out, n, L"Update to %s", update_version());
    else if (g_update == 3) wfmt(out, n, L"Try again");
    else if (p >= 0) wfmt(out, n, L"Updating: %ld%%", (long)p);
    else wfmt(out, n, L"Updating...");
}
static void update_status(void)
{
    wchar_t line[256];
    if (g_repair && !g_update) return;          /* a repair is news; that there is no update is not */
    update_line(line, 256);
    /* a look of its own does not take the place of other news */
    if (line[0] && (g_update || g_checking || g_upd_asked || !g_status[0])) wcscpy(g_status, line);
}

/* "Check for updates": asks GitHub now, also with Check=0 */
static void update_ask(void)
{
    if (!EEP_UPDATE_ON || InterlockedExchange(&g_checking, 1)) return;
    g_upd_asked = 1;
    InterlockedExchange(&g_upd_look, LOOK_NONE);
    update_status();
    HANDLE t = CreateThread(NULL, 0, update_thread, NULL, 0, NULL);
    if (t) CloseHandle(t); else InterlockedExchange(&g_checking, 0);
}

static void update_now(HWND h)
{
    if (!g_update_click()) return;
    g_upd_bad = 0;
    InterlockedExchange(&g_update, 2);
    InterlockedExchange(&g_upd_pct, -1);
    update_status();
    SetTimer(h, 77, 300, NULL);
    HANDLE t = CreateThread(NULL, 0, download_thread, NULL, 0, NULL);
    if (t) CloseHandle(t); else { InterlockedExchange(&g_update, 3); update_status(); }
    InvalidateRect(h, NULL, FALSE);
}

/* the window's message: the check found a version, or the download ended */
static void update_message(HWND h)
{
    if (g_waiting) { SetTimer(h, 78, 500, NULL); return; }     /* a repair is running: look again soon */
    KillTimer(h, 78);
    if (g_update == 4) {                        /* start Setup and make way for it */
        HANDLE held;
        KillTimer(h, 77);
        int r = update_allow(g_upd_file, g_upd_sig, update_key, g_upd_tag, EEP_W(EEP_VERSION), &held);
        if (r == UPD_OK) {
            save_state();                       /* what was changed in this window is kept (it says so itself when it can't) */
            HINSTANCE started = ShellExecuteW(h, L"open", g_upd_file, NULL, NULL, SW_SHOWNORMAL);
            CloseHandle(held);
            if ((INT_PTR)started > 32) { DestroyWindow(h); return; }
        } else g_upd_bad = r != UPD_NO_FILE;
        update_cleanup();
        InterlockedExchange(&g_update, 3);
    }
    if (g_update == 1 && g_upd_asked && !g_page) { g_upd_asked = 0; up_open(); }     /* the player is waiting for it */
    if (g_update == 3) KillTimer(h, 77);
    update_status();
    InvalidateRect(h, NULL, FALSE);
}
