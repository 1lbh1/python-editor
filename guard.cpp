// PyEditGuard.exe —— 崩溃检测器（常驻后台守护）
//
// 职责（用户定义）：
//   1. 后台一直运行（单实例互斥体防多开，首次运行写开机自启，重启电脑后也在后台）。
//   2. 盯 PyEditor.exe 的行为和退出日志：
//      a) 进程退出且没有对应的正常退出日志/标记（last_exit.txt 中该 PID 的 clean=1，且文件刚写不久）
//         → 判异常闪退（排除退出码 0 的短暂自检实例）。
//      b) 进程还活着，但原本可见的 PyEditorMain 主窗口消失/不可见（缩后台、窗口没了）
//         → 连续约 6 秒仍无窗口，判为「跑到后台」按崩溃处理，先结束该无窗口僵尸进程。
//      c) 安装/更新进行中（Setup.exe / Updater.exe 在跑）或修复器已开着时不触发。
//   3. 触发后写日志到 %LOCALAPPDATA%\PyEditor\logs\guard.log，并拉起应急修复 PyEditRescue.exe
//      （带 --crash 参数；3 分钟冷却防反复弹窗）。

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <shlwapi.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <algorithm>

#pragma comment(lib, "shlwapi.lib")

static std::wstring ExeDir() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    std::wstring s = p;
    size_t k = s.find_last_of(L'\\');
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

static std::wstring DataDir() {
    wchar_t lad[MAX_PATH * 2] = L"";
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring d = (n > 0) ? (std::wstring(lad) + L"\\PyEditor") : (ExeDir() + L"\\data");
    CreateDirectoryW(d.c_str(), NULL);
    return d;
}

static std::wstring LogDir() {
    std::wstring d = DataDir() + L"\\logs";
    CreateDirectoryW(d.c_str(), NULL);
    return d;
}

static void AppendGuardLog(const std::wstring& msg) {
    std::wstring path = LogDir() + L"\\guard.log";
    HANDLE f = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t head[64];
    swprintf_s(head, L"[%04d-%02d-%02d %02d:%02d:%02d] ", st.wYear, st.wMonth, st.wDay,
               st.wHour, st.wMinute, st.wSecond);
    std::wstring line = std::wstring(head) + msg + L"\r\n";
    char u8[2048] = {0};
    int n = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), (int)line.size(), u8, (int)sizeof(u8), NULL, NULL);
    if (n > 0) {
        DWORD w = 0;
        WriteFile(f, u8, (DWORD)n, &w, NULL);
    }
    CloseHandle(f);
}

static bool AnyProcRunning(const wchar_t* name) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, name) == 0) { found = true; break; }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

static bool IsInstallingOrUpdating() {
    return AnyProcRunning(L"Setup.exe") || AnyProcRunning(L"Updater.exe") ||
           AnyProcRunning(L"Uninstall.exe") || AnyProcRunning(L"PyEditRescue.exe");
}

// 开机自启（HKCU Run，普通权限可写）；用户放 guard.disable 可关掉守护
static void EnsureAutoStart(const std::wstring& selfPath) {
    std::wstring disableFlag = DataDir() + L"\\guard.disable";
    if (PathFileExistsW(disableFlag.c_str())) return;
    HKEY hk = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_SET_VALUE, &hk) == ERROR_SUCCESS) {
        wchar_t cur[1024] = L"";
        DWORD cb = sizeof(cur), type = 0;
        bool same = false;
        if (RegQueryValueExW(hk, L"PyEditGuard", NULL, &type, (LPBYTE)cur, &cb) == ERROR_SUCCESS) {
            if (type == REG_SZ && _wcsicmp(cur, selfPath.c_str()) == 0) same = true;
        }
        if (!same) {
            RegSetValueExW(hk, L"PyEditGuard", 0, REG_SZ,
                           (const BYTE*)selfPath.c_str(), (DWORD)((selfPath.size() + 1) * sizeof(wchar_t)));
        }
        RegCloseKey(hk);
    }
}

// 主程序 WM_DESTROY 写入 last_exit.txt（UTF-8/ANSI 文本）：pid=<pid> clean=1
static bool HasCleanExitRecord(DWORD pid) {
    std::wstring f = DataDir() + L"\\last_exit.txt";
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &fa)) return false;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER w, n;
    w.LowPart = fa.ftLastWriteTime.dwLowDateTime;
    w.HighPart = fa.ftLastWriteTime.dwHighDateTime;
    n.LowPart = now.dwLowDateTime;
    n.HighPart = now.dwHighDateTime;
    if (n.QuadPart < w.QuadPart) return false;
    unsigned long long sec = (n.QuadPart - w.QuadPart) / 10000000ull;
    if (sec > 60) return false;   // 只认最近 60 秒内写的正常退出记录，防 PID 复用

    HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    char buf[256] = {0};
    DWORD got = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &got, NULL);
    CloseHandle(h);
    buf[got] = 0;
    char want[32];
    sprintf_s(want, "pid=%lu", (unsigned long)pid);
    if (!strstr(buf, want)) return false;
    return strstr(buf, "clean=1") != NULL;
}

struct WindowHit {
    DWORD pid;
    bool visible;
};

static BOOL CALLBACK EnumEditorWndsProc(HWND h, LPARAM lp) {
    wchar_t cls[64] = L"";
    if (GetClassNameW(h, cls, 64) && wcscmp(cls, L"PyEditorMain") == 0) {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        auto* v = (std::vector<WindowHit>*)lp;
        v->push_back({pid, IsWindowVisible(h) != FALSE});
    }
    return TRUE;
}

struct Track {
    DWORD pid = 0;
    HANDLE hProc = NULL;
    ULONGLONG firstSeen = 0;
    bool hadVisibleWnd = false;
    int noWinRounds = 0;
    bool exited = false;
};

static void TriggerRescue(const std::wstring& reason) {
    std::wstring cdFile = DataDir() + L"\\guard_cooldown.txt";
    // 3 分钟冷却：避免用户点取消后马上又被自动拉起
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(cdFile.c_str(), GetFileExInfoStandard, &fa)) {
        FILETIME now;
        GetSystemTimeAsFileTime(&now);
        ULARGE_INTEGER a, b;
        a.LowPart = fa.ftLastWriteTime.dwLowDateTime; a.HighPart = fa.ftLastWriteTime.dwHighDateTime;
        b.LowPart = now.dwLowDateTime; b.HighPart = now.dwHighDateTime;
        if (b.QuadPart >= a.QuadPart && (b.QuadPart - a.QuadPart) / 10000000ull < 180) {
            AppendGuardLog(L"冷却期内，暂不重复拉起修复器（原因：" + reason + L"）");
            return;
        }
    }
    if (IsInstallingOrUpdating()) {
        AppendGuardLog(L"安装/更新/修复正在进行中，跳过本次自动拉起（原因：" + reason + L"）");
        return;
    }
    std::wstring dir = ExeDir();
    std::wstring rescue = dir + L"\\PyEditRescue.exe";
    if (!PathFileExistsW(rescue.c_str())) {
        AppendGuardLog(L"找不到 PyEditRescue.exe，无法自动拉起修复（" + reason + L"）");
        return;
    }
    AppendGuardLog(L"判定为异常：" + reason + L"，正在启动应急修复程序…");
    HINSTANCE r = ShellExecuteW(NULL, L"open", rescue.c_str(), L"--crash", dir.c_str(), SW_SHOWNORMAL);
    if ((INT_PTR)r > 32) {
        // 写入冷却时间戳文件
        HANDLE f = CreateFileW(cdFile.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            const char* t = "1";
            DWORD w = 0; WriteFile(f, t, 1, &w, NULL);
            CloseHandle(f);
        }
    } else {
        AppendGuardLog(L"拉起修复程序失败，错误码 " + std::to_wstring((int)(INT_PTR)r));
    }
}

static std::vector<Track> g_tracks;

static void SnapshotStep() {
    std::vector<WindowHit> wnds;
    EnumWindows(EnumEditorWndsProc, (LPARAM)&wnds);

    std::vector<DWORD> alivePids;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe;
        pe.dwSize = sizeof(pe);
        if (Process32FirstW(snap, &pe)) {
            do {
                if (_wcsicmp(pe.szExeFile, L"PyEditor.exe") == 0) alivePids.push_back(pe.th32ProcessID);
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
    }
    ULONGLONG nowTick = GetTickCount64();

    // 新出现的进程纳入跟踪
    for (DWORD pid : alivePids) {
        bool known = false;
        for (auto& t : g_tracks) if (t.pid == pid && !t.exited) { known = true; break; }
        if (!known) {
            HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (h) {
                Track t;
                t.pid = pid; t.hProc = h; t.firstSeen = nowTick;
                g_tracks.push_back(t);
                AppendGuardLog(L"发现编辑器进程启动，开始监测 pid=" + std::to_wstring(pid));
            }
        }
    }

    for (auto it = g_tracks.begin(); it != g_tracks.end(); ) {
        if (it->exited || !it->hProc) { it = g_tracks.erase(it); continue; }
        bool stillAlive = (WaitForSingleObject(it->hProc, 0) == WAIT_TIMEOUT);
        // 如果 Toolhelp 列表里也没有了，以 WaitForSingleObject 复核为准
        if (!stillAlive) {
            DWORD code = 0;
            GetExitCodeProcess(it->hProc, &code);
            CloseHandle(it->hProc);
            it->hProc = NULL;
            ULONGLONG lived = nowTick - it->firstSeen;
            bool clean = HasCleanExitRecord(it->pid);
            if (clean) {
                AppendGuardLog(L"编辑器正常退出（有正常退出记录）pid=" + std::to_wstring(it->pid) +
                               L" 退出码=" + std::to_wstring(code));
            } else if (code == 0 && lived < 10000 && !it->hadVisibleWnd) {
                // 自检/快速探测实例：返回 0 且从未亮出主窗口
                AppendGuardLog(L"短暂自检实例结束（code=0，无窗口）pid=" + std::to_wstring(it->pid));
            } else {
                wchar_t msg[256];
                swprintf_s(msg, L"进程异常退出且无正常退出日志：pid=%lu 退出码=0x%08lX 存活=%llu毫秒%s",
                           (unsigned long)it->pid, (unsigned long)code,
                           (unsigned long long)lived, it->hadVisibleWnd ? L"（此前有窗口）" : L"（窗口未出现即退出）");
                TriggerRescue(msg);
            }
            it = g_tracks.erase(it);
            continue;
        }

        // 进程还活着：检查它的可见主窗口
        bool hasVis = false;
        for (auto& w : wnds) {
            if (w.pid == it->pid && w.visible) { hasVis = true; break; }
        }
        if (hasVis) {
            it->hadVisibleWnd = true;
            it->noWinRounds = 0;
        } else {
            it->noWinRounds++;
            if (it->hadVisibleWnd && it->noWinRounds >= 5) {
                // 窗口原本在，现在连续约 6 秒不可见 → 跑到后台 / 窗口丢失，判崩溃
                if (IsInstallingOrUpdating()) {
                    AppendGuardLog(L"更新/安装期间窗口暂不可见，暂不处理 pid=" + std::to_wstring(it->pid));
                    it->noWinRounds = 0;
                } else {
                    AppendGuardLog(L"进程仍在但主窗口消失/缩到后台（判定为崩溃）：pid=" +
                                   std::to_wstring(it->pid) + L"，先结束残留进程…");
                    TerminateProcess(it->hProc, 1);
                    // 结束动作下一轮会走退出分支并触发修复；这里主动触发一次（本轮直接拉）
                    TriggerRescue(L"主程序进程存活但窗口消失（跑到后台）pid=" + std::to_wstring(it->pid));
                    it->exited = true;
                    CloseHandle(it->hProc);
                    it = g_tracks.erase(it);
                    continue;
                }
            } else if (!it->hadVisibleWnd && (nowTick - it->firstSeen) > 60000 && it->noWinRounds >= 10) {
                // 60 秒还没出现任何可见主窗口：卡死在后台的启动失败进程
                if (!IsInstallingOrUpdating()) {
                    AppendGuardLog(L"进程启动超过 60 秒仍无主窗口（卡在后台）：pid=" + std::to_wstring(it->pid));
                    TerminateProcess(it->hProc, 1);
                    TriggerRescue(L"主程序启动后一直卡在后台无窗口 pid=" + std::to_wstring(it->pid));
                    it->exited = true;
                    CloseHandle(it->hProc);
                    it = g_tracks.erase(it);
                    continue;
                }
            }
        }
        ++it;
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    SetErrorMode(SEM_NOGPFAULTERRORBOX);
    HANDLE hMutex = CreateMutexW(NULL, TRUE, L"Local\\PyEditCrashGuard_Mutex_v1");
    if (!hMutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }
    if (PathFileExistsW((DataDir() + L"\\guard.disable").c_str())) {
        CloseHandle(hMutex);
        return 0;
    }
    std::wstring self;
    {
        wchar_t p[MAX_PATH * 2] = L"";
        GetModuleFileNameW(NULL, p, MAX_PATH * 2);
        self = p;
    }
    EnsureAutoStart(self);
    AppendGuardLog(L"崩溃检测器已启动（常驻后台），监测 PyEditor.exe 闪退与窗口后台消失。");

    for (;;) {
        SnapshotStep();
        Sleep(1200);
    }
    return 0;
}
