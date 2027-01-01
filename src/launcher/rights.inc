/* rights.inc - EE+ 3.13.2: what the launcher does as administrator, and the rights it gives.
 *
 * Windows asks the player, then starts this same program a second time with one job ("--repair-admin", "--grant-admin").
 * 3.5: a game in a protected folder (NeoEE's copy in Program Files): the normal user may not change files there, so the
 * settings could not be saved. Setup gives the rights (eeplus_install.ps1); when they are missing (a game installed
 * before 3.5, or moved), the launcher asks once and gives the same ones. Until 3.13.1 a hidden command window did that,
 * which is also what malware does.
 */
#include <aclapi.h>

/* this program again, as administrator: its exit code, or ADMIN_NO when the player (or Windows) said no */
#define ADMIN_NO ((DWORD)-1)
static DWORD as_admin(HWND h, const wchar_t *job, DWORD ms)
{
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    SHELLEXECUTEINFOW se;
    memset(&se, 0, sizeof se);
    se.cbSize = sizeof se;
    se.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    se.hwnd = h;
    se.lpVerb = L"runas";
    se.lpFile = self;
    se.lpParameters = job;
    se.lpDirectory = g_dir;
    se.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&se) || !se.hProcess) return ADMIN_NO;
    DWORD code = 1;
    wait_process(se.hProcess, ms);
    GetExitCodeProcess(se.hProcess, &code);
    CloseHandle(se.hProcess);
    return code;
}

/* signed-in users may change EE+'s settings file, its log, the game's Data folder, the keys in EEPlus\hotkeys and, in
   EEPlus-backup, only what the launcher and the renderer write there; in that folder itself they may add files. The
   other files there tell Setup and the uninstaller what to do with administrator rights. Never the game's programs. */
#define MAY_ADD FILE_ADD_FILE
#define MAY_CHANGE (FILE_GENERIC_READ | FILE_GENERIC_WRITE | FILE_GENERIC_EXECUTE | DELETE)
enum { A_FILE, A_LOG, A_TREE, A_FOLDER };
static const struct { const wchar_t *name; int what; } rights[] = {
    { EEP_W(EEP_INI), A_FILE }, { EEP_W(EEP_LOG), A_LOG }, { L"Data", A_TREE }, { EEP_W(EEP_DIR) L"\\hotkeys", A_TREE },
    { EEP_W(EEP_BACKUP_DIR), A_FOLDER }, { EEP_W(EEP_BACKUP_DIR) L"\\lobby", A_TREE },
    { EEP_W(EEP_BACKUP_DIR) L"\\hudsize.txt", A_FILE }, { EEP_W(EEP_BACKUP_DIR) L"\\screen.txt", A_FILE },
    { EEP_W(EEP_BACKUP_DIR) L"\\session.txt", A_FILE }, { EEP_W(EEP_BACKUP_DIR) L"\\session-reported.txt", A_FILE },
};
#define NRIGHTS ((int)(sizeof rights / sizeof rights[0]))

/* instead: an earlier right of theirs goes (before 3.11 they could change all of EEPlus-backup) */
static int give(const wchar_t *p, DWORD may, DWORD inherit, int instead)
{
    BYTE users[SECURITY_MAX_SID_SIZE];
    DWORD n = sizeof users;
    PACL was = NULL, now = NULL;
    PSECURITY_DESCRIPTOR sd = NULL;
    if (!CreateWellKnownSid(WinAuthenticatedUserSid, NULL, users, &n)) return 0;
    EXPLICIT_ACCESSW e;
    memset(&e, 0, sizeof e);
    e.grfAccessPermissions = may;
    e.grfAccessMode = instead ? SET_ACCESS : GRANT_ACCESS;
    e.grfInheritance = inherit;
    e.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    e.Trustee.TrusteeType = TRUSTEE_IS_WELL_KNOWN_GROUP;
    e.Trustee.ptstrName = (LPWSTR)users;
    int ok = !GetNamedSecurityInfoW(p, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, NULL, NULL, &was, NULL, &sd) &&
             !SetEntriesInAclW(1, &e, was, &now) &&
             !SetNamedSecurityInfoW((LPWSTR)p, SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, NULL, NULL, now, NULL);
    if (now) LocalFree(now);
    if (sd) LocalFree(sd);
    return ok;
}
/* the settings can be saved now; what is said when that job did not end well (not every right given, or stopped) */
static const wchar_t *granted(DWORD code)
{
    return code ? L"Your settings are saved, but Windows did not give every permission: hotkeys or text sizes may not be kept. "
                  L"Run " EEP_W(EEP_NAME) L" Setup again: it sets the permissions." : NULL;
}
/* "--grant-admin": 1 = every right is given. A link to another place is left alone. */
static int give_rights(void)
{
    int ok = 1;
    for (int i = 0; i < NRIGHTS; i++) {
        wchar_t p[MAX_PATH];
        path(p, rights[i].name);
        if (rights[i].what == A_TREE) CreateDirectoryW(p, NULL);
        if (rights[i].what == A_LOG) {
            HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
            if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        }
        DWORD a = GetFileAttributesW(p);
        if (a == INVALID_FILE_ATTRIBUTES) continue;
        if (a & FILE_ATTRIBUTE_REPARSE_POINT) { ok = 0; continue; }
        if (!give(p, rights[i].what == A_FOLDER ? MAY_ADD : MAY_CHANGE,
                  rights[i].what == A_TREE ? SUB_CONTAINERS_AND_OBJECTS_INHERIT : NO_INHERITANCE, rights[i].what == A_FOLDER)) ok = 0;
    }
    return ok;
}
