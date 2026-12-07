// PyLibMgr.exe —— 库管理（独立组件，动态链接 libstdc++/libgcc）
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <shellapi.h>
#include <richedit.h>
#include <string>
#include <vector>
#include <cstdio>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

#include "version.h"
#define V_S(x) #x
#define V_W(x) L"" V_S(x)
#define APP_VER  V_W(VER_MAJOR) L"" "." V_W(VER_MINOR) L"" "." V_W(VER_PATCH)
#if VER_MAJOR == 0
#define APP_VER_TEXT APP_VER L"" " 测试版"
#else
#define APP_VER_TEXT APP_VER
#endif

#include "theme.h"
static COLORREF C_BG        = RGB(30, 32, 38);
static COLORREF C_PANEL     = RGB(44, 47, 56);
static COLORREF C_PANEL_HI  = RGB(56, 60, 71);
static COLORREF C_BORDER    = RGB(64, 68, 80);
static COLORREF C_TEXT      = RGB(220, 222, 228);
static COLORREF C_DIM       = RGB(140, 144, 155);
static COLORREF C_ACCENT    = RGB(74, 144, 226);
static COLORREF C_ACCENT_HI = RGB(96, 164, 240);
static COLORREF C_EDIT_BG   = RGB(36, 38, 46);

static void ApplyThemeColors() {
    int mode = theme::LoadMode();
    bool light = theme::EffectiveLight(mode);
    if (mode == THEME_CUSTOM) {
        COLORREF c = theme::LoadCustomColor();
        C_BG      = c;
        C_PANEL   = theme::Shade(c, light ? -10 : 14);
        C_PANEL_HI= theme::Shade(c, light ? -20 : 26);
        C_BORDER  = theme::Shade(c, light ? -34 : 40);
        C_EDIT_BG = theme::Shade(c, light ? 6 : 8);
        C_TEXT    = light ? RGB(28, 32, 40) : RGB(230, 232, 238);
        C_DIM     = light ? RGB(110, 118, 130) : RGB(150, 156, 168);
    } else if (light) {
        C_BG      = RGB(246, 247, 249);
        C_PANEL   = RGB(255, 255, 255);
        C_PANEL_HI= RGB(236, 239, 244);
        C_BORDER  = RGB(214, 219, 227);
        C_EDIT_BG = RGB(255, 255, 255);
        C_TEXT    = RGB(28, 32, 40);
        C_DIM     = RGB(116, 124, 138);
    } else {
        C_BG      = RGB(30, 32, 38);
        C_PANEL   = RGB(44, 47, 56);
        C_PANEL_HI= RGB(56, 60, 71);
        C_BORDER  = RGB(64, 68, 80);
        C_EDIT_BG = RGB(36, 38, 46);
        C_TEXT    = RGB(220, 222, 228);
        C_DIM     = RGB(140, 144, 155);
    }
}

#define ID_LIST     1001
#define ID_INPUT    1002
#define ID_INSTALL  1003
#define ID_REFRESH  1004
#define ID_TITLE    1005
#define ID_HINT     1006

#define WM_APP_TEXT (WM_APP + 1)
#define WM_APP_DONE (WM_APP + 2)

static HINSTANCE g_inst = NULL;
static HWND g_main = NULL, g_list = NULL, g_input = NULL, g_btnInstall = NULL,
            g_btnRefresh = NULL, g_title = NULL, g_hint = NULL;
static HBRUSH g_brBg = NULL, g_brEdit = NULL;
static HFONT g_fontUI = NULL, g_fontTitle = NULL, g_fontMono = NULL;
static std::wstring g_python;
static volatile LONG g_busy = 0;
static std::wstring g_cwd;

// ---------------- 基础工具 ----------------
static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int need = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    std::string s;
    s.resize(need);
    if (need) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], need, NULL, NULL);
    return s;
}

static std::wstring BytesToWideUtf8(const char* p, int n) {
    if (n <= 0) return std::wstring();
    int need = MultiByteToWideChar(CP_UTF8, 0, p, n, NULL, 0);
    std::wstring w;
    w.resize(need);
    if (need) MultiByteToWideChar(CP_UTF8, 0, p, n, &w[0], need);
    return w;
}

static std::wstring TrimW(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\r' || s[a] == L'\n' || s[a] == L'\t')) a++;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\r' || s[b - 1] == L'\n' || s[b - 1] == L'\t')) b--;
    return s.substr(a, b - a);
}

static std::wstring AppDirPath() {
    wchar_t exe[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, exe, MAX_PATH * 2);
    std::wstring p = exe;
    size_t pos = p.find_last_of(L'\\');
    if (pos != std::wstring::npos) p = p.substr(0, pos);
    return p;
}

static std::wstring PrefsPath() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring dir = std::wstring(lad) + L"\\PyEditor";
    SHCreateDirectoryExW(NULL, dir.c_str(), NULL);
    return dir + L"\\prefs.ini";
}

// ---------------- 找 Python ----------------
static bool CaptureCmd(const std::wstring& cmd, std::wstring& out) {
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;
    HANDLE hR = NULL, hW = NULL;
    if (!CreatePipe(&hR, &hW, &sa, 0)) return false;
    SetHandleInformation(hR, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hW;
    si.hStdError = hW;
    si.hStdInput = NULL;

    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::wstring mutableCmd = cmd;
    BOOL ok = CreateProcessW(NULL, &mutableCmd[0], NULL, NULL, TRUE,
                             CREATE_NO_WINDOW, NULL, g_cwd.empty() ? NULL : g_cwd.c_str(), &si, &pi);
    CloseHandle(hW);
    if (!ok) {
        CloseHandle(hR);
        return false;
    }
    std::string acc;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(hR, buf, sizeof(buf), &got, NULL) && got > 0)
        acc.append(buf, got);
    CloseHandle(hR);
    WaitForSingleObject(pi.hProcess, 20000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    out = BytesToWideUtf8(acc.data(), (int)acc.size());
    return true;
}

static bool FileExistsW(const std::wstring& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    return GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d) &&
           !(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
}

static std::wstring PythonFromRegistry() {
    static const wchar_t* roots[] = {
        L"Software\\Python\\PythonCore",
        L"Software\\Python\\PyLauncher",
    };
    for (int r = 0; r < 2; r++) {
        HKEY hk = NULL;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, roots[r], 0, KEY_READ, &hk) != ERROR_SUCCESS) continue;
        wchar_t ver[64];
        DWORD vi = 0, vsz = sizeof(ver);
        DWORD idx = 0;
        while (RegEnumKeyExW(hk, idx++, ver, &vsz, NULL, NULL, NULL, NULL) == ERROR_SUCCESS) {
            std::wstring sub = std::wstring(roots[r]) + L"\\" + ver + L"\\InstallPath";
            HKEY hk2 = NULL;
            if (RegOpenKeyExW(HKEY_CURRENT_USER, sub.c_str(), 0, KEY_READ, &hk2) == ERROR_SUCCESS) {
                wchar_t val[MAX_PATH * 2];
                DWORD sz = sizeof(val), type = 0;
                if (RegQueryValueExW(hk2, L"ExecutablePath", NULL, &type, (LPBYTE)val, &sz) == ERROR_SUCCESS &&
                    type == REG_SZ && val[0] && FileExistsW(val)) {
                    RegCloseKey(hk2);
                    RegCloseKey(hk);
                    return val;
                }
                sz = sizeof(val);
                if (RegQueryValueExW(hk2, NULL, NULL, &type, (LPBYTE)val, &sz) == ERROR_SUCCESS &&
                    type == REG_SZ) {
                    std::wstring d = val;
                    if (!d.empty() && d.back() != L'\\') d += L"\\";
                    std::wstring exe = d + L"python.exe";
                    if (FileExistsW(exe)) {
                        RegCloseKey(hk2);
                        RegCloseKey(hk);
                        return exe;
                    }
                }
                RegCloseKey(hk2);
            }
            vsz = sizeof(ver);
        }
        RegCloseKey(hk);
    }
    // HKEY_LOCAL_MACHINE
    for (int r = 0; r < 1; r++) {
        HKEY hk = NULL;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Python\\PythonCore", 0, KEY_READ, &hk) != ERROR_SUCCESS) continue;
        wchar_t ver[64];
        DWORD vi = 0, vsz = sizeof(ver);
        DWORD idx = 0;
        while (RegEnumKeyExW(hk, idx++, ver, &vsz, NULL, NULL, NULL, NULL) == ERROR_SUCCESS) {
            std::wstring sub = L"Software\\Python\\PythonCore\\" + std::wstring(ver) + L"\\InstallPath";
            HKEY hk2 = NULL;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, sub.c_str(), 0, KEY_READ, &hk2) == ERROR_SUCCESS) {
                wchar_t val[MAX_PATH * 2];
                DWORD sz = sizeof(val), type = 0;
                if (RegQueryValueExW(hk2, L"ExecutablePath", NULL, &type, (LPBYTE)val, &sz) == ERROR_SUCCESS &&
                    type == REG_SZ && val[0] && FileExistsW(val)) {
                    RegCloseKey(hk2);
                    RegCloseKey(hk);
                    return val;
                }
                RegCloseKey(hk2);
            }
            vsz = sizeof(ver);
        }
        RegCloseKey(hk);
    }
    return std::wstring();
}

static std::wstring FindPython() {
    std::wstring p = PythonFromRegistry();
    if (!p.empty()) return p;

    wchar_t buf[MAX_PATH * 2];
    DWORD n = SearchPathW(NULL, L"python.exe", NULL, MAX_PATH * 2, buf, NULL);
    if (n > 0) return buf;
    n = SearchPathW(NULL, L"python3.exe", NULL, MAX_PATH * 2, buf, NULL);
    if (n > 0) return buf;

    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    for (int v = 313; v >= 37; v--) {
        std::wstring exe = std::wstring(lad) + L"\\Programs\\Python\\Python" + std::to_wstring(v) + L"\\python.exe";
        if (FileExistsW(exe)) return exe;
    }
    for (int v = 313; v >= 37; v--) {
        std::wstring exe = std::wstring(L"C:\\Python") + std::to_wstring(v) + L"\\python.exe";
        if (FileExistsW(exe)) return exe;
    }

    std::wstring out;
    if (CaptureCmd(L"py -3 -c \"import sys;print(sys.executable)\"", out)) {
        std::wstring t = TrimW(out);
        size_t nl = t.find(L'\n');
        if (nl != std::wstring::npos) t = TrimW(t.substr(0, nl));
        if (FileExistsW(t)) return t;
    }
    return std::wstring();
}

// ---------------- 界面 ----------------
static HFONT MakeFont(int pt, int weight, const wchar_t* face) {
    HDC dc = GetDC(NULL);
    int h = -MulDiv(pt, GetDeviceCaps(dc, LOGPIXELSY), 72);
    ReleaseDC(NULL, dc);
    return CreateFontW(h, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, face);
}

static void AppendText(const std::wstring& s) {
    if (!g_list) return;
    int len = (int)SendMessageW(g_list, WM_GETTEXTLENGTH, 0, 0);
    if (len > 300000) {
        SetWindowTextW(g_list, L"");
        len = 0;
    }
    SendMessageW(g_list, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    std::wstring t = s;
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i] == L'\n' && (i == 0 || t[i - 1] != L'\r')) t.insert(i++, L"\r");
    }
    SendMessageW(g_list, EM_REPLACESEL, FALSE, (LPARAM)t.c_str());
    SendMessageW(g_list, EM_SCROLLCARET, 0, 0);
}

static void ApplyEditTheme(HWND h) {
    SendMessageW(h, EM_SETBKGNDCOLOR, 0, C_EDIT_BG);
    CHARFORMAT2W cf;
    ZeroMemory(&cf, sizeof(cf));
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
    cf.crTextColor = C_TEXT;
    cf.yHeight = 200;
    wcscpy_s(cf.szFaceName, L"Consolas");
    SendMessageW(h, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    // 空文档上 SCF_ALL 不写默认格式，后续追加的文本会变成黑字（深色主题下等于看不见）
    CHARRANGE zero;
    zero.cpMin = 0;
    zero.cpMax = 0;
    SendMessageW(h, EM_EXSETSEL, 0, (LPARAM)&zero);
    SendMessageW(h, EM_SETCHARFORMAT, SCF_SELECTION | SCF_DEFAULT, (LPARAM)&cf);
}

static void DrawButton(DRAWITEMSTRUCT* dis) {
    bool primary = (dis->CtlID == ID_INSTALL);
    bool hover = (dis->itemState & ODS_SELECTED) != 0;
    COLORREF fill = primary ? (hover ? C_ACCENT_HI : C_ACCENT) : (hover ? C_PANEL_HI : C_PANEL);
    COLORREF border = primary ? fill : C_BORDER;
    COLORREF text = primary ? RGB(255, 255, 255) : C_TEXT;

    HBRUSH b = CreateSolidBrush(fill);
    HRGN rgn = CreateRoundRectRgn(0, 0, dis->rcItem.right + 1, dis->rcItem.bottom + 1, 8, 8);
    SelectClipRgn(dis->hDC, rgn);
    FillRect(dis->hDC, &dis->rcItem, b);
    DeleteObject(b);
    SelectClipRgn(dis->hDC, NULL);
    DeleteObject(rgn);

    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ op = SelectObject(dis->hDC, pen);
    HGDIOBJ ob = SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
    RoundRect(dis->hDC, 0, 0, dis->rcItem.right, dis->rcItem.bottom, 8, 8);
    SelectObject(dis->hDC, ob);
    SelectObject(dis->hDC, op);
    DeleteObject(pen);

    wchar_t label[64];
    GetWindowTextW(dis->hwndItem, label, 64);
    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC, text);
    SelectObject(dis->hDC, g_fontUI);
    RECT rc = dis->rcItem;
    DrawTextW(dis->hDC, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

// ---------------- 后台任务 ----------------
static void PostText(const std::wstring& s) {
    PostMessageW(g_main, WM_APP_TEXT, 0, (LPARAM)new std::wstring(s));
}

static DWORD WINAPI WorkerProc(LPVOID param) {
    int mode = (int)(INT_PTR)param;   // 1 = 刷新列表, 2 = 安装
    std::wstring out;
    if (g_python.empty()) {
        PostText(L"未检测到 Python。\r\n请先安装 Python 3，再回来刷新列表。\r\n");
        PostMessageW(g_main, WM_APP_DONE, 0, 0);
        return 0;
    }
    std::wstring cmd;
    if (mode == 2) cmd = L"\"" + g_python + L"\" -m pip install " + (L"") + L"";
    else cmd = L"\"" + g_python + L"\" -m pip list --disable-pip-version-check";
    std::wstring res;
    if (!CaptureCmd(cmd, res)) res = L"命令执行失败。\r\n";
    PostText(res);
    PostMessageW(g_main, WM_APP_DONE, (mode == 2) ? 1 : 0, 0);
    return 0;
}

static std::wstring g_pendingPkg;

static DWORD WINAPI InstallProc(LPVOID) {
    std::wstring out;
    if (g_python.empty()) {
        PostText(L"未检测到 Python，无法安装。\r\n");
        PostMessageW(g_main, WM_APP_DONE, 0, 0);
        return 0;
    }
    std::wstring cmd = L"\"" + g_python + L"\" -m pip install " + g_pendingPkg + L" --disable-pip-version-check";
    PostText(L"\r\n> pip install " + g_pendingPkg + L"\r\n");
    std::wstring res;
    if (!CaptureCmd(cmd, res)) res = L"命令执行失败。\r\n";
    PostText(res);
    PostMessageW(g_main, WM_APP_DONE, 1, 0);
    return 0;
}

static void DoRefresh() {
    if (InterlockedExchange(&g_busy, 1) != 0) return;
    SetWindowTextW(g_list, L"正在读取已安装的库…\r\n");
    CreateThread(NULL, 0, WorkerProc, (LPVOID)(INT_PTR)1, 0, NULL);
}

static void DoInstall() {
    if (InterlockedCompareExchange(&g_busy, 0, 0) != 0) {
        MessageBoxW(g_main, L"上一个操作还没结束，稍等一下。", L"忙", MB_ICONINFORMATION);
        return;
    }
    wchar_t buf[128] = L"";
    GetWindowTextW(g_input, buf, 128);
    std::wstring s = TrimW(buf);
    if (s.empty()) {
        MessageBoxW(g_main, L"先在输入框里填库名，例如 requests。", L"提示", MB_ICONINFORMATION);
        SetFocus(g_input);
        return;
    }
    for (size_t i = 0; i < s.size(); i++) {
        wchar_t c = s[i];
        bool ok = (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
                  c == L'-' || c == L'_' || c == L'.' || c == L'=' || c == L'[' || c == L']' || c == L'<' || c == L'>';
        if (!ok) {
            MessageBoxW(g_main, L"库名只能包含字母、数字和 - _ . = 这些符号。", L"库名不合法", MB_ICONWARNING);
            return;
        }
    }
    std::wstring ask = L"是否安装库：\n\n    " + s + L"\n\n将通过 pip 自动下载安装，需要联网。";
    if (MessageBoxW(g_main, ask.c_str(), L"确认安装", MB_YESNO | MB_ICONQUESTION) != IDYES) return;

    if (InterlockedExchange(&g_busy, 1) != 0) return;
    g_pendingPkg = s;
    CreateThread(NULL, 0, InstallProc, NULL, 0, NULL);
}

// ---------------- 窗口过程 ----------------
static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_brBg = CreateSolidBrush(C_BG);
        g_brEdit = CreateSolidBrush(C_EDIT_BG);
        g_fontUI = MakeFont(10, FW_NORMAL, L"Microsoft YaHei UI");
        g_fontTitle = MakeFont(15, FW_SEMIBOLD, L"Microsoft YaHei UI");
        g_fontMono = MakeFont(10, FW_NORMAL, L"Consolas");

        g_title = CreateWindowExW(0, L"STATIC", L"库管理 · pip", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                  0, 0, 10, 10, hWnd, (HMENU)ID_TITLE, g_inst, NULL);
        SendMessageW(g_title, WM_SETFONT, (WPARAM)g_fontTitle, TRUE);

        g_hint = CreateWindowExW(0, L"STATIC", L"下面是当前 Python 里已装的库", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                 0, 0, 10, 10, hWnd, (HMENU)ID_HINT, g_inst, NULL);
        SendMessageW(g_hint, WM_SETFONT, (WPARAM)g_fontUI, TRUE);

        g_list = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
                                 WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
                                 0, 0, 10, 10, hWnd, (HMENU)ID_LIST, g_inst, NULL);
        SendMessageW(g_list, WM_SETFONT, (WPARAM)g_fontMono, TRUE);
        ApplyEditTheme(g_list);

        g_input = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                  0, 0, 10, 10, hWnd, (HMENU)ID_INPUT, g_inst, NULL);
        SendMessageW(g_input, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        SendMessageW(g_input, EM_SETCUEBANNER, TRUE, (LPARAM)L"要安装的库名，例如 requests");

        g_btnInstall = CreateWindowExW(0, L"BUTTON", L"安装", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                       0, 0, 10, 10, hWnd, (HMENU)ID_INSTALL, g_inst, NULL);
        g_btnRefresh = CreateWindowExW(0, L"BUTTON", L"刷新列表", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                       0, 0, 10, 10, hWnd, (HMENU)ID_REFRESH, g_inst, NULL);

        g_python = FindPython();
        return 0;
    }
    case WM_SIZE: {
        RECT rc;
        GetClientRect(hWnd, &rc);
        int W = rc.right, H = rc.bottom;
        int pad = 18;
        MoveWindow(g_title, pad, 14, W - pad * 2, 30, TRUE);
        MoveWindow(g_hint, pad, 48, W - pad * 2, 20, TRUE);
        int bottomRow = H - 18 - 34;
        int listTop = 74;
        int listH = bottomRow - 10 - listTop;
        if (listH < 80) listH = 80;
        MoveWindow(g_list, pad, listTop, W - pad * 2, listH, TRUE);
        int btnW = 100, gap = 8;
        int inputW = W - pad * 2 - btnW * 2 - gap * 2;
        if (inputW < 120) inputW = 120;
        MoveWindow(g_input, pad, bottomRow, inputW, 34, TRUE);
        MoveWindow(g_btnInstall, pad + inputW + gap, bottomRow, btnW, 34, TRUE);
        MoveWindow(g_btnRefresh, pad + inputW + gap + btnW + gap, bottomRow, btnW, 34, TRUE);
        return 0;
    }
    case WM_ERASEBKGND: {
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brBg);
        return 1;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        HWND h = (HWND)lParam;
        SetBkMode(dc, TRANSPARENT);
        SetBkColor(dc, C_BG);
        SetTextColor(dc, (GetDlgCtrlID(h) == ID_TITLE) ? C_TEXT : C_DIM);
        return (LRESULT)g_brBg;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT_BG);
        return (LRESULT)g_brEdit;
    }
    case WM_DRAWITEM:
        DrawButton((DRAWITEMSTRUCT*)lParam);
        return TRUE;
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == ID_INSTALL) DoInstall();
        else if (id == ID_REFRESH) {
            if (InterlockedCompareExchange(&g_busy, 0, 0) == 0) { g_python = FindPython(); DoRefresh(); }
        }
        return 0;
    }
    case WM_APP_TEXT: {
        std::wstring* s = (std::wstring*)lParam;
        if (s) { AppendText(*s); delete s; }
        return 0;
    }
    case WM_APP_DONE: {
        InterlockedExchange(&g_busy, 0);
        g_python = FindPython();
        if (wParam == 1) {
            // 安装完成：清空输入，重新拉列表
            SetWindowTextW(g_input, L"");
            DoRefresh();
        }
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* m = (MINMAXINFO*)lParam;
        m->ptMinTrackSize.x = 520;
        m->ptMinTrackSize.y = 380;
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPWSTR cmdLine, int nShow) {
    (void)hPrev;
    (void)cmdLine;
    g_inst = hInstance;
    SetErrorMode(SEM_NOGPFAULTERRORBOX);

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    HMODULE rich = LoadLibraryW(L"Msftedit.dll");
    (void)rich;

    g_cwd = AppDirPath();
    ApplyThemeColors();

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"PyLibMgrWnd";
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);

    g_main = CreateWindowExW(0, L"PyLibMgrWnd", (L"库管理 — Python 编辑器 " + std::wstring(APP_VER_TEXT)).c_str(),
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                             720, 540, NULL, NULL, hInstance, NULL);
    if (!g_main) return 0;
    ShowWindow(g_main, nShow);
    UpdateWindow(g_main);
    DoRefresh();

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
