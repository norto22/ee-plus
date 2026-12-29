/* update.inc - EE+ 3.9: the launcher looks for a newer EE+ on GitHub.
 *
 * At every start (in the background) the launcher asks GitHub for the latest release of EEP_UPDATE_REPO. If its
 * version (the release's tag, "v4.0" or "4.0") is newer than this one, the status line says so in gold; a click
 * downloads the release's "EE Plus Setup.exe" and its signature ("....exe.sig") into a new temporary folder, checks
 * them, starts Setup and closes the launcher (Setup replaces the launcher, finds every copy of the game again and
 * starts the launcher when it is done).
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

/* the value of "key":"..." after p (no escapes in the parts used) */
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
    int i = 0;
    while (*q && *q != '"' && i < n - 1) out[i++] = *q++;
    out[i] = 0;
    return q;
}

/* GitHub's answer: the release's version and the address of its Setup; 0 when one of them is not there */
static int update_release(const char *body)
{
    char tag[64] = "", dl[1024] = "";
    json_str(body, "tag_name", tag, sizeof tag);
    for (const char *p = body; (p = json_str(p, "browser_download_url", dl, sizeof dl)); ) {
        size_t l = strlen(dl);
        char low[1024];
        for (size_t i = 0; i <= l; i++) low[i] = (char)tolower((unsigned char)dl[i]);
        if (l > 4 && !strcmp(low + l - 4, ".exe") && strstr(low, "setup")) break;
        dl[0] = 0;
    }
    if (!tag[0] || strncmp(dl, "https://", 8)) return 0;
    widen(CP_UTF8, tag, g_upd_tag, 32);
    widen(CP_UTF8, dl, g_upd_url, 1024);
    return 1;
}

static DWORD WINAPI update_thread(void *arg)
{
    static const wchar_t repo[] = EEP_UPDATE_REPO;
    wchar_t url[256];
    char *body = NULL;
    DWORD n = 0;
    wfmt(url, 256, L"https://api.github.com/repos/%s/releases/latest", repo);
    if (https_get(url, &body, &n, NULL)) {      /* the release's own list of files */
        int ok = update_release(body);
        free(body);
        if (!ok) return 0;
    } else {                                    /* GitHub's hourly API limit: the release page's address names the tag */
        wchar_t loc[1024];
        wfmt(url, 256, L"https://github.com/%s/releases/latest", repo);
        if (!https_location(url, loc, 1024)) return 0;
        const wchar_t *t = wcsstr(loc, L"/releases/tag/");
        if (!t) return 0;
        wfmt(g_upd_tag, 32, L"%s", t + 14);
        wfmt(g_upd_url, 1024, L"https://github.com/%s/releases/download/%s/" EEP_W(EEP_SETUP_ASSET), repo, g_upd_tag);
        wfmt(url, 256, L"https://github.com/%s/releases/expanded_assets/%s", repo, g_upd_tag);
        if (https_get(url, &body, &n, NULL)) {  /* the release's list of files, as GitHub's page shows it */
            for (char *p = body; (p = strstr(p, "/releases/download/")); p++) {
                char *e = strchr(p, '"');
                if (!e || e - p > 600) continue;
                char low[640];
                int l = (int)(e - p);
                for (int i = 0; i < l; i++) low[i] = (char)tolower((unsigned char)p[i]);
                low[l] = 0;
                if (l > 4 && !strcmp(low + l - 4, ".exe") && strstr(low, "setup")) {
                    char *h = p;
                    while (h > body && h[-1] != '"') h--;           /* the whole href: /owner/name/releases/download/... */
                    char full[1024];
                    snprintf(full, sizeof full, "https://github.com%.*s", (int)(e - h), h);
                    if (h[0] == '/') widen(CP_UTF8, full, g_upd_url, 1024);
                    break;
                }
            }
            free(body);
        }
    }
    if (!newer(g_upd_tag, EEP_W(EEP_VERSION))) return 0;
    InterlockedExchange(&g_update, 1);          /* the window may not be there yet: it looks too once it is */
    MemoryBarrier();
    if (g_wnd) PostMessageW(g_wnd, WM_EEP_UPDATE, 0, 0);
    return 0;
}

static int g_update_click(void) { return g_update == 1 || g_update == 3; }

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

static void update_status(void)
{
    if (g_repair) return;                       /* a repair comes first; the footer then has the update (button 6) */
    const wchar_t *v = g_upd_tag[0] == L'v' || g_upd_tag[0] == L'V' ? g_upd_tag + 1 : g_upd_tag;
    if (g_update == 1) wfmt(g_status, 256, EEP_W(EEP_NAME) L" %s is out: click here to update", v);
    else if (g_update == 2) {
        LONG p = g_upd_pct;
        if (p >= 0) wfmt(g_status, 256, L"Downloading " EEP_W(EEP_NAME) L" %s...  %ld%%", v, (long)p);
        else wfmt(g_status, 256, L"Downloading " EEP_W(EEP_NAME) L" %s...", v);
    } else if (g_update == 3) wfmt(g_status, 256, g_upd_bad ? L"The download is not a genuine " EEP_W(EEP_NAME) L" Setup and was deleted: click to try again" :
                                    L"The download did not work: click here to try again");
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
    if (g_update == 3) KillTimer(h, 77);
    update_status();
    InvalidateRect(h, NULL, FALSE);
}
