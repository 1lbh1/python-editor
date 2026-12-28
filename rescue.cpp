// PyEditRescue.exe —— 应急修复（2.0.5 重做）
//
// 流程（按用户要求严格实现）：
//   0. 打开窗口后先弹确认框：「是否开始执行自动检测（检查本地文件并与云端版本对比）？」
//      点「否」直接退出，什么都不动；点「是 / 确定」开始扫描修复。
//   1. 先彻底结束编辑器相关进程（含残留无窗口主程序、设置、库管理、启动器、崩溃检测器），
//      释放所有文件占用 —— 不再出现「编辑器开着就拒绝修 / 文件被占用换不上」。
//   2. 读取本地版本并拉取云端最新版本对比显示；优先按 repair.json 找与本地版本完全一致的
//      安装包（保证拉下来的文件版本和本机版本一致），没有同版本包记录时才回退云端最新版并说明。
//   3. WinINet 流式下载安装包（进度条实时走动），核对 SHA256。
//   4. 直接从安装包的 RCDATA 资源中提取核心文件（LoadLibraryEx 当资源数据文件读，不走旧安装器
//      静默覆盖那套容易漏换/被跳过的逻辑），逐个扫描本地文件哈希对比，不一致或缺失就替换并复核。
//   5. 重新生成 %LOCALAPPDATA%\PyEditor\files.sha256（与实际落盘文件一致，根除主程序门禁误判
//      启动即退）和 repair.info，清理 repair.flag 冷却标记和共享内存旧校验位。
//   6. 弹一句「修复完成」提示 → 用户点「确定」后拉起主程序 PyEditor.exe（不是启动器）→ 修复器自己退出。

#include <windows.h>
#include <wincrypt.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <wininet.h>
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

#define WM_RESCUE_STATUS (WM_APP + 1)   // wParam=百分比, lParam=new std::wstring(顶部状态行)
#define WM_RESCUE_LOG    (WM_APP + 3)   // lParam=new std::wstring(追加一行明细日志)
#define WM_RESCUE_DONE   (WM_APP + 2)   // wParam=0成功/1失败, lParam=new std::wstring(弹窗摘要)

static HWND g_hMain = NULL, g_hText = NULL, g_hBar = NULL, g_hLog = NULL, g_hBtn = NULL;
static HFONT g_font = NULL;
static volatile bool g_busy = false;
static int g_dpi = 96;
static bool g_okToLaunch = false;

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
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring d = (lad[0] ? std::wstring(lad) : SelfDir()) + L"\\PyEditor";
    CreateDirectoryW(d.c_str(), NULL);
    return d;
}

static bool ReadText(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    sz.QuadPart = 0;
    GetFileSizeEx(f, &sz);
    out.clear();
    if (sz.QuadPart > 0 && sz.QuadPart < (64ll << 20)) {
        out.resize((size_t)sz.QuadPart);
        DWORD got = 0, total = 0;
        while (total < (DWORD)out.size() && ReadFile(f, &out[total], (DWORD)out.size() - total, &got, NULL) && got > 0)
            total += got;
        out.resize(total);
    }
    CloseHandle(f);
    return true;
}

static bool WriteFileBytes(const std::wstring& path, const void* data, size_t sz) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    size_t left = sz;
    const unsigned char* p = (const unsigned char*)data;
    bool ok = true;
    while (left > 0) {
        DWORD chunk = (DWORD)(left > (4u << 20) ? (4u << 20) : left);
        DWORD wrote = 0;
        if (!WriteFile(f, p, chunk, &wrote, NULL) || wrote != chunk) { ok = false; break; }
        p += chunk; left -= chunk;
    }
    CloseHandle(f);
    return ok;
}

static bool WriteAtomic(const std::wstring& path, const std::string& body) {
    std::wstring tmp = path + L".rescuemm.tmp";
    DeleteFileW(tmp.c_str());
    if (!WriteFileBytes(tmp, body.data(), body.size())) { DeleteFileW(tmp.c_str()); return false; }
    for (int r = 0; r < 5; r++) {
        if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        Sleep(250);
    }
    DeleteFileW(tmp.c_str());
    return false;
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

static std::string TrimAscii(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return std::string();
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::wstring ToW(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
    if (n <= 0) return std::wstring(s.begin(), s.end());
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static std::string ToU8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    if (n <= 0) return std::string();
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, NULL, NULL);
    return s;
}

static void PostStatus(int pct, const std::wstring& line) {
    std::wstring* p = new std::wstring(line);
    if (!PostMessageW(g_hMain, WM_RESCUE_STATUS, (WPARAM)pct, (LPARAM)p)) delete p;
}

static void LogLine(const std::wstring& line) {
    std::wstring* p = new std::wstring(line);
    if (!PostMessageW(g_hMain, WM_RESCUE_LOG, 0, (LPARAM)p)) delete p;
}

// ---------------- 哈希 ----------------
static bool Sha256MemHex(const void* data, size_t sz, std::string& hex) {
    hex.clear();
    HCRYPTPROV prov = 0, hProv = 0;
    HCRYPTHASH hash = 0;
    if (!CryptAcquireContextW(&hProv, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return false;
    prov = hProv;
    bool ok = false;
    if (CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hash)) {
        if (sz == 0 || CryptHashData(hash, (const BYTE*)data, (DWORD)sz, 0)) {
            BYTE dig[32]; DWORD dl = sizeof(dig);
            if (CryptGetHashParam(hash, HP_HASHVAL, dig, &dl, 0)) {
                static const char* hx = "0123456789abcdef";
                hex.resize(64);
                for (int i = 0; i < 32; i++) { hex[i*2] = hx[dig[i]>>4]; hex[i*2+1] = hx[dig[i]&15]; }
                ok = true;
            }
        }
        CryptDestroyHash(hash);
    }
    CryptReleaseContext(prov, 0);
    return ok;
}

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

// ---------------- 进程清理（杀干净再修） ----------------
static int KillByName(const wchar_t* name) {
    int killed = 0;
    DWORD selfPid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, name) == 0 && pe.th32ProcessID != selfPid) {
                HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                if (h) {
                    if (TerminateProcess(h, 1)) killed++;
                    CloseHandle(h);
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return killed;
}

static bool AnyProcAlive(const wchar_t* name) {
    DWORD selfPid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, name) == 0 && pe.th32ProcessID != selfPid) { found = true; break; }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

static void KillAllEditorProcessesThoroughly() {
    static const wchar_t* names[] = {
        L"PyEditor.exe", L"PySettings.exe", L"PyLibMgr.exe", L"PyEditLaunch.exe",
        L"PyEditShell.exe", L"PyEditGuard.exe", L"Updater.exe", L"PyEditCheck.exe"
    };
    int totalKilled = 0;
    for (int pass = 0; pass < 4; pass++) {
        int n = 0;
        for (int i = 0; i < (int)(sizeof(names)/sizeof(names[0])); i++)
            n += KillByName(names[i]);
        totalKilled += n;
        Sleep(pass == 0 ? 700 : 350);
        bool anyLeft = false;
        for (int i = 0; i < (int)(sizeof(names)/sizeof(names[0])); i++)
            if (AnyProcAlive(names[i])) { anyLeft = true; break; }
        if (!anyLeft) break;
    }
    LogLine(L"进程清理完成，累计结束相关残留进程 " + std::to_wstring(totalKilled) +
            L" 个（PyEditor / PySettings / PyLibMgr / Guard 等），文件占用已释放。");
}

// ---------------- 云端信息 ----------------
static bool FetchUrlText(const wchar_t* const* urls, int count, std::string& bodyOut) {
    wchar_t tmp[MAX_PATH * 2] = L"";
    GetTempPathW(MAX_PATH * 2, tmp);
    std::wstring jf = std::wstring(tmp) + L"pyedit_rescue_fetch_" + std::to_wstring(GetCurrentProcessId()) + L".txt";
    for (int i = 0; i < count; i++) {
        DeleteFileW(jf.c_str());
        if (FAILED(URLDownloadToFileW(NULL, urls[i], jf.c_str(), 0, NULL))) continue;
        std::string js;
        if (ReadText(jf, js) && !js.empty()) {
            DeleteFileW(jf.c_str());
            bodyOut = js;
            return true;
        }
    }
    DeleteFileW(jf.c_str());
    return false;
}

static bool FetchUpdateJson(std::string& ver, std::string& url, std::string& sha) {
    static const wchar_t* kSrc[] = {
        L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/update.json",
        L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
        L"https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
    };
    std::string js;
    if (!FetchUrlText(kSrc, 3, js)) return false;
    ver = JsonField(js, "ver");
    url = JsonField(js, "setup");
    sha = JsonField(js, "sha256");
    return !ver.empty() && !url.empty();
}

static bool FetchRepairEntryForVer(const std::string& wantVer, std::string& url, std::string& sha) {
    if (wantVer.empty()) return false;
    static const wchar_t* kSrc[] = {
        L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/repair.json",
        L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/repair.json",
        L"https://raw.githubusercontent.com/1lbh1/python-editor/main/repair.json",
    };
    std::string js;
    if (!FetchUrlText(kSrc, 3, js)) return false;
    std::string key = "\"" + wantVer + "\"";
    size_t p = js.find(key);
    while (p != std::string::npos) {
        size_t colon = js.find(':', p + key.size());
        size_t b = (colon != std::string::npos) ? js.find('{', colon) : std::string::npos;
        if (b != std::string::npos && b - colon < 8) {
            size_t e = js.find('}', b);
            if (e != std::string::npos) {
                std::string obj = js.substr(b, e - b + 1);
                std::string u = JsonField(obj, "url");
                std::string h = JsonField(obj, "sha256");
                if (!u.empty()) { url = u; sha = h; return true; }
            }
        }
        p = js.find(key, p + key.size());
    }
    return false;
}

static std::string CurrentInstalledVer() {
    std::string raw;
    if (!ReadText(LocalDataDir() + L"\\repair.info", raw)) return std::string();
    size_t p = raw.find("version=");
    if (p == std::string::npos) return std::string();
    size_t e = raw.find_first_of("\r\n", p);
    std::string v = raw.substr(p + 8, (e == std::string::npos ? std::string::npos : e - p - 8));
    return TrimAscii(v);
}

static std::string InstalledVerFromExe(const std::wstring& dir) {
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
#if VER_REV > 0
    sprintf_s(out, "%u.%u.%u.%u",
              HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS),
              HIWORD(fi->dwFileVersionLS), LOWORD(fi->dwFileVersionLS));
#else
    sprintf_s(out, "%u.%u.%u",
              HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS),
              HIWORD(fi->dwFileVersionLS));
#endif
    return std::string(out);
}

// ---------------- 带进度条的流式下载 ----------------
static bool DownloadWithProgress(const std::string& urlUtf8, const std::wstring& dst,
                                 int pctBase, int pctSpan) {
    DeleteFileW(dst.c_str());
    std::wstring wurl = ToW(urlUtf8);
    HINTERNET hInet = InternetOpenW(L"PyEditRescue/2.0", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!hInet) return false;
    DWORD to = 10000;
    InternetSetOptionW(hInet, INTERNET_OPTION_CONNECT_TIMEOUT, &to, sizeof(to));
    InternetSetOptionW(hInet, INTERNET_OPTION_RECEIVE_TIMEOUT, &to, sizeof(to));
    DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_UI;
    HINTERNET hUrl = InternetOpenUrlW(hInet, wurl.c_str(), NULL, 0, flags, 0);
    if (!hUrl) { InternetCloseHandle(hInet); return false; }

    unsigned long long total = 0;
    wchar_t clBuf[64] = L"";
    DWORD clLen = sizeof(clBuf), clIdx = 0;
    if (HttpQueryInfoW(hUrl, HTTP_QUERY_CONTENT_LENGTH, clBuf, &clLen, &clIdx))
        total = _wcstoui64(clBuf, NULL, 10);

    HANDLE f = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        InternetCloseHandle(hUrl); InternetCloseHandle(hInet);
        return false;
    }
    std::vector<char> buf(64 * 1024);
    unsigned long long gotTotal = 0;
    bool ok = true;
    int lastPct = -1;
    for (;;) {
        DWORD got = 0;
        if (!InternetReadFile(hUrl, buf.data(), (DWORD)buf.size(), &got)) { ok = false; break; }
        if (got == 0) break;
        DWORD wrote = 0;
        if (!WriteFile(f, buf.data(), got, &wrote, NULL) || wrote != got) { ok = false; break; }
        gotTotal += got;
        int pct = (total > 0) ? (int)(gotTotal * 100ull / total) : -1;
        if (pct >= 100) pct = 99;
        if (pct >= 0 && pct != lastPct) {
            lastPct = pct;
            PostStatus(pctBase + (int)((unsigned long long)pct * pctSpan / 100ull),
                       L"正在从云端下载同版本安装包… " + std::to_wstring(pct) + L"%");
        } else if (total == 0 && (gotTotal % (1024 * 1024)) < 65536) {
            LogLine(L"已下载 " + std::to_wstring(gotTotal / 1048576ull) + L" MB…");
        }
    }
    CloseHandle(f);
    InternetCloseHandle(hUrl);
    InternetCloseHandle(hInet);
    if (!ok || gotTotal < 3ull * 1024 * 1024) { DeleteFileW(dst.c_str()); return false; }
    return true;
}

// ---------------- 从安装包资源提取并对比替换 ----------------
struct CompSpec {
    int resId;
    const wchar_t* relPath;
    const wchar_t* label;
    bool critical;
};

static const CompSpec kComps[] = {
    { 101, L"PyEditor.exe",        L"核心主程序 PyEditor.exe", true },
    { 109, L"pyedit_core.dll",     L"核心库 pyedit_core.dll", true },
    { 113, L"PyEditCheck.exe",     L"完整性检查器 PyEditCheck.exe", false },
    { 106, L"PySettings.exe",      L"设置组件 PySettings.exe", false },
    { 105, L"PyLibMgr.exe",        L"库管理组件 PyLibMgr.exe", false },
    { 107, L"PyEditLaunch.exe",    L"打开方式启动器 PyEditLaunch.exe", false },
    { 111, L"PyEditShell.exe",     L"命令行入口 PyEditShell.exe", false },
    { 110, L"Updater.exe",         L"自动更新器 Updater.exe", false },
    { 114, L"components\\blocks\\blocks.dll", L"代码块组件 blocks.dll", false },
    { 115, L"PyEditGuard.exe",     L"崩溃检测器 PyEditGuard.exe", false },
};
static const int kCompCount = (int)(sizeof(kComps) / sizeof(kComps[0]));

static bool WriteAndVerify(const std::wstring& dst, const void* data, size_t sz,
                           const std::string& wantSha) {
    std::wstring tmp = dst + L".repair_tmp";
    // 父目录确保存在
    std::wstring parent = dst;
    size_t sl = parent.find_last_of(L'\\');
    if (sl != std::wstring::npos) {
        parent = parent.substr(0, sl);
        SHCreateDirectoryExW(NULL, parent.c_str(), NULL);
    }
    for (int r = 0; r < 6; r++) {
        DeleteFileW(tmp.c_str());
        if (WriteFileBytes(tmp, data, sz)) {
            for (int m = 0; m < 4; m++) {
                if (MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                    break;
                Sleep(300);
                KillByName(L"PyEditor.exe");
            }
        }
        if (!PathFileExistsW(tmp.c_str()) && Sha256FileHex(dst) == wantSha) return true;
        Sleep(350);
    }
    DeleteFileW(tmp.c_str());
    return false;
}

static void RebuildManifestsAndState(const std::wstring& dir, const std::string& pkgVer) {
    // 1) 完整性哈希清单（与安装器 check.cpp 格式完全一致：<sha256>\t<相对路径>\r\n）
    static const wchar_t* list[] = {
        L"PyEditor.exe", L"PyEditLaunch.exe", L"PySettings.exe", L"PyLibMgr.exe",
        L"PyEditShell.exe", L"PyEditCheck.exe", L"Updater.exe", L"Uninstall.exe",
        L"pyedit_core.dll", L"PyEditGuard.exe"
    };
    std::string out = "# PyEdit 文件完整性清单（应急修复重建）\r\n";
    for (size_t i = 0; i < sizeof(list)/sizeof(list[0]); i++) {
        std::wstring full = dir + L"\\" + list[i];
        std::string h = Sha256FileHex(full);
        if (h.size() != 64) continue;
        std::string rel = ToU8(list[i]);
        out += h + "\t" + rel + "\r\n";
    }
    WriteAtomic(LocalDataDir() + L"\\files.sha256", out);

    // 2) repair.info（记录对齐后的版本与安装目录）
    std::string ri = "version=" + pkgVer + "\r\ninstalldir=" + ToU8(dir) + "\r\n";
    WriteAtomic(LocalDataDir() + L"\\repair.info", ri);

    // 3) 清掉启动核心检查 10 分钟冷却标记，并重置共享内存校验位
    DeleteFileW((LocalDataDir() + L"\\repair.flag").c_str());
    HANDLE map = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, L"Local\\PyEditIntegrityBit_v1");
    if (map) {
        void* p = MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, 16);
        if (p) { *(char*)p = 0; UnmapViewOfFile(p); }
        CloseHandle(map);
    }
}

// ---------------- 主工作线程 ----------------
static void Worker() {
    std::wstring dir = SelfDir();
    LogLine(L"安装目录：" + dir);

    // Step 1：杀干净进程
    PostStatus(3, L"第 1 步：正在结束所有编辑器相关进程，释放文件占用…");
    LogLine(L"[1/5] 正在彻底关闭 PyEditor.exe 等全部相关进程（包括后台隐藏残留进程）…");
    KillAllEditorProcessesThoroughly();

    // Step 2：本地版本 vs 云端版本
    PostStatus(9, L"第 2 步：正在读取本地版本并连接云端对比版本…");
    std::string localVer = CurrentInstalledVer();
    if (localVer.empty()) localVer = InstalledVerFromExe(dir);
    std::string cloudVer, cloudUrl, cloudSha;
    bool gotCloud = FetchUpdateJson(cloudVer, cloudUrl, cloudSha);
    if (!localVer.empty())
        LogLine(L"本机当前安装版本：" + ToW(localVer));
    else
        LogLine(L"未能读取本机版本号（repair.info / 主程序版本信息均缺失）。");
    if (gotCloud)
        LogLine(L"云端最新发布版本：" + ToW(cloudVer) +
                (localVer == cloudVer ? L"（与本机版本号一致）" : L"（与本机版本号不一致）"));
    else {
        LogLine(L"无法连接云端获取 update.json（请检查网络连接后重试）。");
        std::wstring* p = new std::wstring(L"连不上云端服务器（没网或网络被拦截），本次未能执行扫描替换。\n\n请检查网络后再打开应急修复重试。");
        PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
        return;
    }

    // 目标安装包：优先「与本地版本完全一致」的包
    std::string pkgVer = localVer, pkgUrl, pkgSha;
    if (!localVer.empty() && FetchRepairEntryForVer(localVer, pkgUrl, pkgSha)) {
        LogLine(L"已从 repair.json 找到与本机完全同版本（" + ToW(localVer) + L"）的官方安装包地址。");
    } else {
        pkgVer = cloudVer; pkgUrl = cloudUrl; pkgSha = cloudSha;
        LogLine(L"云端未收录本机版本 " + ToW(localVer.empty() ? std::string("未知") : localVer) +
                L" 的独立安装包，改用云端版本 " + ToW(pkgVer) + L" 的安装包统一对齐全部组件。");
    }

    // Step 3：下载并核对 SHA256
    PostStatus(14, L"第 3 步：正在从云端下载版本 " + ToW(pkgVer) + L" 的安装包…");
    wchar_t tmp[MAX_PATH * 2] = L"";
    GetTempPathW(MAX_PATH * 2, tmp);
    std::wstring pkgDir = std::wstring(tmp) + L"PyEditRescue";
    SHCreateDirectoryExW(NULL, pkgDir.c_str(), NULL);
    std::wstring setupPath = pkgDir + L"\\Setup_" + ToW(pkgVer) + L".exe";
    if (!DownloadWithProgress(pkgUrl, setupPath, 14, 30)) {
        DeleteFileW(setupPath.c_str());
        std::wstring* p = new std::wstring(L"下载云端安装包失败（网络中断或被拦截）。\n\n请稍后重新打开应急修复再试一次。");
        PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
        return;
    }
    PostStatus(45, L"正在核对下载的安装包 SHA256…");
    LogLine(L"安装包下载完成，正在核对 SHA256 防错包/半截包…");
    if (!pkgSha.empty()) {
        std::string gotSha = Sha256FileHex(setupPath);
        if (gotSha != pkgSha) {
            DeleteFileW(setupPath.c_str());
            LogLine(L"SHA256 不匹配！期望 " + ToW(pkgSha) + L"，实际 " + ToW(gotSha));
            std::wstring* p = new std::wstring(L"下载的安装包校验没通过（哈希不一致），已自动删除。\n\n请换个网络环境后再试一次。");
            PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
            return;
        }
        LogLine(L"SHA256 核对一致，安装包完整无误。");
    }

    // Step 4：加载包资源，逐文件扫描对比替换
    PostStatus(47, L"第 4 步：正在扫描本地文件并与同版本包内文件对比…");
    LogLine(L"[4/5] 开始逐个扫描本地核心文件并对比包内哈希（共扫描 " + std::to_wstring(kCompCount) + L" 项）…");
    HMODULE hPkg = LoadLibraryExW(setupPath.c_str(), NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (!hPkg) {
        DeleteFileW(setupPath.c_str());
        std::wstring* p = new std::wstring(L"打不开下载的安装包文件（无法读取内部组件资源），已清理临时文件。\n\n请重试或重新下载安装包。");
        PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
        return;
    }

    int replaced = 0, sameCnt = 0, skipped = 0;
    std::vector<std::wstring> failedLabels;
    for (int i = 0; i < kCompCount; i++) {
        const CompSpec& c = kComps[i];
        int basePct = 48 + (i * 38) / kCompCount;
        PostStatus(basePct, std::wstring(L"正在扫描对比：") + c.label);
        if (wcscmp(c.relPath, L"PyEditGuard.exe") == 0) {
            // 守护进程常驻后台会锁住自身 exe：写入前先结束它
            KillByName(L"PyEditGuard.exe");
            Sleep(200);
        }
        HRSRC hr = FindResourceW(hPkg, MAKEINTRESOURCEW(c.resId), RT_RCDATA);
        if (!hr) {
            LogLine(L"[跳过] " + std::wstring(c.label) + L"：该版本云端包内未包含此组件资源。");
            skipped++;
            continue;
        }
        DWORD sz = SizeofResource(hPkg, hr);
        HGLOBAL hg = LoadResource(hPkg, hr);
        void* data = hg ? LockResource(hg) : NULL;
        if (!data || sz == 0) {
            LogLine(L"[失败] 读取包内资源失败：" + std::wstring(c.label));
            failedLabels.push_back(c.label);
            continue;
        }
        std::string pkgHash;
        Sha256MemHex(data, sz, pkgHash);

        std::wstring dst = dir + L"\\" + c.relPath;
        bool existed = PathFileExistsW(dst.c_str()) != FALSE;
        std::string localHash = existed ? Sha256FileHex(dst) : std::string();
        if (existed && !localHash.empty() && localHash == pkgHash) {
            LogLine(L"[一致] " + std::wstring(c.label) + L"（本地与云端包内文件完全相同）");
            sameCnt++;
            continue;
        }
        LogLine(L"[替换] " + std::wstring(c.label) +
                (existed ? L"：本地文件哈希不一致或已损坏，正在用同版本文件强制替换…"
                         : L"：本地缺失，正在从云端包释放…"));
        if (wcscmp(c.relPath, L"PyEditor.exe") == 0 || wcscmp(c.relPath, L"pyedit_core.dll") == 0) {
            KillByName(L"PyEditor.exe");
            Sleep(200);
        }
        if (WriteAndVerify(dst, data, sz, pkgHash)) {
            LogLine(L"[完成] " + std::wstring(c.label) + L" 已替换并复核哈希一致。");
            replaced++;
        } else {
            LogLine(L"[失败] " + std::wstring(c.label) + L" 写不进去（文件被占用或无写入权限）！");
            failedLabels.push_back(c.label);
        }
    }
    FreeLibrary(hPkg);
    DeleteFileW(setupPath.c_str());

    // Step 5：重建清单和状态
    PostStatus(90, L"第 5 步：正在重建完整性哈希清单并清理异常状态缓存…");
    RebuildManifestsAndState(dir, pkgVer);
    LogLine(L"已重建 files.sha256 完整性清单和 repair.info（版本 " + ToW(pkgVer) + L"），主程序启动门禁不会再拿旧清单误拦。");

    // 复核核心主程序和核心库确实在位
    std::string mainHash = Sha256FileHex(dir + L"\\PyEditor.exe");
    std::string coreHash = Sha256FileHex(dir + L"\\pyedit_core.dll");
    bool coreOk = (mainHash.size() == 64 && coreHash.size() == 64);

    if (!coreOk || !failedLabels.empty()) {
        std::wstring summary = L"修复未全部完成，以下组件替换失败：\n";
        for (size_t i = 0; i < failedLabels.size(); i++) summary += L"· " + failedLabels[i] + L"\n";
        if (!coreOk) summary += L"· 核心主程序/核心库复核缺失\n";
        summary += L"\n建议：重启一次电脑释放文件锁后，再右键本修复程序选择「以管理员身份运行」。";
        LogLine(summary);
        std::wstring* p = new std::wstring(summary);
        PostMessageW(g_hMain, WM_RESCUE_DONE, 1, (LPARAM)p);
        return;
    }

    PostStatus(100, L"修复全部完成！版本 " + ToW(pkgVer));
    LogLine(L"扫描替换汇总：新替换/补齐 " + std::to_wstring(replaced) + L" 项，原本已一致 " +
            std::to_wstring(sameCnt) + L" 项，包内未含跳过 " + std::to_wstring(skipped) + L" 项。全部核对通过！");
    std::wstring doneMsg = L"搞好了！编辑器文件已经按版本 " + ToW(pkgVer) +
                           L" 修好并与云端对应版本一致。\n\n点「确定」启动 Python 编辑器。";
    std::wstring* p = new std::wstring(doneMsg);
    PostMessageW(g_hMain, WM_RESCUE_DONE, 0, (LPARAM)p);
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
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)w;
        if (m == WM_CTLCOLOREDIT) {
            SetBkColor(dc, GetSysColor(COLOR_WINDOW));
            return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
        }
        SetBkColor(dc, GetSysColor(COLOR_WINDOW));
        SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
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
    case WM_RESCUE_LOG: {
        std::wstring* p = (std::wstring*)l;
        if (p && g_hLog) {
            int len = GetWindowTextLengthW(g_hLog);
            // 日志行数封顶防无限增长：超 12000 字清掉前半截
            if (len > 40000) {
                SendMessageW(g_hLog, EM_SETSEL, 0, len / 2);
                SendMessageW(g_hLog, EM_REPLACESEL, FALSE, (LPARAM)L"");
                len = GetWindowTextLengthW(g_hLog);
            }
            SendMessageW(g_hLog, EM_SETSEL, len, len);
            std::wstring add = *p + L"\r\n";
            SendMessageW(g_hLog, EM_REPLACESEL, FALSE, (LPARAM)add.c_str());
            SendMessageW(g_hLog, EM_SETSEL, (int)(len + add.size()), (int)(len + add.size()));
            SendMessageW(g_hLog, EM_SCROLLCARET, 0, 0);
        }
        delete p;
        return 0;
    }
    case WM_RESCUE_DONE: {
        std::wstring* p = (std::wstring*)l;
        std::wstring msg = p ? *p : std::wstring();
        delete p;
        g_busy = false;
        if (g_hBar) SendMessageW(g_hBar, PBM_SETPOS, (WPARAM)(w == 0 ? 100 : 0), 0);
        if (w == 0) {
            g_okToLaunch = true;
            if (g_hText) SetWindowTextW(g_hText, L"修复完成！点确定后立即拉起 Python 编辑器。");
            // 弹一句完成提示，点确定后拉起主程序并退出本程序
            MessageBoxW(h, msg.c_str(), L"应急修复", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
            std::wstring exe = SelfDir() + L"\\PyEditor.exe";
            if (PathFileExistsW(exe.c_str())) {
                ShellExecuteW(NULL, L"open", exe.c_str(), NULL, SelfDir().c_str(), SW_SHOWNORMAL);
            }
            DestroyWindow(h);
        } else {
            if (g_hText) SetWindowTextW(g_hText, L"修复未完成（详情见上方记录），可查看后点关闭退出。");
            MessageBoxW(h, msg.c_str(), L"应急修复 - 未完成", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND);
            if (g_hBtn) {
                SetWindowTextW(g_hBtn, L"关闭");
                EnableWindow(g_hBtn, TRUE);
                SetFocus(g_hBtn);
            }
        }
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w) == 1 && !g_busy) DestroyWindow(h);
        return 0;
    case WM_CLOSE:
        if (g_busy) {
            MessageBoxW(h, L"正在替换核心文件，请不要中途关闭修复器，稍等片刻完成即可。", L"应急修复", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmd, int show) {
    (void)prev; (void)cmd; (void)show;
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

    int W = S(600), H = S(475);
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

    g_hText = CreateWindowExW(0, L"STATIC", L"准备就绪：等待确认是否开始自动检测",
                              WS_CHILD | WS_VISIBLE | SS_LEFT,
                              S(20), S(12), W - S(50), S(36), g_hMain, NULL, inst, NULL);
    if (g_font) SendMessageW(g_hText, WM_SETFONT, (WPARAM)g_font, TRUE);

    g_hBar = CreateWindowExW(0, PROGRESS_CLASSW, L"",
                             WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
                             S(20), S(52), W - S(50), S(14), g_hMain, NULL, inst, NULL);
    SendMessageW(g_hBar, PBM_SETRANGE32, 0, 100);

    HWND lbl = CreateWindowExW(0, L"STATIC", L"正在做什么 / 扫描对比明细：",
                              WS_CHILD | WS_VISIBLE | SS_LEFT,
                              S(20), S(74), S(300), S(22), g_hMain, NULL, inst, NULL);
    if (g_font) SendMessageW(lbl, WM_SETFONT, (WPARAM)g_font, TRUE);

    g_hLog = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                             WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                             S(20), S(100), W - S(50), S(292), g_hMain, (HMENU)2, inst, NULL);
    if (g_font) SendMessageW(g_hLog, WM_SETFONT, (WPARAM)g_font, TRUE);
    SendMessageW(g_hLog, EM_SETLIMITTEXT, 200000, 0);

    g_hBtn = CreateWindowExW(0, L"BUTTON", L"自动检测中…",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                             W - S(130), H - S(58), S(104), S(32), g_hMain, (HMENU)1, inst, NULL);
    if (g_font) SendMessageW(g_hBtn, WM_SETFONT, (WPARAM)g_font, TRUE);
    EnableWindow(g_hBtn, FALSE);

    ShowWindow(g_hMain, SW_SHOWNORMAL);
    UpdateWindow(g_hMain);

    // 先弹窗询问是否执行自动检测：点「否」直接退出，不做任何改动
    int ask = MessageBoxW(g_hMain,
                          L"是否开始执行自动检测？\n\n"
                          L"检测会：①先关闭所有编辑器相关进程；②检查本地文件与云端版本是否一致；"
                          L"③扫描核心组件（含主程序 PyEditor.exe、核心库等），发现缺失或不一致就从云端拉取同版本文件直接替换。\n\n"
                          L"点「是」开始扫描并修复；点「否」直接退出本程序。",
                          L"应急修复 - 自动检测确认",
                          MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON1 | MB_TOPMOST | MB_SETFOREGROUND);
    if (ask != IDYES) {
        DestroyWindow(g_hMain);
        return 0;
    }

    g_busy = true;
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
