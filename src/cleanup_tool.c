// cleanup_tool.c — rubrakey-cleanup.exe: removes every version of RubraKey from this PC.
//   A program of its own (no RubraKey source is linked in), shipped beside the MSI and the zip of every release.
//
// What it finds and removes:
//   - installed products: RubraKey (any version, MSI);
//   - an input method registered without an installer: the TIP is unregistered
//     through the DLL itself (64-bit) and SysWOW64's regsvr32 (32-bit), and its keys go if they remain;
//   - what is left in the install folders, HKLM\SOFTWARE\RubraKey, %ProgramData%\RubraKey, HKCU\Software\RubraKey and
//     the RubraKey entries of the user's input method list;
//   - on request (a check box, off by default) the user's own settings, layouts and dictionaries (%APPDATA%\RubraKey).
// A file a running program still holds is deleted at the next restart; then the tool asks for a restart and to be run
// again, which finishes what is left. It asks for administrator rights at start (manifest).
#include <windows.h>
#include <commctrl.h>
#include <msi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "version.h"

#define TIP_CLSID L"{07D81FE7-7279-47F6-B788-FD056EDDF254}"
#define LEGACY_JAMOTONG_CLSID L"{C471BCF2-343F-4187-A103-24151C3E20B9}"
static const wchar_t *const kUpgradeCodes[] = {
    L"{55A48234-C8F8-4D35-B38E-35786ADE553D}",   // RubraKey
};
static const wchar_t *const kJamotongUpgradeCodes[] = {
    L"{6F3A1D52-9C84-5F7B-9A21-0F0F2F0D7A10}",   // Jamotong
    L"{20EB5A9D-485A-4473-91E7-702AD0A2161B}",   // Chinese pack 0.62 / Chinese Simplified 0.63-0.69
    L"{BD50664A-1671-4CDB-9D38-B8B5B3378B56}",   // Chinese Traditional 0.63-0.69
};

enum { K_PROC, K_PACK, K_PRODUCT, K_TIP64, K_TIP32, K_TIPKEY, K_IMM, K_DIR, K_MREG, K_PDATA, K_UREG, K_ULIST, K_UDATA };
typedef struct { int kind; REGSAM view; bool legacy; wchar_t label[600]; wchar_t data[MAX_PATH * 2]; } Item;
#define MAX_ITEMS 256
static Item g_items[MAX_ITEMS];
static int g_count;
static bool g_ko, g_busy, g_reboot, g_pending;
static HWND g_wnd, g_list, g_status, g_chkJamo, g_chk, g_btnRemove, g_btnScan, g_btnClose;
static HFONT g_font;
static wchar_t g_log[MAX_PATH];

#define T(en, ko) (g_ko ? (ko) : (en))
#define WM_STATUS (WM_APP + 1)
#define WM_DONE   (WM_APP + 2)

static void Log(const wchar_t *fmt, ...) {
    wchar_t line[1200];
    va_list ap; va_start(ap, fmt);
    int n = _vsnwprintf(line, 1196, fmt, ap);
    va_end(ap);
    if (n < 0) n = 1195;
    line[n++] = L'\r'; line[n++] = L'\n'; line[n] = 0;
    HANDLE f = CreateFileW(g_log, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    char u[3600];
    int b = WideCharToMultiByte(CP_UTF8, 0, line, n, u, (int)sizeof u, NULL, NULL);
    DWORD put;
    if (b > 0) WriteFile(f, u, (DWORD)b, &put, NULL);
    CloseHandle(f);
}
// 메시지 소유권·완료 통지 (RFC-0025 M3)
static bool PostOwnedStatus(HWND wnd, UINT msg, wchar_t *owned) {
    if (!owned) return false;
    if (PostMessageW(wnd, msg, 0, (LPARAM)owned)) return true;
    free(owned);
    return false;
}
static bool NotifyDone(HWND wnd, int failed, int left) {
    if (PostMessageW(wnd, WM_DONE, (WPARAM)failed, (LPARAM)left)) return true;
    if (IsWindow(wnd)) { SendMessageW(wnd, WM_DONE, (WPARAM)failed, (LPARAM)left); return true; }
    return false;
}
// 메시지 소유권 끝
static void Status(const wchar_t *text) {   // from the worker: the window copies it
    PostOwnedStatus(g_wnd, WM_STATUS, _wcsdup(text));
    Log(L"%ls", text);
}

static const wchar_t *BrandName(bool legacy) { return legacy ? L"Jamotong" : L"RubraKey"; }
static const wchar_t *BrandClsid(bool legacy) { return legacy ? LEGACY_JAMOTONG_CLSID : TIP_CLSID; }

static void Add(int kind, REGSAM view, bool legacy, const wchar_t *label, const wchar_t *data) {
    if (g_count >= MAX_ITEMS) return;
    for (int i = 0; i < g_count; i++)
        if (g_items[i].kind == kind && g_items[i].legacy == legacy && !_wcsicmp(g_items[i].data, data ? data : L"")) return;
    Item *it = &g_items[g_count++];
    it->kind = kind; it->view = view; it->legacy = legacy;
    lstrcpynW(it->label, label, 600);
    lstrcpynW(it->data, data ? data : L"", MAX_PATH * 2);
}
static bool IsGuid(const wchar_t *s) { return wcslen(s) == 38 && s[0] == L'{' && s[37] == L'}'; }
static bool RegStr(HKEY root, const wchar_t *key, const wchar_t *name, REGSAM view, wchar_t *out, DWORD cch) {
    DWORD sz = cch * sizeof(wchar_t);
    out[0] = 0;
    return RegGetValueW(root, key, name, RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | (view == KEY_WOW64_32KEY ? RRF_SUBKEY_WOW6432KEY : RRF_SUBKEY_WOW6464KEY),
                        NULL, out, &sz) == ERROR_SUCCESS && out[0];
}
static bool KeyExists(HKEY root, const wchar_t *key, REGSAM view) {
    HKEY h;
    if (RegOpenKeyExW(root, key, 0, KEY_READ | view, &h) != ERROR_SUCCESS) return false;
    RegCloseKey(h);
    return true;
}
static bool DirExists(const wchar_t *p) { DWORD a = GetFileAttributesW(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
static void DirOf(const wchar_t *path, wchar_t *out) {
    lstrcpynW(out, path, MAX_PATH * 2);
    wchar_t *s = wcsrchr(out, L'\\');
    if (s) *s = 0;
}

// ── finding ──────────────────────────────────────────────────────────────────────────
static void ScanProducts(bool includeJamo) {
    static const REGSAM views[] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    for (int v = 0; v < 2; v++) {
        HKEY h;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", 0, KEY_READ | views[v], &h) != ERROR_SUCCESS) continue;
        wchar_t name[256];
        for (DWORD i = 0;; i++) {
            DWORD n = 256;
            if (RegEnumKeyExW(h, i, name, &n, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            if (!IsGuid(name)) continue;
            wchar_t key[400], dn[256], pub[128], ver[64];
            _snwprintf(key, 400, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\%ls", name);
            if (!RegStr(HKEY_LOCAL_MACHINE, key, L"DisplayName", views[v], dn, 256)) continue;
            if (!RegStr(HKEY_LOCAL_MACHINE, key, L"Publisher", views[v], pub, 128)) continue;
            bool legacy = false;
            if (!wcsncmp(dn, L"RubraKey", 8) && !wcscmp(pub, L"RubraKey")) legacy = false;
            else if (includeJamo && !wcsncmp(dn, L"Jamotong", 8) && !wcscmp(pub, L"Jamotong")) legacy = true;
            else continue;
            RegStr(HKEY_LOCAL_MACHINE, key, L"DisplayVersion", views[v], ver, 64);
            wchar_t label[600];
            _snwprintf(label, 600, T(L"Installed: %ls %ls", L"설치된 제품: %ls %ls"), dn, ver);
            Add(wcscmp(dn, BrandName(legacy)) ? K_PACK : K_PRODUCT, 0, legacy, label, name);
        }
        RegCloseKey(h);
    }
    for (int leg = 0; leg <= (includeJamo ? 1 : 0); leg++) {
        const wchar_t *const *codes = leg ? kJamotongUpgradeCodes : kUpgradeCodes;
        size_t count = leg ? (sizeof kJamotongUpgradeCodes / sizeof kJamotongUpgradeCodes[0])
                           : (sizeof kUpgradeCodes / sizeof kUpgradeCodes[0]);
        for (size_t u = 0; u < count; u++) {   // products the list above missed
            wchar_t pc[39];
            for (DWORD i = 0; MsiEnumRelatedProductsW(codes[u], 0, i, pc) == ERROR_SUCCESS; i++) {
                bool have = false;
                for (int k = 0; k < g_count; k++) if (!_wcsicmp(g_items[k].data, pc)) have = true;
                if (have) continue;
                wchar_t dn[256], label[600];
                lstrcpynW(dn, BrandName(leg != 0), 256);
                DWORD n = 256;
                MsiGetProductInfoW(pc, INSTALLPROPERTY_PRODUCTNAME, dn, &n);
                _snwprintf(label, 600, T(L"Installed: %ls", L"설치된 제품: %ls"), dn);
                Add(u == 0 ? K_PRODUCT : K_PACK, 0, leg != 0, label, pc);
            }
        }
    }
}
static void ScanRegistration(bool includeJamo) {
    static const REGSAM views[] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    for (int leg = 0; leg <= (includeJamo ? 1 : 0); leg++) {
        const wchar_t *clsid = BrandClsid(leg != 0);
        for (int v = 0; v < 2; v++) {
            wchar_t regKey[160], path[MAX_PATH * 2], label[600];
            _snwprintf(regKey, 160, L"SOFTWARE\\Classes\\CLSID\\%ls\\InprocServer32", clsid);
            if (RegStr(HKEY_LOCAL_MACHINE, regKey, NULL, views[v], path, MAX_PATH * 2)) {
                _snwprintf(label, 600, T(L"Registered input method (%ls-bit): %ls", L"등록된 입력기 (%ls비트): %ls"), v ? L"32" : L"64", path);
                Add(v ? K_TIP32 : K_TIP64, views[v], leg != 0, label, path);
                wchar_t dir[MAX_PATH * 2];
                DirOf(path, dir);
                _snwprintf(label, 600, T(L"Folder: %ls", L"폴더: %ls"), dir);
                if (DirExists(dir)) Add(K_DIR, 0, leg != 0, label, dir);
            }
            _snwprintf(regKey, 160, L"SOFTWARE\\Microsoft\\CTF\\TIP\\%ls", clsid);
            if (KeyExists(HKEY_LOCAL_MACHINE, regKey, views[v])) {
                _snwprintf(label, 600, leg ? T(L"Input method profile in the registry (Jamotong)", L"레지스트리의 입력기 프로필 (자모통)")
                                           : T(L"Input method profile in the registry", L"레지스트리의 입력기 프로필"));
                Add(K_TIPKEY, views[v], leg != 0, label, v ? L"32" : L"64");
            }
        }
    }
    if (!includeJamo) return;
    // the IMM32 input method of Jamotong's earliest versions
    HKEY h;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts", 0, KEY_READ, &h) == ERROR_SUCCESS) {
        wchar_t klid[64];
        for (DWORD i = 0;; i++) {
            DWORD n = 64;
            if (RegEnumKeyExW(h, i, klid, &n, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            wchar_t key[160], ime[MAX_PATH];
            _snwprintf(key, 160, L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts\\%ls", klid);
            if (RegStr(HKEY_LOCAL_MACHINE, key, L"IME File", KEY_WOW64_64KEY, ime, MAX_PATH) && !_wcsicmp(ime, L"jamotong.ime"))
                Add(K_IMM, 0, true, T(L"Old IMM32 input method (jamotong.ime)", L"옛 IMM32 입력기 (jamotong.ime)"), klid);
        }
        RegCloseKey(h);
    }
    wchar_t sys[MAX_PATH], p[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    _snwprintf(p, MAX_PATH, L"%ls\\jamotong.ime", sys);
    if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES)
        Add(K_IMM, 0, true, T(L"Old IMM32 input method (jamotong.ime)", L"옛 IMM32 입력기 (jamotong.ime)"), L"file");
}
static void ScanFolders(bool includeJamo) {
    wchar_t dir[MAX_PATH * 2], label[600];
    static const REGSAM views[] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    for (int leg = 0; leg <= (includeJamo ? 1 : 0); leg++) {
        bool legacy = leg != 0;
        const wchar_t *brand = BrandName(legacy);
        wchar_t mkey[64];
        _snwprintf(mkey, 64, L"SOFTWARE\\%ls", brand);
        for (int v = 0; v < 2; v++) {
            if (RegStr(HKEY_LOCAL_MACHINE, mkey, L"InstallDir", views[v], dir, MAX_PATH * 2)) {
                size_t n = wcslen(dir);
                while (n > 3 && dir[n - 1] == L'\\') dir[--n] = 0;
                _snwprintf(label, 600, T(L"Folder: %ls", L"폴더: %ls"), dir);
                if (DirExists(dir)) Add(K_DIR, 0, legacy, label, dir);
            }
            if (KeyExists(HKEY_LOCAL_MACHINE, mkey, views[v])) {
                _snwprintf(label, 600, L"HKLM\\SOFTWARE\\%ls", brand);
                Add(K_MREG, views[v], legacy, label, v ? L"32" : L"64");
            }
        }
        static const int known[] = { CSIDL_PROGRAM_FILES, CSIDL_PROGRAM_FILESX86 };
        for (int k = 0; k < 2; k++) {
            wchar_t base[MAX_PATH];
            if (SHGetFolderPathW(NULL, known[k], NULL, 0, base) != S_OK) continue;
            _snwprintf(dir, MAX_PATH * 2, L"%ls\\%ls", base, brand);
            _snwprintf(label, 600, T(L"Folder: %ls", L"폴더: %ls"), dir);
            if (DirExists(dir)) Add(K_DIR, 0, legacy, label, dir);
        }
        wchar_t pd[MAX_PATH];
        if (SHGetFolderPathW(NULL, CSIDL_COMMON_APPDATA, NULL, 0, pd) == S_OK) {
            _snwprintf(dir, MAX_PATH * 2, L"%ls\\%ls", pd, brand);
            _snwprintf(label, 600, T(L"Folder: %ls", L"폴더: %ls"), dir);
            if (DirExists(dir)) Add(K_PDATA, 0, legacy, label, dir);
        }
    }
}
static void ScanUser(bool includeJamo) {
    if (KeyExists(HKEY_CURRENT_USER, L"Software\\RubraKey", 0)) Add(K_UREG, 0, false, L"HKCU\\Software\\RubraKey", L"ureg");
    if (includeJamo && KeyExists(HKEY_CURRENT_USER, L"Software\\Jamotong", 0)) Add(K_UREG, 0, true, L"HKCU\\Software\\Jamotong", L"ureg");
    HKEY h;   // the user's input method list (Settings > Language): entries that point at RubraKey (or Jamotong)
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile", 0, KEY_READ, &h) == ERROR_SUCCESS) {
        wchar_t lang[128];
        for (DWORD i = 0;; i++) {
            DWORD n = 128;
            if (RegEnumKeyExW(h, i, lang, &n, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            HKEY hl;
            if (RegOpenKeyExW(h, lang, 0, KEY_READ, &hl) != ERROR_SUCCESS) continue;
            wchar_t val[256];
            for (DWORD j = 0;; j++) {
                DWORD vn = 256;
                if (RegEnumValueW(hl, j, val, &vn, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
                bool isRbk = wcsstr(val, TIP_CLSID) != NULL;
                bool isJamo = includeJamo && wcsstr(val, LEGACY_JAMOTONG_CLSID) != NULL;
                if (!isRbk && !isJamo) continue;
                wchar_t label[600], data[MAX_PATH * 2];
                _snwprintf(label, 600, isJamo ? T(L"Input method list entry (%ls, Jamotong)", L"입력기 목록의 항목 (%ls, 자모통)")
                                              : T(L"Input method list entry (%ls)", L"입력기 목록의 항목 (%ls)"), lang);
                _snwprintf(data, MAX_PATH * 2, L"%ls|%ls", lang, val);
                Add(K_ULIST, 0, isJamo, label, data);
            }
            RegCloseKey(hl);
        }
        RegCloseKey(h);
    }
    wchar_t ad[MAX_PATH], dir[MAX_PATH * 2], label[600];
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, ad) == S_OK) {
        for (int leg = 0; leg <= (includeJamo ? 1 : 0); leg++) {
            bool legacy = leg != 0;
            _snwprintf(dir, MAX_PATH * 2, L"%ls\\%ls", ad, BrandName(legacy));
            _snwprintf(label, 600, T(L"Your settings, layouts and dictionaries: %ls (only with the box ticked)",
                                     L"내 설정·자판·사전: %ls (아래 칸을 체크했을 때만)"), dir);
            if (DirExists(dir)) Add(K_UDATA, 0, legacy, label, dir);
        }
    }
}
static void ScanProcesses(bool includeJamo) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe = { .dwSize = sizeof pe };
    for (BOOL ok = Process32FirstW(s, &pe); ok; ok = Process32NextW(s, &pe)) {
        bool isRbk = _wcsicmp(pe.szExeFile, L"rubrakey.exe") == 0;
        bool isJamo = includeJamo && _wcsicmp(pe.szExeFile, L"jamotong.exe") == 0;
        if (!isRbk && !isJamo) continue;
        wchar_t label[600], data[32];
        _snwprintf(label, 600, T(L"Running: %ls (process %lu) - it will be closed", L"실행 중: %ls (프로세스 %lu) - 닫습니다"),
                   pe.szExeFile, pe.th32ProcessID);
        _snwprintf(data, 32, L"%lu", pe.th32ProcessID);
        Add(K_PROC, 0, isJamo, label, data);
    }
    CloseHandle(s);
}
// A restart is still pending for files of an earlier removal
static bool PendingRestart(bool includeJamo) {
    HKEY h;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager", 0, KEY_READ, &h) != ERROR_SUCCESS) return false;
    DWORD sz = 0;
    bool hit = false;
    if (RegQueryValueExW(h, L"PendingFileRenameOperations", NULL, NULL, NULL, &sz) == ERROR_SUCCESS && sz) {
        wchar_t *buf = (wchar_t *)calloc(sz / 2 + 2, sizeof(wchar_t));
        if (buf && RegQueryValueExW(h, L"PendingFileRenameOperations", NULL, NULL, (BYTE *)buf, &sz) == ERROR_SUCCESS) {
            // pairs of (source, target); a deletion's target is an empty string - walk the whole list, not to the first ""
            size_t n = sz / sizeof(wchar_t);
            for (size_t i = 0; i < n && !hit;) {
                size_t len = wcsnlen(buf + i, n - i);
                if (len) {
                    wchar_t low[MAX_PATH * 2];
                    lstrcpynW(low, buf + i, MAX_PATH * 2);
                    CharLowerW(low);
                    if (wcsstr(low, L"\\rubrakey\\") || wcsstr(low, L"\\rubrakey")) hit = true;
                    if (includeJamo && (wcsstr(low, L"\\jamotong\\") || wcsstr(low, L"\\jamotong") || wcsstr(low, L"jamotong.ime"))) hit = true;
                }
                i += len + 1;
            }
        }
        free(buf);
    }
    RegCloseKey(h);
    return hit;
}
static void Scan(bool includeJamo) {
    g_count = 0;
    ScanProcesses(includeJamo);
    ScanProducts(includeJamo);
    ScanRegistration(includeJamo);
    ScanFolders(includeJamo);
    ScanUser(includeJamo);
    g_pending = PendingRestart(includeJamo);
}

// ── removing ─────────────────────────────────────────────────────────────────────────
static void Later(const wchar_t *p) {   // deleted at the next restart
    if (MoveFileExW(p, NULL, MOVEFILE_DELAY_UNTIL_REBOOT)) { g_reboot = true; Log(L"  at restart: %ls", p); }
}
static bool IsReparse(const wchar_t *p) {
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT);
}
static void DeleteTree(const wchar_t *dir) {
    // 뿌리가 연결 지점(junction·symlink)이면 그 연결만 지운다 — 가리키는 곳의 파일은 건드리지 않는다
    // (일반 사용자가 %ProgramData%\RubraKey 을 다른 폴더로의 junction 으로 미리 만들어 둘 수 있다).
    if (IsReparse(dir)) { if (!RemoveDirectoryW(dir)) Later(dir); return; }
    wchar_t pat[MAX_PATH * 2 + 4];
    _snwprintf(pat, MAX_PATH * 2 + 4, L"%ls\\*", dir);
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(pat, &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            wchar_t p[MAX_PATH * 2];
            _snwprintf(p, MAX_PATH * 2, L"%ls\\%ls", dir, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) { RemoveDirectoryW(p); continue; }   // never follow a link
                DeleteTree(p);
            } else {
                SetFileAttributesW(p, FILE_ATTRIBUTE_NORMAL);
                if (!DeleteFileW(p)) Later(p);
            }
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    if (!RemoveDirectoryW(dir)) Later(dir);
}
// 우리가 설치 때 두는 파일의 이름. 두 갈래다 (리뷰 2026-11-19: README·LICENSE·install.bat 같은 흔한 이름을 남의 폴더에서 지웠다):
//   OurFileSure    — 이름만으로 우리 것이 분명한 것(rubrakey* 프로그램·자료). 어느 폴더에서든 지운다.
//   OurFileShipped — 배포 zip 이 함께 두는 흔한 이름(LICENSE, README.md, example*.jmt …). **우리 폴더로 볼 수 있을 때만** 지운다(DedicatedFolder).
// 정확한 이름이나 "접두 + 허용 확장자"만 — 사용자가 고른 폴더에서 남의 파일을 지우지 않는다.
static bool HasExt(const wchar_t *n, const wchar_t *const *exts) {
    const wchar_t *e = wcsrchr(n, L'.');
    if (!e) return false;
    for (int i = 0; exts[i]; i++) if (!_wcsicmp(e, exts[i])) return true;
    return false;
}
static bool OurFileSureFor(const wchar_t *n, bool legacy) {
    static const wchar_t *const prog[] = { L".dll", L".exe", L".msi", L".ico", NULL };
    static const wchar_t *const data[] = { L".rkk", L".rke", L".jmb", L".jmt", L".jdb", L".jdc", L".jdt", NULL };   // .txt 는 뺀다: rubrakey-todo.txt 같은 남의 메모일 수 있다
    const wchar_t *prefix = legacy ? L"jamotong" : L"rubrakey";
    return !_wcsnicmp(n, prefix, 8) && (HasExt(n, prog) || HasExt(n, data) || wcsstr(n, L".old."));   // *.dll, *32.dll, *.old.<n>
}
static bool OurFileSure(const wchar_t *n) { return OurFileSureFor(n, false); }
static bool OurFileShipped(const wchar_t *n) {
    static const wchar_t *const exact[] = { L"COPYRIGHT.md", L"LICENSE", L"README.md", L"README.ko.md", L"UNICODE-LICENSE.txt",
                                            L"rke-format.md", L"rke-format.ko.md", L"jmt-format.md", L"jmt-format.ko.md", L"hanja.txt", L"hanja_hunum.txt",
                                            L"install.bat", L"uninstall.bat", NULL };
    for (int i = 0; exact[i]; i++) if (!_wcsicmp(n, exact[i])) return true;
    static const wchar_t *const data[] = { L".rkk", L".rke", L".jmb", L".jmt", L".jdb", L".jdc", L".jdt", L".txt", NULL };
    static const wchar_t *const dataPre[] = { L"layout-ko-", L"example", L"chinese", L"japanese", L"romaji-kana", L"pinyin-keys", NULL };
    for (int i = 0; dataPre[i]; i++) if (!_wcsnicmp(n, dataPre[i], wcslen(dataPre[i])) && HasExt(n, data)) return true;
    return false;
}
// 폴더 이름(마지막 칸)이 우리 폴더의 꼴인가 — 설치 폴더 `RubraKey`/`Jamotong`, 또는 배포 zip 이 풀리는 `rubrakey-<판>`/`jamotong-<판>` (판 = 숫자·점·줄뿐: 261119, 1.0.0).
//   `rubrakey_ime`·`rubrakey-notes` 처럼 이름만 비슷한 소스 저장소·메모 폴더는 아니다. (리뷰 2026-11-19 #3)
static bool DedicatedNameFor(const wchar_t *dir, bool legacy) {
    size_t n = wcslen(dir);
    while (n > 0 && (dir[n - 1] == L'\\' || dir[n - 1] == L'/')) n--;
    size_t b = n;
    while (b > 0 && dir[b - 1] != L'\\' && dir[b - 1] != L'/') b--;
    const wchar_t *nm = dir + b; size_t len = n - b;
    const wchar_t *prefix = legacy ? L"jamotong" : L"rubrakey";
    if (len < 8 || _wcsnicmp(nm, prefix, 8) != 0) return false;
    if (len == 8) return true;                       // RubraKey / Jamotong
    if (nm[8] != L'-' || len == 9) return false;     // <name>-<판>
    for (size_t i = 9; i < len; i++)
        if (!((nm[i] >= L'0' && nm[i] <= L'9') || nm[i] == L'.' || nm[i] == L'-')) return false;
    return true;
}
static bool DedicatedName(const wchar_t *dir) { return DedicatedNameFor(dir, false); }
// 설치기가 쓰는 기본 위치 — 여기서만 폴더를 통째로 지운다
static bool IsKnownRootFor(const wchar_t *dir, bool legacy) {
    static const int known[] = { CSIDL_PROGRAM_FILES, CSIDL_PROGRAM_FILESX86 };
    for (int k = 0; k < 2; k++) {
        wchar_t base[MAX_PATH], want[MAX_PATH * 2];
        if (SHGetFolderPathW(NULL, known[k], NULL, 0, base) != S_OK) continue;
        _snwprintf(want, MAX_PATH * 2, L"%ls\\%ls", base, BrandName(legacy));
        if (!_wcsicmp(dir, want)) return true;
    }
    return false;
}
static bool IsKnownRoot(const wchar_t *dir) {
    return IsKnownRootFor(dir, false);
}
// 경로가 Program Files 아래이고 ".." 가 없는가 — 관리자 권한으로 그 안의 DLL 을 불러도 되는 곳
static bool UnderProgramFiles(const wchar_t *path) {
    static const int known[] = { CSIDL_PROGRAM_FILES, CSIDL_PROGRAM_FILESX86 };
    if (wcsstr(path, L"..")) return false;
    for (int k = 0; k < 2; k++) {
        wchar_t base[MAX_PATH];
        if (SHGetFolderPathW(NULL, known[k], NULL, 0, base) != S_OK) continue;
        size_t n = wcslen(base);
        if (!_wcsnicmp(path, base, n) && path[n] == L'\\') return true;
    }
    return false;
}
// 이름이 우리 꼴이고, 우리 프로그램이 실제로 그 안에 있는가 (이름이 `rubrakey` 인 소스 저장소 뿌리 같은 곳을 거른다).
static bool DedicatedFolderFor(const wchar_t *dir, bool legacy) {
    if (!(legacy ? DedicatedNameFor(dir, true) : DedicatedName(dir))) return false;
    static const wchar_t *const rbkMarks[] = { L"rubrakey.dll", L"rubrakey32.dll", L"rubrakey.exe", NULL };
    static const wchar_t *const jamoMarks[] = { L"jamotong.dll", L"jamotong32.dll", L"jamotong.exe", NULL };
    const wchar_t *const *marks = legacy ? jamoMarks : rbkMarks;
    for (int i = 0; marks[i]; i++) {
        wchar_t p[MAX_PATH * 2];
        _snwprintf(p, MAX_PATH * 2, L"%ls\\%ls", dir, marks[i]);
        if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) return true;
    }
    return false;
}
static bool DedicatedFolder(const wchar_t *dir) { return DedicatedFolderFor(dir, false); }
static void CleanFolder(const wchar_t *dir, bool legacy) {
    if (IsKnownRoot(dir)) { DeleteTree(dir); return; }
    if (legacy && IsKnownRootFor(dir, true)) { DeleteTree(dir); return; }
    if (IsReparse(dir)) return;   // 연결 지점은 따라가지 않는다
    // 사용자가 고른 폴더(예: Downloads, 소스 폴더): 우리 파일만 지우고 하위 폴더는 건드리지 않는다.
    //   흔한 이름(README·LICENSE …)은 폴더 이름이 rubrakey*/jamotong* 일 때만 — 아니면 남기고 적어 둔다.
    bool dedicated = legacy ? DedicatedFolderFor(dir, true) : DedicatedFolder(dir);
    wchar_t pat[MAX_PATH * 2 + 4];
    _snwprintf(pat, MAX_PATH * 2 + 4, L"%ls\\*", dir);
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        bool sure = legacy ? OurFileSureFor(fd.cFileName, true) : OurFileSure(fd.cFileName);
        if (!sure && !OurFileShipped(fd.cFileName)) continue;
        if (!sure && !dedicated) { Log(L"  left in place (a common name in a folder not named rubrakey*): %ls\\%ls", dir, fd.cFileName); continue; }
        wchar_t p[MAX_PATH * 2];
        _snwprintf(p, MAX_PATH * 2, L"%ls\\%ls", dir, fd.cFileName);
        SetFileAttributesW(p, FILE_ATTRIBUTE_NORMAL);
        if (!DeleteFileW(p)) Later(p);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    RemoveDirectoryW(dir);   // only if now empty
}
typedef HRESULT (WINAPI *RegProc)(void);
static void UnregisterTip(int kind, const wchar_t *path) {
    // 관리자 권한으로 등록된 경로의 DLL 을 불러 실행한다 — 사용자가 쓸 수 있는 폴더의 것이면 그 코드가 관리자로 돈다.
    // Program Files 밖이면 불러 보지 않는다 (키는 아래에서 직접 지운다).
    if (!UnderProgramFiles(path)) { Log(L"  skipped (not under Program Files): %ls", path); return; }
    if (kind == K_TIP64) {
        HMODULE m = LoadLibraryExW(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (m) {
            RegProc p = (RegProc)(void *)GetProcAddress(m, "DllUnregisterServer");
            HRESULT hr = p ? p() : E_FAIL;
            Log(L"  DllUnregisterServer %ls -> 0x%08lx", path, (unsigned long)hr);
            FreeLibrary(m);
        }
    } else {
        wchar_t win[MAX_PATH], cmd[MAX_PATH * 3];
        GetWindowsDirectoryW(win, MAX_PATH);
        _snwprintf(cmd, MAX_PATH * 3, L"\"%ls\\SysWOW64\\regsvr32.exe\" /u /s \"%ls\"", win, path);
        STARTUPINFOW si = { .cb = sizeof si };
        PROCESS_INFORMATION pi;
        if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            WaitForSingleObject(pi.hProcess, 60000);
            CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        }
        Log(L"  regsvr32 /u %ls", path);
    }
}
static DWORD WINAPI Worker(LPVOID arg) {
    uintptr_t flags = (uintptr_t)arg;
    bool userData = (flags & 1u) != 0;
    bool includeJamo = (flags & 2u) != 0;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    g_reboot = false;
    int failed = 0;
    for (int i = 0; i < g_count; i++) if (g_items[i].kind == K_PROC) {   // the manager and the UI helper hold rubrakey.exe / jamotong.exe
        HANDLE p = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, wcstoul(g_items[i].data, NULL, 10));
        if (p) { TerminateProcess(p, 0); WaitForSingleObject(p, 5000); CloseHandle(p); }
    }
    MsiSetInternalUI(INSTALLUILEVEL_NONE, NULL);
    for (int pass = 0; pass < 2; pass++)   // packs first, then main IME product
        for (int i = 0; i < g_count; i++) {
            Item *it = &g_items[i];
            if (it->kind != (pass ? K_PRODUCT : K_PACK)) continue;
            wchar_t s[700];
            _snwprintf(s, 700, T(L"Removing %ls ...", L"%ls 지우는 중 ..."), it->label);
            Status(s);
            UINT r = MsiConfigureProductExW(it->data, INSTALLLEVEL_DEFAULT, INSTALLSTATE_ABSENT, L"REBOOT=ReallySuppress MSIRESTARTMANAGERCONTROL=Disable");
            Log(L"  msi remove %ls -> %u", it->data, r);
            if (r == ERROR_SUCCESS_REBOOT_REQUIRED || r == ERROR_SUCCESS_REBOOT_INITIATED) g_reboot = true;
            else if (r != ERROR_SUCCESS && r != ERROR_UNKNOWN_PRODUCT) failed++;
        }
    // What the installers did not take with them: look again
    Status(T(L"Removing what is left ...", L"남은 것을 지우는 중 ..."));
    Scan(includeJamo);
    for (int i = 0; i < g_count; i++) {
        Item *it = &g_items[i];
        switch (it->kind) {
        case K_TIP64: case K_TIP32: UnregisterTip(it->kind, it->data); break;
        default: break;
        }
    }
    for (int i = 0; i < g_count; i++) {
        Item *it = &g_items[i];
        switch (it->kind) {
        case K_TIP64: case K_TIP32: {   // still there after unregistering (a damaged install): the keys go
            wchar_t key[160];
            _snwprintf(key, 160, it->kind == K_TIP64 ? L"SOFTWARE\\Classes\\CLSID\\%ls" : L"SOFTWARE\\Classes\\WOW6432Node\\CLSID\\%ls",
                       BrandClsid(it->legacy));
            RegDeleteTreeW(HKEY_LOCAL_MACHINE, key);
            break;
        }
        case K_TIPKEY: {
            HKEY h;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\CTF\\TIP", 0, KEY_ALL_ACCESS | it->view, &h) == ERROR_SUCCESS) {
                RegDeleteTreeW(h, BrandClsid(it->legacy));
                RegCloseKey(h);
            }
            break;
        }
        case K_IMM:
            if (wcscmp(it->data, L"file")) {
                wchar_t key[160];
                _snwprintf(key, 160, L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts\\%ls", it->data);
                RegDeleteTreeW(HKEY_LOCAL_MACHINE, key);
            } else {
                wchar_t sys[MAX_PATH], p[MAX_PATH];
                GetSystemDirectoryW(sys, MAX_PATH);
                _snwprintf(p, MAX_PATH, L"%ls\\jamotong.ime", sys);
                if (!DeleteFileW(p)) Later(p);
                if (GetSystemWow64DirectoryW(sys, MAX_PATH)) {
                    _snwprintf(p, MAX_PATH, L"%ls\\jamotong.ime", sys);
                    if (!DeleteFileW(p)) Later(p);
                }
            }
            break;
        case K_DIR: CleanFolder(it->data, it->legacy); break;
        case K_PDATA: DeleteTree(it->data); break;
        case K_MREG: {
            HKEY h;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE", 0, KEY_ALL_ACCESS | it->view, &h) == ERROR_SUCCESS) {
                RegDeleteTreeW(h, BrandName(it->legacy));
                RegCloseKey(h);
            }
            break;
        }
        case K_UREG: {
            wchar_t key[64];
            _snwprintf(key, 64, L"Software\\%ls", BrandName(it->legacy));
            RegDeleteTreeW(HKEY_CURRENT_USER, key);
            break;
        }
        case K_ULIST: {
            wchar_t lang[MAX_PATH * 2];
            lstrcpynW(lang, it->data, MAX_PATH * 2);
            wchar_t *bar = wcschr(lang, L'|');
            if (!bar) break;
            *bar = 0;
            wchar_t key[300];
            _snwprintf(key, 300, L"Control Panel\\International\\User Profile\\%ls", lang);
            RegDeleteKeyValueW(HKEY_CURRENT_USER, key, bar + 1);
            break;
        }
        case K_UDATA: if (userData) DeleteTree(it->data); break;
        default: break;
        }
    }
    Scan(includeJamo);
    int left = 0;
    for (int i = 0; i < g_count; i++) if (g_items[i].kind != K_UDATA && g_items[i].kind != K_PROC) left++;
    Log(L"done: %d failed, %d left, restart %d", failed, left, (int)(g_reboot || g_pending));
    NotifyDone(g_wnd, failed, left);
    CoUninitialize();
    return 0;
}

// ── window ───────────────────────────────────────────────────────────────────────────
enum { ID_LIST = 100, ID_CHK_JAMO, ID_CHK, ID_REMOVE, ID_SCAN, ID_CLOSE };
static bool IncludeJamo(void) { return SendMessageW(g_chkJamo, BM_GETCHECK, 0, 0) == BST_CHECKED; }
static void Fill(void) {
    SendMessageW(g_list, LB_RESETCONTENT, 0, 0);
    int width = 0;
    HDC dc = GetDC(g_list);
    HFONT of = (HFONT)SelectObject(dc, g_font);
    int real = 0;
    for (int i = 0; i < g_count; i++) {
        SendMessageW(g_list, LB_ADDSTRING, 0, (LPARAM)g_items[i].label);
        SIZE sz;
        GetTextExtentPoint32W(dc, g_items[i].label, (int)wcslen(g_items[i].label), &sz);
        if (sz.cx > width) width = sz.cx;
        if (g_items[i].kind != K_UDATA) real++;
    }
    SelectObject(dc, of);
    ReleaseDC(g_list, dc);
    SendMessageW(g_list, LB_SETHORIZONTALEXTENT, (WPARAM)(width + 20), 0);
    if (g_count == 0) {
        SendMessageW(g_list, LB_ADDSTRING, 0, (LPARAM)(IncludeJamo()
            ? T(L"Nothing of RubraKey or Jamotong was found on this PC.", L"이 PC 에 루브라키나 자모통이 남긴 것이 없습니다.")
            : T(L"Nothing of RubraKey was found on this PC.", L"이 PC 에 루브라키가 남긴 것이 없습니다.")));
    }
    EnableWindow(g_btnRemove, real > 0 || (g_count > 0 && SendMessageW(g_chk, BM_GETCHECK, 0, 0) == BST_CHECKED));
    SetWindowTextW(g_status, g_pending
        ? T(L"A restart is still pending from an earlier removal. Restart Windows, then run this tool again.",
            L"앞선 제거가 재부팅을 기다리고 있습니다. Windows 를 다시 시작한 뒤 이 도구를 다시 실행하세요.")
        : real ? T(L"Remove all deletes everything listed above.", L"'모두 지우기'는 위에 보이는 것을 모두 지웁니다.")
               : T(L"Nothing to remove.", L"지울 것이 없습니다."));
}
static HWND Ctl(const wchar_t *cls, const wchar_t *text, DWORD style, int id) {
    HWND h = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, g_wnd, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)g_font, TRUE);
    return h;
}
static void Layout(int w, int h, int dpi) {
    int m = MulDiv(12, dpi, 96), bh = MulDiv(30, dpi, 96), bw = MulDiv(130, dpi, 96), lh = MulDiv(20, dpi, 96);
    HWND intro = GetDlgItem(g_wnd, 99);
    MoveWindow(intro, m, m, w - 2 * m, lh * 3, TRUE);
    int top = m + lh * 3 + m / 2;
    int chk1H = MulDiv(24, dpi, 96);
    int chk2H = lh * 2;
    int bottomReserved = chk1H + chk2H + lh * 2 + bh + m * 3;
    int listH = h - top - bottomReserved;
    if (listH < lh * 3) listH = lh * 3;
    MoveWindow(g_list, m, top, w - 2 * m, listH, TRUE);
    int cy = top + listH + m / 2;
    MoveWindow(g_chkJamo, m, cy, w - 2 * m, chk1H, TRUE);
    MoveWindow(g_chk, m, cy + chk1H, w - 2 * m, chk2H, TRUE);
    MoveWindow(g_status, m, cy + chk1H + chk2H, w - 2 * m, lh * 2, TRUE);
    int by = h - m - bh;
    MoveWindow(g_btnRemove, m, by, bw, bh, TRUE);
    MoveWindow(g_btnScan, m * 2 + bw, by, bw, bh, TRUE);
    MoveWindow(g_btnClose, w - m - bw, by, bw, bh, TRUE);
}
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_wnd = hwnd;
        UINT dpi = GetDpiForWindow(hwnd);
        NONCLIENTMETRICSW ncm = { .cbSize = sizeof ncm };
        SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof ncm, &ncm, 0, dpi);
        g_font = CreateFontIndirectW(&ncm.lfMessageFont);
        wchar_t intro[700];
        _snwprintf(intro, 700, T(L"RubraKey Cleanup %ls removes every version of RubraKey from this PC: the installer (any version), a registration without an installer and what they left behind. Your settings stay unless you tick the box.",
                                 L"루브라키 정리 %ls 는 이 PC 에서 루브라키의 모든 판을 지웁니다: 설치본(어느 판이든), 설치기 없이 한 등록과 그것들이 남긴 것. 내 설정은 아래 칸을 체크하지 않으면 남습니다."),
                   RUBRAKEY_VERSION);
        HWND it = Ctl(L"STATIC", intro, 0, 99);
        (void)it;
        g_list = Ctl(L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | WS_HSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOSEL, ID_LIST);
        g_chkJamo = Ctl(L"BUTTON", T(L"Also remove legacy Jamotong (every version, if installed)", L"구버전 자모통(Jamotong)도 함께 지우기 (설치되어 있을 때)"), BS_AUTOCHECKBOX, ID_CHK_JAMO);
        g_chk = Ctl(L"BUTTON", T(L"Also remove my settings, layouts and dictionaries (%APPDATA%\\RubraKey, and %APPDATA%\\Jamotong if ticked)",
                                 L"내 설정·자판·사전도 지우기 (%APPDATA%\\RubraKey, 자모통 선택 시 %APPDATA%\\Jamotong 포함)"), BS_AUTOCHECKBOX | BS_MULTILINE, ID_CHK);
        g_status = Ctl(L"STATIC", L"", 0, 0);
        g_btnRemove = Ctl(L"BUTTON", T(L"Remove all", L"모두 지우기"), BS_DEFPUSHBUTTON, ID_REMOVE);
        g_btnScan = Ctl(L"BUTTON", T(L"Look again", L"다시 찾기"), 0, ID_SCAN);
        g_btnClose = Ctl(L"BUTTON", T(L"Close", L"닫기"), 0, ID_CLOSE);
        Scan(false);
        Fill();
        return 0;
    }
    case WM_SIZE: Layout(LOWORD(lp), HIWORD(lp), (int)GetDpiForWindow(hwnd)); return 0;
    case WM_GETMINMAXINFO: {
        int dpi = (int)GetDpiForWindow(hwnd);
        ((MINMAXINFO *)lp)->ptMinTrackSize.x = MulDiv(560, dpi, 96);
        ((MINMAXINFO *)lp)->ptMinTrackSize.y = MulDiv(440, dpi, 96);
        return 0;
    }
    case WM_COMMAND:
        if (g_busy) return 0;
        switch (LOWORD(wp)) {
        case ID_CHK_JAMO:
        case ID_SCAN: Scan(IncludeJamo()); Fill(); return 0;
        case ID_CHK: Fill(); return 0;
        case ID_CLOSE: DestroyWindow(hwnd); return 0;
        case ID_REMOVE: {
            bool jamo = IncludeJamo();
            const wchar_t *q = jamo
                ? T(L"Remove everything listed (including legacy Jamotong)? Programs that use them keep working with another input method.",
                    L"보이는 것(자모통 포함)을 모두 지울까요? 쓰던 프로그램은 다른 입력기로 계속 쓸 수 있습니다.")
                : T(L"Remove everything listed? Programs that use RubraKey keep working with another input method.",
                    L"보이는 것을 모두 지울까요? 루브라키를 쓰던 프로그램은 다른 입력기로 계속 쓸 수 있습니다.");
            if (MessageBoxW(hwnd, q, T(L"RubraKey Cleanup", L"루브라키 정리"), MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
            g_busy = true;
            EnableWindow(g_btnRemove, FALSE); EnableWindow(g_btnScan, FALSE); EnableWindow(g_btnClose, FALSE);
            EnableWindow(g_chkJamo, FALSE); EnableWindow(g_chk, FALSE);
            bool user = SendMessageW(g_chk, BM_GETCHECK, 0, 0) == BST_CHECKED;
            uintptr_t flags = (user ? 1u : 0u) | (jamo ? 2u : 0u);
            HANDLE th = CreateThread(NULL, 0, Worker, (LPVOID)flags, 0, NULL);
            if (th) CloseHandle(th);
            else {
                g_busy = false;
                EnableWindow(g_btnRemove, TRUE); EnableWindow(g_btnScan, TRUE); EnableWindow(g_btnClose, TRUE);
                EnableWindow(g_chkJamo, TRUE); EnableWindow(g_chk, TRUE);
            }
            return 0;
        }
        }
        break;
    case WM_STATUS: SetWindowTextW(g_status, (wchar_t *)lp); free((void *)lp); return 0;
    case WM_DONE: {
        g_busy = false;
        Fill();
        EnableWindow(g_btnScan, TRUE); EnableWindow(g_btnClose, TRUE);
        EnableWindow(g_chkJamo, TRUE); EnableWindow(g_chk, TRUE);
        int failed = (int)wp, left = (int)lp;
        if (g_reboot || g_pending || left) {
            const wchar_t *t = T(L"Some files are still in use. Restart Windows, then run this tool again to finish.\n\nRestart now?",
                                 L"아직 쓰이고 있는 파일이 있습니다. Windows 를 다시 시작한 뒤 이 도구를 다시 실행해 마무리하세요.\n\n지금 다시 시작할까요?");
            SetWindowTextW(g_status, T(L"Restart Windows, then run this tool again to finish.", L"Windows 를 다시 시작한 뒤 이 도구를 다시 실행해 마무리하세요."));
            if (MessageBoxW(hwnd, t, T(L"RubraKey Cleanup", L"루브라키 정리"), MB_YESNO | MB_ICONINFORMATION) == IDYES) {
                HANDLE tok;
                if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) {
                    TOKEN_PRIVILEGES tp = { .PrivilegeCount = 1 };
                    LookupPrivilegeValueW(NULL, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid);
                    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
                    AdjustTokenPrivileges(tok, FALSE, &tp, 0, NULL, NULL);
                    CloseHandle(tok);
                }
                ExitWindowsEx(EWX_REBOOT, SHTDN_REASON_MAJOR_APPLICATION | SHTDN_REASON_FLAG_PLANNED);
            }
        } else if (failed) {
            SetWindowTextW(g_status, T(L"Some products could not be removed - see the log in %TEMP%\\rubrakey-cleanup.log.",
                                       L"지우지 못한 제품이 있습니다 - %TEMP%\\rubrakey-cleanup.log 를 보세요."));
        } else {
            const wchar_t *doneMsg = IncludeJamo()
                ? T(L"Done - nothing of RubraKey or Jamotong is left on this PC.", L"끝났습니다 - 이 PC 에 루브라키와 자모통이 남긴 것이 없습니다.")
                : T(L"Done - nothing of RubraKey is left on this PC.", L"끝났습니다 - 이 PC 에 루브라키가 남긴 것이 없습니다.");
            SetWindowTextW(g_status, doneMsg);
            MessageBoxW(hwnd, doneMsg, T(L"RubraKey Cleanup", L"루브라키 정리"), MB_OK | MB_ICONINFORMATION);
        }
        return 0;
    }
    case WM_CLOSE: if (g_busy) return 0; break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev; (void)cmd;
    g_ko = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_KOREAN;
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    _snwprintf(g_log, MAX_PATH, L"%lsrubrakey-cleanup.log", tmp);
    Log(L"== RubraKey Cleanup %ls", RUBRAKEY_VERSION);
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);
    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(100));
    wc.lpszClassName = L"RubraKeyCleanup";
    RegisterClassW(&wc);
    HWND w = CreateWindowExW(0, L"RubraKeyCleanup", T(L"RubraKey Cleanup", L"루브라키 정리"), WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, 760, 560, NULL, NULL, inst, NULL);
    if (!w) return 1;
    UINT dpi = GetDpiForWindow(w);
    SetWindowPos(w, NULL, 0, 0, MulDiv(760, (int)dpi, 96), MulDiv(560, (int)dpi, 96), SWP_NOMOVE | SWP_NOZORDER);
    ShowWindow(w, show);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(w, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    return 0;
}
