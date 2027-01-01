#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <wincodec.h>
#include <string>
#include <vector>
#include <algorithm>
#include <cwctype>
#include <atomic>
#include <shlwapi.h>
#include <set>
#include <utility>

#ifdef _MSC_VER
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "windowscodecs.lib")
#endif

static const wchar_t* kAppName = L"LuckyUninstaller";
static const wchar_t* kVersion = L"0.1.3";

struct App {
    std::wstring name, version, publisher, installDir, uninstallString, modifyPath;
    std::wstring displayIcon, installDate, regFullPath, keyName, packageFullName, packageFamilyName;
    HKEY root = nullptr;
    REGSAM view = 0;
    unsigned long long sizeKB = 0;
    bool isStore = false;
    bool recent = false;
};

struct Leftover {
    int type = 0; // 0 file/dir, 1 registry, 2 shortcut
    std::wstring path;
    HKEY root = nullptr;
    REGSAM view = 0;
    std::wstring subkey;
    bool high = false;
    bool checked = false;
};

static HWND g_hwnd = nullptr, g_list = nullptr, g_search = nullptr, g_status = nullptr;
static HIMAGELIST g_images = nullptr;
static std::vector<App> g_apps;
static std::vector<int> g_view;
static bool g_storeView = false;
static int g_darkMode = 0; // 0 system, 1 light, 2 dark
static int g_sortCol = 0;
static bool g_sortAsc = true;
static HFONT g_font = nullptr;
static HBRUSH g_bgBrush = nullptr;
static const int kColWidths[] = {340, 100, 110, 180, 120};
static std::atomic<int> g_loadGen{0};
#define WM_APP_SIZE_DONE (WM_APP + 10)

enum {
    ID_SEARCH = 1001, ID_LIST, ID_STATUS,
    IDM_EXPORT = 2001, IDM_EXIT, IDM_UNINSTALL, IDM_MODIFY, IDM_FORCE, IDM_FORCE_BATCH,
    IDM_REMOVE_ENTRY, IDM_REMOVE_BATCH, IDM_OPEN_DIR, IDM_OPEN_REG, IDM_WEB_SEARCH, IDM_REFRESH,
    IDM_RESET_COLS,
    IDM_VIEW_DESKTOP, IDM_VIEW_STORE, IDM_DARK_SYSTEM, IDM_DARK_LIGHT, IDM_DARK_DARK,
    IDM_ABOUT, IDM_GITHUB
};

static std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}
static std::wstring Trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) a++;
    while (b > a && iswspace(s[b - 1])) b--;
    return s.substr(a, b - a);
}
static bool StartsWithI(const std::wstring& s, const std::wstring& p) {
    return s.size() >= p.size() && Lower(s.substr(0, p.size())) == Lower(p);
}
static std::wstring ExpandEnv(const std::wstring& s) {
    if (s.find(L'%') == std::wstring::npos) return s;
    DWORD n = ExpandEnvironmentStringsW(s.c_str(), nullptr, 0);
    if (!n) return s;
    std::wstring out(n, L'\0');
    ExpandEnvironmentStringsW(s.c_str(), &out[0], n);
    out.resize(wcslen(out.c_str()));
    return out;
}
static std::wstring RegStr(HKEY key, const wchar_t* name) {
    DWORD type = 0, size = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &size) != ERROR_SUCCESS || !size) return L"";
    if (type != REG_SZ && type != REG_EXPAND_SZ) return L"";
    std::wstring out(size / sizeof(wchar_t) + 1, L'\0');
    if (RegQueryValueExW(key, name, nullptr, nullptr, (LPBYTE)&out[0], &size) != ERROR_SUCCESS) return L"";
    out.resize(wcslen(out.c_str()));
    return type == REG_EXPAND_SZ ? ExpandEnv(out) : out;
}
static DWORD RegDword(HKEY key, const wchar_t* name, DWORD def = 0) {
    DWORD v = def, size = sizeof(v), type = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, (LPBYTE)&v, &size) == ERROR_SUCCESS && type == REG_DWORD) return v;
    return def;
}
static bool RegDwordOpt(HKEY key, const wchar_t* name, DWORD& out) {
    DWORD size = sizeof(out), type = 0;
    return RegQueryValueExW(key, name, nullptr, &type, (LPBYTE)&out, &size) == ERROR_SUCCESS && type == REG_DWORD;
}
static bool PathExists(const std::wstring& p) {
    return !p.empty() && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}
static std::wstring CanonPath(const std::wstring& p) {
    if (p.empty()) return L"";
    std::wstring s = ExpandEnv(Trim(p));
    while (s.size() > 3 && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
    DWORD n = GetFullPathNameW(s.c_str(), 0, nullptr, nullptr);
    if (!n) return Lower(s);
    std::wstring out(n, L'\0');
    GetFullPathNameW(s.c_str(), n, &out[0], nullptr);
    out.resize(wcslen(out.c_str()));
    while (out.size() > 3 && out.back() == L'\\') out.pop_back();
    return Lower(out);
}
static std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &p))) return L"";
    std::wstring out = p;
    CoTaskMemFree(p);
    return out;
}
static std::vector<std::wstring> ProtectedRoots() {
    std::vector<std::wstring> roots;
    wchar_t buf[MAX_PATH];
    if (GetWindowsDirectoryW(buf, MAX_PATH)) roots.push_back(buf);
    if (GetSystemDirectoryW(buf, MAX_PATH)) roots.push_back(buf);
    for (auto id : {FOLDERID_ProgramFiles, FOLDERID_ProgramFilesX86, FOLDERID_ProgramData,
                    FOLDERID_Profile, FOLDERID_LocalAppData, FOLDERID_RoamingAppData,
                    FOLDERID_Desktop, FOLDERID_PublicDesktop, FOLDERID_StartMenu, FOLDERID_CommonStartMenu,
                    FOLDERID_Documents, FOLDERID_Downloads}) {
        std::wstring p = KnownFolder(id);
        if (!p.empty()) roots.push_back(p);
    }
    return roots;
}
static bool IsProtectedPath(const std::wstring& raw) {
    std::wstring p = CanonPath(raw);
    if (p.size() <= 3) return true;
    std::wstring win = CanonPath(KnownFolder(FOLDERID_Windows));
    if (!win.empty() && (p == win || StartsWithI(p, win + L"\\"))) return true;
    for (auto& r : ProtectedRoots()) {
        std::wstring c = CanonPath(r);
        if (p == c) return true;
        if (StartsWithI(c, p + L"\\")) return true;
    }
    int depth = 0;
    for (wchar_t c : p) if (c == L'\\') depth++;
    return depth < 2;
}
static std::atomic<bool> g_deleteCancel{false};
static bool DeleteTree(const std::wstring& raw) {
    if (g_deleteCancel) return false;
    std::wstring p = Trim(raw);
    if (p.empty() || IsProtectedPath(p) || !PathExists(p)) return false;
    DWORD attr = GetFileAttributesW(p.c_str());
    if (!(attr & FILE_ATTRIBUTE_DIRECTORY) || (attr & FILE_ATTRIBUTE_REPARSE_POINT)) {
        SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
        return DeleteFileW(p.c_str()) != FALSE;
    }
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((p + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") && wcscmp(fd.cFileName, L".."))
                DeleteTree(p + L"\\" + fd.cFileName);
            if (g_deleteCancel) break;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
    return RemoveDirectoryW(p.c_str()) != FALSE;
}
static std::wstring FormatSize(unsigned long long kb) {
    if (!kb) return L"";
    wchar_t buf[64];
    if (kb < 1024) swprintf(buf, 64, L"%llu KB", kb);
    else if (kb < 1024 * 1024) swprintf(buf, 64, L"%.1f MB", kb / 1024.0);
    else swprintf(buf, 64, L"%.2f GB", kb / 1048576.0);
    return buf;
}
static unsigned long long DirSizeKB(const std::wstring& root) {
    unsigned long long bytes = 0;
    long long files = 0;
    std::vector<std::wstring> stack{root};
    while (!stack.empty()) {
        std::wstring dir = stack.back();
        stack.pop_back();
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                stack.push_back(dir + L"\\" + fd.cFileName);
            } else {
                bytes += ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
                if (++files > 500000) { FindClose(h); return 0; }
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return (bytes + 1023) / 1024;
}
static std::wstring FormatDate(const std::wstring& d) {
    if (d.size() == 8 && std::all_of(d.begin(), d.end(), [](wchar_t c) { return iswdigit(c); }))
        return d.substr(0, 4) + L"-" + d.substr(4, 2) + L"-" + d.substr(6, 2);
    return d;
}
static bool IsRecent(const std::wstring& d) {
    if (d.size() != 8) return false;
    SYSTEMTIME st{};
    st.wYear = (WORD)_wtoi(d.substr(0, 4).c_str());
    st.wMonth = (WORD)_wtoi(d.substr(4, 2).c_str());
    st.wDay = (WORD)_wtoi(d.substr(6, 2).c_str());
    if (!st.wYear || !st.wMonth || !st.wDay) return false;
    FILETIME ft, now;
    if (!SystemTimeToFileTime(&st, &ft)) return false;
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER a{ft.dwLowDateTime, ft.dwHighDateTime}, b{now.dwLowDateTime, now.dwHighDateTime};
    if (a.QuadPart > b.QuadPart) return false;
    return (b.QuadPart - a.QuadPart) <= 7ULL * 24 * 3600 * 10000000ULL;
}

static void EnumerateDesktop(std::vector<App>& out) {
    struct Root { HKEY root; REGSAM view; const wchar_t* label; };
    const Root roots[] = {
        {HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY, L"HKEY_LOCAL_MACHINE"},
        {HKEY_LOCAL_MACHINE, KEY_WOW64_32KEY, L"HKEY_LOCAL_MACHINE"},
        {HKEY_CURRENT_USER, KEY_WOW64_64KEY, L"HKEY_CURRENT_USER"},
        {HKEY_CURRENT_USER, KEY_WOW64_32KEY, L"HKEY_CURRENT_USER"},
    };
    const wchar_t* sub = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
    std::set<std::wstring> seen;
    for (auto& r : roots) {
        HKEY key;
        if (RegOpenKeyExW(r.root, sub, 0, KEY_READ | r.view, &key) != ERROR_SUCCESS) continue;
        DWORD count = 0, maxLen = 0;
        RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &count, &maxLen, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
        for (DWORD i = 0; i < count; i++) {
            std::wstring name(maxLen + 2, L'\0');
            DWORD len = (DWORD)name.size();
            if (RegEnumKeyExW(key, i, &name[0], &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) continue;
            name.resize(len);
            HKEY subkey;
            if (RegOpenKeyExW(key, name.c_str(), 0, KEY_READ | r.view, &subkey) != ERROR_SUCCESS) continue;
            App app;
            app.name = Trim(RegStr(subkey, L"DisplayName"));
            app.uninstallString = Trim(RegStr(subkey, L"UninstallString"));
            app.modifyPath = Trim(RegStr(subkey, L"ModifyPath"));
            bool systemComponent = RegDword(subkey, L"SystemComponent") == 1;
            std::wstring parent = RegStr(subkey, L"ParentKeyName");
            std::wstring releaseType = Lower(RegStr(subkey, L"ReleaseType"));
            if (!app.name.empty() && !systemComponent && parent.empty() &&
                releaseType.find(L"update") == std::wstring::npos &&
                (!app.uninstallString.empty() || !app.modifyPath.empty())) {
                app.version = RegStr(subkey, L"DisplayVersion");
                app.publisher = RegStr(subkey, L"Publisher");
                app.installDir = Trim(RegStr(subkey, L"InstallLocation"));
                app.displayIcon = RegStr(subkey, L"DisplayIcon");
                app.installDate = RegStr(subkey, L"InstallDate");
                app.sizeKB = RegDword(subkey, L"EstimatedSize");
                app.root = r.root;
                app.view = r.view;
                app.keyName = name;
                app.regFullPath = std::wstring(r.label) + L"\\" + sub + L"\\" + name;
                app.recent = IsRecent(app.installDate);
                std::wstring dedupe = Lower(app.name + L"|" + app.version + L"|" + app.uninstallString);
                if (seen.insert(dedupe).second) out.push_back(app);
            }
            RegCloseKey(subkey);
        }
        RegCloseKey(key);
    }
}
static std::wstring PrettyPackageName(const std::wstring& full) {
    std::wstring name = full.substr(0, full.find(L'_'));
    size_t dot = name.rfind(L'.');
    if (dot != std::wstring::npos) name = name.substr(dot + 1);
    std::wstring out;
    for (size_t i = 0; i < name.size(); i++) {
        if (i && iswupper(name[i]) && iswlower(name[i - 1])) out += L' ';
        out += name[i];
    }
    return out;
}

static std::wstring XmlUnescape(std::wstring v) {
    struct E { const wchar_t* from; wchar_t to; };
    for (auto e : {E{L"&lt;", L'<'}, E{L"&gt;", L'>'}, E{L"&quot;", L'"'}, E{L"&apos;", L'\''}, E{L"&amp;", L'&'}}) {
        size_t pos;
        while ((pos = v.find(e.from)) != std::wstring::npos) v.replace(pos, wcslen(e.from), 1, e.to);
    }
    return Trim(v);
}
static std::wstring ManifestXml(const std::wstring& dir) {
    if (dir.empty()) return L"";
    HANDLE f = CreateFileW((dir + L"\\AppxManifest.xml").c_str(), GENERIC_READ, FILE_SHARE_READ,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return L"";
    LARGE_INTEGER sz;
    std::string raw;
    if (GetFileSizeEx(f, &sz) && sz.QuadPart > 0 && sz.QuadPart < 4 * 1024 * 1024) {
        raw.resize((size_t)sz.QuadPart);
        DWORD read = 0;
        ReadFile(f, &raw[0], (DWORD)raw.size(), &read, nullptr);
        raw.resize(read);
    }
    CloseHandle(f);
    if (raw.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, raw.data(), (int)raw.size(), nullptr, 0);
    if (!n) return L"";
    std::wstring xml(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, raw.data(), (int)raw.size(), &xml[0], n);
    return xml;
}
static std::wstring ManifestValue(const std::wstring& xml, const wchar_t* tag) {
    if (xml.empty()) return L"";
    std::wstring open = std::wstring(L"<") + tag + L">";
    std::wstring close = std::wstring(L"</") + tag + L">";
    size_t a = xml.find(open);
    if (a == std::wstring::npos) return L"";
    a += open.size();
    size_t b = xml.find(close, a);
    if (b == std::wstring::npos) return L"";
    return XmlUnescape(xml.substr(a, b - a));
}
static std::wstring ManifestAttr(const std::wstring& xml, const wchar_t* element, const wchar_t* attr) {
    if (xml.empty()) return L"";
    std::wstring needle = std::wstring(L"<") + element;
    size_t pos = 0;
    while ((pos = xml.find(needle, pos)) != std::wstring::npos) {
        size_t after = pos + needle.size();
        if (after < xml.size() && (iswspace(xml[after]) || xml[after] == L'>' || xml[after] == L'/')) {
            size_t end = xml.find(L'>', after);
            if (end == std::wstring::npos) return L"";
            std::wstring tagText = xml.substr(after, end - after);
            std::wstring key = std::wstring(attr) + L"=\"";
            size_t a = tagText.find(key);
            if (a == std::wstring::npos) return L"";
            a += key.size();
            size_t b = tagText.find(L'"', a);
            if (b == std::wstring::npos) return L"";
            return XmlUnescape(tagText.substr(a, b - a));
        }
        pos = after;
    }
    return L"";
}
static bool IsIndirectString(const std::wstring& v) {
    return StartsWithI(v, L"@{") || StartsWithI(v, L"ms-resource");
}
static std::wstring ResolveIndirect(const std::wstring& value, const std::wstring& packageFullName) {
    std::wstring v = Trim(value);
    if (v.empty()) return L"";
    if (!IsIndirectString(v)) return v;
    std::vector<std::wstring> candidates;
    if (StartsWithI(v, L"@{")) {
        candidates.push_back(v);
    } else {
        std::wstring key = v.substr(11);
        while (!key.empty() && (key[0] == L':' || key[0] == L'/')) key.erase(key.begin());
        std::wstring identity = packageFullName.substr(0, packageFullName.find(L'_'));
        candidates.push_back(L"@{" + packageFullName + L"?ms-resource://" + identity + L"/Resources/" + key + L"}");
        candidates.push_back(L"@{" + packageFullName + L"?ms-resource:///" + key + L"}");
        candidates.push_back(L"@{" + packageFullName + L"?ms-resource://" + identity + L"/" + key + L"}");
    }
    for (auto& c : candidates) {
        wchar_t buf[1024] = L"";
        if (SUCCEEDED(SHLoadIndirectString(c.c_str(), buf, 1024, nullptr)) && buf[0] &&
            !IsIndirectString(Trim(buf)))
            return Trim(buf);
    }
    return L"";
}
static bool IsGuidName(std::wstring s) {
    s = Trim(s);
    if (s.size() >= 2 && s.front() == L'{' && s.back() == L'}') s = s.substr(1, s.size() - 2);
    if (s.size() != 36) return false;
    for (size_t i = 0; i < s.size(); i++) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (s[i] != L'-') return false;
        } else if (!iswxdigit(s[i])) return false;
    }
    return true;
}
static std::wstring PublisherCN(const std::wstring& identityPublisher) {
    std::wstring lower = Lower(identityPublisher);
    size_t a = lower.find(L"cn=");
    if (a == std::wstring::npos) return L"";
    a += 3;
    std::wstring v;
    bool quoted = a < identityPublisher.size() && identityPublisher[a] == L'"';
    if (quoted) a++;
    for (size_t i = a; i < identityPublisher.size(); i++) {
        wchar_t c = identityPublisher[i];
        if (quoted ? c == L'"' : c == L',') break;
        v += c;
    }
    v = Trim(v);
    return IsGuidName(v) ? L"" : v;
}
static std::wstring ResolveLogoPath(const std::wstring& dir, const std::wstring& logoRaw) {
    std::wstring logo = Trim(ExpandEnv(logoRaw));
    if (logo.empty() || dir.empty()) return L"";
    for (auto& c : logo) if (c == L'/') c = L'\\';
    bool absolute = (logo.size() > 2 && logo[1] == L':' && logo[2] == L'\\') ||
                    StartsWithI(logo, L"\\\\");
    std::wstring full = absolute ? logo : dir + L"\\" + logo;
    DWORD attr = GetFileAttributesW(full.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) return full;
    size_t slash = full.rfind(L'\\');
    if (slash == std::wstring::npos) return L"";
    std::wstring parent = full.substr(0, slash);
    std::wstring file = full.substr(slash + 1);
    size_t dot = file.find(L'.');
    std::wstring stem = dot == std::wstring::npos ? file : file.substr(0, dot);
    std::wstring best;
    int bestScore = 1000000;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((parent + L"\\" + stem + L"*.png").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return L"";
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring name = fd.cFileName;
        std::wstring rest = Lower(name.substr(stem.size()));
        if (!rest.empty() && rest[0] != L'.' && rest[0] != L'_' && rest[0] != L'-') continue;
        int score = 100;
        if (rest.find(L"targetsize-32") != std::wstring::npos) score = 10;
        else if (rest.find(L"targetsize-44") != std::wstring::npos) score = 12;
        else if (rest.find(L"targetsize-48") != std::wstring::npos) score = 14;
        else if (rest.find(L"scale-100") != std::wstring::npos) score = 20;
        else if (rest == L".png") score = 5;
        else if (rest.find(L"scale-") != std::wstring::npos) score = 30;
        if (rest.find(L"contrast") != std::wstring::npos) score += 50;
        if (rest.find(L"wide") != std::wstring::npos || rest.find(L"splash") != std::wstring::npos ||
            rest.find(L"lock") != std::wstring::npos) score += 200;
        if (score < bestScore) {
            bestScore = score;
            best = parent + L"\\" + name;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return best;
}
static std::wstring FindStoreLogo(const std::wstring& dir, const std::wstring& regLogo,
                                  const std::wstring& xml) {
    std::wstring candidates[] = {
        regLogo,
        ManifestAttr(xml, L"VisualElements", L"Square44x44Logo"),
        ManifestAttr(xml, L"VisualElements", L"Square71x71Logo"),
        ManifestValue(xml, L"Logo"),
    };
    for (auto& c : candidates) {
        std::wstring p = ResolveLogoPath(dir, c);
        if (!p.empty()) return p;
    }
    return L"";
}
static bool VersionGreater(const std::wstring& a, const std::wstring& b) {
    size_t ia = 0, ib = 0;
    while (ia < a.size() || ib < b.size()) {
        long va = 0, vb = 0;
        while (ia < a.size() && iswdigit(a[ia])) va = va * 10 + (a[ia++] - L'0');
        while (ib < b.size() && iswdigit(b[ib])) vb = vb * 10 + (b[ib++] - L'0');
        if (va != vb) return va > vb;
        if (ia < a.size() && a[ia] == L'.') ia++;
        if (ib < b.size() && b[ib] == L'.') ib++;
    }
    return false;
}
static std::wstring FileTimeToDate(FILETIME ft) {
    FILETIME local;
    SYSTEMTIME st;
    if (!FileTimeToLocalFileTime(&ft, &local) || !FileTimeToSystemTime(&local, &st)) return L"";
    wchar_t buf[16];
    swprintf(buf, 16, L"%04d%02d%02d", st.wYear, st.wMonth, st.wDay);
    return buf;
}
static void EnumerateStore(std::vector<App>& out) {
    const wchar_t* sub = L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages";
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, sub, 0, KEY_READ, &key) != ERROR_SUCCESS) return;
    DWORD count = 0, maxLen = 0;
    RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &count, &maxLen, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    for (DWORD i = 0; i < count; i++) {
        std::wstring name(maxLen + 2, L'\0');
        DWORD len = (DWORD)name.size();
        if (RegEnumKeyExW(key, i, &name[0], &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) continue;
        name.resize(len);
        HKEY subkey;
        if (RegOpenKeyExW(key, name.c_str(), 0, KEY_READ, &subkey) != ERROR_SUCCESS) continue;
        std::wstring identity = name.substr(0, name.find(L'_'));
        DWORD signatureKind = 0;
        bool hasSignatureKind = RegDwordOpt(subkey, L"SignatureKind", signatureKind);
        bool skip = IsGuidName(identity) || RegDword(subkey, L"IsFramework") ||
                    RegDword(subkey, L"IsResourcePackage") || RegDword(subkey, L"NonRemovable") ||
                    (hasSignatureKind && signatureKind == 4);
        if (!skip) {
            App app;
            app.isStore = true;
            app.packageFullName = name;
            app.packageFamilyName = RegStr(subkey, L"PackageFamilyName");
            if (app.packageFamilyName.empty()) {
                size_t last = name.rfind(L'_');
                if (last != std::wstring::npos && last + 1 < name.size())
                    app.packageFamilyName = identity + L"_" + name.substr(last + 1);
            }
            app.installDir = RegStr(subkey, L"PackageRootFolder");
            if (Lower(app.installDir).find(L"\\systemapps\\") != std::wstring::npos) {
                RegCloseKey(subkey);
                continue;
            }
            std::wstring xml = ManifestXml(app.installDir);
            std::wstring identityPublisher = ManifestAttr(xml, L"Identity", L"Publisher");
            if (!hasSignatureKind && Lower(PublisherCN(identityPublisher)) == L"microsoft windows") {
                RegCloseKey(subkey);
                continue;
            }
            app.name = ResolveIndirect(RegStr(subkey, L"DisplayName"), name);
            if (app.name.empty())
                app.name = ResolveIndirect(ManifestValue(xml, L"DisplayName"), name);
            if (app.name.empty()) app.name = PrettyPackageName(name);
            size_t first = name.find(L'_'), second = first == std::wstring::npos ? first : name.find(L'_', first + 1);
            if (first != std::wstring::npos && second != std::wstring::npos)
                app.version = name.substr(first + 1, second - first - 1);
            app.publisher = ResolveIndirect(RegStr(subkey, L"PublisherDisplayName"), name);
            if (app.publisher.empty())
                app.publisher = ResolveIndirect(ManifestValue(xml, L"PublisherDisplayName"), name);
            if (app.publisher.empty()) app.publisher = PublisherCN(identityPublisher);
            FILETIME keyTime{};
            if (RegQueryInfoKeyW(subkey, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                 nullptr, nullptr, nullptr, nullptr, &keyTime) == ERROR_SUCCESS)
                app.installDate = FileTimeToDate(keyTime);
            if (app.installDate.empty() && !app.installDir.empty()) {
                WIN32_FILE_ATTRIBUTE_DATA fad;
                if (GetFileAttributesExW(app.installDir.c_str(), GetFileExInfoStandard, &fad))
                    app.installDate = FileTimeToDate(fad.ftLastWriteTime);
            }
            app.recent = IsRecent(app.installDate);
            app.displayIcon = FindStoreLogo(app.installDir, RegStr(subkey, L"Logo"), xml);
            app.root = HKEY_CURRENT_USER;
            app.keyName = name;
            app.regFullPath = std::wstring(L"HKEY_CURRENT_USER\\") + sub + L"\\" + name;
            if (!app.name.empty()) {
                int existing = -1;
                for (int j = 0; j < (int)out.size(); j++) {
                    std::wstring other = out[j].packageFullName.substr(0, out[j].packageFullName.find(L'_'));
                    if (Lower(other) == Lower(identity)) { existing = j; break; }
                }
                if (existing < 0) out.push_back(app);
                else if (VersionGreater(app.version, out[existing].version)) out[existing] = app;
            }
        }
        RegCloseKey(subkey);
    }
    RegCloseKey(key);
}
static std::wstring IconPath(const App& app, int& index) {
    index = 0;
    std::wstring s = Trim(ExpandEnv(app.displayIcon));
    if (s.empty()) return L"";
    if (s.front() == L'"') {
        size_t end = s.find(L'"', 1);
        if (end != std::wstring::npos) {
            std::wstring rest = Trim(s.substr(end + 1));
            if (!rest.empty() && rest[0] == L',') index = _wtoi(rest.c_str() + 1);
            return s.substr(1, end - 1);
        }
    }
    size_t comma = s.rfind(L',');
    if (comma != std::wstring::npos) {
        std::wstring tail = Trim(s.substr(comma + 1));
        bool numeric = !tail.empty() && std::all_of(tail.begin() + (tail[0] == L'-' ? 1 : 0), tail.end(),
                                                    [](wchar_t c) { return iswdigit(c); });
        if (numeric) {
            index = _wtoi(tail.c_str());
            return Trim(s.substr(0, comma));
        }
    }
    return s;
}
static HICON LoadPngIcon(const std::wstring& path, int size) {
    static IWICImagingFactory* factory = nullptr;
    if (!factory && FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                           IID_PPV_ARGS(&factory))))
        return nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    if (FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                  WICDecodeMetadataCacheOnDemand, &decoder)))
        return nullptr;
    HICON icon = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* converter = nullptr;
    if (SUCCEEDED(decoder->GetFrame(0, &frame)) &&
        SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
        SUCCEEDED(scaler->Initialize(frame, size, size, WICBitmapInterpolationModeFant)) &&
        SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
        SUCCEEDED(converter->Initialize(scaler, GUID_WICPixelFormat32bppPBGRA,
                                        WICBitmapDitherTypeNone, nullptr, 0,
                                        WICBitmapPaletteTypeCustom))) {
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = size;
        bi.bmiHeader.biHeight = -size;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HBITMAP color = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (color && bits &&
            SUCCEEDED(converter->CopyPixels(nullptr, size * 4, size * size * 4, (BYTE*)bits))) {
            HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
            ICONINFO info{};
            info.fIcon = TRUE;
            info.hbmColor = color;
            info.hbmMask = mask;
            icon = CreateIconIndirect(&info);
            if (mask) DeleteObject(mask);
        }
        if (color) DeleteObject(color);
    }
    if (converter) converter->Release();
    if (scaler) scaler->Release();
    if (frame) frame->Release();
    decoder->Release();
    return icon;
}
static HICON ExtractExeIcon(const std::wstring& path, int index) {
    HICON largeIcon = nullptr, smallIcon = nullptr;
    if (ExtractIconExW(path.c_str(), index, &largeIcon, &smallIcon, 1) > 0) {
        if (largeIcon) DestroyIcon(largeIcon);
        if (smallIcon) return smallIcon;
    }
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(path.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON) && sfi.hIcon)
        return sfi.hIcon;
    return nullptr;
}
static HICON LoadAppIcon(const App& app, int size) {
    int index = 0;
    std::wstring path = IconPath(app, index);
    if (!path.empty() && PathExists(path)) {
        std::wstring lower = Lower(path);
        if (lower.size() > 4 && lower.substr(lower.size() - 4) == L".png") {
            HICON icon = LoadPngIcon(path, size);
            if (icon) return icon;
        } else if (lower.size() > 4 && lower.substr(lower.size() - 4) == L".ico") {
            HICON icon = (HICON)LoadImageW(nullptr, path.c_str(), IMAGE_ICON, size, size, LR_LOADFROMFILE);
            if (icon) return icon;
        } else {
            HICON icon = ExtractExeIcon(path, index);
            if (icon) return icon;
        }
    }
    if (!app.installDir.empty() && PathExists(app.installDir)) {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((app.installDir + L"\\*.exe").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                std::wstring lower = Lower(fd.cFileName);
                if (lower.find(L"uninstall") != std::wstring::npos ||
                    lower.find(L"setup") != std::wstring::npos ||
                    lower.find(L"install") != std::wstring::npos) continue;
                HICON icon = ExtractExeIcon(app.installDir + L"\\" + fd.cFileName, 0);
                if (icon) {
                    FindClose(h);
                    return icon;
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    return LoadIconW(nullptr, IDI_APPLICATION);
}
static void LoadSettings() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\LuckyUninstaller", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        g_darkMode = (int)RegDword(key, L"DarkMode", 0);
        g_storeView = RegDword(key, L"StoreView", 0) != 0;
        RegCloseKey(key);
    }
}
static void SaveSettings() {
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\LuckyUninstaller", 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
        DWORD v = (DWORD)g_darkMode;
        RegSetValueExW(key, L"DarkMode", 0, REG_DWORD, (LPBYTE)&v, sizeof(v));
        v = g_storeView ? 1 : 0;
        RegSetValueExW(key, L"StoreView", 0, REG_DWORD, (LPBYTE)&v, sizeof(v));
        RegCloseKey(key);
    }
}
static bool IsDark() {
    if (g_darkMode == 2) return true;
    if (g_darkMode == 1) return false;
    HKEY key;
    DWORD light = 1;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_READ, &key) == ERROR_SUCCESS) {
        light = RegDword(key, L"AppsUseLightTheme", 1);
        RegCloseKey(key);
    }
    return light == 0;
}
static void ApplyMenuTheme() {
    HMODULE ux = LoadLibraryW(L"uxtheme.dll");
    if (!ux) return;
    using SetModeFn = int (WINAPI*)(int);
    using FlushFn = void (WINAPI*)();
    using AllowFn = BOOL (WINAPI*)(HWND, BOOL);
    auto setMode = (SetModeFn)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    auto flush = (FlushFn)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(136));
    auto allow = (AllowFn)(void*)GetProcAddress(ux, MAKEINTRESOURCEA(133));
    if (setMode) setMode(g_darkMode == 2 ? 2 : g_darkMode == 1 ? 3 : 0);
    if (allow && g_hwnd) allow(g_hwnd, IsDark() ? TRUE : FALSE);
    if (flush) flush();
    if (g_hwnd) DrawMenuBar(g_hwnd);
}
static void ApplyTheme() {
    bool dark = IsDark();
    BOOL value = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(g_hwnd, 20, &value, sizeof(value));
    if (g_bgBrush) DeleteObject(g_bgBrush);
    g_bgBrush = CreateSolidBrush(dark ? RGB(32, 32, 32) : GetSysColor(COLOR_WINDOW));
    ListView_SetBkColor(g_list, dark ? RGB(32, 32, 32) : GetSysColor(COLOR_WINDOW));
    ListView_SetTextBkColor(g_list, dark ? RGB(32, 32, 32) : GetSysColor(COLOR_WINDOW));
    ListView_SetTextColor(g_list, dark ? RGB(240, 240, 240) : GetSysColor(COLOR_WINDOWTEXT));
    SetWindowTheme(g_list, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
    ApplyMenuTheme();
    InvalidateRect(g_hwnd, nullptr, TRUE);
}

static int CompareApps(int a, int b) {
    const App& x = g_apps[a];
    const App& y = g_apps[b];
    int r = 0;
    switch (g_sortCol) {
    case 1: r = (x.sizeKB < y.sizeKB) ? -1 : (x.sizeKB > y.sizeKB); break;
    case 2: r = x.installDate.compare(y.installDate); break;
    case 3: r = _wcsicmp(x.publisher.c_str(), y.publisher.c_str()); break;
    case 4: r = _wcsicmp(x.version.c_str(), y.version.c_str()); break;
    default: r = _wcsicmp(x.name.c_str(), y.name.c_str()); break;
    }
    if (r == 0) r = _wcsicmp(x.name.c_str(), y.name.c_str());
    return g_sortAsc ? r : -r;
}
static void UpdateStatus() {
    unsigned long long totalKB = 0;
    for (int idx : g_view) totalKB += g_apps[idx].sizeKB;
    wchar_t query[256] = L"";
    if (g_search) GetWindowTextW(g_search, query, 256);
    wchar_t status[256];
    if (Trim(query).empty())
        swprintf(status, 256, L"共 %zu 个程序，占用 %s", g_view.size(),
                 totalKB ? FormatSize(totalKB).c_str() : L"未知");
    else
        swprintf(status, 256, L"匹配 %zu / 共 %zu 个程序，占用 %s", g_view.size(), g_apps.size(),
                 totalKB ? FormatSize(totalKB).c_str() : L"未知");
    SendMessageW(g_status, SB_SETTEXTW, 0, (LPARAM)status);
}
struct SizeJob {
    int gen;
    std::vector<std::pair<int, std::wstring>> items;
};
struct SizeResult {
    int gen;
    std::vector<std::pair<int, unsigned long long>> sizes;
};
static DWORD WINAPI SizeThread(void* param) {
    auto* job = (SizeJob*)param;
    auto* result = new SizeResult{job->gen, {}};
    for (auto& it : job->items) {
        if (job->gen != g_loadGen.load()) break;
        unsigned long long kb = DirSizeKB(it.second);
        if (kb) result->sizes.push_back({it.first, kb});
    }
    delete job;
    if (!PostMessageW(g_hwnd, WM_APP_SIZE_DONE, 0, (LPARAM)result)) delete result;
    return 0;
}
static void StartSizeCalc() {
    auto* job = new SizeJob{g_loadGen.load(), {}};
    for (int i = 0; i < (int)g_apps.size(); i++)
        if (!g_apps[i].sizeKB && !g_apps[i].installDir.empty() && PathExists(g_apps[i].installDir))
            job->items.push_back({i, g_apps[i].installDir});
    if (job->items.empty()) { delete job; return; }
    HANDLE t = CreateThread(nullptr, 0, SizeThread, job, 0, nullptr);
    if (t) CloseHandle(t);
    else delete job;
}
static void RefreshList(bool reload) {
    if (reload) {
        g_loadGen++;
        g_apps.clear();
        if (g_storeView) EnumerateStore(g_apps);
        else EnumerateDesktop(g_apps);
    }
    wchar_t query[256] = L"";
    GetWindowTextW(g_search, query, 256);
    std::wstring q = Lower(Trim(query));
    g_view.clear();
    for (int i = 0; i < (int)g_apps.size(); i++) {
        if (q.empty() || Lower(g_apps[i].name).find(q) != std::wstring::npos ||
            Lower(g_apps[i].publisher).find(q) != std::wstring::npos)
            g_view.push_back(i);
    }
    std::sort(g_view.begin(), g_view.end(), [](int a, int b) { return CompareApps(a, b) < 0; });
    if (g_images) ImageList_Destroy(g_images);
    int iconSize = GetSystemMetrics(SM_CXSMICON);
    g_images = ImageList_Create(iconSize, iconSize, ILC_COLOR32 | ILC_MASK, (int)g_view.size(), 16);
    for (int idx : g_view) {
        HICON icon = LoadAppIcon(g_apps[idx], iconSize);
        ImageList_AddIcon(g_images, icon);
        if (icon != LoadIconW(nullptr, IDI_APPLICATION)) DestroyIcon(icon);
    }
    ListView_SetImageList(g_list, g_images, LVSIL_SMALL);
    ListView_DeleteAllItems(g_list);
    for (int row = 0; row < (int)g_view.size(); row++) {
        const App& app = g_apps[g_view[row]];
        LVITEMW item{};
        item.mask = LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM;
        item.iItem = row;
        item.iImage = row;
        item.lParam = g_view[row];
        item.pszText = const_cast<LPWSTR>(app.name.c_str());
        ListView_InsertItem(g_list, &item);
        std::wstring size = FormatSize(app.sizeKB);
        std::wstring date = FormatDate(app.installDate);
        ListView_SetItemText(g_list, row, 1, const_cast<LPWSTR>(size.c_str()));
        ListView_SetItemText(g_list, row, 2, const_cast<LPWSTR>(date.c_str()));
        ListView_SetItemText(g_list, row, 3, const_cast<LPWSTR>(app.publisher.c_str()));
        ListView_SetItemText(g_list, row, 4, const_cast<LPWSTR>(app.version.c_str()));
    }
    UpdateStatus();
    SetWindowTextW(g_hwnd, g_storeView ? L"LuckyUninstaller - 商店应用" : L"LuckyUninstaller");
    if (reload) StartSizeCalc();
}
static std::vector<int> SelectedApps() {
    std::vector<int> out;
    int row = -1;
    while ((row = ListView_GetNextItem(g_list, row, LVNI_SELECTED)) >= 0) {
        LVITEMW item{};
        item.mask = LVIF_PARAM;
        item.iItem = row;
        if (ListView_GetItem(g_list, &item)) out.push_back((int)item.lParam);
    }
    return out;
}
static bool RunAndWait(std::wstring command, bool hidden = false) {
    command = Trim(ExpandEnv(command));
    if (command.empty()) return false;
    std::wstring lower = Lower(command);
    size_t msi = lower.find(L"msiexec");
    if (msi != std::wstring::npos) {
        size_t pos = lower.find(L"/i", msi);
        if (pos != std::wstring::npos) command.replace(pos, 2, L"/X");
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    if (hidden) { si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE; }
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> cmd(command.begin(), command.end());
    cmd.push_back(L'\0');
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        wchar_t msg[512];
        swprintf(msg, 512, L"无法启动：%s\n错误代码：%lu", command.c_str(), GetLastError());
        MessageBoxW(g_hwnd, msg, kAppName, MB_OK | MB_ICONERROR);
        return false;
    }
    CloseHandle(pi.hThread);
    HCURSOR old = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    while (true) {
        DWORD r = MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, INFINITE, QS_ALLINPUT);
        if (r == WAIT_OBJECT_0) break;
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    SetCursor(old);
    CloseHandle(pi.hProcess);
    return true;
}
static bool AppStillInstalled(const App& app) {
    if (app.isStore) {
        HKEY key;
        bool ok = RegOpenKeyExW(HKEY_CURRENT_USER,
            (L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages\\" + app.packageFullName).c_str(),
            0, KEY_READ, &key) == ERROR_SUCCESS;
        if (ok) RegCloseKey(key);
        return ok;
    }
    HKEY key;
    std::wstring sub = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\" + app.keyName;
    bool ok = RegOpenKeyExW(app.root, sub.c_str(), 0, KEY_READ | app.view, &key) == ERROR_SUCCESS;
    if (ok) RegCloseKey(key);
    return ok;
}
static void ScanAndShowLeftovers(const std::vector<App>& apps);
struct WaitDlg {
    App app;
    HWND hwnd = nullptr, label = nullptr;
    int result = 1; // 0 已消失, 1 用户取消等待, 2 超时
    bool done = false;
    DWORD start = 0;
};
static LRESULT CALLBACK WaitProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* dlg = (WaitDlg*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        auto* cs = (CREATESTRUCTW*)lp;
        dlg = (WaitDlg*)cs->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)dlg);
        dlg->hwnd = hwnd;
        dlg->start = GetTickCount();
        dlg->label = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                                     12, 12, 416, 44, hwnd, nullptr, nullptr, nullptr);
        HWND btn = CreateWindowExW(0, L"BUTTON", L"取消等待", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                   164, 64, 110, 30, hwnd, (HMENU)2, nullptr, nullptr);
        SendMessageW(dlg->label, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(btn, WM_SETFONT, (WPARAM)g_font, TRUE);
        BOOL dark = IsDark() ? TRUE : FALSE;
        DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
        SetTimer(hwnd, 1, 500, nullptr);
        return 0;
    }
    case WM_TIMER: {
        if (!AppStillInstalled(dlg->app)) {
            dlg->result = 0;
            dlg->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        DWORD elapsed = GetTickCount() - dlg->start;
        if (elapsed >= 180000) {
            dlg->result = 2;
            dlg->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        std::wstring text = L"正在等待「" + dlg->app.name + L"」卸载完成… 已等待 " +
            std::to_wstring(elapsed / 1000) + L" 秒，条目消失后自动检查残留。";
        SetWindowTextW(dlg->label, text.c_str());
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == 2 || LOWORD(wp) == IDCANCEL) {
            dlg->result = 1;
            dlg->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_CLOSE:
        dlg->result = 1;
        dlg->done = true;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
static int WaitAppGone(const App& app) {
    if (!AppStillInstalled(app)) return 0;
    WaitDlg dlg;
    dlg.app = app;
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"LuckyWait", L"等待卸载完成",
        WS_POPUP | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT, 460, 140,
        g_hwnd, nullptr, GetModuleHandleW(nullptr), &dlg);
    if (!hwnd) return AppStillInstalled(app) ? 2 : 0;
    EnableWindow(g_hwnd, FALSE);
    ShowWindow(hwnd, SW_SHOW);
    MSG msg;
    while (!dlg.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    return dlg.result;
}
static void CheckLeftoversAfterUninstall(const App& app) {
    int r = WaitAppGone(app);
    RefreshList(true);
    if (r == 0 || !AppStillInstalled(app)) {
        ScanAndShowLeftovers({app});
        return;
    }
    std::wstring msg = (r == 2)
        ? L"等待超时，「" + app.name + L"」的条目仍在。可能卸载未完成，或卸载程序还在后台运行。\n\n仍然检查残留吗？"
        : L"已取消等待，「" + app.name + L"」的条目仍在。可能卸载未完成，或卸载程序还在后台运行。\n\n仍然检查残留吗？";
    if (MessageBoxW(g_hwnd, msg.c_str(), kAppName, MB_YESNO | MB_ICONQUESTION) == IDYES)
        ScanAndShowLeftovers({app});
}
static void DoUninstall(const App& app, bool modify) {
    if (app.isStore) {
        if (modify) return;
        std::wstring msg = L"确定卸载商店应用「" + app.name + L"」吗？";
        if (MessageBoxW(g_hwnd, msg.c_str(), kAppName, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
        App copy = app;
        std::wstring cmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \"Remove-AppxPackage -Package '" +
                           app.packageFullName + L"'\"";
        if (!RunAndWait(cmd, true)) return;
        CheckLeftoversAfterUninstall(copy);
        return;
    }
    std::wstring cmd = modify ? app.modifyPath : app.uninstallString;
    if (cmd.empty()) {
        MessageBoxW(g_hwnd, modify ? L"该程序没有修改入口。" : L"该程序没有卸载入口，可尝试强制删除。",
                    kAppName, MB_OK | MB_ICONINFORMATION);
        return;
    }
    App copy = app;
    if (!RunAndWait(cmd)) return;
    if (modify) {
        RefreshList(true);
        return;
    }
    CheckLeftoversAfterUninstall(copy);
}
static bool DeleteUninstallKey(const App& app) {
    if (app.isStore) return false;
    std::wstring sub = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\" + app.keyName;
    return RegDeleteTreeW(app.root, sub.c_str()) == ERROR_SUCCESS;
}
static void DoForce(const std::vector<App>& apps) {
    if (apps.empty()) return;
    std::wstring msg;
    if (apps.size() == 1) {
        msg = L"强制删除「" + apps[0].name + L"」？\n\n将直接删除其安装目录和卸载条目，不运行自带卸载程序。随后会扫描残留供你确认。";
    } else {
        msg = L"批量强制删除选中的 " + std::to_wstring(apps.size()) +
              L" 个程序？\n\n将直接删除各自安装目录和卸载条目，不运行自带卸载程序。随后会扫描残留供你确认。";
    }
    if (MessageBoxW(g_hwnd, msg.c_str(), kAppName, MB_YESNO | MB_ICONWARNING) != IDYES) return;
    for (auto& app : apps) {
        if (app.isStore) {
            RunAndWait(L"powershell.exe -NoProfile -ExecutionPolicy Bypass -Command \"Remove-AppxPackage -Package '" +
                       app.packageFullName + L"'\"", true);
            continue;
        }
        if (!app.installDir.empty() && PathExists(app.installDir)) DeleteTree(app.installDir);
        DeleteUninstallKey(app);
    }
    RefreshList(true);
    ScanAndShowLeftovers(apps);
}
static std::wstring UrlEncode(const std::wstring& s) {
    int bytes = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string utf8(bytes, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), -1, &utf8[0], bytes, nullptr, nullptr);
    std::wstring out;
    for (unsigned char c : utf8) {
        if (!c) break;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') out += (wchar_t)c;
        else { wchar_t buf[8]; swprintf(buf, 8, L"%%%02X", c); out += buf; }
    }
    return out;
}
static std::wstring HtmlEscape(const std::wstring& s) {
    std::wstring out;
    for (wchar_t c : s) {
        if (c == L'&') out += L"&amp;";
        else if (c == L'<') out += L"&lt;";
        else if (c == L'>') out += L"&gt;";
        else if (c == L'"') out += L"&quot;";
        else out += c;
    }
    return out;
}
static void ExportHtml() {
    wchar_t path[MAX_PATH] = L"已安装程序.html";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = L"HTML 文件\0*.html\0所有文件\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"html";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return;
    std::wstring html = L"<!DOCTYPE html><html lang=\"zh-CN\"><head><meta charset=\"utf-8\">"
                        L"<title>已安装程序</title><style>body{font-family:sans-serif}table{border-collapse:collapse}"
                        L"td,th{border:1px solid #ccc;padding:6px 10px;text-align:left}</style></head><body>"
                        L"<h1>已安装程序</h1><table><tr><th>名称</th><th>大小</th><th>安装日期</th><th>发布者</th><th>版本</th></tr>";
    for (int idx : g_view) {
        const App& a = g_apps[idx];
        html += L"<tr><td>" + HtmlEscape(a.name) + L"</td><td>" + HtmlEscape(FormatSize(a.sizeKB)) +
                L"</td><td>" + HtmlEscape(FormatDate(a.installDate)) + L"</td><td>" + HtmlEscape(a.publisher) +
                L"</td><td>" + HtmlEscape(a.version) + L"</td></tr>";
    }
    html += L"</table></body></html>";
    int bytes = WideCharToMultiByte(CP_UTF8, 0, html.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string utf8(bytes, '\0');
    WideCharToMultiByte(CP_UTF8, 0, html.c_str(), -1, &utf8[0], bytes, nullptr, nullptr);
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        MessageBoxW(g_hwnd, L"写入文件失败。", kAppName, MB_OK | MB_ICONERROR);
        return;
    }
    DWORD written = 0;
    WriteFile(file, utf8.data(), (DWORD)utf8.size() - 1, &written, nullptr);
    CloseHandle(file);
}

static std::wstring NormalizeName(const std::wstring& s) {
    std::wstring out;
    for (wchar_t c : Lower(s)) if (iswalnum(c) || c > 127) out += c;
    static const wchar_t* junk[] = {L"x64", L"x86", L"64bit", L"32bit", L"edition", L"version",
                                    L"setup", L"installer", L"uninstall", L"forwindows", L"windows"};
    for (auto j : junk) {
        size_t pos;
        while ((pos = out.find(j)) != std::wstring::npos) out.erase(pos, wcslen(j));
    }
    while (!out.empty() && iswdigit(out.back())) out.pop_back();
    return out;
}
static int MatchScore(const std::wstring& candidate, const App& app) {
    std::wstring c = NormalizeName(candidate);
    std::wstring n = NormalizeName(app.name);
    std::wstring p = NormalizeName(app.publisher);
    if (c.empty()) return 0;
    if (!n.empty() && c == n) return 3;
    if (app.isStore) {
        std::wstring identity = NormalizeName(app.packageFullName.substr(0, app.packageFullName.find(L'_')));
        std::wstring family = NormalizeName(app.packageFamilyName);
        if (!identity.empty() && c == identity) return 3;
        if (!family.empty() && c == family) return 3;
        if (identity.size() >= 6 && c.find(identity) != std::wstring::npos) return 2;
        if (c.size() >= 6 && identity.find(c) != std::wstring::npos) return 2;
    }
    if (n.size() >= 4 && (c.find(n) != std::wstring::npos || n.find(c) != std::wstring::npos)) return 2;
    if (p.size() >= 4 && c == p) return 1;
    if (p.size() >= 5 && c.find(p) != std::wstring::npos) return 1;
    return 0;
}
static std::atomic<bool> g_scanCancel{false};
static void AddLeftover(std::vector<Leftover>& out, Leftover item) {
    for (auto& e : out) if (e.type == item.type && Lower(e.path) == Lower(item.path)) {
        if (item.high) { e.high = true; e.checked = true; }
        return;
    }
    item.checked = item.high;
    out.push_back(item);
}
static void ScanDirRoot(const std::wstring& root, const std::vector<App>& apps,
                        std::vector<Leftover>& out, bool shortcutsOnly) {
    if (root.empty() || !PathExists(root)) return;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (g_scanCancel) break;
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        std::wstring full = root + L"\\" + fd.cFileName;
        if (shortcutsOnly) {
            std::wstring name = fd.cFileName;
            if (Lower(name).size() > 4 && Lower(name).substr(Lower(name).size() - 4) == L".lnk")
                name = name.substr(0, name.size() - 4);
            else if (isDir) { ScanDirRoot(full, apps, out, true); continue; }
            else continue;
            for (auto& app : apps) {
                int score = MatchScore(name, app);
                if (score >= 2) AddLeftover(out, {2, full, nullptr, 0, L"", score >= 3, false});
            }
        } else if (isDir) {
            for (auto& app : apps) {
                int score = MatchScore(fd.cFileName, app);
                if (score >= 1 && !IsProtectedPath(full))
                    AddLeftover(out, {0, full, nullptr, 0, L"", score >= 3, false});
                if (score == 1) {
                    WIN32_FIND_DATAW cfd;
                    HANDLE ch = FindFirstFileW((full + L"\\*").c_str(), &cfd);
                    if (ch != INVALID_HANDLE_VALUE) {
                        do {
                            if (!wcscmp(cfd.cFileName, L".") || !wcscmp(cfd.cFileName, L"..")) continue;
                            if (!(cfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                            std::wstring child = full + L"\\" + cfd.cFileName;
                            if (MatchScore(cfd.cFileName, app) >= 2 && !IsProtectedPath(child))
                                AddLeftover(out, {0, child, nullptr, 0, L"", true, false});
                        } while (FindNextFileW(ch, &cfd));
                        FindClose(ch);
                    }
                }
            }
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
static void ScanRegRoot(HKEY root, REGSAM view, const wchar_t* label,
                        const std::vector<App>& apps, std::vector<Leftover>& out) {
    HKEY key;
    if (RegOpenKeyExW(root, L"Software", 0, KEY_READ | view, &key) != ERROR_SUCCESS) return;
    DWORD count = 0, maxLen = 0;
    RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &count, &maxLen, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    for (DWORD i = 0; i < count && !g_scanCancel; i++) {
        std::wstring name(maxLen + 2, L'\0');
        DWORD len = (DWORD)name.size();
        if (RegEnumKeyExW(key, i, &name[0], &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) continue;
        name.resize(len);
        std::wstring lower = Lower(name);
        if (lower == L"classes" || lower == L"policies" || lower == L"luckyuninstaller") continue;
        if (lower == L"microsoft") {
            HKEY sub;
            if (RegOpenKeyExW(root, L"Software\\Microsoft", 0, KEY_READ | view, &sub) == ERROR_SUCCESS) {
                DWORD sc = 0, sml = 0;
                RegQueryInfoKeyW(sub, nullptr, nullptr, nullptr, &sc, &sml, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
                for (DWORD j = 0; j < sc && !g_scanCancel; j++) {
                    std::wstring child(sml + 2, L'\0');
                    DWORD cl = (DWORD)child.size();
                    if (RegEnumKeyExW(sub, j, &child[0], &cl, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) continue;
                    child.resize(cl);
                    std::wstring cl2 = Lower(child);
                    if (cl2 == L"windows" || cl2 == L"windows nt" || cl2 == L"office") continue;
                    for (auto& app : apps) {
                        if (MatchScore(child, app) >= 2) {
                            AddLeftover(out, {1, std::wstring(label) + L"\\Software\\Microsoft\\" + child,
                                              root, view, L"Software\\Microsoft\\" + child, true, false});
                        }
                    }
                }
                RegCloseKey(sub);
            }
            continue;
        }
        for (auto& app : apps) {
            int score = MatchScore(name, app);
            if (score >= 1) {
                AddLeftover(out, {1, std::wstring(label) + L"\\Software\\" + name,
                                  root, view, L"Software\\" + name, score >= 3, false});
            }
            if (score == 1) {
                HKEY sub;
                std::wstring pubPath = L"Software\\" + name;
                if (RegOpenKeyExW(root, pubPath.c_str(), 0, KEY_READ | view, &sub) == ERROR_SUCCESS) {
                    DWORD sc = 0, sml = 0;
                    RegQueryInfoKeyW(sub, nullptr, nullptr, nullptr, &sc, &sml, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
                    for (DWORD j = 0; j < sc; j++) {
                        std::wstring child(sml + 2, L'\0');
                        DWORD cl = (DWORD)child.size();
                        if (RegEnumKeyExW(sub, j, &child[0], &cl, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) continue;
                        child.resize(cl);
                        if (MatchScore(child, app) >= 2) {
                            AddLeftover(out, {1, std::wstring(label) + L"\\Software\\" + name + L"\\" + child,
                                              root, view, L"Software\\" + name + L"\\" + child, true, false});
                        }
                    }
                    RegCloseKey(sub);
                }
            }
        }
    }
    RegCloseKey(key);
}
static std::vector<Leftover> CollectLeftovers(const std::vector<App>& apps) {
    std::vector<Leftover> out;
    for (auto& app : apps) {
        if (!app.isStore && !app.installDir.empty() && PathExists(app.installDir) && !IsProtectedPath(app.installDir))
            AddLeftover(out, {0, app.installDir, nullptr, 0, L"", true, false});
        if (app.isStore) {
            std::wstring local = KnownFolder(FOLDERID_LocalAppData);
            if (!local.empty() && !app.packageFamilyName.empty()) {
                std::wstring pkgDir = local + L"\\Packages\\" + app.packageFamilyName;
                if (PathExists(pkgDir) && !IsProtectedPath(pkgDir))
                    AddLeftover(out, {0, pkgDir, nullptr, 0, L"", true, false});
            }
            if (!app.installDir.empty() && PathExists(app.installDir) && !IsProtectedPath(app.installDir))
                AddLeftover(out, {0, app.installDir, nullptr, 0, L"", false, false});
        }
    }
    std::vector<std::wstring> roots = {
        KnownFolder(FOLDERID_ProgramFiles), KnownFolder(FOLDERID_ProgramFilesX86),
        KnownFolder(FOLDERID_ProgramData), KnownFolder(FOLDERID_LocalAppData),
        KnownFolder(FOLDERID_RoamingAppData), KnownFolder(FOLDERID_LocalAppDataLow),
    };
    for (auto& root : roots) {
        if (g_scanCancel) break;
        ScanDirRoot(root, apps, out, false);
    }
    std::vector<std::wstring> shortcutRoots = {
        KnownFolder(FOLDERID_Desktop), KnownFolder(FOLDERID_PublicDesktop),
        KnownFolder(FOLDERID_Programs), KnownFolder(FOLDERID_CommonPrograms),
    };
    for (auto& root : shortcutRoots) {
        if (g_scanCancel) break;
        ScanDirRoot(root, apps, out, true);
    }
    ScanRegRoot(HKEY_CURRENT_USER, KEY_WOW64_64KEY, L"HKEY_CURRENT_USER", apps, out);
    ScanRegRoot(HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY, L"HKEY_LOCAL_MACHINE", apps, out);
    ScanRegRoot(HKEY_LOCAL_MACHINE, KEY_WOW64_32KEY, L"HKEY_LOCAL_MACHINE", apps, out);
    std::sort(out.begin(), out.end(), [](const Leftover& a, const Leftover& b) {
        if (a.high != b.high) return a.high > b.high;
        return _wcsicmp(a.path.c_str(), b.path.c_str()) < 0;
    });
    return out;
}

struct LeftoverDlg {
    HWND hwnd = nullptr, list = nullptr, okBtn = nullptr, cancelBtn = nullptr, label = nullptr;
    std::vector<App> apps;
    std::vector<Leftover> items;
    std::vector<int> deleteQueue;
    HANDLE worker = nullptr;
    bool scanning = true;
    bool deleting = false;
    bool closeAfter = false;
    bool done = false;
};
#define WM_APP_DELETE_PROGRESS (WM_APP + 3)
#define WM_APP_DELETE_DONE (WM_APP + 4)
static DWORD WINAPI DeleteThread(void* param) {
    auto* dlg = (LeftoverDlg*)param;
    int deleted = 0, failed = 0, doneCount = 0;
    for (int i : dlg->deleteQueue) {
        if (g_deleteCancel) break;
        auto& item = dlg->items[i];
        bool ok = false;
        if (item.type == 1)
            ok = RegDeleteTreeW(item.root, item.subkey.c_str()) == ERROR_SUCCESS;
        else if (!IsProtectedPath(item.path))
            ok = DeleteTree(item.path);
        if (ok) deleted++; else if (!g_deleteCancel) failed++;
        doneCount++;
        PostMessageW(dlg->hwnd, WM_APP_DELETE_PROGRESS, (WPARAM)doneCount,
                     (LPARAM)dlg->deleteQueue.size());
    }
    int skipped = (int)dlg->deleteQueue.size() - deleted - failed;
    PostMessageW(dlg->hwnd, WM_APP_DELETE_DONE, (WPARAM)deleted,
                 (LPARAM)((failed << 16) | (skipped & 0xFFFF)));
    return 0;
}
static LRESULT CALLBACK LeftoverProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* dlg = (LeftoverDlg*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_CREATE: {
        auto* cs = (CREATESTRUCTW*)lp;
        dlg = (LeftoverDlg*)cs->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)dlg);
        dlg->hwnd = hwnd;
        dlg->label = CreateWindowExW(0, L"STATIC", L"正在扫描残留…", WS_CHILD | WS_VISIBLE,
                                     12, 10, 640, 22, hwnd, nullptr, nullptr, nullptr);
        dlg->list = CreateWindowExW(0, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS,
            12, 38, 640, 320, hwnd, nullptr, nullptr, nullptr);
        ListView_SetExtendedListViewStyle(dlg->list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
        LVCOLUMNW col{};
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = const_cast<LPWSTR>(L"类型"); col.cx = 90;
        ListView_InsertColumn(dlg->list, 0, &col);
        col.pszText = const_cast<LPWSTR>(L"路径"); col.cx = 530;
        ListView_InsertColumn(dlg->list, 1, &col);
        dlg->okBtn = CreateWindowExW(0, L"BUTTON", L"停止扫描", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                     420, 368, 110, 30, hwnd, (HMENU)1, nullptr, nullptr);
        dlg->cancelBtn = CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE,
                        542, 368, 110, 30, hwnd, (HMENU)2, nullptr, nullptr);
        for (HWND child = GetWindow(hwnd, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
            SendMessageW(child, WM_SETFONT, (WPARAM)g_font, TRUE);
        BOOL dark = IsDark() ? TRUE : FALSE;
        DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
        if (dark) {
            ListView_SetBkColor(dlg->list, RGB(32, 32, 32));
            ListView_SetTextBkColor(dlg->list, RGB(32, 32, 32));
            ListView_SetTextColor(dlg->list, RGB(240, 240, 240));
        }
        return 0;
    }
    case WM_APP + 1: {
        dlg->scanning = false;
        if (dlg->worker) { CloseHandle(dlg->worker); dlg->worker = nullptr; }
        if (dlg->items.empty()) {
            SetWindowTextW(dlg->label, L"未发现残留。");
            SetWindowTextW(dlg->okBtn, L"关闭");
        } else {
            std::wstring text = L"发现 " + std::to_wstring(dlg->items.size()) +
                L" 项可能的残留。高置信项已默认勾选，删除前请确认。";
            SetWindowTextW(dlg->label, text.c_str());
            SetWindowTextW(dlg->okBtn, L"删除选中");
            const wchar_t* types[] = {L"文件/目录", L"注册表", L"快捷方式"};
            for (int i = 0; i < (int)dlg->items.size(); i++) {
                LVITEMW item{};
                item.mask = LVIF_TEXT;
                item.iItem = i;
                item.pszText = const_cast<LPWSTR>(types[dlg->items[i].type]);
                ListView_InsertItem(dlg->list, &item);
                ListView_SetItemText(dlg->list, i, 1, const_cast<LPWSTR>(dlg->items[i].path.c_str()));
                ListView_SetCheckState(dlg->list, i, dlg->items[i].checked);
            }
        }
        return 0;
    }
    case WM_APP_DELETE_PROGRESS: {
        std::wstring text = L"正在删除残留… " + std::to_wstring((int)wp) + L" / " +
                            std::to_wstring((int)lp);
        SetWindowTextW(dlg->label, text.c_str());
        return 0;
    }
    case WM_APP_DELETE_DONE: {
        dlg->deleting = false;
        int deleted = (int)wp;
        int failed = (int)(lp >> 16);
        int skipped = (int)(lp & 0xFFFF);
        wchar_t msg[256];
        if (skipped > 0)
            swprintf(msg, 256, L"已停止。已删除 %d 项，失败 %d 项，未删除 %d 项。", deleted, failed, skipped);
        else
            swprintf(msg, 256, L"已删除 %d 项，失败 %d 项。", deleted, failed);
        MessageBoxW(hwnd, msg, kAppName, MB_OK | MB_ICONINFORMATION);
        dlg->done = true;
        DestroyWindow(hwnd);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == 2 || LOWORD(wp) == IDCANCEL) {
            if (dlg->deleting) {
                g_deleteCancel = true;
                SetWindowTextW(dlg->label, L"正在停止删除…");
                EnableWindow(dlg->okBtn, FALSE);
                EnableWindow(dlg->cancelBtn, FALSE);
                return 0;
            }
            g_scanCancel = true;
            dlg->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        if (LOWORD(wp) == 1) {
            if (dlg->scanning) {
                g_scanCancel = true;
                SetWindowTextW(dlg->label, L"正在停止…");
                EnableWindow(dlg->okBtn, FALSE);
                return 0;
            }
            if (dlg->deleting) {
                g_deleteCancel = true;
                SetWindowTextW(dlg->label, L"正在停止删除…");
                EnableWindow(dlg->okBtn, FALSE);
                EnableWindow(dlg->cancelBtn, FALSE);
                return 0;
            }
            dlg->deleteQueue.clear();
            for (int i = 0; i < (int)dlg->items.size(); i++)
                if (ListView_GetCheckState(dlg->list, i)) dlg->deleteQueue.push_back(i);
            if (dlg->deleteQueue.empty()) {
                MessageBoxW(hwnd, L"没有勾选任何项。", kAppName, MB_OK | MB_ICONINFORMATION);
                return 0;
            }
            g_deleteCancel = false;
            dlg->deleting = true;
            SetWindowTextW(dlg->okBtn, L"停止删除");
            EnableWindow(dlg->list, FALSE);
            std::wstring text = L"正在删除残留… 0 / " + std::to_wstring(dlg->deleteQueue.size());
            SetWindowTextW(dlg->label, text.c_str());
            dlg->worker = CreateThread(nullptr, 0, DeleteThread, dlg, 0, nullptr);
            if (!dlg->worker) {
                dlg->deleting = false;
                EnableWindow(dlg->list, TRUE);
                SetWindowTextW(dlg->okBtn, L"删除选中");
                MessageBoxW(hwnd, L"无法启动删除线程。", kAppName, MB_OK | MB_ICONERROR);
            }
            return 0;
        }
        break;
    case WM_CLOSE:
        if (dlg->deleting) {
            g_deleteCancel = true;
            SetWindowTextW(dlg->label, L"正在停止删除…");
            EnableWindow(dlg->okBtn, FALSE);
            EnableWindow(dlg->cancelBtn, FALSE);
            return 0;
        }
        g_scanCancel = true;
        dlg->done = true;
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
static DWORD WINAPI ScanThread(void* param) {
    auto* dlg = (LeftoverDlg*)param;
    dlg->items = CollectLeftovers(dlg->apps);
    PostMessageW(dlg->hwnd, WM_APP + 1, 0, 0);
    return 0;
}
static void ScanAndShowLeftovers(const std::vector<App>& apps) {
    if (apps.empty()) return;
    g_scanCancel = false;
    LeftoverDlg dlg;
    dlg.apps = apps;
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"LuckyLeftover", L"残留扫描",
        WS_POPUP | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT, 680, 450,
        g_hwnd, nullptr, GetModuleHandleW(nullptr), &dlg);
    if (!hwnd) return;
    EnableWindow(g_hwnd, FALSE);
    ShowWindow(hwnd, SW_SHOW);
    g_deleteCancel = false;
    dlg.worker = CreateThread(nullptr, 0, ScanThread, &dlg, 0, nullptr);
    MSG msg;
    while (!dlg.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (dlg.worker) {
        WaitForSingleObject(dlg.worker, 5000);
        CloseHandle(dlg.worker);
    }
    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
}

static void UpdateMenuChecks() {
    HMENU menu = GetMenu(g_hwnd);
    CheckMenuItem(menu, IDM_VIEW_DESKTOP, MF_BYCOMMAND | (g_storeView ? MF_UNCHECKED : MF_CHECKED));
    CheckMenuItem(menu, IDM_VIEW_STORE, MF_BYCOMMAND | (g_storeView ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu, IDM_DARK_SYSTEM, MF_BYCOMMAND | (g_darkMode == 0 ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu, IDM_DARK_LIGHT, MF_BYCOMMAND | (g_darkMode == 1 ? MF_CHECKED : MF_UNCHECKED));
    CheckMenuItem(menu, IDM_DARK_DARK, MF_BYCOMMAND | (g_darkMode == 2 ? MF_CHECKED : MF_UNCHECKED));
}
static void ShowContextMenu(HWND hwnd, int x, int y) {
    HMENU menu = CreatePopupMenu();
    bool store = g_storeView;
    AppendMenuW(menu, MF_STRING, IDM_UNINSTALL, L"卸载(&U)");
    if (!store) {
        AppendMenuW(menu, MF_STRING, IDM_MODIFY, L"修改(&M)");
        AppendMenuW(menu, MF_STRING, IDM_FORCE, L"强制删除(&F)");
        AppendMenuW(menu, MF_STRING, IDM_FORCE_BATCH, L"批量强制删除(&B)");
        AppendMenuW(menu, MF_STRING, IDM_REMOVE_ENTRY, L"删除条目(&R)");
        AppendMenuW(menu, MF_STRING, IDM_REMOVE_BATCH, L"批量删除条目(&E)");
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_OPEN_DIR, L"打开安装目录(&O)");
    if (!store) AppendMenuW(menu, MF_STRING, IDM_OPEN_REG, L"定位注册表项(&G)");
    AppendMenuW(menu, MF_STRING, IDM_WEB_SEARCH, L"网上搜索(&S)");
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, x, y, 0, hwnd, nullptr);
    DestroyMenu(menu);
}
static void HandleCommand(int id) {
    std::vector<int> sel = SelectedApps();
    auto first = [&]() -> const App* { return sel.empty() ? nullptr : &g_apps[sel[0]]; };
    switch (id) {
    case IDM_EXIT: PostMessageW(g_hwnd, WM_CLOSE, 0, 0); break;
    case IDM_REFRESH: RefreshList(true); break;
    case IDM_EXPORT: ExportHtml(); break;
    case IDM_VIEW_DESKTOP:
        if (g_storeView) { g_storeView = false; SaveSettings(); UpdateMenuChecks(); RefreshList(true); }
        break;
    case IDM_VIEW_STORE:
        if (!g_storeView) { g_storeView = true; SaveSettings(); UpdateMenuChecks(); RefreshList(true); }
        break;
    case IDM_DARK_SYSTEM: case IDM_DARK_LIGHT: case IDM_DARK_DARK:
        g_darkMode = id - IDM_DARK_SYSTEM;
        SaveSettings(); UpdateMenuChecks(); ApplyTheme();
        break;
    case IDM_ABOUT: {
        std::wstring msg = std::wstring(kAppName) + L" " + kVersion +
            L"\n\n轻量 Windows 卸载工具，简体中文版。\n无更新检查，无遥测。\n\n"
            L"项目地址：https://github.com/QDwbd/LuckyUninstaller";
        MessageBoxW(g_hwnd, msg.c_str(), L"关于", MB_OK | MB_ICONINFORMATION);
        break;
    }
    case IDM_GITHUB:
        ShellExecuteW(g_hwnd, L"open", L"https://github.com/QDwbd/LuckyUninstaller", nullptr, nullptr, SW_SHOWNORMAL);
        break;
    case IDM_UNINSTALL: if (first()) DoUninstall(*first(), false); break;
    case IDM_MODIFY: if (first()) DoUninstall(*first(), true); break;
    case IDM_FORCE: if (first()) DoForce({*first()}); break;
    case IDM_FORCE_BATCH: {
        std::vector<App> apps;
        for (int i : sel) apps.push_back(g_apps[i]);
        DoForce(apps);
        break;
    }
    case IDM_REMOVE_ENTRY:
        if (first() && !first()->isStore) {
            App app = *first();
            std::wstring msg = L"只删除「" + app.name + L"」的卸载条目，不删除程序文件。确定吗？";
            if (MessageBoxW(g_hwnd, msg.c_str(), kAppName, MB_YESNO | MB_ICONQUESTION) == IDYES) {
                DeleteUninstallKey(app);
                RefreshList(true);
            }
        }
        break;
    case IDM_REMOVE_BATCH: {
        if (g_storeView || sel.empty()) break;
        std::wstring msg = L"只删除选中的 " + std::to_wstring(sel.size()) +
            L" 个程序的卸载条目，不删除程序文件。确定吗？";
        if (MessageBoxW(g_hwnd, msg.c_str(), kAppName, MB_YESNO | MB_ICONQUESTION) != IDYES) break;
        int okCount = 0, failCount = 0;
        for (int i : sel) {
            if (DeleteUninstallKey(g_apps[i])) okCount++; else failCount++;
        }
        RefreshList(true);
        if (failCount) {
            wchar_t buf[128];
            swprintf(buf, 128, L"已删除 %d 个条目，失败 %d 个。", okCount, failCount);
            MessageBoxW(g_hwnd, buf, kAppName, MB_OK | MB_ICONINFORMATION);
        }
        break;
    }
    case IDM_RESET_COLS:
        for (int i = 0; i < 5; i++) ListView_SetColumnWidth(g_list, i, kColWidths[i]);
        break;
    case IDM_OPEN_DIR:
        if (first()) {
            if (!first()->installDir.empty() && PathExists(first()->installDir))
                ShellExecuteW(g_hwnd, L"open", L"explorer.exe",
                              (L"\"" + first()->installDir + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
            else MessageBoxW(g_hwnd, L"安装目录不存在或未记录。", kAppName, MB_OK | MB_ICONINFORMATION);
        }
        break;
    case IDM_OPEN_REG:
        if (first() && !first()->isStore) {
            HKEY key;
            if (RegCreateKeyExW(HKEY_CURRENT_USER,
                    L"Software\\Microsoft\\Windows\\CurrentVersion\\Applets\\Regedit",
                    0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
                RegSetValueExW(key, L"LastKey", 0, REG_SZ, (LPBYTE)first()->regFullPath.c_str(),
                               (DWORD)(first()->regFullPath.size() + 1) * sizeof(wchar_t));
                RegCloseKey(key);
            }
            ShellExecuteW(g_hwnd, L"open", L"regedit.exe", nullptr, nullptr, SW_SHOWNORMAL);
        }
        break;
    case IDM_WEB_SEARCH:
        if (first()) {
            std::wstring url = L"https://www.google.com/search?q=" + UrlEncode(first()->name);
            ShellExecuteW(g_hwnd, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        break;
    }
}
static LRESULT CALLBACK ListSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wp == VK_DELETE) {
        HandleCommand(IDM_UNINSTALL);
        return 0;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}
static LRESULT CALLBACK SearchSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
        SetWindowTextW(hwnd, L"");
        return 0;
    }
    if (msg == WM_CHAR && wp == VK_ESCAPE) return 0;
    return DefSubclassProc(hwnd, msg, wp, lp);
}
static LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_hwnd = hwnd;
        g_search = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 8, 8, 400, 26, hwnd, (HMENU)ID_SEARCH, nullptr, nullptr);
        SendMessageW(g_search, EM_SETCUEBANNER, TRUE, (LPARAM)L"搜索程序名称或发布者…");
        SetWindowSubclass(g_search, SearchSubclass, 2, 0);
        g_list = CreateWindowExW(0, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VISIBLE | WS_BORDER | LVS_REPORT | LVS_SHOWSELALWAYS,
            8, 42, 800, 500, hwnd, (HMENU)ID_LIST, nullptr, nullptr);
        ListView_SetExtendedListViewStyle(g_list,
            LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
        SetWindowSubclass(g_list, ListSubclass, 1, 0);
        const wchar_t* cols[] = {L"名称", L"大小", L"安装日期", L"发布者", L"版本"};
        const int* widths = kColWidths;
        for (int i = 0; i < 5; i++) {
            LVCOLUMNW col{};
            col.mask = LVCF_TEXT | LVCF_WIDTH | (i == 1 ? LVCF_FMT : 0);
            col.fmt = LVCFMT_RIGHT;
            col.pszText = const_cast<LPWSTR>(cols[i]);
            col.cx = widths[i];
            ListView_InsertColumn(g_list, i, &col);
        }
        g_status = CreateWindowExW(0, STATUSCLASSNAMEW, L"", WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
                                   0, 0, 0, 0, hwnd, (HMENU)ID_STATUS, nullptr, nullptr);
        RECT cr;
        GetClientRect(hwnd, &cr);
        int parts[] = {cr.right - 20, -1};
        SendMessageW(g_status, SB_SETPARTS, 2, (LPARAM)parts);
        for (HWND child = GetWindow(hwnd, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
            SendMessageW(child, WM_SETFONT, (WPARAM)g_font, TRUE);
        UpdateMenuChecks();
        ApplyTheme();
        RefreshList(true);
        return 0;
    }
    case WM_APP_SIZE_DONE: {
        auto* result = (SizeResult*)lp;
        if (result->gen == g_loadGen.load()) {
            for (auto& kv : result->sizes) {
                int idx = kv.first;
                if (idx < 0 || idx >= (int)g_apps.size() || g_apps[idx].sizeKB) continue;
                g_apps[idx].sizeKB = kv.second;
                for (int row = 0; row < ListView_GetItemCount(g_list); row++) {
                    LVITEMW item{};
                    item.mask = LVIF_PARAM;
                    item.iItem = row;
                    if (ListView_GetItem(g_list, &item) && (int)item.lParam == idx) {
                        std::wstring size = FormatSize(kv.second);
                        ListView_SetItemText(g_list, row, 1, const_cast<LPWSTR>(size.c_str()));
                        break;
                    }
                }
            }
            UpdateStatus();
        }
        delete result;
        return 0;
    }
    case WM_SIZE: {
        int w = LOWORD(lp), h = HIWORD(lp);
        int parts[] = {w - 20, -1};
        SendMessageW(g_status, SB_SETPARTS, 2, (LPARAM)parts);
        SendMessageW(g_status, WM_SIZE, 0, 0);
        RECT sr;
        GetWindowRect(g_status, &sr);
        int statusH = sr.bottom - sr.top;
        MoveWindow(g_search, 8, 8, w - 16, 26, TRUE);
        MoveWindow(g_list, 8, 42, w - 16, h - 42 - statusH - 8, TRUE);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == ID_SEARCH && HIWORD(wp) == EN_CHANGE) RefreshList(false);
        else HandleCommand(LOWORD(wp));
        return 0;
    case WM_NOTIFY: {
        auto* hdr = (NMHDR*)lp;
        if (hdr->hwndFrom == g_list) {
            if (hdr->code == LVN_COLUMNCLICK) {
                int col = ((NMLISTVIEW*)lp)->iSubItem;
                if (col == g_sortCol) g_sortAsc = !g_sortAsc;
                else { g_sortCol = col; g_sortAsc = true; }
                RefreshList(false);
            } else if (hdr->code == NM_DBLCLK) {
                HandleCommand(IDM_UNINSTALL);
            } else if (hdr->code == NM_RCLICK) {
                POINT pt;
                GetCursorPos(&pt);
                ShowContextMenu(hwnd, pt.x, pt.y);
            } else if (hdr->code == NM_CUSTOMDRAW) {
                auto* draw = (NMLVCUSTOMDRAW*)lp;
                if (draw->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
                if (draw->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                    int idx = (int)draw->nmcd.lItemlParam;
                    if (idx >= 0 && idx < (int)g_apps.size() && g_apps[idx].recent) {
                        draw->clrText = IsDark() ? RGB(120, 230, 140) : RGB(0, 128, 0);
                        return CDRF_NEWFONT;
                    }
                }
            }
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_DELETE && GetFocus() == g_list) HandleCommand(IDM_UNINSTALL);
        if (wp == VK_F5) RefreshList(true);
        return 0;
    case WM_CONTEXTMENU:
        if ((HWND)wp == g_list) ShowContextMenu(hwnd, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        return 0;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
        if (IsDark()) {
            HDC dc = (HDC)wp;
            SetTextColor(dc, RGB(240, 240, 240));
            SetBkColor(dc, RGB(45, 45, 45));
            static HBRUSH brush = CreateSolidBrush(RGB(45, 45, 45));
            return (LRESULT)brush;
        }
        break;
    case WM_ERASEBKGND: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect((HDC)wp, &rc, g_bgBrush ? g_bgBrush : (HBRUSH)(COLOR_WINDOW + 1));
        return 1;
    }
    case WM_SETTINGCHANGE:
        if (g_darkMode == 0) ApplyTheme();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
static HMENU BuildMenu() {
    HMENU menu = CreateMenu();
    HMENU file = CreatePopupMenu();
    AppendMenuW(file, MF_STRING, IDM_EXPORT, L"导出 HTML 列表(&E)");
    AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(file, MF_STRING, IDM_EXIT, L"退出(&X)");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)file, L"文件(&F)");
    HMENU action = CreatePopupMenu();
    AppendMenuW(action, MF_STRING, IDM_UNINSTALL, L"卸载(&U)");
    AppendMenuW(action, MF_STRING, IDM_MODIFY, L"修改(&M)");
    AppendMenuW(action, MF_STRING, IDM_FORCE, L"强制删除(&F)");
    AppendMenuW(action, MF_STRING, IDM_FORCE_BATCH, L"批量强制删除(&B)");
    AppendMenuW(action, MF_STRING, IDM_REMOVE_ENTRY, L"删除条目(&R)");
    AppendMenuW(action, MF_STRING, IDM_REMOVE_BATCH, L"批量删除条目(&E)");
    AppendMenuW(action, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(action, MF_STRING, IDM_OPEN_DIR, L"打开安装目录(&O)");
    AppendMenuW(action, MF_STRING, IDM_OPEN_REG, L"定位注册表项(&G)");
    AppendMenuW(action, MF_STRING, IDM_WEB_SEARCH, L"网上搜索(&S)");
    AppendMenuW(action, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(action, MF_STRING, IDM_REFRESH, L"刷新(&F5)");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)action, L"操作(&A)");
    HMENU view = CreatePopupMenu();
    AppendMenuW(view, MF_STRING, IDM_VIEW_DESKTOP, L"桌面程序(&D)");
    AppendMenuW(view, MF_STRING, IDM_VIEW_STORE, L"商店应用(&S)");
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    HMENU dark = CreatePopupMenu();
    AppendMenuW(dark, MF_STRING, IDM_DARK_SYSTEM, L"跟随系统");
    AppendMenuW(dark, MF_STRING, IDM_DARK_LIGHT, L"浅色");
    AppendMenuW(dark, MF_STRING, IDM_DARK_DARK, L"深色");
    AppendMenuW(view, MF_POPUP, (UINT_PTR)dark, L"外观");
    AppendMenuW(view, MF_STRING, IDM_RESET_COLS, L"重置列(&C)");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)view, L"视图(&V)");
    HMENU help = CreatePopupMenu();
    AppendMenuW(help, MF_STRING, IDM_GITHUB, L"GitHub 项目主页");
    AppendMenuW(help, MF_STRING, IDM_ABOUT, L"关于(&A)");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)help, L"帮助(&H)");
    return menu;
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&icc);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    LoadSettings();
    ApplyMenuTheme();
    NONCLIENTMETRICSW ncm{sizeof(ncm)};
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    g_font = CreateFontIndirectW(&ncm.lfMessageFont);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"LuckyUninstallerMain";
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);
    WNDCLASSEXW lc{};
    lc.cbSize = sizeof(lc);
    lc.lpfnWndProc = LeftoverProc;
    lc.hInstance = inst;
    lc.lpszClassName = L"LuckyLeftover";
    lc.hIcon = wc.hIcon;
    lc.hIconSm = wc.hIconSm;
    lc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&lc);
    WNDCLASSEXW wcWait{};
    wcWait.cbSize = sizeof(wcWait);
    wcWait.lpfnWndProc = WaitProc;
    wcWait.hInstance = inst;
    wcWait.lpszClassName = L"LuckyWait";
    wcWait.hIcon = wc.hIcon;
    wcWait.hIconSm = wc.hIconSm;
    wcWait.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wcWait);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, kAppName,
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 920, 640,
        nullptr, BuildMenu(), inst, nullptr);
    if (!hwnd) return 1;
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    HACCEL accel = LoadAcceleratorsW(inst, MAKEINTRESOURCEW(1));
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (accel && TranslateAcceleratorW(hwnd, accel, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return (int)msg.wParam;
}
