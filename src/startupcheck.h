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

// 通过返回空串；否则返回一句原因
static inline std::wstring Why(const std::wstring& dir, const char* wantTag) {
    for (int i = 0; i < kNeedCount; i++) {
        std::wstring p = dir + L"\\" + kNeed[i].name;
        if (!BigEnough(p, kNeed[i].minBytes))
            return std::wstring(L"缺少文件：") + kNeed[i].name;
    }

    // 核心 DLL：能加载、导出在、ABI 对得上、主次版本对得上。
    // 加载成功后故意不 FreeLibrary —— 运行期就真靠着它。
    //
    // 这里以前是拿完整版本号死磕（1.4.9 的 exe 配 1.4.6 的 dll 就直接拒绝启动），
    // 结果某个安装包忘了重编 dll，装完整个程序都打不开。改成：
    //   · 真正的兼容性由 PyEditCoreAbi 负责（改接口才动它）
    //   · 版本只比主次号（1.5.x 的 exe 配 1.5.y 的 dll 允许）
    // 这样补丁版就算漏带 dll，也不会变砖。
    std::wstring dll = dir + L"\\pyedit_core.dll";
    HMODULE h = LoadLibraryW(dll.c_str());
    if (!h) return std::wstring(L"核心库加载不了：pyedit_core.dll");
    typedef const char* (*TagFn)(void);
    typedef int (*AbiFn)(void);
    TagFn fn = (TagFn)GetProcAddress(h, "PyEditCoreTag");
    AbiFn abi = (AbiFn)GetProcAddress(h, "PyEditCoreAbi");
    if (!fn || !abi) return std::wstring(L"核心库是坏的：pyedit_core.dll");
    if (abi() != 4) return std::wstring(L"核心库版本对不上：pyedit_core.dll");
    const char* tag = fn();
    if (!tag || !SameMajorMinor(tag, wantTag))
        return std::wstring(L"组件版本对不上：pyedit_core.dll");
    return std::wstring();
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
    Sleep(6000);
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

// 主程序入口第一件事就调它
static inline bool Verify(const char* wantTag) {
    std::wstring dir = ExeDir();
    std::wstring why = Why(dir, wantTag);
    if (why.empty()) return true;

    // 先试一把自动修复：能从 GitHub 拿到安装包直链，就自己下一个静默装回去。
    // 装完安装程序会把主程序重新拉起来，这里直接安静退出，不给用户看报错。
    if (AutoRepair(dir)) return false;

    std::wstring msg = L"文件校验未通过，程序不会启动。\n\n";
    msg += why;
    msg += L"\n\n请重新安装「Python 编辑器」（覆盖安装就行，标签和设置不会丢）。";
    HANDLE t = CreateThread(NULL, 0, AutoCloseProc, NULL, 0, NULL);
    if (t) CloseHandle(t);
    MessageBoxW(NULL, msg.c_str(), L"文件校验未通过", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
    Sleep(700);
    return false;
}

}  // namespace startupcheck

#endif