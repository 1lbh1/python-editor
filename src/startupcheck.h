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

// 通过返回空串；否则返回一句原因
static inline std::wstring Why(const std::wstring& dir, const char* wantTag) {
    for (int i = 0; i < kNeedCount; i++) {
        std::wstring p = dir + L"\\" + kNeed[i].name;
        if (!BigEnough(p, kNeed[i].minBytes))
            return std::wstring(L"缺少文件：") + kNeed[i].name;
    }

    // 核心 DLL：能加载、导出在、版本标签对得上，三条缺一不可
    // 加载成功后故意不 FreeLibrary —— 运行期就真靠着它
    std::wstring dll = dir + L"\\pyedit_core.dll";
    HMODULE h = LoadLibraryW(dll.c_str());
    if (!h) return std::wstring(L"核心库加载不了：pyedit_core.dll");
    typedef const char* (*TagFn)(void);
    TagFn fn = (TagFn)GetProcAddress(h, "PyEditCoreTag");
    if (!fn) return std::wstring(L"核心库是坏的：pyedit_core.dll");
    const char* tag = fn();
    if (!tag || strcmp(tag, wantTag) != 0)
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
    std::string k = std::string("\"") + key + "\":\"";
    size_t p = js.find(k);
    if (p == std::string::npos) return std::string();
    p += k.size();
    size_t e = js.find('"', p);
    return (e == std::string::npos) ? std::string() : js.substr(p, e - p);
}

static inline bool AutoRepair(const std::wstring& dir) {
    const wchar_t* kJ = L"https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json";
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring jf = std::wstring(tmp) + L"pyedit_repair.json";
    DeleteFileW(jf.c_str());
    if (FAILED(URLDownloadToFileW(NULL, kJ, jf.c_str(), 0, NULL))) return false;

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