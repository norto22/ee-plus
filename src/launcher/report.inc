/* ------------------------------------------------------------------ 3.6: the problem report */
/* "Report a problem" (top right) writes one text file to the Desktop that can be attached to a message:
   what the PC and the game are, the settings, how the last game ended and the end of the logs
   (eeplus_renderer.log; NeoEE: dreXmod's log). report_clean goes over the finished text, whatever part it came
   from: names of the PC and its user, players' names, chat, internet addresses, other programs and the game's
   folder are replaced by <user>, <pc>, <player> and so on. Nothing is sent anywhere: the file is only saved and shown in File Explorer.
   The game writes EEPlus-backup\session.txt when it starts and removes it when it closes normally, so a
   file left over means the last game crashed or was ended in Task Manager: the link then shows in gold. */
static char g_last_session[512];

static void last_session_check(void)
{
    wchar_t p[MAX_PATH];
    path(p, EEP_W(EEP_BACKUP_DIR) L"\\session.txt");
    FILE *f = _wfopen(p, L"rb");
    if (!f) return;
    size_t n = fread(g_last_session, 1, sizeof g_last_session - 1, f);
    fclose(f);
    if (!n) return;                                             /* emptied, or made by grant_args */
    g_last_session[n] = 0;
    DWORD pid = 0;
    sscanf(g_last_session, "running %lu", &pid);
    if (pid && pid == g_game_pid) return;                       /* the game that opened us */
    HANDLE h = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : NULL;
    if (h) {
        DWORD code = 0;
        int alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
        CloseHandle(h);
        if (alive) return;                                       /* still running */
    }
    g_last_bad = 1;
    wfmt(g_status, 256, L"%s - \"Report a problem\" (top right) makes a report to send.",
               strstr(g_last_session, "crashed") ? L"The last game crashed" : strstr(g_last_session, "no pictures") ?
               L"The last game stopped drawing" : L"The last game did not close normally");
}

typedef struct { char *p; size_t n, cap; } Buf;
static void bput(Buf *b, const char *s, size_t n)
{
    if (b->n + n + 1 > b->cap) {
        size_t c = (b->cap + n + 1) * 2;
        char *q = realloc(b->p, c);
        if (!q) return;
        b->p = q; b->cap = c;
    }
    memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = 0;
}
static void bprintf(Buf *b, const char *fmt, ...)
{
    char t[2048];
    va_list a;
    va_start(a, fmt);
    int n = vsnprintf(t, sizeof t, fmt, a);
    va_end(a);
    if (n > 0) bput(b, t, (size_t)n < sizeof t ? (size_t)n : sizeof t - 1);
}
static void utf8(const wchar_t *w, char *o, int n) { WideCharToMultiByte(CP_UTF8, 0, w, -1, o, n, NULL, NULL); }

/* the last lines of a text file (lines of 1 KB at most); "only" keeps the lines containing it */
static void put_tail(Buf *b, const wchar_t *file, int lines, const char *only)
{
    FILE *f = _wfopen(file, L"rb");
    if (!f) { bprintf(b, "(not found)\r\n"); return; }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    long from = size > 600000 ? size - 600000 : 0;
    fseek(f, from, SEEK_SET);
    char *t = malloc((size_t)(size - from) + 1);
    if (!t) { fclose(f); return; }
    size_t n = fread(t, 1, (size_t)(size - from), f);
    fclose(f);
    t[n] = 0;
    for (size_t i = 0; i < n; i++) if (!t[i]) t[i] = ' ';
    size_t *st = malloc(sizeof(size_t) * (size_t)lines), *ln = malloc(sizeof(size_t) * (size_t)lines);
    int k = 0;                                   /* a ring of the last matching lines */
    long total = 0;
    size_t i = 0;
    if (from) { while (i < n && t[i] != '\n') i++; i++; }          /* the rest of a line would hide what it is about */
    while (i < n && st && ln) {
        size_t e = i;
        while (e < n && t[e] != '\n') e++;
        size_t len = e - i;
        while (len && t[i + len - 1] == '\r') len--;
        int keep = 1;
        if (only) { char c = t[i + len]; t[i + len] = 0; keep = strstr(t + i, only) != NULL; t[i + len] = c; }
        if (keep) { st[k] = i; ln[k] = len; k = (k + 1) % lines; total++; }
        i = e + 1;
    }
    if (!total) bprintf(b, "(nothing)\r\n");
    int cnt = total < lines ? (int)total : lines, first = total < lines ? 0 : k;
    for (int q = 0; q < cnt && st && ln; q++) {
        int r = (first + q) % lines;
        bput(b, t + st[r], ln[r] > 1024 ? 1024 : ln[r]);
        bput(b, "\r\n", 2);
    }
    free(st); free(ln); free(t);
}

static int wordc(int c) { return isalnum(c & 255) || c == '_' || (c & 128); }
/* a word out of the text (any letter case); one of one or two letters only where it stands alone */
static void scrub(Buf *b, const char *word, const char *with)
{
    size_t wl = strlen(word), hl = strlen(with);
    if (!wl || !b->p) return;
    Buf o = { 0 };
    for (size_t i = 0; i < b->n;) {
        int is = i + wl <= b->n && !_strnicmp(b->p + i, word, wl);
        if (is && wl < 3) is = !(i && wordc(b->p[i - 1])) && !(i + wl < b->n && wordc(b->p[i + wl]));
        if (is) { bput(&o, with, hl); i += wl; }
        else { bput(&o, b->p + i, 1); i++; }
    }
    free(b->p);
    *b = o;
}
/* the same in both code pages the logs use */
static void scrub_w(Buf *b, const wchar_t *word, const char *with)
{
    char t[1024];
    utf8(word, t, sizeof t); scrub(b, t, with);
    if (WideCharToMultiByte(CP_ACP, 0, word, -1, t, sizeof t, NULL, NULL)) scrub(b, t, with);
}

/* how many characters at p are an internet address: 1.2.3.4, fe80::1, http://..., name@example.org; 0 = none.
   before: the character in front of p */
static size_t address_at(const char *p, const char *end, char before)
{
    const char *q = p;
    if (isdigit(before & 255) || before == '.') return 0;
    int dots = 0, digits = 0;
    for (; q < end && (isdigit(*q & 255) || (*q == '.' && digits && dots < 3)); q++) {
        if (*q == '.') { dots++; digits = 0; } else if (++digits > 3) break;
    }
    if (dots == 3 && digits && digits <= 3) return (size_t)(q - p);
    if (wordc(before)) return 0;
    int colons = 0, twice = 0, hex = 0;
    for (q = p; q < end && (isxdigit(*q & 255) || *q == ':' || (*q == '.' && colons)); q++) {
        if (*q != ':') { hex++; continue; }
        colons++;
        if (q > p && q[-1] == ':') twice = 1;
    }
    if (hex && ((twice && colons >= 2) || colons >= 5)) {
        if (q < end && *q == '%') while (q < end && !isspace(*q & 255) && *q != ']') q++;
        return (size_t)(q - p);
    }
    size_t left = (size_t)(end - p);
    if ((left > 7 && !_strnicmp(p, "http://", 7)) || (left > 8 && !_strnicmp(p, "https://", 8))) {
        for (q = p; q < end && !isspace(*q & 255) && *q != '"' && *q != ')'; q++) ;
        return (size_t)(q - p);
    }
    for (q = p; q < end && (wordc(*q) || strchr(".+-", *q)); q++) ;
    if (q > p && q + 1 < end && *q == '@' && isalnum(q[1] & 255)) {
        const char *at = q;
        for (q++; q < end && (wordc(*q) || strchr(".-", *q)); q++) ;
        if (memchr(at, '.', (size_t)(q - at))) return (size_t)(q - p);
    }
    return 0;
}

/* p .. e (one line) has `word` in any letter case: where it ends, else NULL */
static const char *after(const char *p, const char *e, const char *word)
{
    size_t n = strlen(word);
    for (; p + n <= e; p++) if (!_strnicmp(p, word, n)) return p + n;
    return NULL;
}

#define MAXNAMES 64
typedef struct { char t[MAXNAMES][64]; int n; } Names;
static void name_add(Names *k, const char *p, size_t n)
{
    while (n && *p == ' ') { p++; n--; }
    while (n && p[n - 1] == ' ') n--;
    if (!n || n > 63 || k->n >= MAXNAMES) return;
    for (int i = 0; i < k->n; i++) if (strlen(k->t[i]) == n && !_strnicmp(k->t[i], p, n)) return;
    memcpy(k->t[k->n], p, n);
    k->t[k->n++][n] = 0;
}

/* one line without what belongs to people; the players' names it gives away are kept in k, for the other lines */
static void clean_line(Buf *o, const char *p, const char *e, Names *k)
{
    /* what our own log writes (the format strings in src/renderer) */
    static const struct { const char *start, *end, *with; int name; } known[] = {
        { "match report: final ", ": score", "<player>", 1 },
        { "notice: ", NULL, "<text>", 0 },
        { "router found at ", NULL, "<address>", 0 },
        { "router control ", NULL, "<address>", 0 },
        { "connects to ", NULL, "<address>", 0 },
        { "over the game: ", ", style", "<program>", 0 },
        { "another program: ", NULL, "<program>", 0 },
    };
    /* a line of any log: what follows such a word, from the next : = or quote on, is somebody's */
    static const char *const words[] = { "chat", "says", "whisper", "nick", "player name", "playername", "username", "user name", "login",
                                         "account", "password", "token", "e-mail", "email", "joined", "message from", "clan" };
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) {
        const char *q = after(p, e, known[i].start);
        if (!q) continue;
        const char *z = e;
        if (!strncmp(q, "no other window", 15)) break;
        if (known[i].end) { z = after(q, e, known[i].end); z = z ? z - strlen(known[i].end) : e; }
        if (known[i].name) name_add(k, q, (size_t)(z - q));
        bput(o, p, (size_t)(q - p));
        bput(o, known[i].with, strlen(known[i].with));
        p = z;
        break;
    }
    const char *stop = e;
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
        const char *q = after(p, e, words[i]);
        while (q && q < e && !strchr(":=\"'", *q)) q++;
        if (!q || q >= stop) continue;
        size_t left = (size_t)(e - q - 1);                      /* (Chat=1 is a switch) */
        if (left == 1 && isdigit(q[1] & 255)) continue;
        stop = q + (*q == ':' || *q == '=');
    }
    /* a text in quotes: chat, a name, a text drawn on the screen (but not a name of our own) */
    for (const char *q = p; q < stop; ) {
        size_t n = address_at(q, stop, q == p ? ' ' : q[-1]);
        if (n) { bput(o, "<address>", 9); q += n; continue; }
        if (*q == '"' || (*q == '\'' && (q == p || q[-1] == ' ') && memchr(q + 1, '\'', (size_t)(stop - q - 1)))) {
            static const char own[] = "\"" EEP_RENDERER_NAME "\"";
            if ((size_t)(stop - q) >= sizeof own - 1 && !memcmp(q, own, sizeof own - 1)) { bput(o, q, sizeof own - 1); q += sizeof own - 1; continue; }
            const char *z = stop - 1;                           /* to the line's last quote: the text may have some itself */
            while (z > q && *z != *q) z--;
            bput(o, "<text>", 6);
            q = z > q ? z + 1 : stop;
            continue;
        }
        bput(o, q++, 1);
    }
    if (stop < e) bput(o, " <text>", 7);
}

/* a text written by somebody else's program, or by hand: only the words of this list, numbers and signs stay */
static void put_known(Buf *b, const char *p, size_t n)
{
    static const char known[] =
        " a access active address after already an and apply at be before bit build by bytes cannot changed check client code color colour config "
        "connected connection could crash crashed create d3d d3d8 d3d9 d3d11 ddraw debug default detected device direct3d directdraw "
        "disabled disconnected display dll done drexmod driver enabled end error exception exe exit exited failed fatal file files finished "
        "found frame frames from full game get gl graphics handle height hook hooked hooks in info init initialised initialized initializing "
        "injected install installed invalid is it library line load loaded loading lobby log lost memory menu missing mode module ms neoee "
        "network new no not null of off ok old on open opened opengl or out patch patched pictures plugin pointer port process ready "
        "renderer reset resolution restart result return returned running save saved screen server set settings shader size start started "
        "starting stop stopped success successful texture textures the thread time timeout to true false unknown unload unloaded update "
        "version violation warn warning width window windowed windows with write x yes ";
    for (const char *e = p + n; p < e; ) {
        const char *q = p;
        while (q < e && wordc(*q)) q++;
        if (q == p) { bput(b, p++, 1); continue; }
        size_t k = (size_t)(q - p);
        char w[26];
        int number = isdigit(*p & 255) && k <= 10 && (strspn(p, "0123456789") >= k || strspn(p, "0123456789abcdefABCDEFxX") >= k);
        int ok = number;
        if (!ok && k < sizeof w - 2) {
            w[0] = ' '; memcpy(w + 1, p, k); w[k + 1] = ' '; w[k + 2] = 0;
            ok = strstr(known, _strlwr(w)) != NULL;
        }
        if (ok) bput(b, p, k); else bput(b, "<..>", 4);
        p = q;
    }
}

/* any path below a folder of users: <drive>:\Users\<name>\..., /home/<name>/... */
static void clean_profiles(Buf *b)
{
    static const char *const at[] = { "\\users\\", "/users/", "\\home\\", "/home/", "\\documents and settings\\" };
    Buf o = { 0 };
    for (size_t i = 0; i < b->n; ) {
        size_t n = 0;
        for (size_t k = 0; k < sizeof at / sizeof at[0] && !n; k++)
            if (i + strlen(at[k]) <= b->n && !_strnicmp(b->p + i, at[k], strlen(at[k]))) n = strlen(at[k]);
        if (!n) { bput(&o, b->p + i, 1); i++; continue; }
        bput(&o, b->p + i, n);
        bput(&o, "<user>", 6);
        for (i += n; i < b->n && !strchr("\\/\r\n\"", b->p[i]); i++) ;
    }
    free(b->p);
    *b = o;
}

/* the finished report without anything private; the one place that does it */
static void report_clean(Buf *b)
{
    wchar_t w[512];
    DWORD n;
    static Names names;
    if (!b->p) return;
    memset(&names, 0, sizeof names);
    scrub_w(b, g_dir, "<game folder>");
    for (wchar_t *c = wcscpy(w, g_dir); *c; c++) if (*c == L'\\') *c = L'/';
    scrub_w(b, w, "<game folder>");
    if (GetEnvironmentVariableW(L"USERPROFILE", w, 512)) {               /* its folder's name can differ from the user's */
        const wchar_t *s = wcsrchr(w, L'\\');
        if (s && s[1]) scrub_w(b, s + 1, "<user>");
    }
    if (GetEnvironmentVariableW(L"USERNAME", w, 512)) scrub_w(b, w, "<user>");
    n = 512;
    if (GetComputerNameW(w, &n)) scrub_w(b, w, "<pc>");
    HMODULE m = LoadLibraryW(L"secur32.dll");                            /* the user's full name */
    typedef BOOLEAN (WINAPI *full_fn)(int, LPWSTR, PULONG);
    full_fn full = m ? (full_fn)(void *)GetProcAddress(m, "GetUserNameExW") : NULL;
    n = 512;
    if (full && full(3, w, &n)) {
        scrub_w(b, w, "<user>");
        for (wchar_t *c = wcstok(w, L" "); c; c = wcstok(NULL, L" ")) if (wcslen(c) > 2) scrub_w(b, c, "<user>");
    }
    if (m) FreeLibrary(m);
    HKEY k;                                                              /* the names typed in the game */
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, gkey(), 0, KEY_READ, &k)) {
        wchar_t vn[128];
        for (DWORD i = 0; ; i++) {
            DWORD nn = 128, t = 0, sz = sizeof w - 2;
            LONG e = RegEnumValueW(k, i, vn, &nn, NULL, &t, (BYTE *)w, &sz);
            if (e == ERROR_MORE_DATA) continue;
            if (e) break;
            _wcslwr(vn);
            if (t != REG_SZ || !wcsstr(vn, L"name") || !wcscmp(vn, L"rasterizer name")) continue;
            w[sz / 2] = 0;
            scrub_w(b, w, "<player>");
        }
        RegCloseKey(k);
    }
    clean_profiles(b);
    Buf o = { 0 };
    for (const char *p = b->p, *end = b->p + b->n; p < end; ) {
        const char *e = memchr(p, '\n', (size_t)(end - p)), *z = e ? e : end;
        if (z > p && z[-1] == '\r') z--;
        clean_line(&o, p, z, &names);
        p = e ? e + 1 : end;
        bput(&o, z, (size_t)(p - z));
    }
    free(b->p);
    *b = o;
    for (int i = 0; i < names.n; i++) scrub(b, names.t[i], "<player>");
}

/* a setting's value as it may be shown: a number or one of the words the settings file knows */
static const char *setting_shown(const char *v)
{
    static const char *const known[] = { "on", "off", "auto", "game", "d3d11", "classic", "aspect", "stretch", "integer", "none", "smooth", "cleartype",
                                         "low", "medium", "high", "ultra", "custom", "snow", "rain", "standard", "true", "false", "yes", "no" };
    size_t n = strlen(v);
    if (!n || (n <= 8 && strspn(v, "0123456789.,-x ") == n)) return v;
    if ((v[0] == 'F' || v[0] == 'f') && n <= 3 && strspn(v + 1, "0123456789") == n - 1) return v;
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) if (!_stricmp(v, known[i])) return v;
    return "<hidden>";
}

static Buf report_text(const SYSTEMTIME *st)
{
    Buf b = { 0 };
    char t[1024];
    bprintf(&b, EEP_TITLE " - problem report\r\n");
    bprintf(&b, "Made %04d-%02d-%02d %02d:%02d by the " EEP_NAME " launcher (%s). Names, internet addresses and chat are taken out.\r\n\r\n",
            st->wYear, st->wMonth, st->wDay, st->wHour, st->wMinute, EEP_VERSION);
    /* the PC */
    typedef LONG (WINAPI *rtl_fn)(OSVERSIONINFOW *);
    rtl_fn rtl = (rtl_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    OSVERSIONINFOW v;
    memset(&v, 0, sizeof v);
    v.dwOSVersionInfoSize = sizeof v;
    if (rtl) rtl(&v);
    bprintf(&b, "== PC\r\nWindows %lu.%lu build %lu\r\n", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
    bprintf(&b, "Monitor %d x %d, %d Hz, launcher scale %.2f\r\n", g_mon_w, g_mon_h, g_refresh, g_scale);
    char low[MAX_PATH * 3];
    utf8(g_dir, low, sizeof low);
    _strlwr(low);
    utf8(kind_src[g_kind], t, sizeof t);
    bprintf(&b, "Game folder: %s, %d characters long\r\nGame: %s%s\r\n", in_steam(g_dir) ? "in a Steam library" : strstr(low, "program files") ? "in Program Files" :
            strstr(low, "\\users\\") ? "in a user's folder" : "somewhere else", (int)wcslen(g_dir), t, g_aoc ? ", The Art of Conquest" : "");
    wchar_t p[MAX_PATH];
    int scr = saved_screen();
    if (scr >= 0) bprintf(&b, "Menus and HUD made for: %d x %d\r\n", scr_vals[scr][0], scr_vals[scr][1]);
    /* the last game */
    bprintf(&b, "\r\n== The last game\r\n");
    if (g_last_bad) put_known(&b, g_last_session, strlen(g_last_session)); else bprintf(&b, "closed normally (or still running)\r\n");
    bprintf(&b, "\r\n");
    /* what stands out in the log */
    path(p, EEP_W(EEP_LOG));
    bprintf(&b, "== Problems in " EEP_LOG "\r\n");
    Buf x = { 0 };
    put_tail(&x, p, 40, "CRASH");
    if (x.p && strncmp(x.p, "(nothing)", 9)) bput(&b, x.p, x.n);
    free(x.p); memset(&x, 0, sizeof x);
    put_tail(&x, p, 30, "freeze:");
    if (x.p && strncmp(x.p, "(nothing)", 9)) bput(&b, x.p, x.n);
    free(x.p); memset(&x, 0, sizeof x);
    put_tail(&x, p, 20, "failed");
    if (x.p && strncmp(x.p, "(nothing)", 9)) bput(&b, x.p, x.n);
    free(x.p); memset(&x, 0, sizeof x);
    /* the settings */
    bprintf(&b, "\r\n== Settings (" EEP_INI ", without the comments)\r\n");
    FILE *f = _wfopen(g_ini, L"rb");
    if (f) {
        while (fgets(t, sizeof t, f)) {
            size_t n = strlen(t);
            while (n && (t[n - 1] == '\n' || t[n - 1] == '\r')) t[--n] = 0;
            if (!n || t[0] == ';' || t[0] == '#') continue;
            char *eq = strchr(t, '=');
            if (eq) { *eq = 0; bprintf(&b, "%s=%s\r\n", t, setting_shown(eq + 1)); }
            else if (t[0] == '[') bprintf(&b, "%s\r\n", t);
        }
        fclose(f);
    }
    bprintf(&b, "\r\n== " EEP_LOG " (the last 500 lines)\r\n");
    put_tail(&b, p, 500, NULL);
    if (game_is_neoee()) {
        path(p, L"Data\\dxm\\logs\\drexmod.txt");
        bprintf(&b, "\r\n== NeoEE: dreXmod's log (the last 120 lines)\r\n");
        put_tail(&x, p, 120, NULL);
        if (x.p) put_known(&b, x.p, x.n);
        free(x.p);
    }
    report_clean(&b);
    return b;
}

static void make_report(HWND h)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    Buf b = report_text(&st);
    /* to the Desktop */
    wchar_t desk[MAX_PATH], out[MAX_PATH];
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desk))) wcscpy(desk, g_dir);
    wfmt(out, MAX_PATH, L"%s\\" EEP_W(EEP_FILE_NAME) L" problem report %04d-%02d-%02d %02d-%02d.txt", desk, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
    FILE *f = _wfopen(out, L"wb");
    if (!f) {
        wfmt(g_status, 256, L"Could not save the report on the Desktop.");
        free(b.p);
        InvalidateRect(h, NULL, FALSE);
        return;
    }
    fwrite("\xef\xbb\xbf", 1, 3, f);
    if (b.p) fwrite(b.p, 1, b.n, f);
    fclose(f);
    free(b.p);
    /* the notice is done with */
    if (g_last_bad) {
        wchar_t s[MAX_PATH], r[MAX_PATH];
        path(s, EEP_W(EEP_BACKUP_DIR) L"\\session.txt");
        path(r, EEP_W(EEP_BACKUP_DIR) L"\\session-reported.txt");
        if (!MoveFileExW(s, r, MOVEFILE_REPLACE_EXISTING) && (f = _wfopen(s, L"wb"))) fclose(f);   /* (a protected folder: emptied) */
        g_last_bad = 0;
    }
    wchar_t arg[MAX_PATH + 16];
    wfmt(arg, MAX_PATH + 16, L"/select,\"%s\"", out);
    ShellExecuteW(h, L"open", L"explorer.exe", arg, NULL, SW_SHOWNORMAL);
    wfmt(g_status, 256, L"Report saved on your Desktop - attach it to your message. Names, addresses and chat are taken out.");
    InvalidateRect(h, NULL, FALSE);
}
