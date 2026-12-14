// PyEditRescue.exe —— 应急修复 / 回退
//
// 什么时候用：应用装完打不开、双击没反应、一直卡在「校验未通过」这类情况，
// 又不想自己去翻下载目录找安装包。
//
// 它干两件事，自动判断：
//   1. 先试着把最新版装回来：拉 update.json 取直链 → 下载安装包 → 静默安装 → 启动自检
//   2. 如果「上一次也这么修过，还是起不来」，就认为这一版在你的机器上有问题，
//      直接把安装前备份的上一版文件复制回安装目录，回到能用的那个版本，
//      并把这个坏版本记进 ignorever，免得下次又被自动更新拉回来
//
// 备份由安装程序在覆盖前做（%LOCALAPPDATA%\PyEditor\backup\<版本号>\）。
#include <windows.h>
#include <wincrypt.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <urlmon.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <algorithm>

#include "version.h"

#define S2(x) #x
#define S1(x) S2(x)
#if VER_REV > 0
#define SELF_VER S1(VER_MAJOR) "." S1(VER_MINOR) "." S1(VER_PATCH) "." S1(VER_REV)
#else
#define SELF_VER S1(VER_MAJOR) "." S1(VER_MINOR) "." S1(VER_PATCH)
#endif
static std::wstring SelfVerW() {
    char b[32];
#if VER_REV > 0
    sprintf_s(b, "%d.%d.%d.%d", (int)VER_MAJOR, (int)VER_MINOR, (int)VER_PATCH, (int)VER_REV);
#else
    sprintf_s(b, "%d.%d.%d", (int)VER_MAJOR, (int)VER_MINOR, (int)VER_PATCH);
#endif
    return std::wstring(b, b + strlen(b));
}

#define WM_RESCUE_STATUS (WM_APP + 1)   // wParam = 百分比，lParam = new std::wstring(状态行)
#define WM_RESCUE_DONE   (WM_APP + 2)   // wParam = 0 成功 / 1 失败，lParam = new std::wstring(收尾说明)

static HWND g_hMain = NULL, g_hText = NULL, g_hBar = NULL, g_hBtn = NULL;
static HFONT g_font = NULL;
static bool g_busy = true;
static int g_dpi = 96;

static int S(int v) { return MulDiv(v, g_dpi, 96); }

// ---------------- 小工具 ----------------
static std::wstring SelfDir() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    std::wstring s = p;
    size_t k = s.find_last_of(L'\\');
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

static std::wstring LocalDataDir() {
    wchar_t lad[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
    std::wstring d = std::wstring(lad) + L"\\PyEditor";
    CreateDirectoryW(std::wstring(lad).c_str(), NULL);
    CreateDirectoryW(d.c_str(), NULL);
    return d;
}

static std::wstring StatePath() { return LocalDataDir() + L"\\rescue.state"; }

static bool ReadText(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD sz = GetFileSize(f, NULL);
    out.clear();
    if (sz > 0 && sz != INVALID_FILE_SIZE) {
        out.resize(sz);
        DWORD got = 0;
        ReadFile(f, &out[0], sz, &got, NULL);
        out.resize(got);
    }
    CloseHandle(f);
    return true;
}

static void WriteText(const std::wstring& path, const std::string& s) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    WriteFile(f, s.data(), (DWORD)s.size(), &w, NULL);
    CloseHandle(f);
}

static std::string Kv(const std::string& body, const char* key) {
    std::string k = std::string(key) + "=";
    size_t p = 0;
    while ((p = body.find(k, p)) != std::string::npos) {
        if (p == 0 || body[p - 1] == '\n' || body[p - 1] == '\r') {
            size_t e = body.find_first_of("\r\n", p);
            return body.substr(p + k.size(),
                               e == std::string::npos ? std::string::npos : e - p - k.size());
        }
        p += k.size();
    }
    return std::string();
}

static std::string JsonField(const std::string& js, const char* key) {
    std::string k = std::string("\"") + key + "\"";
    size_t p = js.find(k);
    if (p == std::string::npos) return std::string();
    p = js.find(':', p + k.size());
    if (p == std::string::npos) return std::string();
    size_t q1 = js.find('"', p + 1);
    if (q1 == std::string::npos) return std::string();
    size_t q2 = js.find('"', q1 + 1);
    if (q2 == std::string::npos) return std::string();
    return js.substr(q1 + 1, q2 - q1 - 1);
}

static int CmpVer(const std::string& a, const std::string& b) {
    int ai[3] = {0, 0, 0}, bi[3] = {0, 0, 0};
    const char* p = a.c_str();
    for (int i = 0; i < 3 && *p; i++) {
        while (*p == '.') p++;
        int v = 0;
        while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
        ai[i] = v;
        while (*p && *p != '.') p++;
    }
    p = b.c_str();
    for (int i = 0; i < 3 && *p; i++) {
        while (*p == '.') p++;
        int v = 0;
        while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
        bi[i] = v;
        while (*p && *p != '.') p++;
    }
    for (int i = 0; i < 3; i++) {
        if (ai[i] != bi[i]) return ai[i] < bi[i] ? -1 : 1;
    }
    return 0;
}

static void PostStatus(int pct, const std::wstring& line) {
    std::wstring* p = new std::wstring(line);
    if (!PostMessageW(g_hMain, WM_RESCUE_STATUS, (WPARAM)pct, (LPARAM)p)) delete p;
}

// ---------------- 进程与自检 ----------------
static void KillByName(const wchar_t* name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, name) == 0) {
                HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                if (h) { TerminateProcess(h, 0); CloseHandle(h); }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
}

static bool AnyRunning(const wchar_t* name) {
    bool found = false;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, name) == 0) { found = true; break; }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

static void KillAll() {
    KillByName(L"PyEditor.exe");
    KillByName(L"PySettings.exe");
    KillByName(L"PyLibMgr.exe");
    KillByName(L"PyEditLaunch.exe");
    KillByName(L"PyEditShell.exe");
}

// 拉起主程序 /selftest：正常初始化的会自己退出并返回 0
static bool CanStart(const std::wstring& dir) {
    std::wstring exe = dir + L"\\PyEditor.exe";
    if (!PathFileExistsW(exe.c_str())) return false;
    KillAll();
    Sleep(600);
    std::wstring cmd = L"\"" + exe + L"\" /selftest";
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessW(NULL, &cmd[0], NULL, NULL, FALSE, 0, NULL, dir.c_str(), &si, &pi))
        return false;
    DWORD wait = WaitForSingleObject(pi.hProcess, 20000);
    DWORD code = 1;
    if (wait == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (wait != WAIT_OBJECT_0) {          // 卡住了：当成失败，顺手收拾掉
        KillByName(L"PyEditor.exe");
        return false;
    }
    return code == 0;
}

// ---------------- 更新信息 / 安装包 ----------------
static bool FetchUpdate(std::string& ver, std::string& url) {
    static const wchar_t* kSrc[] = {
        L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/update.json",
        L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
        L"https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
    };
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring jf = std::wstring(tmp) + L"pyedit_rescue.json";
    for (int i = 0; i < 3; i++) {
        DeleteFileW(jf.c_str());
        if (FAILED(URLDownloadToFileW(NULL, kSrc[i], jf.c_str(), 0, NULL))) continue;
        std::string js;
        if (!ReadText(jf, js)) continue;
        std::string v = JsonField(js, "ver");
        std::string u = JsonField(js, "setup");
        if (!v.empty() && !u.empty()) { ver = v; url = u; DeleteFileW(jf.c_str()); return true; }
    }
    DeleteFileW(jf.c_str());
    return false;
}

static bool DownloadSetup(const std::string& url, const std::string& ver, std::wstring& out) {
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"PyEditRescue";
    CreateDirectoryW(dir.c_str(), NULL);
    std::wstring file = dir + L"\\Setup_" + std::wstring(ver.begin(), ver.end()) + L".exe";
    DeleteFileW(file.c_str());
    std::wstring wurl(url.begin(), url.end());
    if (FAILED(URLDownloadToFileW(NULL, wurl.c_str(), file.c_str(), 0, NULL))) return false;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    ZeroMemory(&fa, sizeof(fa));
    if (!GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &fa)) return false;
    unsigned long long sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (sz < 3ull * 1024 * 1024) { DeleteFileW(file.c_str()); return false; }
    out = file;
    return true;
}


// ---------------- 按「当前版本」修复 ----------------
// 用户机器上装的是哪一版，就下哪一版，别一股脑塞最新版：
// 老版本可能刚好跟这台机器/这个 Python 不合适。版本清单在仓库根目录 repair.json。
static std::string Sha256FileHex(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return std::string();
    HCRYPTPROV prov = 0;
    HCRYPTHASH hash = 0;
    std::string hex;
    if (CryptAcquireContextW(&prov, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) {
        if (CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hash)) {
            std::vector<BYTE> buf(128 * 1024);
            DWORD rd = 0;
            bool ok = true;
            while (ReadFile(f, buf.data(), (DWORD)buf.size(), &rd, NULL) && rd > 0) {
                if (!CryptHashData(hash, buf.data(), rd, 0)) { ok = false; break; }
            }
            if (ok) {
                BYTE dig[32];
                DWORD dl = sizeof(dig);
                if (CryptGetHashParam(hash, HP_HASHVAL, dig, &dl, 0)) {
                    static const char* hx = "0123456789abcdef";
                    hex.resize(64);
                    for (int i = 0; i < 32; i++) { hex[i*2] = hx[dig[i]>>4]; hex[i*2+1] = hx[dig[i]&15]; }
                }
            }
            CryptDestroyHash(hash);
        }
        CryptReleaseContext(prov, 0);
    }
    CloseHandle(f);
    return hex;
}

// 本机装的是哪一版（安装器装的时候写在 repair.info 里）
static std::string CurrentInstalledVer() {
    wchar_t lad[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
    std::wstring f = std::wstring(lad) + L"\\PyEditor\\repair.info";
    std::string raw;
    if (!ReadText(f, raw)) return std::string();
    size_t p = raw.find("version=");
    if (p == std::string::npos) return std::string();
    size_t e = raw.find_first_of("\r\n", p);
    std::string v = raw.substr(p + 8, (e == std::string::npos ? std::string::npos : e - p - 8));
    while (!v.empty() && (v.back() == ' ' || v.back() == '\r')) v.pop_back();
    return v;
}

static bool FetchRepair(std::string& ver, std::string& url, std::string& sha) {
    ver = CurrentInstalledVer();
    if (ver.empty()) return false;
    static const wchar_t* kSrc[] = {
        L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/repair.json",
        L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/repair.json",
        L"https://raw.githubusercontent.com/1lbh1/python-editor/main/repair.json",
    };
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring jf = std::wstring(tmp) + L"pyedit_repair.json";
    for (int i = 0; i < 3; i++) {
        DeleteFileW(jf.c_str());
        if (FAILED(URLDownloadToFileW(NULL, kSrc[i], jf.c_str(), 0, NULL))) continue;
        std::string js;
        if (!ReadText(jf, js)) continue;
        std::string key = "\"" + ver + "\"";
        size_t p = js.find(key);
        if (p == std::string::npos) continue;
        size_t b = js.find('{', p), e = js.find('}', b);
        if (b == std::string::npos || e == std::string::npos) continue;
        std::string obj = js.substr(b, e - b + 1);
        std::string u = JsonField(obj, "url");
        std::string h = JsonField(obj, "sha256");
        if (!u.empty()) {
            url = u;
            sha = h;
            DeleteFileW(jf.c_str());
            return true;
        }
    }
    DeleteFileW(jf.c_str());
    return false;
}

static bool RunSetup(const std::wstring& setup, const std::wstring& dir) {
    // /nolaunch：装完别自动拉起主程序，交给本程序自检
    std::wstring params = L"/silent-install \"" + dir + L"\" /nolaunch";
    SHELLEXECUTEINFOW sei;
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";
    sei.lpFile = setup.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) return false;
    if (sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 300000);
        DWORD code = 2;
        GetExitCodeProcess(sei.hProcess, &code);
        CloseHandle(sei.hProcess);
        return code == 0;
    }
    return true;
}

// ---------------- 备份 / 回退 ----------------
static std::wstring BackupRoot() { return LocalDataDir() + L"\\backup"; }

struct Backup {
    std::wstring path;
    std::string ver;
};

static std::vector<Backup> ListBackups() {
    std::vector<Backup> v;
    std::wstring root = BackupRoot();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return v;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring p = root + L"\\" + fd.cFileName;
        std::string ver;
        ReadText(p + L"\\ver.txt", ver);
        while (!ver.empty() && (ver.back() == '\r' || ver.back() == '\n')) ver.pop_back();
        if (ver.empty()) continue;
        v.push_back({p, ver});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(v.begin(), v.end(), [](const Backup& a, const Backup& b) {
        return CmpVer(a.ver, b.ver) > 0;      // 新的在前
    });
    return v;
}

// 目录里现在装的是什么版本（读 version.json 太绕，直接看 exe 的文件版本）
static std::string InstalledVer(const std::wstring& dir) {
    std::wstring exe = dir + L"\\PyEditor.exe";
    DWORD dummy = 0;
    DWORD sz = GetFileVersionInfoSizeW(exe.c_str(), &dummy);
    if (!sz) return std::string();
    std::vector<char> buf(sz);
    if (!GetFileVersionInfoW(exe.c_str(), 0, sz, buf.data())) return std::string();
    VS_FIXEDFILEINFO* fi = NULL;
    UINT len = 0;
    if (!VerQueryValueW(buf.data(), L"\\", (void**)&fi, &len) || !fi) return std::string();
    char out[64];
    sprintf_s(out, "%u.%u.%u",
              HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS),
              HIWORD(fi->dwFileVersionLS));
    return std::string(out);
}

static bool RestoreFrom(const Backup& b, const std::wstring& dir) {
    static const wchar_t* kFiles[] = {
        L"PyEditor.exe", L"PySettings.exe", L"PyLibMgr.exe", L"Updater.exe",
        L"PyEditLaunch.exe", L"PyEditShell.exe", L"pyedit_core.dll", L"Uninstall.exe"
    };
    KillAll();
    Sleep(800);
    bool any = false;
    for (int i = 0; i < 8; i++) {
        std::wstring src = b.path + L"\\" + kFiles[i];
        if (!PathFileExistsW(src.c_str())) continue;
        std::wstring dst = dir + L"\\" + kFiles[i];
        for (int r = 0; r < 4; r++) {
            if (CopyFileW(src.c_str(), dst.c_str(), FALSE)) { any = true; break; }
            Sleep(400);
            KillAll();
        }
    }
    if (any) {
        // 回退完把这一版记成「忽略」，不然下次自动更新又把它拉上来
        std::wstring prefs = LocalDataDir() + L"\\prefs.ini";
        std::string body;
        ReadText(prefs, body);
        std::string keep;
        size_t p = 0;
        while (p < body.size()) {
            size_t e = body.find('\n', p);
            std::string line = body.substr(p, e == std::string::npos ? std::string::npos : e - p);
            if (line.compare(0, 10, "ignorever=") != 0) {
                keep += line;
                keep += "\n";
            }
            if (e == std::string::npos) break;
            p = e + 1;
        }
        keep += "ignorever=" + b.ver + "\n";
        WriteText(prefs, keep);
    }
    return any;
}

// ---------------- 主流程（工作线程） ----------------
static void Worker() {
    std::wstring dir = SelfDir();

    // 编辑器正开着就别动它：这说明它本身是能起来的，
    // 用户点这个大概只是想更新，杀掉他手上的工作不合适。
    if (AnyRunning(L"PyEditor.exe")) {
        std::wstring* p = new std::wstring(
            L"检测到编辑器正在运行。\n\n如果它已经能正常用，直接关掉本窗口就好；"
            L"要修的话先把编辑器彻底退出，再双击这个程序。");
        PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
        return;
    }
    std::string state;
    ReadText(StatePath(), state);
    std::string lastVer = Kv(state, "lastver");
    std::string fails = Kv(state, "fails");

    // 0. 先看现在还能不能起
    PostStatus(5, L"正在检查当前版本能不能正常启动…");
    if (CanStart(dir)) {
        std::wstring* p = new std::wstring(
            L"当前版本能正常启动，不用修。\n\n如果刚才只是偶发卡住，直接开编辑器用就行。");
        PostMessageW(g_hMain, WM_RESCUE_DONE, 0, (LPARAM)p);
        return;
    }

    // 1. 上一次已经修过、还是同一个版本起不来 → 回退
    bool retrySame = (!lastVer.empty() && !fails.empty() &&
                      _strtoi64(fails.c_str(), NULL, 10) >= 1);
    if (retrySame) {
        PostStatus(45, L"上次修过还是起不来，准备回退到上一个能用的版本…");
        auto list = ListBackups();
        std::string cur = InstalledVer(dir);
        for (size_t i = 0; i < list.size(); i++) {
            if (!cur.empty() && CmpVer(list[i].ver, cur) == 0) continue;   // 跳过坏掉的这版
            PostStatus(70, L"正在回退到 " + std::wstring(list[i].ver.begin(), list[i].ver.end()) + L" …");
            if (RestoreFrom(list[i], dir)) {
                DeleteFileW(StatePath().c_str());
                std::wstring msg = L"已经回退到 " + std::wstring(list[i].ver.begin(), list[i].ver.end()) +
                                   L"。\n\n这一版会记进「忽略更新」，不会再自动装上那个起不来的版本。\n"
                                   L"确认能用之后，可以到设置里点一次「检查更新」，装更新的版本。";
                std::wstring* p = new std::wstring(msg);
                PostMessageW(g_hMain, WM_RESCUE_DONE, 0, (LPARAM)p);
                return;
            }
        }
        std::wstring* p = new std::wstring(
            L"没找到可用的备份（安装目录下没有备份过旧版本）。\n\n"
            L"这种情况只能手动跑安装包覆盖装一次，或者先卸载再装。");
        PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
        return;
    }

    // 2. 常规修复：优先装回「你这一版」，拿不到清单再退回最新版
    PostStatus(12, L"正在获取版本信息…");
    std::string ver, url, wantSha;
    bool sameVer = FetchRepair(ver, url, wantSha);
    if (!sameVer && !FetchUpdate(ver, url)) {
        std::wstring* p = new std::wstring(L"连不上更新服务器（没网或被墙），过会儿再试。");
        PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
        return;
    }
    std::wstring wver(ver.begin(), ver.end());
    PostStatus(28, L"正在下载 " + wver + L" 安装包…");
    std::wstring setup;
    if (!DownloadSetup(url, ver, setup)) {
        std::wstring* p = new std::wstring(L"安装包没下下来（网络断了或被拦了），过会儿再试。");
        PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
        return;
    }
    // 有哈希就必须对上：CDN 缓存错包、下到半截都在这拦下来
    if (!wantSha.empty()) {
        PostStatus(42, L"正在核对安装包…");
        std::string got = Sha256FileHex(setup);
        if (got != wantSha) {
            DeleteFileW(setup.c_str());
            std::wstring* p = new std::wstring(L"安装包校验没通过（下到的内容不对），已删掉。\n\n过一会儿再点一次试试。");
            PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
            return;
        }
    }
    PostStatus(58, L"正在安装 " + wver + L"（会弹一次管理员授权）…");
    KillAll();
    bool ok = RunSetup(setup, dir);
    DeleteFileW(setup.c_str());
    if (!ok) {
        std::wstring* p = new std::wstring(L"安装程序没跑成功（多半是取消了管理员授权）。再点一次试试。");
        PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
        return;
    }
    PostStatus(86, L"安装完成，正在验证能不能启动…");
    if (CanStart(dir)) {
        DeleteFileW(StatePath().c_str());
        std::wstring* p = new std::wstring(L"修好了，已经装上 " + wver + L"，现在能正常启动。");
        PostMessageW(g_hMain, WM_RESCUE_DONE, 0, (LPARAM)p);
        return;
    }
    // 装完还是起不来：记一笔，下次点它会走回退
    WriteText(StatePath(), "lastver=" + ver + "\nfails=1\n");
    std::wstring* p = new std::wstring(
        L"装完还是启动不了，这一版在你的机器上可能有问题。\n\n"
        L"再双击一次这个程序，它会回退到安装前的备份版本。");
    PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
}

// ---------------- 界面 ----------------
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: {
        RECT rc;
        GetClientRect(h, &rc);
        FillRect((HDC)w, &rc, (HBRUSH)(COLOR_WINDOW + 1));
        return 1;
    }
    case WM_CTLCOLORSTATIC: {
        SetBkColor((HDC)w, GetSysColor(COLOR_WINDOW));
        SetTextColor((HDC)w, GetSysColor(COLOR_WINDOWTEXT));
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    }
    case WM_RESCUE_STATUS: {
        std::wstring* p = (std::wstring*)l;
        if (p) {
            if (g_hText) SetWindowTextW(g_hText, p->c_str());
            delete p;
        }
        if (g_hBar && (int)w >= 0) SendMessageW(g_hBar, PBM_SETPOS, (WPARAM)w, 0);
        return 0;
    }
    case WM_RESCUE_DONE: {
        std::wstring* p = (std::wstring*)l;
        if (p) {
            if (g_hText) SetWindowTextW(g_hText, p->c_str());
            delete p;
        }
        if (g_hBar) SendMessageW(g_hBar, PBM_SETPOS, (WPARAM)(w == 0 ? 100 : 0), 0);
        g_busy = false;
        if (g_hBtn) {
            SetWindowTextW(g_hBtn, L"关闭");
            EnableWindow(g_hBtn, TRUE);
            SetFocus(g_hBtn);
        }
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w) == 1 && !g_busy) DestroyWindow(h);
        return 0;
    case WM_CLOSE:
        if (g_busy) return 0;      // 修复中不许关，免得半截
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmd, int show) {
    (void)prev; (void)cmd;
    SetErrorMode(SEM_NOGPFAULTERRORBOX);
    {
        typedef BOOL(WINAPI* Fn)(void*);
        auto f = (Fn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext");
        if (f) f((void*)-4);
    }
    HDC scr = GetDC(NULL);
    if (scr) { g_dpi = GetDeviceCaps(scr, LOGPIXELSX); ReleaseDC(NULL, scr); }
    if (g_dpi < 96) g_dpi = 96;

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = Proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"PyEditRescueWnd";
    wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    if (!RegisterClassExW(&wc)) return 1;

    int W = S(520), H = S(230);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    g_hMain = CreateWindowExW(0, L"PyEditRescueWnd",
                              (std::wstring(L"Python 编辑器 应急修复  ") + SelfVerW()).c_str(),
                              WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                              (sw - W) / 2, (sh - H) / 2, W, H,
                              NULL, NULL, inst, NULL);
    if (!g_hMain) return 1;

    g_font = CreateFontW(-S(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");

    g_hText = CreateWindowExW(0, L"STATIC", L"准备中…",
                              WS_CHILD | WS_VISIBLE | SS_LEFT,
                              S(20), S(18), W - S(50), S(96), g_hMain, NULL, inst, NULL);
    if (g_font) SendMessageW(g_hText, WM_SETFONT, (WPARAM)g_font, TRUE);

    g_hBar = CreateWindowExW(0, PROGRESS_CLASSW, L"",
                             WS_CHILD | WS_VISIBLE,
                             S(20), S(122), W - S(50), S(10), g_hMain, NULL, inst, NULL);
    SendMessageW(g_hBar, PBM_SETRANGE32, 0, 100);

    g_hBtn = CreateWindowExW(0, L"BUTTON", L"修复中…",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                             W - S(120), S(158), S(96), S(30), g_hMain, (HMENU)1, inst, NULL);
    if (g_font) SendMessageW(g_hBtn, WM_SETFONT, (WPARAM)g_font, TRUE);
    EnableWindow(g_hBtn, FALSE);

    ShowWindow(g_hMain, show);
    UpdateWindow(g_hMain);

    HANDLE th = CreateThread(NULL, 0, [](LPVOID) -> DWORD { Worker(); return 0; }, NULL, 0, NULL);
    if (th) CloseHandle(th);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (g_font) DeleteObject(g_font);
    return 0;
}