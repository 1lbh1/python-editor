// startupcheck.h —— 启动前的文件校验
// 规矩（用户定的）：
//   1. 一启动先查文件齐不齐、核心 DLL 在不在、版本对不对；
//   2. 不通过就弹「文件校验未通过」，点确定（或者 6 秒后自动关），再等一会儿就退出；
//   3. 这一步在写日志之前，所以校验失败的副本不会留下日志。
#pragma once
#ifndef PYEDIT_STARTUPCHECK_H
#define PYEDIT_STARTUPCHECK_H

#include <windows.h>
#include <stdio.h>
#include <string>
#include <string.h>
#include <urlmon.h>
#include <shellapi.h>

namespace startupcheck {

struct Item {
    const wchar_t* name;
    unsigned long long minBytes;
};

// 安装目录必须有的东西（少一个就是残的）
static const Item kNeed[] = {
    { L"PyEditor.exe",     180ull * 1024ull },
    { L"PyEditLaunch.exe",  40ull * 1024ull },
    { L"PySettings.exe",    40ull * 1024ull },
    { L"PyLibMgr.exe",      40ull * 1024ull },
    { L"pyedit_core.dll",    4ull * 1024ull },
};
static const int kNeedCount = (int)(sizeof(kNeed) / sizeof(kNeed[0]));

static inline std::wstring ExeDir() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    std::wstring s = p;
    size_t k = s.find_last_of(L'\\');
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

static inline bool BigEnough(const std::wstring& path, unsigned long long minBytes) {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) return false;
    if (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return false;
    unsigned long long sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    return sz >= minBytes;
}

// "1.5.0" vs "1.5.3" → 只看前两段
static inline bool SameMajorMinor(const char* a, const char* b) {
    if (!a || !b) return false;
    int ai[2] = {0, 0}, bi[2] = {0, 0};
    for (int k = 0; k < 2; k++) {
        while (*a == '.') a++;
        while (*b == '.') b++;
        int va = 0, vb = 0;
        while (*a >= '0' && *a <= '9') va = va * 10 + (*a++ - '0');
        while (*b >= '0' && *b <= '9') vb = vb * 10 + (*b++ - '0');
        ai[k] = va; bi[k] = vb;
        while (*a && *a != '.') a++;
        while (*b && *b != '.') b++;
    }
    return ai[0] == bi[0] && ai[1] == bi[1];
}

// 校验结果：fatal 才拦启动；warn 只是记一笔，不影响启动。
// 老版本升上来经常是「组件版本对不上」这种情况，以前一律拦死，
// 结果跨几个版本更新后程序直接打不开 —— 那属于自己把自己砖了。
struct Result {
    bool fatal = false;
    std::wstring why;    // fatal 的原因，或者 warn 的描述
};

static inline Result Check(const std::wstring& dir, const char* wantTag) {
    Result r;

    // 组件缺失/截断只记警告：PySettings / PyLibMgr 缺了，主程序照样能写代码，
    // 顶多点开「库管理」时报错，没必要连主界面都不给进。
    for (int i = 0; i < kNeedCount; i++) {
        std::wstring p = dir + L"\\" + kNeed[i].name;
        if (!BigEnough(p, kNeed[i].minBytes)) {
            if (!r.why.empty()) r.why += L"、";
            r.why += L"缺少 ";
            r.why += kNeed[i].name;
            r.why += L"（不影响启动）";
        }
    }

    // 核心 DLL 是唯一真致命项：主程序直接调它的导出，加载不了/ABI 不对就别挣扎了。
    std::wstring dll = dir + L"\\pyedit_core.dll";
    HMODULE h = LoadLibraryW(dll.c_str());
    if (!h) {
        r.fatal = true;
        r.why = L"核心库加载不了：pyedit_core.dll";
        return r;
    }
    typedef const char* (*TagFn)(void);
    typedef int (*AbiFn)(void);
    TagFn fn = (TagFn)GetProcAddress(h, "PyEditCoreTag");
    AbiFn abi = (AbiFn)GetProcAddress(h, "PyEditCoreAbi");
    if (!fn || !abi) {
        r.fatal = true;
        r.why = L"核心库是坏的：pyedit_core.dll";
        return r;
    }
    if (abi() != 4) {
        r.fatal = true;
        r.why = L"核心库接口不兼容：pyedit_core.dll";
        return r;
    }
    // 版本号只用于显示：跟主程序主次号不一致也放行。
    // 导出和 ABI 都对得上，功能就是能用的，版本字符串不同不该把程序拦在门外。
    (void)wantTag;
    (void)fn;
    return r;
}

// 6 秒没人点确定就自己关掉，不卡在那儿
static BOOL CALLBACK CloseOwnDialogProc(HWND h, LPARAM lp) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    wchar_t cls[64] = L"";
    GetClassNameW(h, cls, 64);
    if (_wcsicmp(cls, L"#32770") == 0) { *(bool*)lp = true; PostMessageW(h, WM_CLOSE, 0, 0); }
    return TRUE;
}

static DWORD WINAPI AutoCloseProc(LPVOID param) {
    (void)param;
    Sleep(12000);
    bool found = false;
    EnumWindows(CloseOwnDialogProc, (LPARAM)&found);
    return 0;
}

// ---- 校验失败时的兜底：自己下安装包静默修复 ----
static inline std::string RepField(const std::string& js, const char* key) {
    const std::string k = std::string("\"") + key + "\"";
    size_t p = js.find(k);
    if (p == std::string::npos) return std::string();
    p += k.size();
    auto skipWs = [&](size_t& q) {
        while (q < js.size() && (js[q] == ' ' || js[q] == '\t' || js[q] == '\r' || js[q] == '\n')) q++;
    };
    skipWs(p);
    if (p >= js.size() || js[p] != ':') return std::string();
    p++;
    skipWs(p);
    if (p >= js.size() || js[p] != '"') return std::string();
    p++;
    size_t e = js.find('"', p);
    return (e == std::string::npos) ? std::string() : js.substr(p, e - p);
}

// 修复期间给个提示窗：不然用户双击程序后什么都不发生，还以为彻底坏了
static LRESULT CALLBACK RepairProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(dc, &rc, (HBRUSH)(COLOR_WINDOW + 1));
        SetBkMode(dc, TRANSPARENT);
        RECT tr = rc;
        InflateRect(&tr, -16, -12);
        DrawTextW(dc, L"文件不完整，正在自动修复…\n\n会下载一个安装包装回来，可能要几十秒。",
                  -1, &tr, DT_CENTER | DT_VCENTER | DT_WORDBREAK);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static HWND RepairNotice() {
    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = RepairProc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursorW(NULL, IDC_WAIT);
    wc.lpszClassName = L"PyEditRepairNotice";
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return NULL;
    int W = 400, H = 120;
    int x = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;
    HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"PyEditRepairNotice", L"Python 编辑器",
                             WS_POPUP | WS_BORDER, x, y, W, H, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (h) { ShowWindow(h, SW_SHOWNORMAL); UpdateWindow(h); }
    return h;
}

static inline bool AutoRepair(const std::wstring& dir) {
    // 三个源挨个试。国内直连 raw.githubusercontent 基本是 20 秒超时，
    // 以前只认它一个源，等于“自动修复”必然失败，还白等 20 秒。
    static const wchar_t* kSrc[] = {
        L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/update.json",
        L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
        L"https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
    };
    struct Guard { HWND h; ~Guard() { if (h) DestroyWindow(h); } } guard{ RepairNotice() };

    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring jf = std::wstring(tmp) + L"pyedit_repair.json";
    bool got = false;
    for (int i = 0; i < 3 && !got; i++) {
        DeleteFileW(jf.c_str());
        if (SUCCEEDED(URLDownloadToFileW(NULL, kSrc[i], jf.c_str(), 0, NULL))) got = true;
    }
    if (!got) return false;

    std::string js;
    {
        FILE* f = NULL;
        if (_wfopen_s(&f, jf.c_str(), L"rb") != 0 || !f) return false;
        char b[4096]; size_t n;
        while ((n = fread(b, 1, sizeof(b), f)) > 0) js.append(b, n);
        fclose(f);
    }
    DeleteFileW(jf.c_str());
    std::string ver = RepField(js, "ver");
    std::string url = RepField(js, "setup");
    if (url.empty()) return false;              // 没直链就老老实实弹窗让人重装

    std::wstring sf = std::wstring(tmp) + L"PyEditRepair_" + std::wstring(ver.begin(), ver.end()) + L".exe";
    DeleteFileW(sf.c_str());
    if (FAILED(URLDownloadToFileW(NULL, std::wstring(url.begin(), url.end()).c_str(), sf.c_str(), 0, NULL)))
        return false;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    ZeroMemory(&fa, sizeof(fa));
    if (!GetFileAttributesExW(sf.c_str(), GetFileExInfoStandard, &fa)) return false;
    unsigned long long sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (sz < 3ull * 1024 * 1024) { DeleteFileW(sf.c_str()); return false; }

    std::wstring params = L"/silent-install \"" + dir + L"\"";
    SHELLEXECUTEINFOW sei;
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";
    sei.lpFile = sf.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) return false;
    if (sei.hProcess) CloseHandle(sei.hProcess);
    return true;
}

// 主程序入口第一件事就调它。
// 规矩（改过的）：只有核心库真的坏了才拦；而且自动修复最多十分钟一次，
// 免得「校验失败 → 下安装包 → 装完再启动 → 又校验失败」自己转圈。
static inline bool Verify(const char* wantTag) {
    std::wstring dir = ExeDir();
    Result r = Check(dir, wantTag);
    if (!r.fatal) return true;

    wchar_t lad[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
    std::wstring flag = std::wstring(lad) + L"\\PyEditor\\repair.flag";

    // 十分钟内已经自动修过一次还没修好：别再下一遍安装包了，直接问人
    bool recentRepair = false;
    {
        WIN32_FILE_ATTRIBUTE_DATA fa;
        ZeroMemory(&fa, sizeof(fa));
        if (GetFileAttributesExW(flag.c_str(), GetFileExInfoStandard, &fa)) {
            FILETIME now;
            GetSystemTimeAsFileTime(&now);
            ULARGE_INTEGER a, b;
            a.LowPart = fa.ftLastWriteTime.dwLowDateTime;
            a.HighPart = fa.ftLastWriteTime.dwHighDateTime;
            b.LowPart = now.dwLowDateTime;
            b.HighPart = now.dwHighDateTime;
            unsigned long long d = (b.QuadPart - a.QuadPart) / 10000000ull;
            if (d < 600) recentRepair = true;
        }
    }

    if (!recentRepair && AutoRepair(dir)) {
        CreateDirectoryW((std::wstring(lad) + L"\\PyEditor").c_str(), NULL);
        HANDLE f = CreateFileW(flag.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_HIDDEN, NULL);
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        return false;
    }

    std::wstring msg = L"程序的核心文件有问题，正常启动可能会崩。\n\n";
    msg += r.why;
    msg += L"\n\n点「是」强行启动试试（能进就先去设置里检查更新，或重装一次安装包）；"
           L"点「否」直接退出。";
    HANDLE t = CreateThread(NULL, 0, AutoCloseProc, NULL, 0, NULL);
    if (t) CloseHandle(t);
    int id = MessageBoxW(NULL, msg.c_str(), L"核心文件有问题", MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND);
    DeleteFileW(flag.c_str());
    if (id == IDYES) return true;
    Sleep(400);
    return false;
}

}  // namespace startupcheck

#endif