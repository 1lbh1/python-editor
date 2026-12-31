// ============================================================
//  Python 编辑器 安装程序 / 卸载程序
//  - 选择安装目录 → 释放 PyEditor.exe + 运行时 DLL → 建快捷方式 → 注册卸载项
//  - 卸载：把自身复制到临时目录后逆向删除，退出码干净
//  - 不修改 .py 文件图标与打开方式（完全不碰 HKEY_CLASSES_ROOT\.py）
//  编译：x86_64-w64-mingw32-g++ -std=c++17 -O2 -s -municode -mwindows \
//         -static -static-libgcc -static-libstdc++ setup.cpp setup_res.o -o Setup.exe
// ============================================================
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0601

#include <windows.h>
#include <wincrypt.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <knownfolders.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdarg.h>
#include <string>
#include <vector>
#include <algorithm>
#include <wchar.h>
#include "miniz.h"

// ---------------- 配色 ----------------
static const COLORREF C_BG       = RGB(24, 25, 30);
static const COLORREF C_PANEL    = RGB(34, 36, 44);
static const COLORREF C_BORDER   = RGB(56, 60, 72);
static const COLORREF C_TEXT     = RGB(216, 220, 229);
static const COLORREF C_DIM      = RGB(130, 138, 156);
static const COLORREF C_ACCENT   = RGB(59, 130, 246);
static const COLORREF C_ACCENT_H= RGB(88, 152, 255);
static const COLORREF C_YELLOW   = RGB(255, 212, 59);

// ---------------- 资源 ----------------
#include "version.h"
#include "verfile.h"
#define V_S(x) #x
#define V_W(x) L"" V_S(x)
#define SETUP_VER PYEDIT_FULL_VER_W
#if VER_MAJOR == 0
#define SETUP_VER_TEXT  SETUP_VER L"" " 测试版"
#else
#define SETUP_VER_TEXT  SETUP_VER
#endif

#define RES_EXE     101
#define RES_STDCXX  102
#define RES_LIBGCC  103
#define RES_PYICO   104
#define RES_LIBMGR  105
#define RES_SETTINGS 106
#define RES_LAUNCH  107
#define RES_UNINST  108
#define RES_UPD     110   // 独立更新检测程序 Updater.exe（没有版本号，更新时不动它）
#define RES_SHELL   111   // 命令行入口 PyEditShell.exe，双击直接进 Python
#define RES_RESCUE  112   // 应急修复程序 PyEditRescue.exe：装完打不开时双击它，自动重装或回退
#define RES_CHECK   113   // 完整性校验程序 PyEditCheck.exe：只负责算哈希、写一个比特
#define RES_GUARD   115   // 崩溃检测器 PyEditGuard.exe：常驻后台盯主程序闪退/窗口缩后台
#define RES_BLOCKS  114   // 「代码块」组件的积木视图（blocks.dll），装到 components\blocks
#define RES_CORE    109   // 自带核心动态库 pyedit_core.dll   // 独立卸载程序（垃圾桶图标，装的时候释放成 Uninstall.exe）
#define RES_PYRT    200   // 内置 Python 运行时（runtime.zip，11 MB）
#define RT_RCDATA_ID 10

// ---------------- 控件 ----------------
#define IDC_TITLE     1001
#define IDC_SUB       1002
#define IDC_LBLPATH   1003
#define IDC_PATH      1004
#define IDC_BROWSE    1005
#define IDC_NOTE      1006
#define IDC_PROGRESS  1007
#define IDC_INSTALL   1008
#define IDC_CANCEL    1009

static HINSTANCE g_hInst = NULL;
static HWND g_hMain = NULL, g_hTitle = NULL, g_hSub = NULL, g_hLbl = NULL;
static HWND g_hPath = NULL, g_hBrowse = NULL, g_hNote = NULL;
static HWND g_hProg = NULL, g_hInstall = NULL, g_hCancel = NULL;
static HFONT g_fTitle = NULL, g_fUI = NULL, g_fSmall = NULL;
static HBRUSH g_brBg = NULL;
static HICON  g_iconBig = NULL, g_iconSmall = NULL;
static int g_dpi = 96;
static int g_hover = 0;
static bool g_installing = false;

static void PumpMain();

static int S(int v) { return MulDiv(v, g_dpi, 96); }

static HFONT MakeFont(int pt, int weight, const wchar_t* face) {
    LOGFONTW lf;
    ZeroMemory(&lf, sizeof(lf));
    lf.lfHeight = -MulDiv(pt, g_dpi, 72);
    lf.lfWeight = weight;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcsncpy_s(lf.lfFaceName, face, _TRUNCATE);
    return CreateFontIndirectW(&lf);
}

static std::wstring GetSelfPath() {
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(NULL, buf, MAX_PATH);
    return std::wstring(buf);
}

// 目标文件跟包里这份一模一样就别动它：不重写、不改时间戳。
// 这样「这次只改了主程序」的时候，库管理 / 更新器 / 命令行 这些没动过的组件
// 在资源管理器里还是原来的日期，用户一眼能看出来它们真没被碰过，
// 也少了一堆覆盖写（覆盖时还要先杀进程、挪 .old，最容易出岔子）。
static bool SameContent(const std::wstring& path, const void* data, DWORD sz) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER li;
    if (!GetFileSizeEx(f, &li) || li.QuadPart != (LONGLONG)sz) { CloseHandle(f); return false; }
    const BYTE* p = (const BYTE*)data;
    std::vector<BYTE> buf(64 * 1024);
    DWORD left = sz, pos = 0;
    bool same = true;
    while (left > 0 && same) {
        DWORD want = left > (DWORD)buf.size() ? (DWORD)buf.size() : left;
        DWORD rd = 0;
        if (!ReadFile(f, buf.data(), want, &rd, NULL) || rd != want) { same = false; break; }
        if (memcmp(buf.data(), p + pos, want) != 0) same = false;
        pos += want;
        left -= want;
    }
    CloseHandle(f);
    return same;
}

static bool ExtractRes(HINSTANCE h, int id, const std::wstring& outPath) {
    HRSRC hr = FindResourceW(h, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(RT_RCDATA_ID));
    if (!hr) return false;
    DWORD sz = SizeofResource(h, hr);
    HGLOBAL hg = LoadResource(h, hr);
    if (!hg) return false;
    void* data = LockResource(hg);
    if (!data || sz == 0) return false;

    // 内容一致 → 已是最新，直接算成功，不产生任何写入
    if (SameContent(outPath, data, sz)) return true;

    HANDLE f = CreateFileW(outPath.c_str(), GENERIC_WRITE, 0, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(f, data, sz, &written, NULL);
    CloseHandle(f);
    return ok && written == sz;
}

// 目标文件还在被占用时（错误码 32 / 5）：把旧文件挪开、等一会儿再写，最多试 8 轮
static bool ExtractResRetry(HINSTANCE h, int id, const std::wstring& outPath, int tries = 8) {
    for (int i = 0; i < tries; i++) {
        if (ExtractRes(h, id, outPath)) return true;
        if (PathFileExistsW(outPath.c_str())) {
            std::wstring bak = outPath + L".old";
            DeleteFileW(bak.c_str());
            MoveFileExW(outPath.c_str(), bak.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
        Sleep(500);
    }
    return ExtractRes(h, id, outPath);
}

// 卸载程序（Uninstall.exe）：优先用包里带的独立卸载器，没有就退回安装程序副本
static bool EnsureUninstaller(const std::wstring& dir) {
    std::wstring uninst = dir + L"\\Uninstall.exe";
    if (ExtractResRetry(g_hInst, RES_UNINST, uninst, 4)) return true;
    return CopyFileW(GetSelfPath().c_str(), uninst.c_str(), FALSE) != 0;
}

// 把内嵌的 runtime.zip 释放并解压到 <安装目录>\python
static std::wstring Utf8ToW(const char* s) {
    if (!s || !*s) return std::wstring();
    int need = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (need <= 1) return std::wstring();
    std::wstring w((size_t)need, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], need);
    w.resize((size_t)need - 1);
    return w;
}

static bool ExtractPythonRuntime(const std::wstring& dir) {
    std::wstring pydir = dir + L"\\python";
    if (PathFileExistsW((pydir + L"\\python.exe").c_str())) return true;  // 已经有了就不重复解

    HRSRC hr = FindResourceW(g_hInst, MAKEINTRESOURCEW(RES_PYRT), MAKEINTRESOURCEW(RT_RCDATA_ID));
    if (!hr) return true;   // 包里没内嵌运行时（老包）就跳过
    DWORD sz = SizeofResource(g_hInst, hr);
    HGLOBAL hg = LoadResource(g_hInst, hr);
    void* data = hg ? LockResource(hg) : NULL;
    if (!data || !sz) return false;

    SHCreateDirectoryExW(NULL, pydir.c_str(), NULL);

    mz_zip_archive zip;
    ZeroMemory(&zip, sizeof(zip));
    if (!mz_zip_reader_init_mem(&zip, data, (size_t)sz, 0)) return false;

    bool ok = true;
    mz_uint num = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < num; i++) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st)) continue;
        std::wstring rel = Utf8ToW(st.m_filename);
        for (size_t k = 0; k < rel.size(); k++) if (rel[k] == L'/') rel[k] = L'\\';
        if (rel.empty()) continue;
        std::wstring out = pydir + L"\\" + rel;

        if (mz_zip_reader_is_file_a_directory(&zip, i)) {
            SHCreateDirectoryExW(NULL, out.c_str(), NULL);
            continue;
        }
        size_t sl = out.find_last_of(L'\\');
        if (sl != std::wstring::npos) SHCreateDirectoryExW(NULL, out.substr(0, sl).c_str(), NULL);

        size_t outsz = 0;
        void* buf = mz_zip_reader_extract_to_heap(&zip, i, &outsz, 0);
        if (!buf) { ok = false; continue; }
        HANDLE f = CreateFileW(out.c_str(), GENERIC_WRITE, 0, NULL,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(f, buf, (DWORD)outsz, &written, NULL);
            CloseHandle(f);
            if (written != (DWORD)outsz) ok = false;
        } else {
            ok = false;
        }
        mz_free(buf);
        if ((i % 8) == 0) PumpMain();
    }
    mz_zip_reader_end(&zip);
    return ok;
}

// ---------------- 快捷方式 ----------------
static bool CreateShortcut(const std::wstring& lnkPath, const std::wstring& target,
                           const std::wstring& workDir, const std::wstring& iconPath) {
    IShellLinkW* sl = NULL;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW, (void**)&sl);
    if (FAILED(hr) || !sl) return false;

    sl->SetPath(target.c_str());
    sl->SetWorkingDirectory(workDir.c_str());
    sl->SetDescription(L"Python 编辑器");
    if (!iconPath.empty()) sl->SetIconLocation(iconPath.c_str(), 0);

    IPersistFile* pf = NULL;
    hr = sl->QueryInterface(IID_IPersistFile, (void**)&pf);
    bool ok = false;
    if (SUCCEEDED(hr) && pf) {
        ok = SUCCEEDED(pf->Save(lnkPath.c_str(), TRUE));
        pf->Release();
    }
    sl->Release();
    return ok;
}

static std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    wchar_t* p = NULL;
    if (FAILED(SHGetKnownFolderPath(id, 0, NULL, &p)) || !p) return std::wstring();
    std::wstring s(p);
    CoTaskMemFree(p);
    return s;
}

// ---------------- 注册表 ----------------
static std::wstring g_verBad;   // 装完对版本时没对上的组件名
static bool g_pyBad = false;       // 内置 python 运行时没解出来（主程序“运行”会用不了）
static const wchar_t* UNINST_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PyEditor";

static void WriteUninstallEntry(const std::wstring& dir) {
    HKEY k = NULL;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, UNINST_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS)
        return;

    auto setStr = [&](const wchar_t* name, const std::wstring& val) {
        RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)val.c_str(),
                       (DWORD)((val.size() + 1) * sizeof(wchar_t)));
    };
    auto setDword = [&](const wchar_t* name, DWORD v) {
        RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE*)&v, sizeof(v));
    };

    setStr(L"DisplayName", std::wstring(L"Python 编辑器 ") + SETUP_VER_TEXT);
    setStr(L"DisplayVersion", SETUP_VER);
    setStr(L"Publisher", L"PyEdit");
    setStr(L"InstallLocation", dir);
    setStr(L"DisplayIcon", dir + L"\\PyEditor.exe");
    setStr(L"UninstallString", L"\"" + dir + L"\\Uninstall.exe\" /uninstall");
    setStr(L"QuietUninstallString", L"\"" + dir + L"\\Uninstall.exe\" /uninstall /q");
    setDword(L"NoModify", 1);
    setDword(L"NoRepair", 1);

    HANDLE f = CreateFileW((dir + L"\\PyEditor.exe").c_str(), GENERIC_READ, FILE_SHARE_READ,
                           NULL, OPEN_EXISTING, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER sz;
        GetFileSizeEx(f, &sz);
        CloseHandle(f);
        setDword(L"EstimatedSize", (DWORD)(sz.QuadPart / 1024));
    }
    RegCloseKey(k);
}

static void RemoveUninstallEntry() {
    RegDeleteTreeW(HKEY_CURRENT_USER, UNINST_KEY);
    // 老版本/手工装过的可能写在全局项里，一起清（卸载器是管理员权限，删得动）
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, UNINST_KEY);
}

// ---------------- 安装 ----------------
// 进度条改成自己画：系统的 PROGRESS_CLASS 在深色底上是浅灰块的直角条，
// 跟这套深色界面完全不搭。这里画一条圆角轨道 + 强调色填充。
static int  g_progPct = 0;
static bool g_progShow = false;
static RECT g_progRect = { 0, 0, 0, 0 };

static void PaintProgressBar(HDC dc) {
    if (!g_progShow) return;
    RECT r = g_progRect;
    if (r.right - r.left < 4 || r.bottom - r.top < 4) return;
    int rad = r.bottom - r.top;

    HBRUSH tb = CreateSolidBrush(RGB(38, 40, 48));
    HRGN tr = CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, rad, rad);
    SelectClipRgn(dc, tr);
    FillRect(dc, &r, tb);
    SelectClipRgn(dc, NULL);
    DeleteObject(tr);
    DeleteObject(tb);

    int pct = g_progPct < 0 ? 0 : (g_progPct > 100 ? 100 : g_progPct);
    int w = (int)((r.right - r.left) * pct / 100);
    if (w <= 0) return;
    if (w < r.bottom - r.top) w = r.bottom - r.top;      // 至少一个圆头，别缩成一条针
    RECT pr = { r.left, r.top, r.left + w, r.bottom };
    HBRUSH ab = CreateSolidBrush(C_ACCENT);
    HRGN prg = CreateRoundRectRgn(pr.left, pr.top, pr.right + 1, pr.bottom + 1, rad, rad);
    SelectClipRgn(dc, prg);
    FillRect(dc, &pr, ab);
    SelectClipRgn(dc, NULL);
    DeleteObject(prg);
    DeleteObject(ab);
}

static void SetProgress(HWND h, int percent) {
    (void)h;
    g_progPct = percent;
    if (g_hMain && g_progRect.right > g_progRect.left)
        InvalidateRect(g_hMain, &g_progRect, FALSE);
    // 让进度条即时刷新
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}


// ---------------- 覆盖安装：先清旧版 ----------------
// 安装过程中主线程一直忙，不泵消息窗口就会被系统标成“未响应”
static bool g_pumping = false;
static void PumpMain() {
    if (g_pumping) return;
    g_pumping = true;
    MSG m;
    while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
        if (m.message == WM_QUIT) continue;
        // 安装进行中不理会关闭窗口，免得半截中断
        if (g_installing && m.message == WM_CLOSE && m.hwnd == g_hMain) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    g_pumping = false;
}

// 一边等一边泵消息
static void WaitWithPump(HANDLE h, DWORD ms) {
    DWORD step = 40;
    DWORD waited = 0;
    while (waited < ms) {
        DWORD r = WaitForSingleObject(h, step);
        if (r == WAIT_OBJECT_0) return;
        PumpMain();
        waited += step;
    }
    PumpMain();
}

static void RunHidden(const std::wstring& cmd, DWORD waitMs) {
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::wstring c = cmd;
    if (CreateProcessW(NULL, &c[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitWithPump(pi.hProcess, waitMs);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

static int CountEditorProcesses() {
    int n = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe;
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                if (_wcsicmp(pe.szExeFile, L"PyEditor.exe") == 0) n++;
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    return n;
}

static bool g_editorWasRunning = false;

// 请编辑器自己关窗口：它会先把标签/未保存内容写进会话，再退出
static BOOL CALLBACK EnumEditorWndProc(HWND h, LPARAM lp) {
    wchar_t cls[64] = { 0 };
    GetClassNameW(h, cls, 64);
    if (_wcsicmp(cls, L"PyEditorMain") == 0) {
        PostMessageW(h, WM_CLOSE, 0, 0);
        *(bool*)lp = true;
        return TRUE;   // 所有开着的编辑器窗口都通知正常关闭存会话
    }
    return TRUE;
}
static void RequestEditorQuit(int waitMs) {
    bool found = false;
    EnumWindows(EnumEditorWndProc, (LPARAM)&found);
    if (!found) return;
    for (int t = 0; t < waitMs; t += 200) {
        if (CountEditorProcesses() == 0) return;
        Sleep(200);
    }
}

// 结束正在运行的编辑器（不弹任何窗口）：taskkill + 逐进程 TerminateProcess 双保险
// 覆盖安装前，凡是会挡住文件写入的自家进程都得先请走。
// 以前只结束了主程序，设置页/库管理/命令行/更新器还开着的时候，
// 那几个文件就会被占用，安装器只能重试，重试完还是失败。
static const wchar_t* kOurProcs[] = {
    L"PyEditor.exe", L"PySettings.exe", L"PyLibMgr.exe",
    L"PyEditShell.exe", L"Updater.exe", L"PyEditLaunch.exe", L"PyEditGuard.exe"
};
static const int kOurProcCount = (int)(sizeof(kOurProcs) / sizeof(kOurProcs[0]));

static void KillEditorProcesses() {
    for (int i = 0; i < kOurProcCount; i++) {
        std::wstring cmd = std::wstring(L"taskkill /IM ") + kOurProcs[i] + L" /F";
        RunHidden(cmd.c_str(), 2000);
    }
    for (int pass = 0; pass < 5; pass++) {
        bool alive = false;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap != INVALID_HANDLE_VALUE) {
            PROCESSENTRY32W pe;
            pe.dwSize = sizeof(pe);
            if (Process32FirstW(snap, &pe)) {
                do {
                    for (int i = 0; i < kOurProcCount; i++) {
                        if (_wcsicmp(pe.szExeFile, kOurProcs[i]) == 0) {
                            alive = true;
                            HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
                            if (h) {
                                TerminateProcess(h, 1);
                                WaitForSingleObject(h, 1500);
                                CloseHandle(h);
                            }
                            break;
                        }
                    }
                } while (Process32NextW(snap, &pe));
            }
            CloseHandle(snap);
        }
        Sleep(400);
        if (!alive) break;
    }
}

// 等目标文件不再被占用（能独占写打开 = 没人占着）
static bool FileWritableNow(const std::wstring& path) {
    if (!PathFileExistsW(path.c_str())) return true;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}

static void WaitFileUnlocked(const std::wstring& path, int totalMs) {
    for (int t = 0; t < totalMs; t += 200) {
        if (FileWritableNow(path)) return;
        PumpMain();
        Sleep(180);
    }
}

static bool WaitFileGone(const std::wstring& path, int totalMs) {
    for (int t = 0; t < totalMs; t += 200) {
        if (!PathFileExistsW(path.c_str())) return true;
        PumpMain();
        Sleep(180);
    }
    return !PathFileExistsW(path.c_str());
}

// 按进程名数个数（卸载器会把自己复制成 %TEMP%\PyEditUninst.exe 异步跑）
static int CountProcessByName(const wchar_t* name) {
    int n = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe;
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                if (_wcsicmp(pe.szExeFile, name) == 0) n++;
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    return n;
}

static void WaitProcessGoneByName(const wchar_t* name, int totalMs) {
    for (int t = 0; t < totalMs; t += 200) {
        if (CountProcessByName(name) == 0) return;
        PumpMain();
        Sleep(180);
    }
}

// 删掉本产品的 4 个文件（重试，防止句柄没释放）
static void DeleteOurFiles(const std::wstring& dir, int rounds) {
    const wchar_t* names[8] = {L"PyEditor.exe", L"Updater.exe", L"libstdc++-6.dll",
                               L"libgcc_s_seh-1.dll", L"Uninstall.exe", L"PyEditLaunch.exe",
                               L"pyedit_core.dll", L"PyEditShell.exe"};
    for (int r = 0; r < rounds; r++) {
        bool allGone = true;
        for (int i = 0; i < 8; i++) {
            std::wstring p = dir + L"\\" + names[i];
            if (PathFileExistsW(p.c_str())) {
                if (!DeleteFileW(p.c_str())) allGone = false;
            }
        }
        if (allGone) break;
        PumpMain();
        Sleep(400);
    }
}

// ---------------- 版本号 ----------------
static std::vector<int> ParseVersion(const std::wstring& v) {
    std::vector<int> out;
    std::wstring cur;
    for (size_t i = 0; i <= v.size(); i++) {
        wchar_t c = (i < v.size()) ? v[i] : L'.';
        if (c == L'-' || c == L'+' || c == L' ') break;
        if (c >= L'0' && c <= L'9') {
            cur.push_back(c);
        } else {
            if (!cur.empty()) { out.push_back(_wtoi(cur.c_str())); cur.clear(); }
        }
    }
    while (out.size() < 4) out.push_back(0);
    return out;
}

// 返回 1:a>b  0:相等  -1:a<b
static int CompareVersion(const std::wstring& a, const std::wstring& b) {
    std::vector<int> x = ParseVersion(a), y = ParseVersion(b);
    for (size_t i = 0; i < 4; i++) {
        if (x[i] != y[i]) return x[i] > y[i] ? 1 : -1;
    }
    return 0;
}

// 读已安装版本：注册表优先，其次 exe 的版本资源；读不到返回空
static std::wstring ReadInstalledVersion(const std::wstring& dir) {
    HKEY k = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, UNINST_KEY, 0, KEY_READ, &k) == ERROR_SUCCESS) {
        wchar_t loc[MAX_PATH * 2] = L"", ver[128] = L"";
        DWORD s1 = sizeof(loc), s2 = sizeof(ver), t1 = 0, t2 = 0;
        bool okLoc = RegQueryValueExW(k, L"InstallLocation", NULL, &t1, (BYTE*)loc, &s1) == ERROR_SUCCESS;
        bool okVer = RegQueryValueExW(k, L"DisplayVersion", NULL, &t2, (BYTE*)ver, &s2) == ERROR_SUCCESS;
        RegCloseKey(k);
        if (okLoc && okVer) {
            std::wstring a = loc, b = dir;
            for (size_t i = 0; i < a.size(); i++) a[i] = towlower(a[i]);
            for (size_t i = 0; i < b.size(); i++) b[i] = towlower(b[i]);
            while (!a.empty() && (a.back() == L'\\' || a.back() == L' ')) a.pop_back();
            while (!b.empty() && (b.back() == L'\\' || b.back() == L' ')) b.pop_back();
            if (a == b) return ver;
        }
    }

    std::wstring exe = dir + L"\\PyEditor.exe";
    if (!PathFileExistsW(exe.c_str())) return L"";
    DWORD dummy = 0;
    DWORD sz = GetFileVersionInfoSizeW(exe.c_str(), &dummy);
    if (sz == 0) return L"";
    std::vector<BYTE> buf(sz);
    if (!GetFileVersionInfoW(exe.c_str(), 0, sz, buf.data())) return L"";
    VS_FIXEDFILEINFO* fi = NULL;
    UINT len = 0;
    if (!VerQueryValueW(buf.data(), L"\\", (void**)&fi, &len) || !fi) return L"";
    wchar_t outv[64];
    swprintf_s(outv, L"%u.%u.%u", HIWORD(fi->dwFileVersionMS),
               LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS));
    return outv;
}

// 安装包自己的版本号（= version.h）
static std::wstring PackVersionText() {
    return PYEDIT_FULL_VER_W;
}

// 读任意 exe 的文件版本串，读不到返回空
static std::wstring FileVersionOf(const std::wstring& path) {
    if (!PathFileExistsW(path.c_str())) return L"";
    DWORD dummy = 0;
    DWORD sz = GetFileVersionInfoSizeW(path.c_str(), &dummy);
    if (sz == 0) return L"";
    std::vector<BYTE> buf(sz);
    if (!GetFileVersionInfoW(path.c_str(), 0, sz, buf.data())) return L"";
    VS_FIXEDFILEINFO* fi = NULL;
    UINT len = 0;
    if (!VerQueryValueW(buf.data(), L"\\", (void**)&fi, &len) || !fi) return L"";
    wchar_t outv[64];
    swprintf_s(outv, L"%u.%u.%u", HIWORD(fi->dwFileVersionMS),
               LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS));
    return outv;
}

// 装完对版本：把每个组件跟安装包版本比一遍，不对就杀掉进程重写，
// 还是不对就记进 bad 让上层报错（以前这里静默失败，结果设置窗口还是老版）
// 内嵌资源和盘上文件是不是同一份（逐字节比，不写盘）
static bool ResEqualsFile(HINSTANCE h, int res, const std::wstring& path) {
    HRSRC hr = FindResourceW(h, MAKEINTRESOURCEW(res), MAKEINTRESOURCEW(10));
    if (!hr) return false;
    DWORD sz = SizeofResource(h, hr);
    HGLOBAL hg = LoadResource(h, hr);
    void* data = hg ? LockResource(hg) : NULL;
    if (!data || !sz) return false;
    return SameContent(path, data, sz);
}

// 装完对一遍：只要盘上这份跟包里这份字节一致就算装好。
// 以前比的是「版本号字符串完全相同」，于是每次发版，连一行代码都没动过的组件
// （库管理、命令行、更新器）也会被强行杀进程 + 重写一遍 —— 版本号一升，
// 所有组件的版本资源都跟着变，文件当然"不同"。现在改成比内容：
// 没改动的组件保持原样，连修改时间都不变；真改过的才覆盖。
static bool EnsureComponent(HINSTANCE h, int res, const std::wstring& path,
                            const wchar_t* name, std::wstring& bad) {
    for (int attempt = 0; attempt < 3; attempt++) {
        if (ResEqualsFile(h, res, path)) return true;
        if (attempt == 0) {
            std::wstring cmd = std::wstring(L"taskkill /IM ") + name + L" /F";
            RunHidden(cmd.c_str(), 3000);
            Sleep(400);
        }
        DeleteFileW(path.c_str());
        ExtractRes(h, res, path);
        Sleep(200);
    }
    if (ResEqualsFile(h, res, path)) return true;
    if (!bad.empty()) bad += L"、";
    bad += std::wstring(name) + L"（内容对不上）";
    return false;
}

// 核心库 pyedit_core.dll 没有版本资源，只能按“和资源里的字节数一致”来判断是不是这一份。
// 以前完全不校验它：某个安装包忘了重编 dll，装完主程序一起来就“核心库版本对不上”，
// 整个程序打不开，而且安装器还报“安装完成”。现在补上，装完就能当场发现。
static bool EnsureCoreDll(HINSTANCE h, int res, const std::wstring& path, std::wstring& bad) {
    for (int attempt = 0; attempt < 3; attempt++) {
        if (ResEqualsFile(h, res, path)) return true;
        DeleteFileW(path.c_str());
        ExtractRes(h, res, path);
        Sleep(200);
    }
    if (!bad.empty()) bad += L"、";
    bad += L"pyedit_core.dll";
    return false;
}

// 目标目录里有没有装过我们这套（exe / 卸载器 / 注册表项任一命中）
static bool HasOldInstall(const std::wstring& dir) {
    if (PathFileExistsW((dir + L"\\PyEditor.exe").c_str())) return true;
    if (PathFileExistsW((dir + L"\\Uninstall.exe").c_str())) return true;
    HKEY k = NULL;
    std::wstring loc;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, UNINST_KEY, 0, KEY_READ, &k) == ERROR_SUCCESS) {
        wchar_t buf[MAX_PATH * 2] = L"";
        DWORD sz = sizeof(buf), type = 0;
        if (RegQueryValueExW(k, L"InstallLocation", NULL, &type, (BYTE*)buf, &sz) == ERROR_SUCCESS)
            loc = buf;
        RegCloseKey(k);
    }
    if (!loc.empty()) {
        std::wstring a = loc, b = dir;
        for (size_t i = 0; i < a.size(); i++) a[i] = towlower(a[i]);
        for (size_t i = 0; i < b.size(); i++) b[i] = towlower(b[i]);
        while (!a.empty() && (a.back() == L'\\' || a.back() == L' ')) a.pop_back();
        while (!b.empty() && (b.back() == L'\\' || b.back() == L' ')) b.pop_back();
        if (a == b) return true;
    }
    return false;
}

// ---------------- 增量更新：文件比对 ----------------
static bool FilesEqual(const std::wstring& a, const std::wstring& b) {
    HANDLE fa = CreateFileW(a.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (fa == INVALID_HANDLE_VALUE) return false;
    HANDLE fb = CreateFileW(b.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (fb == INVALID_HANDLE_VALUE) { CloseHandle(fa); return false; }
    LARGE_INTEGER sa, sb;
    bool eq = false;
    if (GetFileSizeEx(fa, &sa) && GetFileSizeEx(fb, &sb) && sa.QuadPart == sb.QuadPart) {
        eq = true;
        char ba[8192], bb[8192];
        while (eq) {
            DWORD ra = 0, rb = 0;
            if (!ReadFile(fa, ba, sizeof(ba), &ra, NULL) || !ReadFile(fb, bb, sizeof(bb), &rb, NULL)) { eq = false; break; }
            if (ra != rb) { eq = false; break; }
            if (ra == 0) break;
            if (memcmp(ba, bb, ra) != 0) { eq = false; break; }
        }
    }
    CloseHandle(fa);
    CloseHandle(fb);
    return eq;
}

// 内嵌资源与磁盘上的文件是否完全一致
static bool FileSameAsRes(int resId, const std::wstring& path) {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring tmpFile = std::wstring(tmp) + L"pyedit_cmp_" + std::to_wstring(resId) + L".bin";
    if (!ExtractRes(g_hInst, resId, tmpFile)) return false;
    bool same = FilesEqual(tmpFile, path);
    DeleteFileW(tmpFile.c_str());
    return same;
}

// 把旧版彻底清干净：杀进程 → 跑旧卸载器 → 等它删完 → 兜底删残留
// forceDialog：旧卸载器支持 /force 时用它（跳过确认，但仍显示“正在卸载/卸载完成”）
static bool SelfCleanup(const std::wstring& dir, const std::wstring& keep, int waitMs);

static bool RemoveOldInstall(const std::wstring& dir, HWND hProg, bool forceDialog) {
    std::wstring exePath  = dir + L"\\PyEditor.exe";
    std::wstring unPath   = dir + L"\\Uninstall.exe";

    // 1. 结束正在运行的编辑器，否则文件被占用卸不干净
    //    （是否需要在装完后重启，已在点「安装」时记录，这里不覆盖）
    RequestEditorQuit(6000);
    KillEditorProcesses();
    if (hProg) SetProgress(hProg, 8);

    // 2. 不再调用旧卸载器整目录删除 —— 它会把 logs 和内置 python 一起清掉，
    //    更新完用户发现日志没了、下次启动还要重新解压 21MB 运行时。
    //    改成安装器派生隐藏副本，只删我们自己发布的 exe / dll / 图标，
    //    logs、内置 python、用户自己放进目录的东西全部保留。
    (void)unPath;
    (void)forceDialog;
    SelfCleanup(dir, L"", 25000);
    if (hProg) SetProgress(hProg, 18);
    WaitFileGone(exePath, 20000);
    if (hProg) SetProgress(hProg, 26);

    // 3. 兜底：直接删我们自己的几个文件（旧版残留 / 没有卸载器的情况）
    DeleteOurFiles(dir, 8);
    if (hProg) SetProgress(hProg, 30);

    // 4. 还删不掉说明进程没退干净，再来一轮
    if (PathFileExistsW(exePath.c_str())) {
        KillEditorProcesses();
        Sleep(800);
        DeleteOurFiles(dir, 8);
    }
    return !PathFileExistsW(exePath.c_str());
}

static void BusyPump();

// 安装程序自己当卸载器：派生一个隐藏的自身副本，只删要换的文件，留日志/配置/运行时
// 子进程干完写 flag，前台看到 flag 且子进程退出才继续写新文件
static bool SelfCleanup(const std::wstring& dir, const std::wstring& keep, int waitMs) {
    std::wstring flag = dir + L"\\_cleanup.done";
    DeleteFileW(flag.c_str());
    std::wstring self = GetSelfPath();
    std::wstring cmd = L"\"" + self + L"\" /partialdo \"" + dir + L"\" /keep \"" + keep +
                       L"\" /q /flag \"" + flag + L"\"";

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(0);
    if (!CreateProcessW(self.c_str(), buf.data(), NULL, NULL, FALSE,
                        CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);

    bool exited = false, flagged = false;
    int waited = 0;
    while (waited < waitMs) {
        if (!exited) {
            DWORD r = WaitForSingleObject(pi.hProcess, 150);
            if (r == WAIT_OBJECT_0) exited = true;
        } else {
            Sleep(120);
            waited += 120;
        }
        if (PathFileExistsW(flag.c_str())) flagged = true;
        if (exited && flagged) break;
        if (!exited) waited += 160;
        PumpMain();
    }
    if (!exited) WaitForSingleObject(pi.hProcess, 4000);
    CloseHandle(pi.hProcess);
    DeleteFileW(flag.c_str());
    return flagged;
}

static void RegSetStr(const std::wstring& key, const wchar_t* name, const std::wstring& val) {
    HKEY k = NULL;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS)
        return;
    RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)val.c_str(),
                   (DWORD)((val.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
}

// 注册“用本编辑器打开 .py”，但图标使用内置的 Python 官方图标（资源 ID 3）
static void WritePyAssociation(const std::wstring& dir) {
    std::wstring launch = dir + L"\\PyEditLaunch.exe";
    if (!PathFileExistsW((dir + L"\\pyfile.ico").c_str()))
        ExtractRes(g_hInst, RES_PYICO, dir + L"\\pyfile.ico");
    // 只在“打开方式”里登记本程序，不建 ProgId、不写 .py\OpenWithProgids、不动默认打开方式。
    // 登记的是引导程序：双击 .py 时先看设置里的“编辑/运行”，再决定怎么起主程序。
    // 老版本登记过 PyEditor.exe，这里顺手清掉，免得打开方式里出现两个同名项。
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\PyEditor.exe");

    std::wstring app = L"Software\\Classes\\Applications\\PyEditLaunch.exe";
    RegSetStr(app + L"\\DefaultIcon", NULL, L"\"" + dir + L"\\pyfile.ico\"");
    RegSetStr(app, L"FriendlyAppName", L"Python 编辑器");
    RegSetStr(app + L"\\SupportedTypes", L".py", L"");
    RegSetStr(app + L"\\shell\\open\\command", NULL, L"\"" + launch + L"\" \"%1\"");
}

static void MarkAnnouncePending() {
    std::wstring local = KnownFolder(FOLDERID_LocalAppData);
    if (local.empty()) return;
    std::wstring dir = local + L"\\PyEditor";
    SHCreateDirectoryExW(NULL, dir.c_str(), NULL);
    std::wstring flag = dir + L"\\announce.flag";
    HANDLE h = CreateFileW(flag.c_str(), GENERIC_WRITE, 0, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(h, "1", 1, &w, NULL);
        CloseHandle(h);
    }
}

// ---------------- 覆盖前备份上一版（给应急修复程序回退用） ----------------
// 只留最近两份，多了占地方；备份的是组件本体，个人文件（项目、会话、prefs）不在里面。
static std::wstring BackupRootDir() {
    wchar_t lad[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
    std::wstring d = std::wstring(lad) + L"\\PyEditor";
    return d + L"\\backup";
}

static std::string ReadExeVersionText(const std::wstring& exe) {
    DWORD dummy = 0;
    DWORD sz = GetFileVersionInfoSizeW(exe.c_str(), &dummy);
    if (!sz) return std::string();
    std::vector<char> buf(sz);
    if (!GetFileVersionInfoW(exe.c_str(), 0, sz, buf.data())) return std::string();
    VS_FIXEDFILEINFO* fi = NULL;
    UINT len = 0;
    if (!VerQueryValueW(buf.data(), L"\\", (void**)&fi, &len) || !fi) return std::string();
    char out[64];
    sprintf_s(out, "%u.%u.%u", HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS),
              HIWORD(fi->dwFileVersionLS));
    return std::string(out);
}

// 只保留最新 maxKeep 份备份
static void PruneBackups(int maxKeep) {
    std::wstring root = BackupRootDir();
    struct Item { std::wstring path; FILETIME t; };
    std::vector<Item> v;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        v.push_back({ root + L"\\" + fd.cFileName, fd.ftLastWriteTime });
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if ((int)v.size() <= maxKeep) return;
    std::sort(v.begin(), v.end(), [](const Item& a, const Item& b) {
        return CompareFileTime(&a.t, &b.t) > 0;     // 新的在前
    });
    for (size_t i = maxKeep; i < v.size(); i++) {
        WIN32_FIND_DATAW f2;
        HANDLE h2 = FindFirstFileW((v[i].path + L"\\*").c_str(), &f2);
        if (h2 != INVALID_HANDLE_VALUE) {
            do {
                if (wcscmp(f2.cFileName, L".") == 0 || wcscmp(f2.cFileName, L"..") == 0) continue;
                DeleteFileW((v[i].path + L"\\" + f2.cFileName).c_str());
            } while (FindNextFileW(h2, &f2));
            FindClose(h2);
        }
        RemoveDirectoryW(v[i].path.c_str());
    }
}

static void BackupCurrentInstall(const std::wstring& dir) {
    std::wstring exe = dir + L"\\PyEditor.exe";
    if (!PathFileExistsW(exe.c_str())) return;                  // 全新安装，没有可备份的
    std::string ver = ReadExeVersionText(exe);
    if (ver.empty()) return;

    std::wstring root = BackupRootDir();
    {
        wchar_t lad[MAX_PATH] = L"";
        GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
        CreateDirectoryW((std::wstring(lad) + L"\\PyEditor").c_str(), NULL);
    }
    CreateDirectoryW(root.c_str(), NULL);
    std::wstring dst = root + L"\\" + std::wstring(ver.begin(), ver.end());
    CreateDirectoryW(dst.c_str(), NULL);

    static const wchar_t* kFiles[] = {
        L"PyEditor.exe", L"PySettings.exe", L"PyLibMgr.exe", L"Updater.exe",
        L"PyEditLaunch.exe", L"PyEditShell.exe", L"pyedit_core.dll", L"Uninstall.exe"
    };
    for (int i = 0; i < 8; i++) {
        std::wstring src = dir + L"\\" + kFiles[i];
        if (!PathFileExistsW(src.c_str())) continue;
        CopyFileW(src.c_str(), (dst + L"\\" + kFiles[i]).c_str(), FALSE);
    }
    HANDLE f = CreateFileW((dst + L"\\ver.txt").c_str(), GENERIC_WRITE, 0, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(f, ver.data(), (DWORD)ver.size(), &w, NULL);
        CloseHandle(f);
    }
    PruneBackups(2);
}

// 更新器下载的安装包落在 %TEMP%\PyEditSetup_<版本>.exe，装完不删会一直堆着。
// 这里顺手扫一遍，把自己以外的同款临时包清掉（自己正在跑，删不动）。
static void PurgeTempSetups() {
    wchar_t self[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, self, MAX_PATH * 2);
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring pat = std::wstring(tmp) + L"PyEditSetup_*.exe";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::wstring full = std::wstring(tmp) + fd.cFileName;
        if (_wcsicmp(full.c_str(), self) == 0) continue;
        DeleteFileW(full.c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void WriteIntegrityManifest(const std::wstring& dir);   // 定义在下面（卸载段附近）

static bool DoInstall(const std::wstring& dir) {
    PurgeTempSetups();
    // 递归创建目录，父目录不存在也能建
    SHCreateDirectoryExW(NULL, dir.c_str(), NULL);
    if (!PathFileExistsW(dir.c_str())) return false;

    SetProgress(g_hProg, 35);

    // 卸载程序先落地：哪怕后面哪个组件被占用没写成，卸载入口也一定还在
    EnsureUninstaller(dir);

    if (!ExtractResRetry(g_hInst, RES_CORE, dir + L"\\pyedit_core.dll")) return false;
    if (!ExtractResRetry(g_hInst, RES_EXE, dir + L"\\PyEditor.exe")) return false;
    // 下面两个组件必须写成功，不然装完会出现“主程序新版、设置老版”的混合状态

    SetProgress(g_hProg, 55);

    SetProgress(g_hProg, 72);

    ExtractResRetry(g_hInst, RES_PYICO, dir + L"\\pyfile.ico");
    // 两个独立组件（库管理 / 设置）
    if (!ExtractResRetry(g_hInst, RES_LIBMGR, dir + L"\\PyLibMgr.exe")) return false;
    if (!ExtractResRetry(g_hInst, RES_SETTINGS, dir + L"\\PySettings.exe")) return false;
    // 更新检测程序：它没有版本号，正常情况下更新时不覆盖它自己；
    // 但盘上那份要是缺了、或者被截成 0 字节（下载/杀软干过这事），就补一份新的，
    // 否则设置页的「检查更新」会一直点不动。
    {
        std::wstring upd = dir + L"\\Updater.exe";
        bool need = true;
        if (PathFileExistsW(upd.c_str())) {
            DWORD resSz = 0;
            HRSRC hr = FindResourceW(g_hInst, MAKEINTRESOURCEW(RES_UPD), MAKEINTRESOURCEW(10));
            if (hr) resSz = SizeofResource(g_hInst, hr);
            WIN32_FILE_ATTRIBUTE_DATA fa;
            ZeroMemory(&fa, sizeof(fa));
            if (resSz > 0 && GetFileAttributesExW(upd.c_str(), GetFileExInfoStandard, &fa) &&
                fa.nFileSizeHigh == 0 && fa.nFileSizeLow == resSz)
                need = false;
        }
        if (need) ExtractResRetry(g_hInst, RES_UPD, upd);
    }
    // 引导程序：.py 的“打开方式”指向它
    if (!ExtractResRetry(g_hInst, RES_LAUNCH, dir + L"\\PyEditLaunch.exe")) return false;
    // 命令行入口：双击就是一个干净的 Python shell，不加载编辑器界面
    if (!ExtractResRetry(g_hInst, RES_SHELL, dir + L"\\PyEditShell.exe")) return false;
    // 应急修复程序：装完打不开的时候，双击它就能自动重装 / 回退
    ExtractResRetry(g_hInst, RES_RESCUE, dir + L"\\PyEditRescue.exe");
    ExtractResRetry(g_hInst, RES_CHECK,  dir + L"\\PyEditCheck.exe");
    // 崩溃检测器：常驻后台组件，装完由主程序自动拉起
    ExtractResRetry(g_hInst, RES_GUARD,  dir + L"\\PyEditGuard.exe");
    // 内置 Python 运行时（首次安装解压一份，更新时已存在就跳过）
    if (!ExtractPythonRuntime(dir)) g_pyBad = true;   // 解不出来要告诉用户，别装完才发现“运行”用不了
    SetProgress(g_hProg, 84);

    // 卸载程序：前面已经放过一次，这里再确认一遍（防止中途被什么清理工具带走）
    std::wstring uninst = dir + L"\\Uninstall.exe";
    if (!PathFileExistsW(uninst.c_str())) EnsureUninstaller(dir);

    // 快捷方式
    std::wstring desktop = KnownFolder(FOLDERID_Desktop);
    if (!desktop.empty())
        CreateShortcut(desktop + L"\\Python 编辑器.lnk", dir + L"\\PyEditor.exe",
                       dir, dir + L"\\PyEditor.exe");

    std::wstring programs = KnownFolder(FOLDERID_Programs);
    if (!programs.empty()) {
        std::wstring menuDir = programs + L"\\Python 编辑器";
        CreateDirectoryW(menuDir.c_str(), NULL);
        CreateShortcut(menuDir + L"\\Python 编辑器.lnk", dir + L"\\PyEditor.exe",
                       dir, dir + L"\\PyEditor.exe");
        CreateShortcut(menuDir + L"\\Python 命令行.lnk", dir + L"\\PyEditShell.exe",
                       dir, dir + L"\\PyEditShell.exe");
        CreateShortcut(menuDir + L"\\卸载 Python 编辑器.lnk", uninst,
                       dir, uninst);
    }

    SetProgress(g_hProg, 92);
    // 版本文件：一串看着像乱码的 Base64，里面只有版本号。
    // 安装程序负责写；主程序读了它就知道自己是不是最新，文件被删了自己会补。
    {
        std::string verA;
        std::wstring vw = PackVersionText();
        for (size_t i = 0; i < vw.size(); i++) verA.push_back((char)(vw[i] & 0x7F));
        std::string blob = VerMakeBlob(verA);
        HANDLE f = CreateFileW((dir + L"\\version.json").c_str(), GENERIC_WRITE, 0, NULL,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD w = 0;
            WriteFile(f, blob.data(), (DWORD)blob.size(), &w, NULL);
            CloseHandle(f);
        }
    }

    WritePyAssociation(dir);
    WriteUninstallEntry(dir);
    MarkAnnouncePending();   // 每次安装/更新都写一次：编辑器首次启动弹公告，弹完删除

    // —— 最后统一对一遍版本号：主程序 / 设置 / 库管理 三个必须都是这一版
    {
        std::wstring bad;
        EnsureComponent(g_hInst, RES_EXE,      dir + L"\\PyEditor.exe",  L"PyEditor.exe",  bad);
        EnsureComponent(g_hInst, RES_SETTINGS, dir + L"\\PySettings.exe", L"PySettings.exe", bad);
        EnsureComponent(g_hInst, RES_LIBMGR,    dir + L"\\PyLibMgr.exe",  L"PyLibMgr.exe",  bad);
        EnsureComponent(g_hInst, RES_SHELL,     dir + L"\\PyEditShell.exe", L"PyEditShell.exe", bad);
        EnsureCoreDll(g_hInst, RES_CORE,       dir + L"\\pyedit_core.dll", bad);
        // 「代码块」组件的本体：DLL 跟着安装包一起放，清单（manifest.json）才由设置页按需下载
        {
            std::wstring bd = dir + L"\\components\\blocks";
            SHCreateDirectoryExW(NULL, bd.c_str(), NULL);
            EnsureCoreDll(g_hInst, RES_BLOCKS, bd + L"\\blocks.dll", bad);
        }
        if (!bad.empty()) g_verBad = bad;   // 只记录，不打断安装：装完再提示，别把用户卡在半路
    }
    SetProgress(g_hProg, 100);
    if (g_hMain) UpdateWindow(g_hMain);   // 先把满格进度画出来，再弹完成提示

    // 安装完成标记：记下这一版装完了，下次启动能一眼看出是不是半截中断的安装
    {
        HANDLE f = CreateFileW((dir + L"\\_install.done").c_str(), GENERIC_WRITE, 0, NULL,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            std::wstring vw = PackVersionText();
            char vb[64] = {0};
            int vn = WideCharToMultiByte(CP_UTF8, 0, vw.c_str(), (int)vw.size(), vb, 60, NULL, NULL);
            DWORD w = 0;
            if (vn > 0) WriteFile(f, vb, (DWORD)vn, &w, NULL);
            CloseHandle(f);
        }
    }

    WriteIntegrityManifest(dir);   // 顺手把这一版的哈希清单和修复信息落下

    // 刷新资源管理器图标缓存，否则桌面/开始菜单还挂着旧图标
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, (dir + L"\\PyEditor.exe").c_str(), NULL);
    {
        std::wstring deskLnk = KnownFolder(FOLDERID_Desktop) + L"\\Python 编辑器.lnk";
        SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, deskLnk.c_str(), NULL);
    }
    return true;
}


// ---------------- 安装完写一份文件哈希清单 ----------------
// 只收程序本体（exe / dll / 版本号文件），用户数据一律不进清单：
// 校验程序靠这份清单判断"文件是不是原装的"，配置被改属于正常情况，不该拦人。
static std::string Sha256OfFile(const std::wstring& path, bool& okOut) {
    okOut = false;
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
            okOut = true;
            while (ReadFile(f, buf.data(), (DWORD)buf.size(), &rd, NULL) && rd > 0) {
                if (!CryptHashData(hash, buf.data(), rd, 0)) { okOut = false; break; }
            }
            if (okOut) {
                BYTE dig[32];
                DWORD dl = sizeof(dig);
                if (CryptGetHashParam(hash, HP_HASHVAL, dig, &dl, 0)) {
                    static const char* hx = "0123456789abcdef";
                    hex.resize(64);
                    for (int i = 0; i < 32; i++) {
                        hex[i * 2] = hx[dig[i] >> 4];
                        hex[i * 2 + 1] = hx[dig[i] & 15];
                    }
                } else okOut = false;
            }
            CryptDestroyHash(hash);
        }
        CryptReleaseContext(prov, 0);
    }
    CloseHandle(f);
    return hex;
}

static void WriteIntegrityManifest(const std::wstring& dir) {
    static const wchar_t* kFiles[] = {
        L"PyEditor.exe", L"PyEditLaunch.exe", L"PySettings.exe", L"PyLibMgr.exe",
        // 修复程序自己不进清单：它本来就是「文件烂了才用」的那颗救星，
        // 而且它由云端单独下发，版本可能比本体新，用它的存在性单算一个比特
        L"PyEditShell.exe", L"PyEditCheck.exe", L"Updater.exe",
        L"Uninstall.exe", L"pyedit_core.dll", L"PyEditGuard.exe",
    };
    std::string out;
    out += "# PyEdit 文件完整性清单（安装器生成，别手改）\r\n";
    for (int i = 0; i < (int)(sizeof(kFiles) / sizeof(kFiles[0])); i++) {
        std::wstring full = dir + L"\\" + kFiles[i];
        bool ok = false;
        std::string h = Sha256OfFile(full, ok);
        if (!ok || h.size() != 64) continue;          // 缺的文件不写进去，免得校验必然失败
        std::string rel;
        int n = WideCharToMultiByte(CP_UTF8, 0, kFiles[i], -1, NULL, 0, NULL, NULL);
        if (n > 1) {
            rel.resize(n - 1);
            WideCharToMultiByte(CP_UTF8, 0, kFiles[i], -1, &rel[0], n, NULL, NULL);
        }
        out += h + "\t" + rel + "\r\n";
    }
    wchar_t lad[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
    std::wstring dataDir = std::wstring(lad) + L"\\PyEditor";
    CreateDirectoryW(dataDir.c_str(), NULL);
    HANDLE f = CreateFileW((dataDir + L"\\files.sha256").c_str(), GENERIC_WRITE, 0, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(f, out.data(), (DWORD)out.size(), &w, NULL);
        CloseHandle(f);
    }

    // 修复用：记下装的是哪一版、装到哪，Rescue 靠它找"同版本的安装包"
    std::wstring ri = L"version=" + PackVersionText();
    ri += L"\r\ninstalldir=" + dir + L"\r\n";
    std::string u8;
    int n = WideCharToMultiByte(CP_UTF8, 0, ri.c_str(), (int)ri.size(), NULL, 0, NULL, NULL);
    if (n > 0) {
        u8.resize(n);
        WideCharToMultiByte(CP_UTF8, 0, ri.c_str(), (int)ri.size(), &u8[0], n, NULL, NULL);
    }
    HANDLE g = CreateFileW((dataDir + L"\\repair.info").c_str(), GENERIC_WRITE, 0, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN, NULL);
    if (g != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(g, u8.data(), (DWORD)u8.size(), &w, NULL);
        CloseHandle(g);
    }

    // 安装目录里落一份 update.json：更新器五个远程源全挂时拿它兜底，
    // 断网也能看出本机版本跟安装包差多少
    {
        char vv[256];
        sprintf_s(vv, "{\"ver\":\"%s\",\"note\":\"安装包自带\"}", PYEDIT_FULL_VER_A);
        HANDLE q = CreateFileW((dir + L"\\update.json").c_str(), GENERIC_WRITE, 0, NULL,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (q != INVALID_HANDLE_VALUE) {
            DWORD w = 0;
            WriteFile(q, vv, (DWORD)strlen(vv), &w, NULL);
            CloseHandle(q);
        }
    }

    // [beta_internal] 安装成功：写入票证标记与默认更新通道（只写配置，不改动用户任何 .py 文件）
    {
        std::wstring lic = L"channel=beta_internal\nver=2.0.8-beta0.02\n";
        std::string lic8;
        int ln8 = WideCharToMultiByte(CP_UTF8, 0, lic.c_str(), (int)lic.size(), NULL, 0, NULL, NULL);
        lic8.resize(ln8);
        if (ln8 > 0) WideCharToMultiByte(CP_UTF8, 0, lic.c_str(), (int)lic.size(), &lic8[0], ln8, NULL, NULL);
        std::wstring licPaths[2];
        licPaths[0] = dir + L"\\beta_channel.lic";
        licPaths[1] = dataDir + L"\\beta_channel.lic";
        for (int li = 0; li < 2; li++) {
            HANDLE lh = CreateFileW(licPaths[li].c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (lh != INVALID_HANDLE_VALUE) { DWORD w = 0; WriteFile(lh, lic8.data(), (DWORD)lic8.size(), &w, NULL); CloseHandle(lh); }
        }
        std::wstring pp = dataDir + L"\\prefs.ini";
        std::string raw;
        HANDLE rh = CreateFileW(pp.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (rh != INVALID_HANDLE_VALUE) {
            char rb[8192]; DWORD rr = 0;
            while (ReadFile(rh, rb, sizeof(rb), &rr, NULL) && rr > 0) raw.append(rb, rr);
            CloseHandle(rh);
        }
        std::string out, line; bool found = false;
        size_t pos = 0;
        while (pos <= raw.size()) {
            size_t e = raw.find('\n', pos);
            line = raw.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("updatechan=", 0) == 0) { out += "updatechan=beta_internal\r\n"; found = true; }
            else if (!line.empty()) { out += line + "\r\n"; }
            if (e == std::string::npos) break;
            pos = e + 1;
        }
        if (!found) out += "updatechan=beta_internal\r\n";
        HANDLE wh = CreateFileW(pp.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (wh != INVALID_HANDLE_VALUE) { DWORD w = 0; WriteFile(wh, out.data(), (DWORD)out.size(), &w, NULL); CloseHandle(wh); }
    }

    // 装完立刻把校验程序拉起来跑一次：它把两个比特写好，主程序下次启动就是秒开，
    // 不用再等「检查一次吗」那个弹窗。跑不起来也不影响安装，下次启动主程序会自己补。
    {
        std::wstring chk = dir + L"\\PyEditCheck.exe";
        if (GetFileAttributesW(chk.c_str()) != INVALID_FILE_ATTRIBUTES) {
            STARTUPINFOW si2;
            ZeroMemory(&si2, sizeof(si2));
            si2.cb = sizeof(si2);
            si2.dwFlags = STARTF_USESHOWWINDOW;
            si2.wShowWindow = SW_HIDE;
            PROCESS_INFORMATION pi2;
            ZeroMemory(&pi2, sizeof(pi2));
            std::wstring c2 = L"\"" + chk + L"\"";
            if (CreateProcessW(NULL, &c2[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, dir.c_str(), &si2, &pi2)) {
                WaitForSingleObject(pi2.hProcess, 6000);
                CloseHandle(pi2.hThread);
                CloseHandle(pi2.hProcess);
            }
        }
    }
}

// ---------------- 卸载 ----------------
static void DeleteShortcutFiles() {
    std::wstring desktop = KnownFolder(FOLDERID_Desktop);
    if (!desktop.empty())
        DeleteFileW((desktop + L"\\Python 编辑器.lnk").c_str());

    std::wstring programs = KnownFolder(FOLDERID_Programs);
    if (!programs.empty()) {
        std::wstring menuDir = programs + L"\\Python 编辑器";
        DeleteFileW((menuDir + L"\\Python 编辑器.lnk").c_str());
        DeleteFileW((menuDir + L"\\卸载 Python 编辑器.lnk").c_str());
        RemoveDirectoryW(menuDir.c_str());
    }
}

// 递归删除目录内容（logs 子目录也要清掉，否则 RemoveDirectory 会失败）
static void DeleteTree(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring p = dir + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) DeleteTree(p);
            else DeleteFileW(p.c_str());
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir.c_str());
}

// 跟 DeleteTree 一样，但跳过指定名字的目录/文件（卸载时保留 logs）
static void DeleteTreeExcept(const std::wstring& dir, const std::wstring& keepName) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (_wcsicmp(fd.cFileName, keepName.c_str()) == 0) continue;
        std::wstring p = dir + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) DeleteTree(p);
        else DeleteFileW(p.c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    // 目录本身留着（里面有 logs），别把空的安装目录也删掉
}

// ---------------- 卸载进度小窗 ----------------
static HWND g_busy = NULL, g_busyLbl = NULL, g_busyBar = NULL;

static LRESULT CALLBACK BusyProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: {
        HDC dc = (HDC)w;
        RECT rc;
        GetClientRect(h, &rc);
        FillRect(dc, &rc, g_brBg);
        return 1;
    }
    case WM_CTLCOLORSTATIC: {
        SetBkMode((HDC)w, TRANSPARENT);
        SetTextColor((HDC)w, C_TEXT);
        return (LRESULT)g_brBg;
    }
    case WM_CLOSE:
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static void BusyPump() {
    MSG m;
    while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
}

static void BusyShow(const wchar_t* text) {
    if (g_busy) return;
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = BusyProc;
    wc.hInstance = g_hInst;
    wc.hbrBackground = g_brBg;
    wc.lpszClassName = L"PyBusy";
    RegisterClassExW(&wc);

    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int wpx = S(360), hpx = S(132);
    int cx = wa.left + ((wa.right - wa.left) - wpx) / 2;
    int cy = wa.top + ((wa.bottom - wa.top) - hpx) / 2;
    g_busy = CreateWindowExW(WS_EX_TOOLWINDOW, L"PyBusy", L"Python 编辑器",
                             WS_POPUP | WS_CAPTION | WS_SYSMENU,
                             cx, cy, wpx, hpx, NULL, NULL, g_hInst, NULL);
    if (!g_busy) return;
    g_busyLbl = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_CENTER,
                                S(16), S(20), wpx - S(32), S(28), g_busy, NULL, g_hInst, NULL);
    HFONT f = g_fUI ? g_fUI : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    SendMessageW(g_busyLbl, WM_SETFONT, (WPARAM)f, TRUE);
    g_busyBar = CreateWindowExW(0, PROGRESS_CLASSW, L"",
                                WS_CHILD | WS_VISIBLE | PBS_MARQUEE,
                                S(16), S(62), wpx - S(32), S(18), g_busy, NULL, g_hInst, NULL);
    SendMessageW(g_busyBar, PBM_SETMARQUEE, TRUE, 60);
    ShowWindow(g_busy, SW_SHOWNORMAL);
    UpdateWindow(g_busy);
    BusyPump();
}

static void BusyClose() {
    if (g_busy) {
        DestroyWindow(g_busy);
        g_busy = NULL;
        g_busyLbl = NULL;
        g_busyBar = NULL;
        BusyPump();
    }
}

// ---------------- 局部卸载（增量更新用） ----------------
static bool KeepListHas(const std::wstring& keepLower, const std::wstring& name) {
    std::wstring n = name;
    for (size_t i = 0; i < n.size(); i++) n[i] = towlower(n[i]);
    std::wstring list = L"," + keepLower + L",";
    return list.find(L"," + n + L",") != std::wstring::npos;
}

// 只删我们发布的组件；白名单里的保留；用户自己的文件不碰
static void PartialRemoveFiles(const std::wstring& dir, const std::wstring& keepLower) {
    const wchar_t* names[] = {
        L"PyEditor.exe", L"PySettings.exe", L"PyLibMgr.exe", L"PyEditLaunch.exe",
        L"PyEditShell.exe", L"pyfile.ico", L"Uninstall.exe", L"pyedit_core.dll",
        L"PyEditRescue.exe", L"PyEditGuard.exe",
        L"libstdc++-6.dll", L"libgcc_s_seh-1.dll", L"libwinpthread-1.dll"
    };
    for (int i = 0; i < (int)(sizeof(names)/sizeof(names[0])); i++) {
        std::wstring name = names[i];
        if (KeepListHas(keepLower, name)) continue;
        std::wstring p = dir + L"\\" + name;
        for (int r = 0; r < 4 && PathFileExistsW(p.c_str()); r++) {
            DeleteFileW(p.c_str());
            if (PathFileExistsW(p.c_str())) Sleep(250);
            BusyPump();
        }
    }
}

// 卸载时清掉安装期写过的“打开方式”注册表项（老版本也会写 PyEditor.py / OpenWithProgids，这里一并清）
static void RemovePyAssociation() {
    {
        HKEY hkRun = NULL;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &hkRun) == ERROR_SUCCESS) {
            RegDeleteValueW(hkRun, L"PyEditGuard");
            RegCloseKey(hkRun);
        }
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\PyEditor.py");
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\PyEditor.exe");
    // 现在的“打开方式”登记在引导程序名下，卸载时一并清掉，不留死链
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\PyEditLaunch.exe");
    HKEY k = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\.py\\OpenWithProgids",
                      0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
        RegDeleteValueW(k, L"PyEditor.py");
        RegCloseKey(k);
    }
}

// 卸载收尾：剩下的零碎一个个删掉；删不掉的排到重启后删，绝不留半截
static void PurgeLeftovers(const std::wstring& dir) {
    for (int round = 0; round < 4; round++) {
        bool anyLeft = false;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) break;
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            if (_wcsicmp(fd.cFileName, L"logs") == 0) continue;   // logs 单独处理
            std::wstring p = dir + L"\\" + fd.cFileName;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) DeleteTree(p);
            if (PathFileExistsW(p.c_str())) {
                DeleteFileW(p.c_str());
                if (PathFileExistsW(p.c_str())) {
                    MoveFileExW(p.c_str(), NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
                    anyLeft = true;
                }
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
        if (!anyLeft) break;
        Sleep(200);
    }

    // logs 里还有东西就留着（出问题要能翻日志）；全是 0 字节就直接删掉
    std::wstring logs = dir + L"\\logs";
    if (PathFileExistsW(logs.c_str())) {
        {
            WIN32_FIND_DATAW fd0;
            HANDLE h0 = FindFirstFileW((logs + L"\\*").c_str(), &fd0);
            if (h0 != INVALID_HANDLE_VALUE) {
                do {
                    if (wcscmp(fd0.cFileName, L".") == 0 || wcscmp(fd0.cFileName, L"..") == 0) continue;
                    if (fd0.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                    if (fd0.nFileSizeHigh == 0 && fd0.nFileSizeLow == 0)
                        DeleteFileW((logs + L"\\" + fd0.cFileName).c_str());
                } while (FindNextFileW(h0, &fd0));
                FindClose(h0);
            }
        }
        bool empty = true;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((logs + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                empty = false;
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        if (empty) RemoveDirectoryW(logs.c_str());
    }
    RemoveDirectoryW(dir.c_str());   // 空目录才删得掉，非空会失败，留着等下次
}

// /do <dir>：真正执行删除（此时本进程位于 %TEMP%）
static void DoRemove(const std::wstring& dir) {
    // 先关掉可能还在运行的程序
    {
        std::wstring cmd = L"taskkill /IM PyEditor.exe /F & taskkill /IM PySettings.exe /F & taskkill /IM PyLibMgr.exe /F & taskkill /IM PyEditGuard.exe /F";
        STARTUPINFOW si;
        ZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi;
        ZeroMemory(&pi, sizeof(pi));
        std::wstring mutableCmd = cmd;
        if (CreateProcessW(NULL, &mutableCmd[0], NULL, NULL, FALSE,
                           CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            while (WaitForSingleObject(pi.hProcess, 200) == WAIT_TIMEOUT) BusyPump();
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }
    Sleep(400);

    // 先删注册表（否则文件删失败时还会留下死链），再删文件；文件删 3 次，防句柄没释放
    RemovePyAssociation();
    DeleteShortcutFiles();
    RemoveUninstallEntry();
    // 卸载保留 logs（出问题要能翻日志）和用户自己放进去的文件：
    // 只清我们发布的 exe / dll / 图标 / 内置 python 运行时
    for (int i = 0; i < 3; i++) {
        DeleteTreeExcept(dir, L"logs");
        if (!PathFileExistsW((dir + L"\\PyEditor.exe").c_str()) &&
            !PathFileExistsW((dir + L"\\python").c_str())) break;
        Sleep(200);
    }
    PurgeLeftovers(dir);   // 剩下的零碎收尾：能删的现在删，删不掉排重启后

    // 备份目录和应急状态文件是程序自己造的，卸载时一起清掉；
    // %LOCALAPPDATA%\PyEditor 下的 prefs / 会话 / 项目属于用户，保留不动。
    {
        wchar_t lad[MAX_PATH] = L"";
        GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
        std::wstring base = std::wstring(lad) + L"\\PyEditor";
        std::wstring bak = base + L"\\backup";
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((bak + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                std::wstring sub = bak + L"\\" + fd.cFileName;
                WIN32_FIND_DATAW f2;
                HANDLE h2 = FindFirstFileW((sub + L"\\*").c_str(), &f2);
                if (h2 != INVALID_HANDLE_VALUE) {
                    do {
                        if (wcscmp(f2.cFileName, L".") == 0 || wcscmp(f2.cFileName, L"..") == 0) continue;
                        DeleteFileW((sub + L"\\" + f2.cFileName).c_str());
                    } while (FindNextFileW(h2, &f2));
                    FindClose(h2);
                }
                RemoveDirectoryW(sub.c_str());
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        RemoveDirectoryW(bak.c_str());
        DeleteFileW((base + L"\\rescue.state").c_str());
    }

    // 删掉临时目录里的自己（正在运行的 exe 删不掉，重启后删除兜底）
    {
        std::wstring self = GetSelfPath();
        std::wstring inDir = dir + L"\\Uninstall.exe";
        if (_wcsicmp(self.c_str(), inDir.c_str()) != 0) {
            if (!DeleteFileW(self.c_str()))
                MoveFileExW(self.c_str(), NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
        }
    }
}

// ---------------- 安装界面绘制 ----------------
static void DrawOwnButton(DRAWITEMSTRUCT* dis) {
    int id = (int)dis->CtlID;
    bool primary = (id == IDC_INSTALL);
    bool hover = (g_hover == id);
    bool disabled = g_installing && id != IDC_CANCEL;

    COLORREF fill, border, textCol;
    if (primary) {
        fill = disabled ? RGB(52, 58, 70) : (hover ? C_ACCENT_H : C_ACCENT);
        border = fill;
        textCol = disabled ? C_DIM : RGB(255, 255, 255);
    } else {
        fill = hover && !disabled ? RGB(48, 52, 63) : C_PANEL;
        border = C_BORDER;
        textCol = disabled ? RGB(90, 96, 110) : C_TEXT;
    }

    HDC dc = dis->hDC;
    // 先把整个按钮矩形铺成窗口底色，再裁圆角填色；否则裁掉的四个角露出系统按钮底色（白角）
    FillRect(dc, &dis->rcItem, g_brBg);
    HRGN rgn = CreateRoundRectRgn(0, 0, dis->rcItem.right + 1, dis->rcItem.bottom + 1, S(8), S(8));
    HBRUSH b = CreateSolidBrush(fill);
    SelectClipRgn(dc, rgn);
    FillRect(dc, &dis->rcItem, b);
    DeleteObject(b);
    SelectClipRgn(dc, NULL);
    DeleteObject(rgn);

    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, 0, 0, dis->rcItem.right, dis->rcItem.bottom, S(8), S(8));
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);

    wchar_t label[64];
    GetWindowTextW(dis->hwndItem, label, 64);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, textCol);
    HGDIOBJ of = SelectObject(dc, g_fUI);
    DrawTextW(dc, label, -1, &dis->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, of);
}

static void LayoutControls() {
    if (!g_hMain) return;
    RECT rc;
    GetClientRect(g_hMain, &rc);
    int W = rc.right, H = rc.bottom;

    int pad = S(28);
    int y = S(26);
    MoveWindow(g_hTitle, pad, y, W - pad * 2, S(34), TRUE);
    y += S(40);
    MoveWindow(g_hSub, pad, y, W - pad * 2, S(24), TRUE);
    y += S(52);
    MoveWindow(g_hLbl, pad, y, W - pad * 2, S(20), TRUE);
    y += S(26);

    int browseW = S(92);
    MoveWindow(g_hPath, pad, y, W - pad * 2 - browseW - S(10), S(34), TRUE);
    MoveWindow(g_hBrowse, W - pad - browseW, y, browseW, S(34), TRUE);
    y += S(56);

    MoveWindow(g_hNote, pad, y, W - pad * 2, S(72), TRUE);

    int progY = H - S(96);
    g_progRect.left = pad; g_progRect.top = progY; g_progRect.right = W - pad;
        g_progRect.bottom = progY + S(20);

    int btnW = S(104), btnH = S(38);
    int by = H - S(56);
    MoveWindow(g_hCancel, W - pad - btnW, by, btnW, btnH, TRUE);
    MoveWindow(g_hInstall, W - pad - btnW * 2 - S(12), by, btnW, btnH, TRUE);
}

static LRESULT CALLBACK BtnSubProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                   UINT_PTR idSub, DWORD_PTR ref) {
    (void)idSub; (void)ref;
    int id = GetDlgCtrlID(hWnd);
    if (msg == WM_MOUSEMOVE) {
        if (g_hover != id) {
            g_hover = id;
            InvalidateRect(hWnd, NULL, TRUE);
            TRACKMOUSEEVENT t;
            ZeroMemory(&t, sizeof(t));
            t.cbSize = sizeof(t);
            t.dwFlags = TME_LEAVE;
            t.hwndTrack = hWnd;
            TrackMouseEvent(&t);
        }
    } else if (msg == WM_MOUSELEAVE) {
        if (g_hover == id) {
            g_hover = 0;
            InvalidateRect(hWnd, NULL, TRUE);
        }
    } else if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(hWnd, BtnSubProc, idSub);
    }
    return DefSubclassProc(hWnd, msg, wParam, lParam);
}

static void FinishAndRun(const std::wstring& dir) {
    if (g_pyBad) {
        g_pyBad = false;
        MessageBoxW(g_hMain,
            L"内置 Python 运行时没解压完整，主程序能开，但「运行」脚本可能会失败。\n\n"
            L"一般是解压到一半被杀毒软件拦了。把安装包再跑一遍，或者暂时关掉杀软重试。",
            L"Python 运行时没装好", MB_ICONWARNING);
    }
    if (!g_verBad.empty()) {
        std::wstring m = L"这些组件没能更新到 " + PackVersionText() + L"：\n" + g_verBad +
                         L"\n\n程序已经装好了，但这几个还是旧版本。"
                         L"\n把它们全部关掉（或者重启一次电脑）再跑一遍安装包就能修好。";
        MessageBoxW(g_hMain, m.c_str(), L"组件版本没对上",
                    MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
        g_verBad.clear();
    }
    if (g_editorWasRunning) {
        // 安装前本来是开着的：装完直接拉起来，标签和没保存的内容都靠会话恢复
        std::wstring exe = dir + L"\\PyEditor.exe";
        ShellExecuteW(NULL, L"open", exe.c_str(), NULL, dir.c_str(), SW_SHOWNORMAL);
        DestroyWindow(g_hMain);
        return;
    }
    int r = MessageBoxW(g_hMain,
        L"安装完成。\n\n已经在桌面和开始菜单创建了快捷方式，\n"
        L"也可以在「设置 → 应用 → 已安装的应用」里卸载。\n\n要现在打开 Python 编辑器吗？",
        L"安装完成",
        MB_YESNO | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
    if (r == IDYES) {
        std::wstring exe = dir + L"\\PyEditor.exe";
        ShellExecuteW(NULL, L"open", exe.c_str(), NULL, dir.c_str(), SW_SHOWNORMAL);
    }
    DestroyWindow(g_hMain);
}

static void OnInstallClicked() {
    if (g_installing) return;
    wchar_t buf[MAX_PATH * 2] = L"";
    GetWindowTextW(g_hPath, buf, MAX_PATH * 2);
    std::wstring dir = buf;
    while (!dir.empty() && (dir.back() == L' ' || dir.back() == L'\\')) dir.pop_back();
    if (dir.empty()) {
        MessageBoxW(g_hMain, L"请先填写安装目录。", L"提示", MB_ICONWARNING);
        return;
    }
    if (dir.size() < 3) {
        MessageBoxW(g_hMain, L"安装目录路径太短，请重新选择。", L"提示", MB_ICONWARNING);
        return;
    }

    // 版本检查：读得到已装版本才比较；读不到就当作旧版本，直接覆盖
    if (HasOldInstall(dir)) {
        std::wstring installed = ReadInstalledVersion(dir);
        if (!installed.empty()) {
            int cmp = CompareVersion(SETUP_VER, installed);
            if (cmp < 0) {
                // 旧包不许压新版本：以前这里问一句“确定要装吗”，结果真有人点下去把新版降级了
                std::wstring msg = L"这台机器上装的是更新版本 " + installed +
                                   L"，而这个安装包是 " + std::wstring(SETUP_VER_TEXT) +
                                   L"。\n\n旧版本的安装包不会覆盖新版本，这次不做任何改动。"
                                   L"\n要重装新版，请用同版本或更新的安装包。";
                MessageBoxW(g_hMain, msg.c_str(), L"不用装这个包", MB_ICONINFORMATION);
                return;
            }
            // cmp == 0：同版本也强制覆盖一次（修坏掉的组件）；cmp > 0：直接升级
        }
    }

    // 设置/库管理开着的话文件被占用，覆盖会失败，装完就还是老版本
    RunHidden(L"taskkill /IM PySettings.exe /F", 3000);
    RunHidden(L"taskkill /IM PyLibMgr.exe /F", 3000);
    g_editorWasRunning = CountEditorProcesses() > 0;
    if (g_editorWasRunning) {
        RequestEditorQuit(8000);   // 只关窗口，安装流程照旧
        KillEditorProcesses();
    }
    // 编辑器进程退干净了，可能还有句柄没释放，等一会儿再动文件（错误码 32 就是被占用）
    WaitFileUnlocked(dir + L"\\PyEditor.exe", 8000);
    g_installing = true;
    EnableWindow(g_hPath, FALSE);
    EnableWindow(g_hBrowse, FALSE);
    SetWindowTextW(g_hInstall, L"处理中…");
    InvalidateRect(g_hInstall, NULL, TRUE);
    g_progShow = true;
    SetProgress(g_hProg, 0);
    UpdateWindow(g_hMain);

    bool ok = true;

    // 目标位置已有旧版：能增量就只删变动的组件，全变了才整套卸载重装
    if (HasOldInstall(dir)) {
        SetWindowTextW(g_hTitle, L"正在更新");
        UpdateWindow(g_hMain);

        std::wstring installed = ReadInstalledVersion(dir);
        bool oldSupportsPartial = !installed.empty() &&
                                  CompareVersion(installed, L"1.1.5") >= 0;
        bool mainSame = FileSameAsRes(RES_EXE, dir + L"\\PyEditor.exe");
        bool libSame  = FileSameAsRes(RES_LIBMGR, dir + L"\\PyLibMgr.exe");
        bool setSame  = FileSameAsRes(RES_SETTINGS, dir + L"\\PySettings.exe");
        bool lauSame  = FileSameAsRes(RES_LAUNCH, dir + L"\\PyEditLaunch.exe");
        bool unSame   = FilesEqual(GetSelfPath(), dir + L"\\Uninstall.exe");
        bool allChanged = !mainSame && !libSame && !setSame;

        if (oldSupportsPartial && !allChanged) {
            // 白名单：没变的组件 + 现存的旧 DLL（本次不再发布，但别把用户环境弄坏）
            std::wstring keep;
            auto addKeep = [&](const wchar_t* n) {
                if (!keep.empty()) keep += L",";
                keep += n;
            };
            if (mainSame) addKeep(L"PyEditor.exe");
            if (libSame)  addKeep(L"PyLibMgr.exe");
            if (setSame)  addKeep(L"PySettings.exe");
            if (lauSame)  addKeep(L"PyEditLaunch.exe");
            // 卸载程序永远留着：上次就是被一起删掉，装失败后连卸载入口都没了
            (void)unSame;
            addKeep(L"Uninstall.exe");
            const wchar_t* dlls[3] = {L"libstdc++-6.dll", L"libgcc_s_seh-1.dll", L"libwinpthread-1.dll"};
            for (int i = 0; i < 3; i++)
                if (PathFileExistsW((dir + L"\\" + dlls[i]).c_str())) addKeep(dlls[i]);

            std::wstring unPath = dir + L"\\Uninstall.exe";
            if (!unSame && PathFileExistsW(unPath.c_str())) {
                // 旧卸载器要换新：先改名，让别人跑它时不锁住原文件
                std::wstring oldPath = dir + L"\\Uninstall.old.exe";
                DeleteFileW(oldPath.c_str());
                if (MoveFileExW(unPath.c_str(), oldPath.c_str(), MOVEFILE_REPLACE_EXISTING))
                    unPath = oldPath;
            }
            SetProgress(g_hProg, 14);
            // 不跑旧卸载器（会弹窗、可能删配置），由本安装程序派生的隐藏副本自己删
            SelfCleanup(dir, keep, 25000);
            if (!mainSame) WaitFileGone(dir + L"\\PyEditor.exe", 12000);
            Sleep(700);
            std::wstring oldPath = dir + L"\\Uninstall.old.exe";
            for (int i = 0; i < 6 && PathFileExistsW(oldPath.c_str()); i++) {
                DeleteFileW(oldPath.c_str());
                if (PathFileExistsW(oldPath.c_str())) Sleep(300);
            }
            ok = !PathFileExistsW((dir + L"\\PyEditor.exe").c_str()) || mainSame;
        } else {
            // 组件全变了：同样自己清（保留日志、prefs、会话和 python 运行时）
            SetWindowTextW(g_hTitle, L"正在清理旧文件");
            UpdateWindow(g_hMain);
            SetProgress(g_hProg, 12);
            bool cleaned = SelfCleanup(dir, L"uninstall.exe", 30000);
            ok = cleaned && (!PathFileExistsW((dir + L"\\PyEditor.exe").c_str()) ||
                             WaitFileGone(dir + L"\\PyEditor.exe", 8000));
            if (!ok) {
                // 还有进程死咬着文件：走老路（调旧卸载器 / 暴力删）兜底
                ok = RemoveOldInstall(dir, g_hProg, oldSupportsPartial);
            }
            SetProgress(g_hProg, 26);
        }

        if (!ok) {
            MessageBoxW(g_hMain,
                L"旧版本的文件删不掉，可能是编辑器还在后台运行或被别的程序占用。\n\n"
                L"请关掉正在运行的 Python 编辑器窗口，或者重启一次电脑，再点「安装」。",
                L"无法移除旧版本", MB_ICONERROR);
        }
    }

    if (ok) {
        SetWindowTextW(g_hTitle, L"正在安装");
        SetProgress(g_hProg, 30);
        UpdateWindow(g_hMain);
        ok = DoInstall(dir);
    }

    g_installing = false;
    if (ok) {
        FinishAndRun(dir);
    } else {
        if (!g_verBad.empty()) {
            std::wstring m = L"这些组件没能更新到 " + PackVersionText() +
                             L"：\n" + g_verBad + L"\n\n一般是被杀毒软件或正在运行的程序占用。"
                             L"\n关掉它们再点一次安装就行。";
            MessageBoxW(g_hMain, m.c_str(), L"组件版本没对上", MB_ICONERROR);
            g_verBad.clear();
            EnableWindow(g_hPath, TRUE);
            EnableWindow(g_hBrowse, TRUE);
            SetWindowTextW(g_hInstall, L"安装");
            SetWindowTextW(g_hTitle, (std::wstring(L"Python 编辑器 ") + SETUP_VER_TEXT + L" 安装程序").c_str());
            g_progShow = false;
            return;
        }
        EnsureUninstaller(dir);   // 装到一半失败也要保住卸载入口
        wchar_t msg[640];
        DWORD e32 = GetLastError();
        if (e32 == 32 || e32 == 5) {
            swprintf_s(msg, L"安装没写进去（错误码 %lu）。\n\n"
                            L"目录里还有程序在占用文件，已经自动重试过 8 次还是不行。\n"
                            L"把编辑器、设置、库管理全部关掉（或重启一次电脑）再点「安装」就行。\n"
                            L"卸载入口已经保住了，开始菜单里能卸载。", e32);
        } else {
            swprintf_s(msg, L"安装没写进去（错误码 %lu）。\n\n"
                            L"可能是目录没有写入权限，或文件被杀毒软件占用。\n"
                            L"换个安装目录，或者关掉杀软再试一次。", e32);
        }
        MessageBoxW(g_hMain, msg, L"安装失败", MB_ICONERROR);
        EnableWindow(g_hPath, TRUE);
        EnableWindow(g_hBrowse, TRUE);
        SetWindowTextW(g_hInstall, L"安装");
        SetWindowTextW(g_hTitle, (std::wstring(L"Python 编辑器 ") + SETUP_VER_TEXT + L" 安装程序").c_str());
        g_progShow = false;
        InvalidateRect(g_hInstall, NULL, TRUE);
    }
}

static void BrowseFolder() {
    wchar_t cur[MAX_PATH * 2] = L"";
    GetWindowTextW(g_hPath, cur, MAX_PATH * 2);

    BROWSEINFOW bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.hwndOwner = g_hMain;
    bi.lpszTitle = L"选择 Python 编辑器的安装目录";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_USENEWUI;

    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;
    wchar_t path[MAX_PATH];
    if (SHGetPathFromIDListW(pidl, path)) {
        SetWindowTextW(g_hPath, path);
    }
    CoTaskMemFree(pidl);
}

static LRESULT CALLBACK MainWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND: {
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brBg);
        // 顶部强调条
        RECT bar = {0, 0, rc.right, S(4)};
        HBRUSH b = CreateSolidBrush(C_ACCENT);
        FillRect(dc, &bar, b);
        DeleteObject(b);
        return 1;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lParam;
        if (dis->CtlID == IDC_INSTALL || dis->CtlID == IDC_CANCEL || dis->CtlID == IDC_BROWSE) {
            DrawOwnButton(dis);
            return TRUE;
        }
        return FALSE;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        SetBkMode(dc, TRANSPARENT);
        SetBkColor(dc, C_BG);
        HWND h = (HWND)lParam;
        if (h == g_hTitle) SetTextColor(dc, C_TEXT);
        else if (h == g_hSub) SetTextColor(dc, C_DIM);
        else if (h == g_hNote) SetTextColor(dc, C_DIM);
        else SetTextColor(dc, C_TEXT);
        return (LRESULT)g_brBg;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, RGB(40, 43, 52));
        static HBRUSH brEdit = NULL;
        if (!brEdit) brEdit = CreateSolidBrush(RGB(40, 43, 52));
        return (LRESULT)brEdit;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (HIWORD(wParam) == BN_CLICKED || HIWORD(wParam) == 0) {
            if (id == IDC_INSTALL) OnInstallClicked();
            else if (id == IDC_CANCEL) {
                if (g_installing) return 0;
                DestroyWindow(hWnd);
            } else if (id == IDC_BROWSE) BrowseFolder();
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brBg);
        RECT bar = {0, 0, rc.right, S(4)};
        HBRUSH b = CreateSolidBrush(C_ACCENT);
        FillRect(dc, &bar, b);
        DeleteObject(b);
        // 底部按钮上方的分隔线
        HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
        HGDIOBJ op = SelectObject(dc, pen);
        MoveToEx(dc, 0, rc.bottom - S(72), NULL);
        LineTo(dc, rc.right, rc.bottom - S(72));
        SelectObject(dc, op);
        DeleteObject(pen);
        PaintProgressBar(dc);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_CLOSE:
        if (g_installing) return 0;
        DestroyWindow(hWnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void CreateChildControls(HWND hWnd) {
    auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int id) {
        return CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style,
                               0, 0, 10, 10, hWnd, (HMENU)(INT_PTR)id, g_hInst, NULL);
    };

    {
        std::wstring t = std::wstring(L"Python 编辑器 ") + SETUP_VER_TEXT;
        g_hTitle = mk(L"STATIC", t.c_str(), SS_LEFT, IDC_TITLE);
    }
    SendMessageW(g_hTitle, WM_SETFONT, (WPARAM)g_fTitle, TRUE);

    g_hSub = mk(L"STATIC", L"一个轻量的 Python 代码编辑器 —— 选择安装位置后点「安装」即可。", SS_LEFT, IDC_SUB);
    SendMessageW(g_hSub, WM_SETFONT, (WPARAM)g_fUI, TRUE);

    g_hLbl = mk(L"STATIC", L"安装目录", SS_LEFT, IDC_LBLPATH);
    SendMessageW(g_hLbl, WM_SETFONT, (WPARAM)g_fUI, TRUE);

    g_hPath = mk(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, IDC_PATH);
    SendMessageW(g_hPath, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    SendMessageW(g_hPath, EM_SETLIMITTEXT, MAX_PATH * 2, 0);

    g_hBrowse = mk(L"BUTTON", L"浏览…", BS_OWNERDRAW, IDC_BROWSE);
    SendMessageW(g_hBrowse, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    SetWindowSubclass(g_hBrowse, BtnSubProc, 0, 0);

    g_hNote = mk(L"STATIC",
        L"会安装 PyEditor.exe（静态链接，不需要额外 DLL），并在桌面 / 开始菜单创建快捷方式；\r\n"
        L"可以在「设置 → 应用」里找到卸载入口。\r\n"
        L"不会改 .py 的图标和默认打开方式，只在右键「打开方式」里添加一项。",
        SS_LEFT, IDC_NOTE);
    SendMessageW(g_hNote, WM_SETFONT, (WPARAM)g_fSmall, TRUE);

    g_hProg = NULL;   // 进度条自己画，见 PaintProgressBar

    g_hInstall = mk(L"BUTTON", L"安装", BS_OWNERDRAW, IDC_INSTALL);
    SendMessageW(g_hInstall, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    SetWindowSubclass(g_hInstall, BtnSubProc, 1, 0);

    g_hCancel = mk(L"BUTTON", L"取消", BS_OWNERDRAW, IDC_CANCEL);
    SendMessageW(g_hCancel, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    SetWindowSubclass(g_hCancel, BtnSubProc, 2, 0);
}

static int RunInstallerUI() {
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = g_hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = g_brBg;
    wc.lpszClassName = L"PyEditSetup";
    wc.hIcon = g_iconBig;
    wc.hIconSm = g_iconSmall;
    RegisterClassExW(&wc);

    int w = S(660), h = S(430);
    RECT rc = {0, 0, w, h};
    AdjustWindowRectEx(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE, 0);

    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int winW = rc.right - rc.left, winH = rc.bottom - rc.top;
    int x = wa.left + ((wa.right - wa.left) - winW) / 2;
    int y = wa.top + ((wa.bottom - wa.top) - winH) / 2;

    std::wstring winTitle = std::wstring(L"Python 编辑器 ") + SETUP_VER_TEXT + L" 安装程序";
    g_hMain = CreateWindowExW(0, L"PyEditSetup", winTitle.c_str(),
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        x, y, winW, winH, NULL, NULL, g_hInst, NULL);
    if (!g_hMain) return 1;

    g_fTitle = MakeFont(19, FW_SEMIBOLD, L"Microsoft YaHei UI");
    g_fUI = MakeFont(10, FW_NORMAL, L"Microsoft YaHei UI");
    g_fSmall = MakeFont(9, FW_NORMAL, L"Microsoft YaHei UI");

    CreateChildControls(g_hMain);
    LayoutControls();

    // 默认安装目录
    {
        std::wstring local = KnownFolder(FOLDERID_LocalAppData);
        std::wstring def = local + L"\\Programs\\PyEditor";
        SetWindowTextW(g_hPath, def.c_str());
        SendMessageW(g_hPath, EM_SETSEL, 0, -1);
    }

    ShowWindow(g_hMain, SW_SHOWNORMAL);
    UpdateWindow(g_hMain);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        if (!IsDialogMessageW(g_hMain, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return 0;
}

// ---------------- 卸载入口 ----------------
static bool CmdHasSwitch(const std::wstring& cl, const wchar_t* sw) {
    std::wstring lower = cl;
    for (size_t i = 0; i < lower.size(); i++) lower[i] = towlower(lower[i]);
    std::wstring s = sw;
    for (size_t i = 0; i < s.size(); i++) s[i] = towlower(s[i]);
    return lower.find(s) != std::wstring::npos;
}

static std::wstring CmdArgAfter(const std::wstring& cl, const wchar_t* sw) {
    size_t pos = cl.find(sw);
    if (pos == std::wstring::npos) return std::wstring();
    pos += wcslen(sw);
    while (pos < cl.size() && cl[pos] == L' ') pos++;
    std::wstring out;
    bool quote = false;
    if (pos < cl.size() && cl[pos] == L'"') { quote = true; pos++; }
    while (pos < cl.size()) {
        if (quote) {
            if (cl[pos] == L'"') break;
        } else if (cl[pos] == L' ') break;
        out.push_back(cl[pos]);
        pos++;
    }
    return out;
}

static int32_t RunUninstall(const std::wstring& installDir, bool silent, bool force, bool quiet = false) {
    if (!silent && !force) {
        int r = MessageBoxW(NULL,
            L"确定要卸载 Python 编辑器吗？\n\n"
            L"会删除程序文件、桌面和开始菜单快捷方式。\n"
            L"你自己写的 .py 文件不会被动。",
            L"卸载 Python 编辑器", MB_YESNO | MB_ICONQUESTION);
        if (r != IDYES) return 0;
    }

    // 复制自身到临时目录，再执行删除（否则删不掉正在运行的本体）
    wchar_t tempDir[MAX_PATH];
    GetTempPathW(MAX_PATH, tempDir);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);

    std::wstring tmp = std::wstring(tempDir) + L"PyEditUninst.exe";
    if (_wcsicmp(self, tmp.c_str()) != 0) {
        DeleteFileW(tmp.c_str());
        if (CopyFileW(self, tmp.c_str(), FALSE)) {
            std::wstring params = L"/do \"" + installDir + L"\"";
            if (silent) params += L" /silent";
            if (quiet) params += L" /q";
            ShellExecuteW(NULL, L"open", tmp.c_str(), params.c_str(), tempDir, SW_SHOWNORMAL);
            return 0;
        }
    }
    return 0;
}

// 局部卸载入口：调用方已把旧 Uninstall.exe 改名，本进程从 %TEMP% 跑，可以删掉它
static int32_t StartPartialUninstall(const std::wstring& installDir, const std::wstring& keep, bool silent) {
    wchar_t tempDir[MAX_PATH];
    GetTempPathW(MAX_PATH, tempDir);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    std::wstring tmp = std::wstring(tempDir) + L"PyEditUninst.exe";
    if (_wcsicmp(self, tmp.c_str()) == 0) {
        BusyShow(L"正在卸载旧版本…");
        PartialRemoveFiles(installDir, keep);
        BusyClose();
        if (!silent) MessageBoxW(NULL, L"卸载完成。", L"Python 编辑器", MB_ICONINFORMATION | MB_OK);
        return 0;
    }
    DeleteFileW(tmp.c_str());
    if (CopyFileW(self, tmp.c_str(), FALSE)) {
        std::wstring params = L"/partialdo \"" + installDir + L"\" /keep \"" + keep + L"\"";
        if (silent) params += L" /silent";
        ShellExecuteW(NULL, L"open", tmp.c_str(), params.c_str(), tempDir, SW_SHOWNORMAL);
    }
    return 0;
}


// ==================== 安装票门禁（beta_internal 独立实现） ====================
static bool g_ticketPassed = false;
static HWND g_ticketEdit = NULL;
static HFONT g_ticketFont = NULL;
static int TKS(int v) { return MulDiv(v, g_dpi, 96); }

static std::string TicketSha256Utf8(const std::wstring& in) {
    std::string u8;
    int n = WideCharToMultiByte(CP_UTF8, 0, in.c_str(), (int)in.size(), NULL, 0, NULL, NULL);
    u8.resize(n);
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, in.c_str(), (int)in.size(), &u8[0], n, NULL, NULL);
    HCRYPTPROV prov = 0; HCRYPTHASH hh = 0;
    std::string hex;
    if (CryptAcquireContextW(&prov, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) {
        if (CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hh)) {
            CryptHashData(hh, (const BYTE*)u8.data(), (DWORD)u8.size(), 0);
            BYTE dig[32]; DWORD dl = 32;
            if (CryptGetHashParam(hh, HP_HASHVAL, dig, &dl, 0)) {
                const char* hd = "0123456789abcdef";
                for (int i = 0; i < 32; i++) { hex += hd[dig[i] >> 4]; hex += hd[dig[i] & 15]; }
            }
            CryptDestroyHash(hh);
        }
        CryptReleaseContext(prov, 0);
    }
    return hex;
}

static bool TicketVerifyInput(const std::wstring& rawIn) {
    std::wstring w = rawIn;
    while (!w.empty() && (w.front() == L' ' || w.front() == L'\t' || w.front() == L'\r' || w.front() == L'\n')) w.erase(w.begin());
    while (!w.empty() && (w.back() == L' ' || w.back() == L'\t' || w.back() == L'\r' || w.back() == L'\n')) w.pop_back();
    if (w.empty()) return false;
    std::string h = TicketSha256Utf8(w);
    std::string lo;
    if (w.size() == 64) {
        for (wchar_t c : w) { if (c >= L'A' && c <= L'F') c += 32; lo += (char)c; }
    }
    return (h == "71696bc9437979acaeeb02012d35c55829c31e71f7110cc3134fb04503f3f265") || (lo == "71696bc9437979acaeeb02012d35c55829c31e71f7110cc3134fb04503f3f265");
}

static void TicketFailAndExit(HWND hWnd, const wchar_t* why) {
    MessageBoxW(hWnd, why, L"安装失败", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
    g_ticketPassed = false;
    DestroyWindow(hWnd);
}

static LRESULT CALLBACK TicketGateProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        CreateWindowW(L"STATIC", L"安装 Beta 抢先体验版需要输入密钥（哈希乱码或其哈希值）。\n密钥不正确会直接拒绝安装并退出。",
                      WS_CHILD | WS_VISIBLE, TKS(20), TKS(18), TKS(540), TKS(58), hWnd, NULL, NULL, NULL);
        g_ticketEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                      WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                      TKS(20), TKS(86), TKS(540), TKS(32), hWnd, (HMENU)4101, NULL, NULL);
        HWND bOk = CreateWindowW(L"BUTTON", L"确定安装",
                      WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                      TKS(20), TKS(146), TKS(160), TKS(40), hWnd, (HMENU)4102, NULL, NULL);
        HWND bNo = CreateWindowW(L"BUTTON", L"取消",
                      WS_CHILD | WS_VISIBLE,
                      TKS(196), TKS(146), TKS(130), TKS(40), hWnd, (HMENU)4103, NULL, NULL);
        g_ticketFont = CreateFontW(TKS(17), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                  DEFAULT_PITCH, L"Microsoft YaHei UI");
        if (g_ticketFont) {
            SendMessageW(g_ticketEdit, WM_SETFONT, (WPARAM)g_ticketFont, TRUE);
            SendMessageW(bOk, WM_SETFONT, (WPARAM)g_ticketFont, TRUE);
            SendMessageW(bNo, WM_SETFONT, (WPARAM)g_ticketFont, TRUE);
        }
        SetFocus(g_ticketEdit);
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == 4102) {
            wchar_t buf[256] = L"";
            GetWindowTextW(g_ticketEdit, buf, 255);
            if (TicketVerifyInput(buf)) {
                g_ticketPassed = true;
                DestroyWindow(hWnd);
            } else {
                TicketFailAndExit(hWnd, L"安装失败：安装票错误，没票拒绝安装，安装程序直接退出。");
            }
            return 0;
        }
        if (id == 4103) {
            TicketFailAndExit(hWnd, L"安装失败：未提供安装票，安装程序直接退出。");
            return 0;
        }
        break;
    }
    case WM_CLOSE:
        TicketFailAndExit(hWnd, L"安装失败：未提供安装票，安装程序直接退出。");
        return 0;
    case WM_DESTROY:
        if (g_ticketFont) { DeleteObject(g_ticketFont); g_ticketFont = NULL; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wp, lp);
}

static bool RunInstallTicketGate(HINSTANCE inst) {
    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = TicketGateProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"PyEditTicketGateWnd_beta_internal";
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassW(&wc);
    int W = TKS(590), H = TKS(248);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    HWND h = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, L"安装 Beta 抢先体验版 — 需要密钥",
                             WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                             (sw - W) / 2, (sh - H) / 2, W, H, NULL, NULL, inst, NULL);
    if (!h) return false;
    ShowWindow(h, SW_SHOW);
    UpdateWindow(h);
    SetForegroundWindow(h);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && msg.hwnd == g_ticketEdit) {
            SendMessageW(h, WM_COMMAND, MAKEWPARAM(4102, BN_CLICKED), (LPARAM)0);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return g_ticketPassed;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPWSTR cmdLine, int nShow) {
    (void)hPrev; (void)nShow;
    g_hInst = hInstance;

    SetErrorMode(SEM_NOGPFAULTERRORBOX);
    {
        typedef BOOL(WINAPI* SetCtxFn)(void*);
        auto setCtx = (SetCtxFn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext");
        if (setCtx) setCtx((void*)-4);
    }

    HDC screen = GetDC(NULL);
    if (screen) {
        g_dpi = GetDeviceCaps(screen, LOGPIXELSX);
        ReleaseDC(NULL, screen);
    }
    if (g_dpi < 96) g_dpi = 96;

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES;
    InitCommonControlsEx(&icc);

    g_brBg = CreateSolidBrush(C_BG);
    g_iconBig = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                  GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    g_iconSmall = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);

    std::wstring cl = cmdLine ? cmdLine : L"";

    // 局部卸载执行态：/partialdo "<安装目录>" /keep "a,b,c"
    if (CmdHasSwitch(cl, L"/partialdo")) {
        std::wstring dir = CmdArgAfter(cl, L"/partialdo");
        std::wstring keep = CmdArgAfter(cl, L"/keep");
        std::wstring flag = CmdArgAfter(cl, L"/flag");
        std::wstring keepLower = keep;
        for (size_t i = 0; i < keepLower.size(); i++) keepLower[i] = towlower(keepLower[i]);
        bool quiet  = CmdHasSwitch(cl, L"/q");     // 纯后台：连进度窗都不建
        bool silent = quiet || CmdHasSwitch(cl, L"/silent");
        if (!quiet) BusyShow(L"正在清理旧文件…");
        PartialRemoveFiles(dir, keepLower);
        if (!quiet) BusyClose();
        // 干完留标记：前台安装程序看到它 + 本进程退出，才动手写新文件
        if (!flag.empty()) {
            HANDLE f = CreateFileW(flag.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_HIDDEN, NULL);
            if (f != INVALID_HANDLE_VALUE) {
                char b[64];
                int n = sprintf(b, "done %lu", (unsigned long)GetCurrentProcessId());
                DWORD w = 0;
                WriteFile(f, b, (DWORD)n, &w, NULL);
                CloseHandle(f);
            }
        }
        if (!silent) MessageBoxW(NULL, L"卸载完成。", L"Python 编辑器", MB_ICONINFORMATION | MB_OK);
        return 0;
    }

    // 卸载执行态：/do "<安装目录>"
    if (CmdHasSwitch(cl, L"/do")) {
        std::wstring dir = CmdArgAfter(cl, L"/do");
        bool silent = CmdHasSwitch(cl, L"/silent");
        bool quiet  = CmdHasSwitch(cl, L"/q");   // /q = 连进度窗都不显示
        if (dir.empty()) {
            wchar_t self[MAX_PATH];
            GetModuleFileNameW(NULL, self, MAX_PATH);
            dir = std::wstring(self);
            int slash = (int)dir.find_last_of(L'\\');
            if (slash > 0) dir = dir.substr(0, (size_t)slash);
        }
        if (!quiet) BusyShow(L"正在卸载中…");
        DoRemove(dir);
        if (!quiet) BusyClose();
        if (!silent) {
            MessageBoxW(NULL, L"卸载完成。", L"Python 编辑器", MB_ICONINFORMATION | MB_OK);
        }
        return 0;
    }

    // 常规卸载入口：Uninstall.exe 或带 /uninstall
    {
        wchar_t self[MAX_PATH];
        GetModuleFileNameW(NULL, self, MAX_PATH);
        std::wstring path(self);
        bool byName = false;
        {
            size_t p = path.find_last_of(L'\\');
            std::wstring file = (p == std::wstring::npos) ? path : path.substr(p + 1);
            if (_wcsicmp(file.c_str(), L"Uninstall.exe") == 0) byName = true;
        }
        if (byName || CmdHasSwitch(cl, L"/uninstall") || CmdHasSwitch(cl, L"/partial")) {
            std::wstring dir = CmdArgAfter(cl, L"/dir");
            if (dir.empty()) {
                size_t p = path.find_last_of(L'\\');
                if (p != std::wstring::npos) dir = path.substr(0, p);
            }
            bool silent = CmdHasSwitch(cl, L"/silent");
            bool force  = CmdHasSwitch(cl, L"/force");
            bool quiet  = CmdHasSwitch(cl, L"/q");   // 静默卸载：不带任何界面
            if (CmdHasSwitch(cl, L"/partial")) {
                std::wstring keep = CmdArgAfter(cl, L"/keep");
                std::wstring keepLower = keep;
                for (size_t i = 0; i < keepLower.size(); i++) keepLower[i] = towlower(keepLower[i]);
                return StartPartialUninstall(dir, keepLower, silent);
            }
            return RunUninstall(dir, silent || quiet, force, quiet);
        }
    }

    // 静默安装：Setup.exe /silent-install "目录"
    // 走这条路的是主程序自己（或 Updater）发起的自动更新 —— 编辑器是先退出再交给安装程序的，
    // 所以装完必须由这里把程序重新拉起来，否则用户刚点完“现在就更新”，桌面上就什么都不剩了。
    if (CmdHasSwitch(cl, L"/silent-install")) {
        std::wstring dir = CmdArgAfter(cl, L"/silent-install");
        while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L' ')) dir.pop_back();
        if (!dir.empty()) {
            // —— 「更新后恢复原窗口」开关（prefs.ini: restoreui=on，默认关）——
            // 必须在 RemoveOldInstall 杀进程之前记录主程序/设置哪些开着，以及设置停在哪个分类页。
            bool ruOn = false;
            int ruTab = 0;
            {
                wchar_t lad[MAX_PATH] = L"";
                GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
                std::wstring prefsPath = std::wstring(lad) + L"\\PyEditor\\prefs.ini";
                HANDLE pf = CreateFileW(prefsPath.c_str(), GENERIC_READ,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                                        FILE_ATTRIBUTE_NORMAL, NULL);
                std::string praw;
                if (pf != INVALID_HANDLE_VALUE) {
                    char buf[8192]; DWORD got = 0;
                    while (ReadFile(pf, buf, sizeof(buf), &got, NULL) && got > 0) praw.append(buf, got);
                    CloseHandle(pf);
                }
                ruOn = (praw.find("restoreui=on") != std::string::npos);
                std::wstring tbPath = std::wstring(lad) + L"\\PyEditor\\settab.txt";
                HANDLE tf = CreateFileW(tbPath.c_str(), GENERIC_READ,
                                        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                                        FILE_ATTRIBUTE_NORMAL, NULL);
                if (tf != INVALID_HANDLE_VALUE) {
                    char tbuf[16] = {0}; DWORD tg = 0;
                    ReadFile(tf, tbuf, sizeof(tbuf) - 1, &tg, NULL);
                    CloseHandle(tf);
                    if (tg > 0) {
                        int v = atoi(tbuf);
                        if (v >= 0 && v < 4) ruTab = v;
                    }
                }
            }
            bool ruEditor = false, ruSettings = false;
            if (ruOn) {
                ruEditor = (FindWindowW(L"PyEditorMain", NULL) != NULL);
                ruSettings = (FindWindowW(L"PySettingsWnd", NULL) != NULL);
                // 主程序先走正常关闭保存关闭前的标签/未保存内容/页面状态，后续清理再兜底杀残留
                if (ruEditor) RequestEditorQuit(8000);
            }

            bool ok = true;
            if (HasOldInstall(dir)) ok = RemoveOldInstall(dir, NULL, false);
            if (ok) ok = DoInstall(dir);
            if (ok) {
                // /nolaunch：应急修复程序要自己验一遍启动，别在这儿抢着拉起来
                bool noLaunch = cl.find(L"/nolaunch") != std::wstring::npos;
                std::wstring exe = dir + L"\\PyEditor.exe";
                if (!noLaunch) {
                    if (ruOn) {
                        // 开着选项：之前主程序开着就自动重开并恢复关闭前会话；之前设置开着就回到原分类页。
                        // 更新前关着的那个一律不打开，也不弹确认框打扰。
                        if (ruEditor && PathFileExistsW(exe.c_str()))
                            ShellExecuteW(NULL, L"open", exe.c_str(), NULL, dir.c_str(), SW_SHOWNORMAL);
                        if (ruSettings) {
                            std::wstring setExe = dir + L"\\PySettings.exe";
                            if (PathFileExistsW(setExe.c_str())) {
                                std::wstring sp = L"/tab=" + std::to_wstring(ruTab);
                                ShellExecuteW(NULL, L"open", setExe.c_str(), sp.c_str(), dir.c_str(), SW_SHOWNORMAL);
                            }
                        }
                    } else {
                        // 自动更新是「编辑器先退、安装器接手」，装完之后得由这边收尾并给结果。
                        // 只有一个确定按钮：点完就拉起主程序，安装器自己退出。
                        MessageBoxW(NULL, L"更新完成，是否启动主程序并退出更新程序？",
                                    L"更新完成", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND | MB_TOPMOST);
                        if (PathFileExistsW(exe.c_str()))
                            ShellExecuteW(NULL, L"open", exe.c_str(), NULL, dir.c_str(), SW_SHOWNORMAL);
                    }
                }
                return 0;
            }
            // 失败必须出声：自动更新时界面已经没了，不提示就等于静默失败
            std::wstring m = g_verBad.empty()
                ? std::wstring(L"自动更新没完成：旧文件删不掉，或者新文件写不进去。\n\n"
                               L"一般是编辑器还在后台跑，或者被杀毒软件占着。\n"
                               L"把编辑器彻底退出（必要时重启一次电脑），再手动跑一遍安装包就行。")
                : std::wstring(L"自动更新没完成，这些组件还是旧版本：\n") + g_verBad +
                  L"\n\n把它们关掉（或重启一次电脑），再手动跑一遍安装包。";
            // 失败原因落日志：自动更新时界面已经没了，只有这个能事后查
            {
                wchar_t lad[MAX_PATH] = L"";
                GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
                if (lad[0]) {
                    std::wstring ld = std::wstring(lad) + L"\\PyEditor\\logs";
                    CreateDirectoryW((std::wstring(lad) + L"\\PyEditor").c_str(), NULL);
                    CreateDirectoryW(ld.c_str(), NULL);
                    HANDLE lf = CreateFileW((ld + L"\\install-silent.log").c_str(), FILE_APPEND_DATA,
                                            FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                    if (lf != INVALID_HANDLE_VALUE) {
                        SYSTEMTIME st; GetLocalTime(&st);
                        std::wstring line = L"[";
                        wchar_t tb[64];
                        swprintf_s(tb, L"%04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay,
                                   st.wHour, st.wMinute, st.wSecond);
                        line += tb;
                        line += L"] 静默安装失败 dir=" + dir;
                        if (!g_verBad.empty()) line += L" 版本没对上：" + g_verBad;
                        line += L"\r\n";
                        std::string u8;
                        int n = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), (int)line.size(), NULL, 0, NULL, NULL);
                        if (n > 0) {
                            u8.resize(n);
                            WideCharToMultiByte(CP_UTF8, 0, line.c_str(), (int)line.size(), &u8[0], n, NULL, NULL);
                            DWORD wr = 0;
                            WriteFile(lf, u8.data(), (DWORD)u8.size(), &wr, NULL);
                        }
                        CloseHandle(lf);
                    }
                }
            }
            MessageBoxW(NULL, m.c_str(), L"更新未完成", MB_ICONERROR | MB_OK);
            return 2;
        }
    }

    // 带票安装门禁：只有手动安装（非自动更新/卸载）才需要输入安装票
    if (!RunInstallTicketGate(hInstance)) {
        return 1;
    }

    return RunInstallerUI();
}
