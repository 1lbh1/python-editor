// PyEditLaunch.exe —— .py 关联用的引导程序（只做启动，不内嵌任何组件）
// 做的事只有三件：
//   1. 读 prefs.ini 里的 openmode，知道用户要“编辑”还是“直接运行”；
//   2. 用同一个目录（安装目录）里的 PyEditor.exe 启动；
//   3. 把文件路径原样带过去，自己立刻退出。
// 桌面/开始菜单的快捷方式不走这里，直连主程序。
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include "version.h"

// 托盘提示里的版本号直接由 version.h 生成，改版本只改一处，不会再出现“显示的版本和实际对不上”
#define LT_S1(x) #x
#define LT_S(x) LT_S1(x)
#if VER_REV > 0
#define APP_VER_A LT_S(VER_MAJOR) "." LT_S(VER_MINOR) "." LT_S(VER_PATCH) "." LT_S(VER_REV)
#else
#define APP_VER_A LT_S(VER_MAJOR) "." LT_S(VER_MINOR) "." LT_S(VER_PATCH)
#endif

static std::wstring VerW() {
    const char* a = APP_VER_A;
    std::wstring w;
    for (; *a; ++a) w.push_back((wchar_t)(unsigned char)*a);
    return w;
}

static std::wstring SelfDir() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    std::wstring s = p;
    size_t k = s.find_last_of(L'\\');
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

static int ReadOpenModeKind() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring p = std::wstring(lad) + L"\\PyEditor\\prefs.ini";
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD sz = GetFileSize(h, NULL);
    if (sz == 0 || sz > 256 * 1024) { CloseHandle(h); return false; }
    std::string raw;
    raw.resize(sz);
    DWORD got = 0;
    ReadFile(h, &raw[0], sz, &got, NULL);
    raw.resize(got);
    CloseHandle(h);
    int need = MultiByteToWideChar(CP_UTF8, 0, raw.data(), (int)raw.size(), NULL, 0);
    if (need <= 0) return 0;
    std::wstring w;
    w.resize(need);
    MultiByteToWideChar(CP_UTF8, 0, raw.data(), (int)raw.size(), &w[0], need);
    // 按行解析，最后一行为准（和主程序一致）
    int kind = 0;
    size_t pos = 0;
    while (pos < w.size()) {
        size_t e = w.find(L'\n', pos);
        std::wstring line = (e == std::wstring::npos) ? w.substr(pos) : w.substr(pos, e - pos);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        size_t b = line.find_first_not_of(L" \t");
        if (b != std::wstring::npos && b > 0) line = line.substr(b);
        if (line.rfind(L"openmode=", 0) == 0) kind = (line.substr(9) == L"pyrun") ? 2 : ((line.substr(9) == L"run") ? 1 : 0);
        if (e == std::wstring::npos) break;
        pos = e + 1;
    }
    return kind;
}


// ---------------- 托盘小模式：开机自启只跑这个 ----------------
// 只干一件事：在托盘挂个图标，右键能开编辑器、能退出。占内存一两 MB。
static std::wstring SelfExe() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    return p;
}

static bool AutoRunOn() {
    HKEY k = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS)
        return false;
    wchar_t buf[MAX_PATH * 4] = L"";
    DWORD sz = sizeof(buf), type = 0;
    LONG r = RegQueryValueExW(k, L"PyEditTray", NULL, &type, (LPBYTE)buf, &sz);
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}

static void LaunchEditor(const std::wstring& dir) {
    std::wstring cmd = L"\"" + dir + L"\\PyEditor.exe\"";
    STARTUPINFOW si; ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
    PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof(pi));
    std::vector<wchar_t> b(cmd.begin(), cmd.end()); b.push_back(L'\0');
    if (CreateProcessW(NULL, b.data(), NULL, NULL, FALSE, 0, NULL, dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
}

// 托盘菜单里打开任意组件（库管理 / 设置）：先普通启动，被 UAC 的 740 挡住就退回 runas
// 返回 false 表示确实没启动起来（文件丢了或被拒绝到没法提示的程度）
static bool LaunchTool(const std::wstring& dir, const wchar_t* exeName) {
    std::wstring exe = dir + L"\\" + exeName;
    if (!PathFileExistsW(exe.c_str())) {
        std::wstring msg = std::wstring(L"找不到 ") + exeName + L"。\n\n请重新安装「Python 编辑器」，或者把这个文件放回安装目录。";
        MessageBoxW(NULL, msg.c_str(), L"Python 编辑器", MB_ICONERROR | MB_OK);
        return false;
    }
    STARTUPINFOW si; ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
    PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof(pi));
    std::wstring cmd = L"\"" + exe + L"\"";
    std::vector<wchar_t> b(cmd.begin(), cmd.end()); b.push_back(L'\0');
    if (CreateProcessW(NULL, b.data(), NULL, NULL, FALSE, 0, NULL, dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        return true;
    }
    DWORD err = GetLastError();
    SHELLEXECUTEINFOW sei; ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";
    sei.lpFile = exe.c_str();
    sei.lpDirectory = dir.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&sei)) {
        if (sei.hProcess) CloseHandle(sei.hProcess);
        return true;
    }
    DWORD err2 = GetLastError();
    if (err2 == ERROR_CANCELLED) return true;   // 用户自己点了“否”，不算错误
    wchar_t buf[360];
    swprintf_s(buf, L"打开 %ls 失败（错误码 %lu / %lu）。", exeName, err, err2);
    MessageBoxW(NULL, buf, L"Python 编辑器", MB_ICONERROR | MB_OK);
    return false;
}

static NOTIFYICONDATAW g_nid;
static std::wstring     g_trayDir;
static UINT             g_wmTaskbarCreated = 0;

static void TrayAdd() {
    Shell_NotifyIconW(NIM_ADD, &g_nid);
    // 不声明版本的话，Win10/11 上单击/双击的回调行为不一致，个别机器上还会吞掉单击
    g_nid.uVersion = 4;   // = NOTIFYICON_VERSION_4（mingw 老头文件里没有这个宏）
    Shell_NotifyIconW(NIM_SETVERSION, &g_nid);
}

// 命令行是控制台程序：必须交给 ShellExecute，系统才会给它分配真正的控制台窗口
static void LaunchShell(const std::wstring& dir) {
    std::wstring exe = dir + L"\\PyEditShell.exe";
    if (!PathFileExistsW(exe.c_str())) {
        MessageBoxW(NULL, L"安装目录里没有 PyEditShell.exe。\n\n重装一次安装包就能补上（个人文件不会丢）。",
                    L"Python 命令行", MB_OK | MB_ICONWARNING);
        return;
    }
    ShellExecuteW(NULL, L"open", exe.c_str(), NULL, dir.c_str(), SW_SHOWNORMAL);
}

static void TrayQuit(NOTIFYICONDATAW* nid) {
    Shell_NotifyIconW(NIM_DELETE, nid);
    PostQuitMessage(0);
}

static LRESULT CALLBACK TrayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    // 资源管理器重启（或崩溃后重启）会广播 TaskbarCreated：不重建图标的话，
    // 托盘里那颗豆包就永远消失了，用户只能以为程序坏了
    if (g_wmTaskbarCreated && m == g_wmTaskbarCreated) {
        TrayAdd();
        return 0;
    }
    switch (m) {
    case WM_CREATE: {
        g_trayDir = SelfDir();
        ZeroMemory(&g_nid, sizeof(g_nid));
        g_nid.cbSize = sizeof(g_nid);
        g_nid.hWnd = h;
        g_nid.uID = 1;
        g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        g_nid.uCallbackMessage = WM_APP + 1;
        g_nid.hIcon = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                        16, 16, LR_DEFAULTCOLOR);
        if (!g_nid.hIcon) g_nid.hIcon = LoadIconW(NULL, IDI_APPLICATION);
        lstrcpynW(g_nid.szTip, (L"Python 编辑器 " + VerW() + L"  ·  单击打开，右键更多").c_str(), 128);
        g_wmTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
        TrayAdd();
        SetTimer(h, 1, 30000, NULL);   // 自启被关掉就自己退，不留在后台
        return 0;
    }
    case WM_APP + 1:
        // 单击（不是双击）就直接开编辑器；双击的第二下会落进下面的节流里，不会开第二个窗口
        if (LOWORD(l) == WM_LBUTTONUP || LOWORD(l) == WM_LBUTTONDBLCLK) {
            static DWORD lastClick = 0;
            DWORD now = GetTickCount();
            if (now - lastClick > 700) { lastClick = now; LaunchEditor(g_trayDir); }
        }
        else if (LOWORD(l) == WM_RBUTTONUP || LOWORD(l) == WM_CONTEXTMENU) {
            POINT pt; GetCursorPos(&pt);
            HMENU mu = CreatePopupMenu();
            AppendMenuW(mu, MF_STRING, 1, L"打开 Python 编辑器");
            AppendMenuW(mu, MF_STRING, 5, L"Python 命令行");
            AppendMenuW(mu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(mu, MF_STRING, 3, L"库管理");
            AppendMenuW(mu, MF_STRING, 4, L"设置");
            AppendMenuW(mu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(mu, MF_STRING, 2, L"退出托盘");
            SetForegroundWindow(h);
            int cmd = (int)TrackPopupMenu(mu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, h, NULL);
            DestroyMenu(mu);
            if (cmd == 1) LaunchEditor(g_trayDir);
            else if (cmd == 5) LaunchShell(g_trayDir);
            else if (cmd == 3) LaunchTool(g_trayDir, L"PyLibMgr.exe");
            else if (cmd == 4) LaunchTool(g_trayDir, L"PySettings.exe");
            else if (cmd == 2) TrayQuit(&g_nid);
        }
        return 0;
    case WM_TIMER:
        if (!AutoRunOn()) TrayQuit(&g_nid);
        return 0;
    case WM_DESTROY:
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        KillTimer(h, 1);
        g_wmTaskbarCreated = 0;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static int RunTray(HINSTANCE hInst) {
    HANDLE once = CreateMutexW(NULL, TRUE, L"PyEditTrayMutex");
    if (once && GetLastError() == ERROR_ALREADY_EXISTS) return 0;   // 已经在托盘里了
    WNDCLASSW wc; ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = TrayProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"PyEditTrayWnd";
    RegisterClassW(&wc);
    // 不显示任何窗口，只在托盘挂图标（wine 对 HWND_MESSAGE 支持不稳，用 0 尺寸弹窗更保险）
    HWND h = CreateWindowExW(0, L"PyEditTrayWnd", L"PyEditTray", WS_POPUP,
                             0, 0, 0, 0, NULL, NULL, hInst, NULL);
    if (!h) return 0;
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

// 给「默认打开方式：Python 直跑」找本机解释器：注册表 → PATH（跳过商店占位）→ py.exe 启动器 → 安装目录内置
static std::wstring FindPythonForLaunch(const std::wstring& appDir, bool& usePyLauncher) {
    usePyLauncher = false;
    const wchar_t* roots[] = { L"SOFTWARE\\Python\\PythonCore", L"SOFTWARE\\WOW6432Node\\Python\\PythonCore" };
    HKEY bases[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    for (int b = 0; b < 2; b++) {
        for (int r = 0; r < 2; r++) {
            HKEY hk = NULL;
            if (RegOpenKeyExW(bases[b], roots[r], 0, KEY_READ, &hk) != ERROR_SUCCESS) continue;
            std::wstring best;
            wchar_t name[128];
            DWORD idx = 0;
            for (;;) {
                DWORD len = 128;
                if (RegEnumKeyExW(hk, idx++, name, &len, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
                if (name[0] >= L'3' && (best.empty() || wcscmp(name, best.c_str()) > 0)) best = name;
            }
            RegCloseKey(hk);
            if (best.empty()) continue;
            std::wstring key = std::wstring(roots[r]) + L"\\" + best + L"\\InstallPath";
            HKEY hk2 = NULL;
            if (RegOpenKeyExW(bases[b], key.c_str(), 0, KEY_READ, &hk2) != ERROR_SUCCESS) continue;
            wchar_t val[MAX_PATH * 2] = L"";
            DWORD sz = sizeof(val), type = 0;
            LONG rr = RegQueryValueExW(hk2, NULL, NULL, &type, (LPBYTE)val, &sz);
            RegCloseKey(hk2);
            if (rr == ERROR_SUCCESS && val[0]) {
                std::wstring dir = val;
                if (!dir.empty() && dir.back() != L'\\' && dir.back() != L'/') dir += L"\\";
                std::wstring exe = dir + L"python.exe";
                if (PathFileExistsW(exe.c_str())) return exe;
            }
        }
    }
    wchar_t buf[MAX_PATH * 2] = L"";
    if (SearchPathW(NULL, L"python.exe", NULL, MAX_PATH * 2, buf, NULL) > 0) {
        std::wstring p = buf;
        if (p.find(L"\\WindowsApps\\") == std::wstring::npos && PathFileExistsW(p.c_str())) return p;
    }
    if (SearchPathW(NULL, L"py.exe", NULL, MAX_PATH * 2, buf, NULL) > 0 && PathFileExistsW(buf)) {
        usePyLauncher = true;
        return std::wstring(buf);
    }
    std::wstring bundled = appDir + L"\\python\\python.exe";
    if (PathFileExistsW(bundled.c_str())) return bundled;
    return std::wstring();
}

static bool IsPybcHeader(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    char b[4] = {0};
    DWORD rd = 0;
    BOOL ok = ReadFile(h, b, 4, &rd, NULL);
    CloseHandle(h);
    return ok && rd == 4 && memcmp(b, "PYB2", 4) == 0;
}

// 不经编辑器：直接拉起系统 Python 跑这个 .py；如果是字节码二进制 .py，用一小段引导装载字节码执行
static bool LaunchPythonDirect(const std::wstring& target, const std::wstring& appDir) {
    bool usePy = false;
    std::wstring py = FindPythonForLaunch(appDir, usePy);
    if (py.empty()) return false;

    std::wstring cmd = L"\"" + py + L"\" ";
    if (usePy) cmd += L"-3 ";
    cmd += L"-X utf8 -u ";
    if (IsPybcHeader(target)) {
        const char* bcBoot = "import sys,marshal,importlib.util;d=open(sys.argv[1],'rb').read();n=int.from_bytes(d[8:12],'little');p=sys.argv[1];sys.argv=[p];g={'__name__':'__main__','__file__':p};c=marshal.loads(d[12:12+n]) if d[4:8]==importlib.util.MAGIC_NUMBER else compile(d[16+n:].decode('utf-8-sig'),p,'exec');exec(c,g)";
        std::wstring bw;
        for (const char* c = bcBoot; *c; c++) bw.push_back((wchar_t)(unsigned char)*c);
        cmd += L"-c \"" + bw + L"\" \"" + target + L"\"";
    } else {
        cmd += L"\"" + target + L"\"";
    }

    std::wstring wd = target;
    size_t slash = wd.find_last_of(L"\\/");
    if (slash != std::wstring::npos) wd = wd.substr(0, slash); else wd = appDir;

    STARTUPINFOW si; ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
    PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof(pi));
    std::vector<wchar_t> buf(cmd.begin(), cmd.end()); buf.push_back(L'\0');
    // 不加 CREATE_NO_WINDOW：控制台脚本会弹真正的 Python 黑窗，能正常 print / input()
    if (!CreateProcessW(NULL, buf.data(), NULL, NULL, FALSE,
                        CREATE_UNICODE_ENVIRONMENT, NULL, wd.c_str(), &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPWSTR cmdLine, int nShow) {
    (void)hPrev; (void)nShow;
    {
        std::wstring cl0 = cmdLine ? cmdLine : L"";
        if (cl0.find(L"--tray") != std::wstring::npos) return RunTray(hInstance);   // 参数里带 --tray 就走托盘模式
    }
    std::wstring dir = SelfDir();
    std::wstring exe = dir + L"\\PyEditor.exe";
    if (!PathFileExistsW(exe.c_str())) {
        MessageBoxW(NULL,
            L"找不到主程序 PyEditor.exe。\n\n"
            L"请重新安装「Python 编辑器」，或者把这个文件放回安装目录。",
            L"Python 编辑器", MB_ICONERROR | MB_OK);
        return 2;
    }

    // 只取第一个存在的文件参数，其余（--shot 之类）不拦，原样保留
    std::wstring cl = cmdLine ? cmdLine : L"";
    std::vector<std::wstring> args;
    {
        size_t i = 0;
        std::wstring cur; bool inQuote = false;
        for (; i < cl.size(); i++) {
            wchar_t c = cl[i];
            if (c == L'"') { inQuote = !inQuote; continue; }
            if (c == L' ' && !inQuote) {
                if (!cur.empty()) { args.push_back(cur); cur.clear(); }
                continue;
            }
            cur.push_back(c);
        }
        if (!cur.empty()) args.push_back(cur);
    }

    std::wstring target;
    for (size_t k = 0; k < args.size(); k++) {
        if (args[k].size() > 1 && args[k][0] == L'-') continue;   // 开关参数先跳过
        if (PathFileExistsW(args[k].c_str()) && !PathIsDirectoryW(args[k].c_str())) { target = args[k]; break; }
    }

    int openKind = ReadOpenModeKind();
    if (!target.empty() && openKind == 2 && LaunchPythonDirect(target, dir)) {
        // Python 已经直接拉起来了，启动器任务完成，立刻退出不驻留
        return 0;
    }

    std::wstring cmd = L"\"" + exe + L"\"";
    if (!target.empty()) {
        if (openKind == 1) cmd += L" --run";
        cmd += L" \"" + target + L"\"";
    } else {
        // 没带文件：把原参数原样转过去（比如 --shot），都没有就是普通启动
        for (size_t k = 0; k < args.size(); k++) cmd += L" \"" + args[k] + L"\"";
    }
#ifdef PYEL_DEBUG
    {
        FILE* f = _wfopen(L"C:\\PyEditLaunch.log", L"a");
        if (f) { fwprintf(f, L"cl=%ls\nargs=%zu target=%ls\ncmd=%ls\nrun=%d\n\n",
                          cl.c_str(), args.size(), target.c_str(), cmd.c_str(),
                          openKind); fclose(f); }
    }
#endif

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    // 工作目录固定成安装目录：脚本里的相对路径、日志目录都不会跑到别处
    if (CreateProcessW(NULL, buf.data(), NULL, NULL, FALSE, 0, NULL, dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return 0;
    }

    // 主程序是 requireAdministrator，普通权限直接 CreateProcess 会被 740 挡下来，
    // 这里退一步走 ShellExecuteEx，让系统自己弹 UAC 授权框。
    DWORD err = GetLastError();
    std::wstring params = cmd.substr(exe.size() + 2);   // 跳过包在 exe 外面的两个引号，不然参数会多一个引号变脏
    while (!params.empty() && params[0] == L' ') params.erase(0, 1);
    SHELLEXECUTEINFOW sei;
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";
    sei.lpFile = exe.c_str();
    sei.lpParameters = params.empty() ? NULL : params.c_str();
    sei.lpDirectory = dir.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&sei)) {
        if (sei.hProcess) CloseHandle(sei.hProcess);
        return 0;
    }
    DWORD err2 = GetLastError();
    if (err2 == ERROR_CANCELLED) return 0;   // 用户点了“否”，安静退出就行
    wchar_t msg[320];
    swprintf_s(msg, L"启动主程序失败（错误码 %lu / %lu）。", err, err2);
    MessageBoxW(NULL, msg, L"Python 编辑器", MB_ICONERROR | MB_OK);
    return 3;
}