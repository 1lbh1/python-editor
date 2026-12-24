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
#include <urlmon.h>
#include <winhttp.h>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

#include "version.h"
#define V_S(x) #x
#define V_W(x) L"" V_S(x)
#if VER_REV > 0
#define APP_VER  V_W(VER_MAJOR) L"" "." V_W(VER_MINOR) L"" "." V_W(VER_PATCH) L"" "." V_W(VER_REV)
#else
#define APP_VER  V_W(VER_MAJOR) L"" "." V_W(VER_MINOR) L"" "." V_W(VER_PATCH)
#endif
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
#define ID_SEARCH   1011   // 列表上方的搜索框
#define ID_FEEDBACK 1012   // 反馈：打开提交页
#define ID_LOG      1007
#define ID_UPDATE   1008   // 检查更新：拉起 Updater.exe
#define ID_DONE     1010   // 安装完成面板上的「确定」

#define WM_APP_TEXT (WM_APP + 1)
#define WM_APP_DONE (WM_APP + 2)

static HINSTANCE g_inst = NULL;
static HWND g_main = NULL, g_list = NULL, g_input = NULL, g_btnInstall = NULL,
            g_btnRefresh = NULL, g_title = NULL, g_hint = NULL, g_log = NULL;

// 仓库「库」目录里的清单
struct CatItem {
    std::wstring name;      // 包名
    std::wstring ver;       // 版本
    std::wstring file;      // 仓库里自带的 wheel 相对路径（空=仓库不带，走 pip 下载）
    long long size = 0;
};
static std::vector<CatItem> g_cat;
static bool g_catReady = false;
static std::wstring g_catErr;
static std::vector<std::wstring> g_installed;   // 本机已装（小写）
static int g_selected = -1;
static HBRUSH g_brBg = NULL, g_brEdit = NULL;
static HFONT g_fontUI = NULL, g_fontTitle = NULL, g_fontMono = NULL;
static std::wstring g_python;
static volatile LONG g_busy = 0;

// 后台线程句柄立刻释放；启动失败时把忙标志解开，免得按钮永远按不动
static bool RunLibThread(LPTHREAD_START_ROUTINE fn, LPVOID arg) {
    HANDLE h = CreateThread(NULL, 0, fn, arg, 0, NULL);
    if (!h) { InterlockedExchange(&g_busy, 0); return false; }
    CloseHandle(h);
    return true;
}
static std::wstring g_cwd;
static HWND g_hovBtn = NULL;
static HWND g_search = NULL;      // 搜索框
static int  g_hovRow = -1;        // 列表里鼠标停在哪一行
static std::wstring g_flt;        // 当前过滤词（小写）
static std::wstring g_themeSig;
static HWND g_btnUpdate = NULL;
static HWND g_btnDone = NULL;          // 安装完成面板上唯一的「确定」

// 安装遮罩：0 没有 / 1 安装中 / 2 成功 / 3 失败
static int g_ovMode = 0;
static std::wstring g_ovPkg;
static int g_ovPct = 0;
static volatile LONG g_catForce = 0;   // 「刷新列表」按下的那一次：忽略缓存，真扫

static int g_dpiX = 96;
static int S(int v) { return MulDiv(v, g_dpiX, 96); }
static void BeginOverlay(const std::wstring& pkg);
static void LayoutOverlay(HWND h);
static void DrawOverlay(HDC dc, HWND h);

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
    if (!g_log) return;
    int len = (int)SendMessageW(g_log, WM_GETTEXTLENGTH, 0, 0);
    if (len > 300000) {
        SetWindowTextW(g_log, L"");
        len = 0;
    }
    SendMessageW(g_log, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    std::wstring t = s;
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i] == L'\n' && (i == 0 || t[i - 1] != L'\r')) t.insert(i++, L"\r");
    }
    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)t.c_str());
    SendMessageW(g_log, EM_SCROLLCARET, 0, 0);
}

static LRESULT CALLBACK HoverProc(HWND h, UINT m, WPARAM w, LPARAM l, DWORD_PTR) {
    switch (m) {
    case WM_MOUSEMOVE:
        if (g_hovBtn != h) {
            HWND old = g_hovBtn;
            g_hovBtn = h;
            if (old && IsWindow(old)) InvalidateRect(old, NULL, TRUE);
            InvalidateRect(h, NULL, TRUE);
        }
        {
            TRACKMOUSEEVENT t; ZeroMemory(&t, sizeof(t));
            t.cbSize = sizeof(t); t.dwFlags = TME_LEAVE; t.hwndTrack = h;
            TrackMouseEvent(&t);
        }
        break;
    case WM_MOUSELEAVE:
        if (g_hovBtn == h) { g_hovBtn = NULL; InvalidateRect(h, NULL, TRUE); }
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(h, NULL, TRUE);
        break;
    case WM_NCDESTROY:
        if (g_hovBtn == h) g_hovBtn = NULL;
        break;
    }
    return DefSubclassProc(h, m, w, l);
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
    bool primary = (dis->CtlID == ID_INSTALL || dis->CtlID == ID_DONE);
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool hover = (g_hovBtn == dis->hwndItem) || pressed;
    COLORREF fill = primary ? (hover ? C_ACCENT_HI : C_ACCENT) : (hover ? C_PANEL_HI : C_PANEL);
    COLORREF border = primary ? fill : C_BORDER;
    COLORREF text = primary ? RGB(255, 255, 255) : C_TEXT;

    int rad = theme::LoadRound() ? 8 : 0;
    // 圆角之外的四角先铺成窗口底色。以前这里没铺，露出的是子窗口系统白底，
    // 黑主题下每颗按钮都镶四块白角。
    {
        HBRUSH wb = CreateSolidBrush(C_BG);
        FillRect(dis->hDC, &dis->rcItem, wb);
        DeleteObject(wb);
    }

    HBRUSH b = CreateSolidBrush(fill);
    HRGN rgn = CreateRoundRectRgn(0, 0, dis->rcItem.right + 1, dis->rcItem.bottom + 1, rad, rad);
    SelectClipRgn(dis->hDC, rgn);
    FillRect(dis->hDC, &dis->rcItem, b);
    DeleteObject(b);
    SelectClipRgn(dis->hDC, NULL);
    DeleteObject(rgn);

    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ op = SelectObject(dis->hDC, pen);
    HGDIOBJ ob = SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
    RoundRect(dis->hDC, 0, 0, dis->rcItem.right, dis->rcItem.bottom, rad, rad);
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

// ---------------- 列表行自绘 ----------------
// 以前是 LISTBOX 里一行等宽字：包名、版本、来源全挤在一起，还带一圈系统白边。
// 现在每行是一张卡片：左边包名，右边版本和来源标签，选中整行填强调色。
static int LibRowH() { return S(46); }

static void DrawLibRow(const DRAWITEMSTRUCT* dis) {
    if ((int)dis->itemID < 0) return;
    int dataIdx = (int)SendMessageW(g_list, LB_GETITEMDATA, dis->itemID, 0);
    bool sel = (dis->itemState & ODS_SELECTED) != 0;
    bool hot = (g_hovRow == (int)dis->itemID);
    RECT r = dis->rcItem;

    // 统一底色 + 圆角高亮：原来一行深一行浅的斑马纹，配深色主题看久了发花
    HBRUSH bb0 = CreateSolidBrush(C_BG);
    FillRect(dis->hDC, &r, bb0);
    DeleteObject(bb0);
    if (sel || hot) {
        RECT hr = r;
        InflateRect(&hr, -S(6), -S(3));
        HBRUSH hb = CreateSolidBrush(sel ? C_ACCENT : C_PANEL);
        HRGN rr = CreateRoundRectRgn(hr.left, hr.top, hr.right + 1, hr.bottom + 1, S(10), S(10));
        SelectClipRgn(dis->hDC, rr);
        FillRect(dis->hDC, &hr, hb);
        SelectClipRgn(dis->hDC, NULL);
        DeleteObject(rr);
        DeleteObject(hb);
        if (sel) {   // 左边一条亮线，选中更明确
            RECT bar = hr;
            bar.right = bar.left + S(3);
            HBRUSH bbar = CreateSolidBrush(RGB(255, 255, 255));
            FillRect(dis->hDC, &bar, bbar);
            DeleteObject(bbar);
        }
    }

    std::wstring name, ver, tag;
    bool repo = false;
    double mb = 0;
    if (dataIdx >= 0 && dataIdx < (int)g_cat.size()) {
        const CatItem& it = g_cat[dataIdx];
        name = it.name;
        ver = it.ver;
        repo = !it.file.empty();
        mb = it.size / 1048576.0;
    }
    if (repo) {
        wchar_t t[64];
        swprintf_s(t, L"仓库自带 · %.1f MB", mb);
        tag = t;
    } else {
        tag = L"联网 pip";
    }

    SetBkMode(dis->hDC, TRANSPARENT);
    // 包名
    RECT rn = r;
    rn.left += S(16);
    rn.right -= S(210);
    SelectObject(dis->hDC, g_fontUI);
    SetTextColor(dis->hDC, sel ? RGB(255, 255, 255) : C_TEXT);
    DrawTextW(dis->hDC, name.c_str(), -1, &rn, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    // 版本号（包名右边一小段，浅色）
    if (!ver.empty()) {
        RECT rv = r;
        rv.left = rn.right + S(4);
        rv.right = r.right - S(120);
        SetTextColor(dis->hDC, sel ? RGB(230, 238, 255) : C_DIM);
        DrawTextW(dis->hDC, (L"v" + ver).c_str(), -1, &rv, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    // 右侧来源标签：小圆角块
    {
        RECT rt = r;
        rt.right -= S(14);
        rt.left = rt.right - S(120);
        int th = S(22);
        rt.top = (r.top + r.bottom) / 2 - th / 2;
        rt.bottom = rt.top + th;
        COLORREF tb = sel ? RGB(255, 255, 255) : (repo ? C_ACCENT : C_PANEL_HI);
        COLORREF tt = sel ? C_ACCENT : (repo ? RGB(255, 255, 255) : C_TEXT);
        HRGN rg = CreateRoundRectRgn(rt.left, rt.top, rt.right + 1, rt.bottom + 1, S(11), S(11));
        HBRUSH bb = CreateSolidBrush(tb);
        HGDIOBJ oc = SelectObject(dis->hDC, rg);
        FillRect(dis->hDC, &rt, bb);
        SelectObject(dis->hDC, oc);
        DeleteObject(bb);
        DeleteObject(rg);
        SetTextColor(dis->hDC, tt);
        SelectObject(dis->hDC, g_fontMono);
        DrawTextW(dis->hDC, tag.c_str(), -1, &rt, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    // 行底一条淡分隔线
    HPEN pen = CreatePen(PS_SOLID, 1, sel ? C_ACCENT : C_BORDER);
    HGDIOBJ op = SelectObject(dis->hDC, pen);
    MoveToEx(dis->hDC, r.left + S(8), r.bottom - 1, NULL);
    LineTo(dis->hDC, r.right - S(8), r.bottom - 1);
    SelectObject(dis->hDC, op);
    DeleteObject(pen);
}

static LRESULT CALLBACK ListSubProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_MOUSEMOVE) {
        LRESULT pos = SendMessageW(h, LB_ITEMFROMPOINT, 0, l);
        int idx = (int)LOWORD(pos);
        if (HIWORD(pos)) idx = -1;
        if (idx != g_hovRow) { g_hovRow = idx; InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT t;
        ZeroMemory(&t, sizeof(t));
        t.cbSize = sizeof(t);
        t.dwFlags = TME_LEAVE;
        t.hwndTrack = h;
        TrackMouseEvent(&t);
    } else if (m == WM_MOUSELEAVE) {
        if (g_hovRow != -1) { g_hovRow = -1; InvalidateRect(h, NULL, FALSE); }
    }
    return DefSubclassProc(h, m, w, l);
}

// ---------------- 后台任务 ----------------
static void PostText(const std::wstring& s) {
    HWND m = g_main;
    if (!m || !IsWindow(m)) return;
    std::wstring* heap = new std::wstring(s);
    if (!PostMessageW(m, WM_APP_TEXT, 0, (LPARAM)heap)) delete heap;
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
    if (!RunLibThread(WorkerProc, (LPVOID)(INT_PTR)1)) SetWindowTextW(g_list, L"任务线程启动失败，请再点一次刷新。");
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
    BeginOverlay(s);
    RunLibThread(InstallProc, NULL);
}


// ---------------- 仓库「库」目录 ----------------
// 清单放在仓库根目录的 libs.json（跟 库/index.json 同一份内容，取个纯英文路径好下载）
static const wchar_t* kCatJsonUrl = L"https://raw.githubusercontent.com/1lbh1/python-editor/main/libs.json";
static const wchar_t* kCatBase    = L"https://raw.githubusercontent.com/1lbh1/python-editor/main/";
#define WM_APP_CAT (WM_APP + 3)

// 先用 WinHTTP 下（带超时，不会像 urlmon 那样卡死），失败再退回 urlmon
static bool HttpGetToFile(const std::wstring& url, const std::wstring& path) {
    URL_COMPONENTS uc;
    ZeroMemory(&uc, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256] = L"", urlPath[2048] = L"";
    uc.lpszHostName = host;   uc.dwHostNameLength = 255;
    uc.lpszUrlPath = urlPath; uc.dwUrlPathLength = 2047;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) return false;

    HINTERNET ses = WinHttpOpen(L"PyEdit/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) return false;
    WinHttpSetTimeouts(ses, 10000, 10000, 15000, 15000);
    bool ok = false;
    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    if (con) {
        DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        HINTERNET req = WinHttpOpenRequest(con, L"GET", urlPath, NULL, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (req) {
            if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, NULL, 0, 0, 0) &&
                WinHttpReceiveResponse(req, NULL)) {
                DeleteFileW(path.c_str());
                HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                       FILE_ATTRIBUTE_NORMAL, NULL);
                if (f != INVALID_HANDLE_VALUE) {
                    char buf[16384];
                    DWORD n = 0;
                    while (WinHttpReadData(req, buf, sizeof(buf), &n) && n > 0) {
                        DWORD w = 0;
                        if (!WriteFile(f, buf, n, &w, NULL)) break;
                    }
                    CloseHandle(f);
                    ok = FileExistsW(path);
                }
            }
            WinHttpCloseHandle(req);
        }
        WinHttpCloseHandle(con);
    }
    WinHttpCloseHandle(ses);
    return ok;
}

static bool DownloadToFile(const std::wstring& url, const std::wstring& path) {
    DeleteFileW(path.c_str());
    if (HttpGetToFile(url, path)) return true;
    HRESULT hr = URLDownloadToFileW(NULL, url.c_str(), path.c_str(), 0, NULL);
    return SUCCEEDED(hr) && FileExistsW(path);
}

// 中文路径要转成 %E5%BA%93 这种形式，否则 URL 打不开
static std::wstring UrlEncodePath(const std::wstring& s) {
    static const wchar_t* hex = L"0123456789ABCDEF";
    std::wstring out;
    std::string u8 = WideToUtf8(s);
    for (size_t i = 0; i < u8.size(); i++) {
        unsigned char c = (unsigned char)u8[i];
        bool safe = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                    c == '/' || c == '.' || c == '-' || c == '_' || c == '~';
        if (safe) out.push_back((wchar_t)c);
        else {
            out.push_back(L'%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

static std::wstring JsonStr(const std::string& js, size_t from, const char* key, bool* found) {
    *found = false;
    std::string pat = std::string("\"") + key + "\":\"";
    size_t p = js.find(pat, from);
    if (p == std::string::npos) return L"";
    p += pat.size();
    size_t e = js.find('"', p);
    if (e == std::string::npos) return L"";
    *found = true;
    return BytesToWideUtf8(js.data() + p, (int)(e - p));
}

static void ParseCatalog(const std::string& js) {
    g_cat.clear();
    size_t pos = 0;
    while (true) {
        size_t p = js.find("\"name\":\"", pos);
        if (p == std::string::npos) break;
        size_t objEnd = js.find('}', p);
        if (objEnd == std::string::npos) break;
        std::string obj = js.substr(p, objEnd - p);
        bool f1 = false, f2 = false, f3 = false;
        CatItem it;
        it.name = JsonStr(obj, 0, "name", &f1);
        it.ver  = JsonStr(obj, 0, "ver", &f2);
        it.file = JsonStr(obj, 0, "file", &f3);
        size_t sp = obj.find("\"size\":");
        if (sp != std::string::npos) {
            it.size = _atoi64(obj.c_str() + sp + 7);
        }
        if (!it.name.empty()) g_cat.push_back(it);
        pos = objEnd + 1;
    }
}

// ---------------- 扫描缓存 ----------------
// 每次开窗口都跑一遍 pip list，冷启动要好几秒（起 Python + 扫 site-packages），
// 用户看到的就是「一直在扫描，扫描不完」。改成落盘缓存：下次先读缓存秒开，
// 只有缓存过期、手动点「刷新列表」、或者刚装完库，才真去问 pip。
static std::wstring CacheDir() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring d = std::wstring(lad) + L"\\PyEditor";
    SHCreateDirectoryExW(NULL, d.c_str(), NULL);
    return d;
}
static std::wstring InstalledCachePath() { return CacheDir() + L"\\libs.cache"; }
static std::wstring CatCachePath()       { return CacheDir() + L"\\libcat.json"; }

// 缓存过期就当没有：不返回过期内容，宁可老实扫一次
static bool ReadCacheText(const std::wstring& path, std::string& out, long long maxAgeSec) {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    ZeroMemory(&fa, sizeof(fa));
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) return false;
    ULARGE_INTEGER m, n;
    m.LowPart = fa.ftLastWriteTime.dwLowDateTime; m.HighPart = fa.ftLastWriteTime.dwHighDateTime;
    FILETIME now; GetSystemTimeAsFileTime(&now);
    n.LowPart = now.dwLowDateTime; n.HighPart = now.dwHighDateTime;
    if (n.QuadPart > m.QuadPart &&
        (n.QuadPart - m.QuadPart) / 10000000ULL > (unsigned long long)maxAgeSec) return false;

    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD sz = GetFileSize(h, NULL), got = 0;
    if (sz == 0 || sz > 4u * 1024 * 1024) { CloseHandle(h); return false; }
    std::string buf(sz, '\0');
    ReadFile(h, &buf[0], sz, &got, NULL);
    CloseHandle(h);
    buf.resize(got);
    out.swap(buf);
    return !out.empty();
}
static void WriteCacheText(const std::wstring& path, const std::string& utf8) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    WriteFile(h, utf8.data(), (DWORD)utf8.size(), &w, NULL);
    CloseHandle(h);
}

// force=true：不管缓存，真跑一次 pip list（「刷新列表」和装完库之后用）
static bool LoadInstalledList(bool force = false) {
    g_installed.clear();
    if (!force) {
        std::string cached;
        if (ReadCacheText(InstalledCachePath(), cached, 7LL * 24 * 3600)) {
            std::wstring w = BytesToWideUtf8(cached.data(), (int)cached.size());
            size_t pos = 0;
            while (pos < w.size()) {
                size_t e = w.find(L'\n', pos);
                std::wstring nm = (e == std::wstring::npos) ? w.substr(pos) : w.substr(pos, e - pos);
                if (!nm.empty() && nm.back() == L'\r') nm.pop_back();
                nm = TrimW(nm);
                if (!nm.empty()) g_installed.push_back(nm);
                if (e == std::wstring::npos) break;
                pos = e + 1;
            }
            if (!g_installed.empty()) return true;   // 命中缓存，一次 pip 都不跑
        }
    }
    if (g_python.empty()) return false;
    std::wstring out;
    CaptureCmd(L"\"" + g_python + L"\" -m pip list --format=freeze --disable-pip-version-check", out);
    size_t pos = 0;
    while (pos < out.size()) {
        size_t e = out.find(L'\n', pos);
        std::wstring line = (e == std::wstring::npos) ? out.substr(pos) : out.substr(pos, e - pos);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        size_t eq = line.find(L'=');
        std::wstring nm = (eq == std::wstring::npos) ? line : line.substr(0, eq);
        for (size_t i = 0; i < nm.size(); i++) nm[i] = towlower(nm[i]);
        nm = TrimW(nm);
        if (!nm.empty()) g_installed.push_back(nm);
        if (e == std::wstring::npos) break;
        pos = e + 1;
    }
    if (!g_installed.empty()) {
        std::wstring all;
        for (size_t i = 0; i < g_installed.size(); i++) all += g_installed[i] + L"\n";
        WriteCacheText(InstalledCachePath(), WideToUtf8(all));
    }
    return true;
}

// ---------------- 安装遮罩 ----------------
static void OverlayCard(HWND h, RECT& card) {
    RECT rc;
    GetClientRect(h, &rc);
    int cw = S(400), ch = S(184);
    if (cw > rc.right - S(40)) cw = rc.right - S(40);
    int cx = (rc.right - cw) / 2;
    int cy = (rc.bottom - ch) / 2 - S(20);
    if (cy < S(20)) cy = S(20);
    card.left = cx; card.top = cy; card.right = cx + cw; card.bottom = cy + ch;
}

static void LayoutOverlay(HWND h) {
    RECT card;
    OverlayCard(h, card);
    if (g_btnDone) {
        int bw = S(96), bh = S(34);
        MoveWindow(g_btnDone, card.right - S(20) - bw, card.bottom - S(18) - bh, bw, bh, TRUE);
    }
}

static void BeginOverlay(const std::wstring& pkg) {
    g_ovMode = 1;
    g_ovPkg = pkg;
    g_ovPct = 0;
    // 安装期间下面这些都不该点，避免叠着装两个
    EnableWindow(g_input, FALSE);
    EnableWindow(g_list, FALSE);
    EnableWindow(g_btnInstall, FALSE);
    EnableWindow(g_btnRefresh, FALSE);
    if (g_btnUpdate) EnableWindow(g_btnUpdate, FALSE);
    if (g_btnDone) ShowWindow(g_btnDone, SW_HIDE);
    LayoutOverlay(g_main);
    SetTimer(g_main, 9, 120, NULL);
    InvalidateRect(g_main, NULL, TRUE);
}

static void FinishOverlay(bool ok) {
    KillTimer(g_main, 9);
    g_ovMode = ok ? 2 : 3;
    g_ovPct = 100;
    if (g_btnDone) {
        SetWindowTextW(g_btnDone, ok ? L"确定" : L"再试一次");
        ShowWindow(g_btnDone, SW_SHOW);
        LayoutOverlay(g_main);
    }
    InvalidateRect(g_main, NULL, TRUE);
}

static void CloseOverlay() {
    g_ovMode = 0;
    KillTimer(g_main, 9);
    if (g_btnDone) ShowWindow(g_btnDone, SW_HIDE);
    EnableWindow(g_input, TRUE);
    EnableWindow(g_list, TRUE);
    EnableWindow(g_btnInstall, TRUE);
    EnableWindow(g_btnRefresh, TRUE);
    if (g_btnUpdate) EnableWindow(g_btnUpdate, TRUE);
    InvalidateRect(g_main, NULL, TRUE);
}

static void DrawOverlay(HDC dc, HWND h) {
    RECT rc;
    GetClientRect(h, &rc);
    HBRUSH bg = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    RECT card;
    OverlayCard(h, card);
    HBRUSH cb = CreateSolidBrush(C_PANEL);
    HPEN   cp = CreatePen(PS_SOLID, 1, C_BORDER);
    HGDIOBJ ob = SelectObject(dc, cb), op = SelectObject(dc, cp);
    RoundRect(dc, card.left, card.top, card.right, card.bottom, S(12), S(12));
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(cb); DeleteObject(cp);

    wchar_t title[256];
    if (g_ovMode == 1)      swprintf_s(title, L"正在安装 %ls", g_ovPkg.c_str());
    else if (g_ovMode == 2) wcscpy_s(title, L"安装完成");
    else                    wcscpy_s(title, L"安装失败");

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, g_ovMode == 3 ? RGB(226, 96, 96) : C_TEXT);
    HGDIOBJ of = SelectObject(dc, g_fontTitle);
    RECT tr = { card.left + S(20), card.top + S(16), card.right - S(20), card.top + S(50) };
    DrawTextW(dc, title, -1, &tr, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

    SelectObject(dc, g_fontUI);
    SetTextColor(dc, C_DIM);
    std::wstring sub = (g_ovMode == 1) ? L"pip 正在下载并安装，装完会自动刷新列表"
                     : (g_ovMode == 2) ? (g_ovPkg + L" 已经装好了")
                                       : L"下面输出区有原因，可以再试一次";
    RECT sr = { card.left + S(20), card.top + S(52), card.right - S(20), card.top + S(76) };
    DrawTextW(dc, sub.c_str(), -1, &sr, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

    // 进度条：安装中按时间往前爬（pip 不给百分比），完成时直接满
    int bx = card.left + S(20), by = card.top + S(88);
    int bw = (card.right - S(20)) - bx, bh = S(8);
    RECT trk = { bx, by, bx + bw, by + bh };
    HBRUSH tb = CreateSolidBrush(C_BORDER);
    HRGN r1 = CreateRoundRectRgn(trk.left, trk.top, trk.right + 1, trk.bottom + 1, bh, bh);
    SelectClipRgn(dc, r1);
    FillRect(dc, &trk, tb);
    SelectClipRgn(dc, NULL);
    DeleteObject(r1); DeleteObject(tb);
    if (g_ovPct > 0) {
        int fw = bw * g_ovPct / 100;
        if (fw < bh) fw = bh;
        RECT fb = { bx, by, bx + fw, by + bh };
        HBRUSH fbb = CreateSolidBrush(g_ovMode == 3 ? RGB(210, 76, 76) : C_ACCENT);
        HRGN r2 = CreateRoundRectRgn(trk.left, trk.top, trk.right + 1, trk.bottom + 1, bh, bh);
        SelectClipRgn(dc, r2);
        FillRect(dc, &fb, fbb);
        SelectClipRgn(dc, NULL);
        DeleteObject(r2); DeleteObject(fbb);
    }
    wchar_t pct[32];
    swprintf_s(pct, L"%d%%", g_ovPct);
    RECT pr = { bx, by + S(14), bx + bw, by + S(34) };
    DrawTextW(dc, pct, -1, &pr, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, of);
}

static bool IsInstalled(const std::wstring& name) {
    std::wstring n = name;
    for (size_t i = 0; i < n.size(); i++) n[i] = towlower(n[i]);
    for (size_t i = 0; i < g_installed.size(); i++)
        if (g_installed[i] == n) return true;
    return false;
}

// 只把本机没装的塞进列表
static void RebuildMissingList() {
    if (!g_list) return;
    SendMessageW(g_list, LB_RESETCONTENT, 0, 0);
    g_selected = -1;
    g_hovRow = -1;
    int shown = 0, missing = 0;
    for (size_t i = 0; i < g_cat.size(); i++) {
        const CatItem& it = g_cat[i];
        if (IsInstalled(it.name)) continue;
        missing++;
        if (!g_flt.empty()) {
            std::wstring low = it.name;
            for (size_t k = 0; k < low.size(); k++) low[k] = towlower(low[k]);
            if (low.find(g_flt) == std::wstring::npos) continue;
        }
        // 自绘行只认 item data，这串文字留给无障碍/键盘搜索用
        wchar_t line[256];
        if (!it.file.empty())
            swprintf_s(line, L"%ls %ls 仓库自带 %.1f MB", it.name.c_str(), it.ver.c_str(), it.size / 1048576.0);
        else
            swprintf_s(line, L"%ls %ls 联网 pip 安装", it.name.c_str(), it.ver.c_str());
        int idx = (int)SendMessageW(g_list, LB_ADDSTRING, 0, (LPARAM)line);
        SendMessageW(g_list, LB_SETITEMDATA, idx, (LPARAM)i);
        shown++;
    }
    InvalidateRect(g_list, NULL, FALSE);

    wchar_t hint[320];
    if (!g_catErr.empty()) {
        swprintf_s(hint, L"清单没取到（%ls）；下面还能手动填库名装", g_catErr.c_str());
    } else if (!g_flt.empty()) {
        swprintf_s(hint, L"搜到 %d 个可装的库（本机缺 %d 个）", shown, missing);
    } else if (shown == 0) {
        swprintf_s(hint, L"仓库里的 %zu 个库本机全都有，没啥要装的", g_cat.size());
    } else {
        swprintf_s(hint, L"仓库里有 %zu 个库，本机缺 %d 个（只显示缺的，双击直接装）",
                   g_cat.size(), shown);
    }
    SetWindowTextW(g_hint, hint);
}

static void PostLog(const std::wstring& s) {
    HWND m = g_main;
    if (!m || !IsWindow(m)) return;
    std::wstring* heap = new std::wstring(s);
    if (!PostMessageW(m, WM_APP_TEXT, 0, (LPARAM)heap)) delete heap;
}

static DWORD WINAPI CatLoadProc(LPVOID) {
    g_python = FindPython();
    bool force = (InterlockedExchange(&g_catForce, 0) != 0);
    LoadInstalledList(force);

    // 仓库清单也缓存一天：每次打开都去 GitHub 拉一遍，国内网络下经常要等好几秒
    if (!force) {
        std::string cached;
        if (ReadCacheText(CatCachePath(), cached, 24LL * 3600)) {
            ParseCatalog(cached);
            if (!g_cat.empty()) {
                g_catErr.clear();
                g_catReady = true;
                InterlockedExchange(&g_busy, 0);
                PostMessageW(g_main, WM_APP_CAT, 0, 0);
                return 0;
            }
        }
    }
    wchar_t tmp[MAX_PATH * 2] = L"";
    GetTempPathW(MAX_PATH * 2, tmp);
    std::wstring jf = std::wstring(tmp) + L"pyedit_libs.json";
    if (DownloadToFile(kCatJsonUrl, jf)) {
        HANDLE h = CreateFileW(jf.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        std::string js;
        if (h != INVALID_HANDLE_VALUE) {
            DWORD sz = GetFileSize(h, NULL), got = 0;
            if (sz > 0 && sz < 4 * 1024 * 1024) {
                js.resize(sz);
                ReadFile(h, &js[0], sz, &got, NULL);
                js.resize(got);
            }
            CloseHandle(h);
        }
        ParseCatalog(js);
        g_catErr = g_cat.empty() ? L"清单是空的" : L"";
        if (!g_cat.empty() && !js.empty()) WriteCacheText(CatCachePath(), js);
    } else {
        g_catErr = L"连不上 GitHub";
        g_cat.clear();
    }
    DeleteFileW(jf.c_str());
    g_catReady = true;
    InterlockedExchange(&g_busy, 0);
    PostMessageW(g_main, WM_APP_CAT, 0, 0);
    return 0;
}

static void InstallCatalogItem(int catIdx) {
    if (catIdx < 0 || catIdx >= (int)g_cat.size()) return;
    CatItem it = g_cat[catIdx];

    std::wstring spec;
    if (!it.file.empty()) {
        // 仓库自带 wheel：下下来装本地文件，不依赖 pip 的镜像
        wchar_t tmp[MAX_PATH * 2] = L"";
        GetTempPathW(MAX_PATH * 2, tmp);
        std::wstring dir = std::wstring(tmp) + L"pyedit_libs";
        SHCreateDirectoryExW(NULL, dir.c_str(), NULL);
        size_t sl = it.file.find_last_of(L'/');
        std::wstring fn = (sl == std::wstring::npos) ? it.file : it.file.substr(sl + 1);
        std::wstring dst = dir + L"\\" + fn;
        std::wstring url = std::wstring(kCatBase) + UrlEncodePath(it.file);
        PostLog(L"正在从仓库下载 " + fn + L" …\r\n");
        if (DownloadToFile(url, dst)) {
            spec = L"\"" + dst + L"\"";
        } else {
            PostLog(L"仓库下载失败，改用 pip 在线安装。\r\n");
            spec = it.name;
        }
    } else {
        spec = it.name;
    }

    std::wstring cmd = L"\"" + g_python + L"\" -m pip install " + spec + L" --disable-pip-version-check";
    PostLog(L"\r\n> pip install " + spec + L"\r\n");
    std::wstring res;
    if (!CaptureCmd(cmd, res)) res = L"命令执行失败。\r\n";
    PostLog(res);
    PostMessageW(g_main, WM_APP_DONE, 1, 0);
}

static DWORD WINAPI CatInstallProc(LPVOID param) {
    InstallCatalogItem((int)(INT_PTR)param);
    return 0;
}

static void DoInstallSelected() {
    if (InterlockedCompareExchange(&g_busy, 0, 0) != 0) {
        MessageBoxW(g_main, L"上一个操作还没结束，稍等一下。", L"忙", MB_ICONINFORMATION);
        return;
    }
    int sel = (int)SendMessageW(g_list, LB_GETCURSEL, 0, 0);
    if (sel < 0) {
        MessageBoxW(g_main, L"先在列表里选一个库（双击也能直接装）。", L"提示", MB_ICONINFORMATION);
        return;
    }
    int catIdx = (int)SendMessageW(g_list, LB_GETITEMDATA, sel, 0);
    if (catIdx < 0 || catIdx >= (int)g_cat.size()) return;
    wchar_t ask[512];
    swprintf_s(ask, L"要给这个 Python 装上 %ls %ls 吗？\n\n%ls", g_cat[catIdx].name.c_str(),
               g_cat[catIdx].ver.c_str(), g_python.c_str());
    if (MessageBoxW(g_main, ask, L"确认安装", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    if (InterlockedExchange(&g_busy, 1) != 0) return;
    wchar_t ovb[256];
    swprintf_s(ovb, L"%ls %ls", g_cat[catIdx].name.c_str(), g_cat[catIdx].ver.c_str());
    BeginOverlay(ovb);
    RunLibThread(CatInstallProc, (LPVOID)(INT_PTR)catIdx);
}

// 主题是别的进程（设置页 / 主程序）写的，这里只有轮询才跟得上
static void ReloadTheme(HWND hWnd) {
    if (!hWnd) return;
    wchar_t sig[96];
    swprintf_s(sig, L"%d|%d|%d|%d", theme::LoadMode(), theme::EffectiveLight(theme::LoadMode()) ? 1 : 0,
               (int)theme::LoadAccent(), theme::LoadRound() ? 1 : 0);
    if (g_themeSig == sig) return;
    g_themeSig = sig;
    ApplyThemeColors();
    if (g_brBg) { DeleteObject(g_brBg); g_brBg = NULL; }
    g_brBg = CreateSolidBrush(C_BG);
    if (g_brEdit) { DeleteObject(g_brEdit); g_brEdit = NULL; }
    g_brEdit = CreateSolidBrush(C_EDIT_BG);
    if (g_log) ApplyEditTheme(g_log);
    theme::ApplyDarkTitle(hWnd, !theme::EffectiveLight(theme::LoadMode()));
    RedrawWindow(hWnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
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

        g_hint = CreateWindowExW(0, L"STATIC", L"正在读取仓库清单…", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                 0, 0, 10, 10, hWnd, (HMENU)ID_HINT, g_inst, NULL);
        SendMessageW(g_hint, WM_SETFONT, (WPARAM)g_fontUI, TRUE);

        // 搜索：库多了以后靠滚动找太慢，直接按名字筛
        g_search = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                   0, 0, 10, 10, hWnd, (HMENU)ID_SEARCH, g_inst, NULL);
        SendMessageW(g_search, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        SendMessageW(g_search, EM_SETCUEBANNER, TRUE, (LPARAM)L"搜索库名…");

        // 上面是“本机缺的库”列表（本机已有的不显示），下面是装的时候的输出
        g_list = CreateWindowExW(0, L"LISTBOX", L"",
                                 WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED |
                                 LBS_NOINTEGRALHEIGHT | LBS_HASSTRINGS,
                                 0, 0, 10, 10, hWnd, (HMENU)ID_LIST, g_inst, NULL);
        SendMessageW(g_list, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        SendMessageW(g_list, LB_SETITEMHEIGHT, 0, LibRowH());
        SetWindowSubclass(g_list, (SUBCLASSPROC)ListSubProc, 310, 0);

        g_log = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
                                WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
                                0, 0, 10, 10, hWnd, (HMENU)ID_LOG, g_inst, NULL);
        SendMessageW(g_log, WM_SETFONT, (WPARAM)g_fontMono, TRUE);
        ApplyEditTheme(g_log);

        g_input = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                  0, 0, 10, 10, hWnd, (HMENU)ID_INPUT, g_inst, NULL);
        SendMessageW(g_input, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        SendMessageW(g_input, EM_SETCUEBANNER, TRUE, (LPARAM)L"要安装的库名，例如 requests");

        g_btnInstall = CreateWindowExW(0, L"BUTTON", L"安装选中", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                       0, 0, 10, 10, hWnd, (HMENU)ID_INSTALL, g_inst, NULL);
        g_btnRefresh = CreateWindowExW(0, L"BUTTON", L"刷新列表", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                       0, 0, 10, 10, hWnd, (HMENU)ID_REFRESH, g_inst, NULL);
        // 检查更新：库管理里也能直接查版本，不用退回设置页
        g_btnUpdate = CreateWindowExW(0, L"BUTTON", L"检查更新", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                      0, 0, 10, 10, hWnd, (HMENU)ID_UPDATE, g_inst, NULL);
        {   // 反馈：和设置页一样，打开 GitHub 提交页
            HWND fb = CreateWindowExW(0, L"BUTTON", L"反馈", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                      0, 0, 10, 10, hWnd, (HMENU)ID_FEEDBACK, g_inst, NULL);
            SetWindowSubclass(fb, (SUBCLASSPROC)HoverProc, 305, 0);
        }
        g_btnDone = CreateWindowExW(0, L"BUTTON", L"确定", WS_CHILD | BS_OWNERDRAW,
                                    0, 0, 10, 10, hWnd, (HMENU)ID_DONE, g_inst, NULL);
        SetWindowSubclass(g_btnDone, (SUBCLASSPROC)HoverProc, 304, 0);
        SetWindowSubclass(g_btnInstall, (SUBCLASSPROC)HoverProc, 301, 0);
        SetWindowSubclass(g_btnRefresh, (SUBCLASSPROC)HoverProc, 302, 0);
        SetWindowSubclass(g_btnUpdate, (SUBCLASSPROC)HoverProc, 303, 0);
        g_themeSig = std::wstring();
        SetTimer(hWnd, 7, 1200, NULL);   // 别的窗口改了主题，这边跟着变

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
        if (g_search) {
            MoveWindow(g_search, pad, 74, W - pad * 2, 30, TRUE);
            listTop = 74 + 30 + 10;
        }
        int logH = 84;
        int listH = bottomRow - 10 - logH - 8 - listTop;
        if (listH < 80) listH = 80;
        MoveWindow(g_list, pad, listTop, W - pad * 2, listH, TRUE);
        if (g_log) MoveWindow(g_log, pad, listTop + listH + 8, W - pad * 2, logH, TRUE);
        int btnW = 100, gap = 10;
        int inputW = W - pad * 2 - btnW * 4 - gap * 4;
        if (inputW < 120) inputW = 120;
        MoveWindow(g_input, pad, bottomRow, inputW, 34, TRUE);
        int bx = pad + inputW + gap;
        MoveWindow(g_btnInstall, bx, bottomRow, btnW, 34, TRUE);
        MoveWindow(g_btnRefresh, bx + btnW + gap, bottomRow, btnW, 34, TRUE);
        if (g_btnUpdate) MoveWindow(g_btnUpdate, bx + (btnW + gap) * 2, bottomRow, btnW, 34, TRUE);
        HWND fb = GetDlgItem(hWnd, ID_FEEDBACK);
        if (fb) MoveWindow(fb, bx + (btnW + gap) * 3, bottomRow, btnW, 34, TRUE);
        if (g_ovMode) LayoutOverlay(hWnd);
        return 0;
    }
    case WM_TIMER:
        if (wParam == 7) { ReloadTheme(hWnd); return 0; }
        if (wParam == 9) {
            // pip 不吐百分比，按时间往前爬；爬到 90 停住，等安装真的结束再补到 100
            if (g_ovMode == 1 && g_ovPct < 90) {
                g_ovPct += 2;
                if (g_ovPct > 90) g_ovPct = 90;
                InvalidateRect(hWnd, NULL, FALSE);
            }
            return 0;
        }
        break;
    case WM_ERASEBKGND: {
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brBg);
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        // 列表去掉了系统边框（深色下是一条白线），改成自己画一圈细边
        if (g_list && IsWindowVisible(g_list)) {
            RECT lr;
            GetWindowRect(g_list, &lr);
            MapWindowPoints(NULL, hWnd, (POINT*)&lr, 2);
            HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
            HGDIOBJ op = SelectObject(dc, pen);
            HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Rectangle(dc, lr.left - 1, lr.top - 1, lr.right + 1, lr.bottom + 1);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(pen);
        }
        if (g_ovMode) DrawOverlay(dc, hWnd);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        HWND h = (HWND)lParam;
        SetBkMode(dc, TRANSPARENT);
        SetBkColor(dc, C_BG);
        SetTextColor(dc, (GetDlgCtrlID(h) == ID_TITLE) ? C_TEXT : C_DIM);
        return (LRESULT)g_brBg;
    }
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_PANEL);
        static HBRUSH brList = NULL;
        if (brList) DeleteObject(brList);
        brList = CreateSolidBrush(C_PANEL);
        return (LRESULT)brList;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT_BG);
        return (LRESULT)g_brEdit;
    }
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT* mis = (MEASUREITEMSTRUCT*)lParam;
        if (mis->CtlID == ID_LIST) { mis->itemHeight = LibRowH(); return TRUE; }
        break;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lParam;
        if (dis->CtlID == ID_LIST) { DrawLibRow(dis); return TRUE; }
        DrawButton(dis);
        return TRUE;
    }
    case WM_APP_CAT: {
        RebuildMissingList();
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if (id == ID_LIST && code == LBN_DBLCLK) { DoInstallSelected(); return 0; }
        if (id == ID_SEARCH && code == EN_CHANGE) {
            wchar_t t[128] = L"";
            GetWindowTextW(g_search, t, 128);
            g_flt = t;
            for (size_t i = 0; i < g_flt.size(); i++) g_flt[i] = towlower(g_flt[i]);
            RebuildMissingList();
            return 0;
        }
        if (id == ID_DONE) {
            bool retry = (g_ovMode == 3);
            std::wstring pkg = g_ovPkg;
            CloseOverlay();
            if (retry && !pkg.empty()) {
                // 失败后「再试一次」：同一个库再走一遍 pip
                if (InterlockedExchange(&g_busy, 1) == 0) {
                    g_pendingPkg = pkg;
                    BeginOverlay(pkg);
                    RunLibThread(InstallProc, NULL);
                }
            } else if (InterlockedExchange(&g_busy, 1) == 0) {
                SetWindowTextW(g_hint, L"正在更新列表…");
                RunLibThread(CatLoadProc, NULL);
            }
            return 0;
        }
        if (id == ID_INSTALL) {
            // 列表里选中了就装选中那个；没选就按输入框里的库名走 pip
            int sel = (int)SendMessageW(g_list, LB_GETCURSEL, 0, 0);
            if (sel >= 0) DoInstallSelected();
            else DoInstall();
        } else if (id == ID_UPDATE) {
            std::wstring upd = AppDirPath() + L"\\Updater.exe";
            if (PathFileExistsW(upd.c_str()))
                ShellExecuteW(hWnd, L"open", upd.c_str(), NULL, AppDirPath().c_str(), SW_SHOWNORMAL);
            else
                MessageBoxW(hWnd, L"安装目录里没有 Updater.exe，没法自动检查更新。\n\n重装一次安装包就能补上（个人文件不会丢）。",
                            L"检查更新", MB_OK | MB_ICONWARNING);
            return 0;
        } else if (id == ID_FEEDBACK) {
            ShellExecuteW(hWnd, L"open", L"https://github.com/1lbh1/python-editor/issues/new?title=feedback",
                          NULL, NULL, SW_SHOWNORMAL);
            return 0;
        } else if (id == ID_REFRESH) {
            if (InterlockedCompareExchange(&g_busy, 0, 0) == 0) {
                SetWindowTextW(g_hint, L"正在重新扫描…");
                g_catReady = false;
                InterlockedExchange(&g_busy, 1);
                InterlockedExchange(&g_catForce, 1);
                DeleteFileW(InstalledCachePath().c_str());
                DeleteFileW(CatCachePath().c_str());
                RunLibThread(CatLoadProc, NULL);
            }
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
        if (g_ovMode == 1) FinishOverlay(wParam == 1);
        if (wParam == 1) {
            // 安装完成：清空输入，重新算一遍“缺什么”
            SetWindowTextW(g_input, L"");
            DeleteFileW(InstalledCachePath().c_str());   // 刚装完，缓存不能再用
            SetWindowTextW(g_hint, L"刷新中…");
            RunLibThread(CatLoadProc, NULL);
        }
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* m = (MINMAXINFO*)lParam;
        m->ptMinTrackSize.x = 620;
        m->ptMinTrackSize.y = 420;
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hWnd, 7);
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

    {
        HDC scr = GetDC(NULL);
        if (scr) { g_dpiX = GetDeviceCaps(scr, LOGPIXELSX); ReleaseDC(NULL, scr); }
        if (g_dpiX < 96) g_dpiX = 96;
    }
    g_cwd = AppDirPath();
    ApplyThemeColors();

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(C_BG);   // 白色类刷会在首帧闪一下
    wc.lpszClassName = L"PyLibMgrWnd";
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);

    g_main = CreateWindowExW(0, L"PyLibMgrWnd", (L"库管理 — Python 编辑器 " + std::wstring(APP_VER_TEXT)).c_str(),
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                             820, 640, NULL, NULL, hInstance, NULL);
    if (!g_main) return 0;
    {
        RECT wr;
        GetWindowRect(g_main, &wr);
        int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
        int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
        SetWindowPos(g_main, NULL, (sw - ww) / 2, (sh - wh) / 2, ww, wh, SWP_NOZORDER);
    }
    ShowWindow(g_main, SW_SHOWNORMAL);
    UpdateWindow(g_main);
    RunLibThread(CatLoadProc, NULL);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        if (IsDialogMessageW(g_main, &msg)) continue;   // Tab 在三颗按钮之间走焦点
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
