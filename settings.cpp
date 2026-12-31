// PySettings.exe —— 设置（独立组件，动态链接 libstdc++/libgcc）
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <shellapi.h>
#include <commdlg.h>
#include <wininet.h>
#include <wincrypt.h>
#include <string>
#include <vector>
#include <cstdio>
#include <ctime>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

#include "version.h"
#define V_S(x) #x
#define V_W(x) L"" V_S(x)
#define APP_VER PYEDIT_FULL_VER_W
#if VER_MAJOR == 0
#define APP_VER_TEXT APP_VER L"" " 测试版"
#else
#define APP_VER_TEXT APP_VER
#endif

// 主程序/安装程序拉起来时会带 /ver 1.2.0：用它核对“我是不是那一版”
// 后台线程句柄立刻释放：句柄不关，退出的线程对象就一直留在内核里
static bool RunDetachedThread(LPTHREAD_START_ROUTINE fn, LPVOID arg) {
    HANDLE h = CreateThread(NULL, 0, fn, arg, 0, NULL);
    if (!h) return false;
    CloseHandle(h);
    return true;
}

static std::wstring g_verArg;

#include "theme.h"
static COLORREF C_BG        = RGB(30, 32, 38);
static COLORREF C_PANEL     = RGB(44, 47, 56);
static COLORREF C_PANEL_HI  = RGB(56, 60, 71);
static COLORREF C_BORDER    = RGB(64, 68, 80);
static COLORREF C_TEXT      = RGB(220, 222, 228);
static COLORREF C_DIM       = RGB(140, 144, 155);
static COLORREF C_ACCENT    = RGB(74, 144, 226);
static COLORREF C_ACCENT_HI = RGB(96, 164, 240);

static void ApplyThemeColors() {
    C_ACCENT    = theme::LoadAccent();
    C_ACCENT_HI = theme::Shade(C_ACCENT, 22);
    int mode = theme::LoadMode();
    bool light = theme::EffectiveLight(mode);
    if (mode == THEME_CUSTOM) {
        COLORREF c = theme::LoadCustomColor();
        C_BG      = c;
        C_PANEL   = theme::Shade(c, light ? -10 : 14);
        C_PANEL_HI= theme::Shade(c, light ? -20 : 26);
        C_BORDER  = theme::Shade(c, light ? -34 : 40);
        C_TEXT    = light ? RGB(28, 32, 40) : RGB(230, 232, 238);
        C_DIM     = light ? RGB(110, 118, 130) : RGB(150, 156, 168);
    } else if (light) {
        C_BG      = RGB(246, 247, 249);
        C_PANEL   = RGB(255, 255, 255);
        C_PANEL_HI= RGB(236, 239, 244);
        C_BORDER  = RGB(214, 219, 227);
        C_TEXT    = RGB(28, 32, 40);
        C_DIM     = RGB(116, 124, 138);
    } else {
        C_BG      = RGB(30, 32, 38);
        C_PANEL   = RGB(44, 47, 56);
        C_PANEL_HI= RGB(56, 60, 71);
        C_BORDER  = RGB(64, 68, 80);
        C_TEXT    = RGB(220, 222, 228);
        C_DIM     = RGB(140, 144, 155);
    }
}

#define ID_INFO      1001
#define ID_TITLE     1002
#define ID_BTN_DET   1101
#define ID_BTN_PY    1102
#define ID_BTN_APP   1103
#define ID_BTN_LOG   1104
#define ID_BTN_BIG   1105
#define ID_BTN_SMALL 1106
#define ID_BTN_MODE  1107
#define ID_BTN_T_SYS    1111
#define ID_BTN_T_LIGHT  1112
#define ID_BTN_T_DARK   1113
#define ID_BTN_T_CUST   1114
#define ID_BTN_ACCENT   1115
#define ID_BTN_CORNER   1116
#define ID_BTN_CMPTGL   1117   // 代码补全 开/关
#define ID_BTN_AUTORUN  1118   // 开机自启（托盘小启动器）
#define ID_BTN_UPDATE   1119   // 检查更新：拉起 Updater.exe，由它判断有没有新版
#define ID_BTN_FEEDBACK 1120   // 反馈：写内容 → 打开 GitHub 反馈页（内容同时存进仓库 反馈.txt）
#define ID_BTN_AUTOUPD  1121   // 自动检查更新：启动后 24 小时查一次，可以关
#define ID_BTN_TIMEDUPD 1122   // 定时检查：交给 Windows 任务计划按点拉起 Updater.exe
#define ID_BTN_OFFLINE  1125   // 离线模式：开了就完全不联网查更新
#define ID_BTN_COMP     1127
#define ID_BTN_UPDCHAN  1130   // 更新源设置…（需哈希参数打开）
#define ID_BTN_RESTOREUI 1131   // 更新后按关闭前状态恢复原窗口（抢先体验可选，默认关）
#define ID_TAB_BASE     1310   // 4 个分类标签按钮 1310..1313   // 装/卸「代码块」组件
#define ID_BTN_PYBC     1128   // 字节码工坊（点版本号两次后出现的入口）
#define ID_BTN_KEEPSTATE 1126  // 更新完保持当前状态（标签、会话原样恢复）
#define ID_BTN_FUP      1123   // 程序（编辑器）字号 +
#define ID_BTN_FDN      1124   // 程序（编辑器）字号 -
#define ID_BTN_GHOST    1199   // 隐藏按钮：2×2 像素，和背景同色，几乎点不到
#define ID_FB_SEND      1201   // 反馈窗口：发送
#define ID_FB_CANCEL    1202   // 反馈窗口：取消
#define ID_FB_IMG       1204   // 反馈窗口：附图片
#define ID_FB_VID       1205   // 反馈窗口：附视频

#define BTN_FIRST 1101
#define BTN_LAST  1107

#define WM_APP_PYDONE (WM_APP + 1)

static HINSTANCE g_inst = NULL;
static HWND g_main = NULL, g_info = NULL, g_title = NULL;
static HWND g_btnGhost = NULL;
static HWND g_btns[26] = {0};
static HWND g_hTabs[4] = {0};
static int g_curTab = 0;
static int g_initTab = -1;
static int g_scrollY = 0, g_maxScroll = 0;
static int g_viewTop = 80, g_viewBottom = 560;
static RECT g_vsbTrack = {0,0,0,0}, g_vsbThumb = {0,0,0,0};
static bool g_vsbDrag = false;
static int g_vsbDragY0 = 0, g_vsbScroll0 = 0;

static int BtnTabIndex(int i) {
    if (i == 4 || i == 5 || i == 21 || i == 22) return -1;   // 滑块替代的旧 +/- 字号按钮不显示
    if (i >= 0 && i <= 3) return 1;                          // Python 环境页
    if (i == 6 || i == 13 || i == 14 || i == 23) return 2;   // 行为页
    if (i >= 7 && i <= 12) return 0;                         // 外观页
    return 3;                                                // 更新页：15..20 与 24(更新源设置)
}

static std::string ReadChanFromPrefs() {
    wchar_t lad[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
    if (!lad[0]) return "stable";
    HANDLE f = CreateFileW((std::wstring(lad) + L"\\PyEditor\\prefs.ini").c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return "stable";
    char buf[16384]; DWORD got = 0;
    ReadFile(f, buf, sizeof(buf), &got, NULL); buf[got] = 0;
    CloseHandle(f);
    std::string body(buf, got);
    size_t p = body.find("updatechan=");
    if (p != std::string::npos) {
        std::string v = body.substr(p + 11, 24);
        if (v.rfind("beta_internal", 0) == 0) return "beta_internal";
        if (v.rfind("beta", 0) == 0) return "beta";
    }
    return "stable";
}

static std::wstring CurrentChanLabel() {
    std::string c = ReadChanFromPrefs();
    if (c == "beta") return L"当前更新源：Beta 版（普通）";
    if (c == "beta_internal") return L"当前更新源：抢先体验版（实时）";
    return L"当前更新源：正式版";
}

static void LayoutSettingsPage();
static HWND g_sec[4] = {0};        // 分组小标题：Python / 外观 / 行为 / 更新
static RECT g_secRc[4] = { {0,0,0,0}, {0,0,0,0}, {0,0,0,0}, {0,0,0,0} };  // 分组标题自绘用

static HWND g_hovBtn = NULL;       // 鼠标现在停在哪颗按钮上（自己画悬停色）

// 按钮原来只有“按下”比“没按”亮一点，鼠标划过毫无反应，看着像死的。
// 这里补上悬停高亮，鼠标一走就还原。
// 多行标准 EDIT 控件默认不支持 Ctrl+A 全选，子类化拦截 Ctrl+A 发送 EM_SETSEL 全选
static LRESULT CALLBACK EditCtrlSubProc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR uIdSub, DWORD_PTR refData) {
    (void)uIdSub; (void)refData;
    if (m == WM_KEYDOWN && w == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) {
        SendMessageW(h, EM_SETSEL, 0, -1);
        return 0;
    }
    if (m == WM_NCDESTROY) RemoveWindowSubclass(h, EditCtrlSubProc, 0);
    return DefSubclassProc(h, m, w, l);
}

static LRESULT CALLBACK BtnHoverProc(HWND h, UINT m, WPARAM w, LPARAM l, DWORD_PTR idSub) {
    (void)idSub;
    switch (m) {
    case WM_MOUSEMOVE: {
        // 鼠标快速从 A 划到 B 时，原来只重绘 B，A 的悬停色会一直挂着，
        // 看起来像“同时选中了两个”。切走时必须把上一颗也刷回去。
        if (g_hovBtn != h) {
            HWND old = g_hovBtn;
            g_hovBtn = h;
            if (old && IsWindow(old)) InvalidateRect(old, NULL, TRUE);
            InvalidateRect(h, NULL, TRUE);
        }
        TRACKMOUSEEVENT t;
        ZeroMemory(&t, sizeof(t));
        t.cbSize = sizeof(t);
        t.dwFlags = TME_LEAVE;
        t.hwndTrack = h;
        t.dwFlags |= TME_QUERY;
        TrackMouseEvent(&t);           // 先查有没有在跟踪
        if (!(t.dwFlags & TME_LEAVE)) { // 没有就登记，避免每个 mousemove 都重设
            t.dwFlags = TME_LEAVE;
            t.hwndTrack = h;
            TrackMouseEvent(&t);
        }
        break;
    }
    case WM_MOUSELEAVE:
        if (g_hovBtn == h) { g_hovBtn = NULL; InvalidateRect(h, NULL, TRUE); }
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(h, NULL, TRUE);   // 焦点框要跟着焦点走
        break;
    case WM_MOUSEWHEEL: {
        HWND p = GetParent(h);
        if (p) return SendMessageW(p, WM_MOUSEWHEEL, w, l);
        break;
    }
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            SetCursor(LoadCursorW(NULL, IsWindowEnabled(h) ? IDC_HAND : IDC_NO));
            return TRUE;
        }
        break;
    case WM_NCDESTROY:
        if (g_hovBtn == h) g_hovBtn = NULL;
        break;
    }
    return DefSubclassProc(h, m, w, l);
}
static BOOL CALLBACK InvalChildProc(HWND h, LPARAM) {
    InvalidateRect(h, NULL, TRUE);
    return TRUE;
}
// 换主题/换强调色之后必须整页刷一次：只刷背景和部分控件会留下“底部还是一条黑”这种半截状态
static void RepaintAll() {
    if (!g_main) return;
    // 连子窗口一起擦：换主题时只擦父窗口，分组标题和底部空白会留着上一套配色，
    // 看着就是“切白了但底下还有一条黑”
    RedrawWindow(g_main, NULL, NULL,
                 RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    EnumChildWindows(g_main, InvalChildProc, 0);
    UpdateWindow(g_main);
}

static HBRUSH g_brBg = NULL;
static HFONT g_fontUI = NULL, g_fontTitle = NULL, g_fontMono = NULL;
static HFONT g_fontBtn = NULL;   // 按钮字：固定不超过 10pt，不跟着设置字号涨
static HFONT g_fontFb = NULL;   // 反馈窗编辑框字体，字号封顶，不跟着设置字号一起飙
static HFONT g_fontFbBtn = NULL; // 反馈窗按钮/提示：固定 10pt
static std::wstring g_python;
static std::wstring g_pyVer;
static int g_fontPt = 11;      // 编辑器字号（只显示，不在这里改）
static int g_uiPt = 10;        // 设置界面自己的字号，上限放到 72，只管这个窗口
static int BtnPt() { return g_uiPt > 10 ? 10 : g_uiPt; }   // 按钮/分组标题的固定小字
static bool g_modeRun = false;
static int g_modeKind = 0;
static bool g_pybcUnlock = false;
static HWND g_hPybcBtn = NULL;
static volatile LONG g_busy = 0;
static std::wstring g_cwd;

// ---------------- 工具 ----------------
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

static bool ReadWholeFile(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(h, NULL);
    out.clear();
    if (size > 0 && size < 8u * 1024 * 1024) {
        out.resize(size);
        DWORD got = 0;
        if (!ReadFile(h, &out[0], size, &got, NULL)) out.clear();
        else out.resize(got);
    }
    CloseHandle(h);
    return true;
}

static bool WriteWholeFile(const std::wstring& path, const std::string& data) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    bool ok = data.empty() || WriteFile(h, data.data(), (DWORD)data.size(), &wrote, NULL);
    CloseHandle(h);
    return ok;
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

static std::wstring LogDirPath() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    return std::wstring(lad) + L"\\PyEditor\\logs";
}

static bool CompleteEnabled();

// 设置界面字号：prefs 里的 uifont 键，缺省 10，允许 6~72
static int LoadUiPt() {
    std::string raw;
    if (!ReadWholeFile(PrefsPath(), raw)) return 10;
    size_t p = raw.find("uifont=");
    if (p == std::string::npos) return 10;
    int v = atoi(raw.c_str() + p + 7);
    if (v < 6) v = 6;
    if (v > 72) v = 72;
    return v;
}

static void LoadPrefs() {
    g_modeRun = false;
    g_modeKind = 0;
    g_fontPt = 11;
    std::string raw;
    if (ReadWholeFile(PrefsPath(), raw) && !raw.empty()) {
        std::wstring w = BytesToWideUtf8(raw.data(), (int)raw.size());
        size_t pos = 0;
        while (pos < w.size()) {
            size_t e = w.find(L'\n', pos);
            std::wstring line = (e == std::wstring::npos) ? w.substr(pos) : w.substr(pos, e - pos);
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            size_t b = line.find_first_not_of(L" \t");
            if (b != std::wstring::npos && b > 0) line = line.substr(b);
            if (line.rfind(L"openmode=", 0) == 0) {
                g_modeKind = (line.substr(9) == L"pyrun") ? 2 : ((line.substr(9) == L"run") ? 1 : 0);
                g_modeRun = (g_modeKind == 1);
            } else if (line.rfind(L"pybcunlock=", 0) == 0) {
                g_pybcUnlock = (line.substr(10) == L"1");
            }
            if (e == std::wstring::npos) break;
            pos = e + 1;
        }
        size_t fp = w.find(L"fontsize=");
        if (fp != std::wstring::npos) {
            int v = _wtoi(w.c_str() + fp + 9);
            if (v >= 6 && v <= 32) g_fontPt = v;
        }
    }
}

static void SavePrefs() {
    const wchar_t* omStr = (g_modeKind == 2) ? L"pyrun" : ((g_modeKind == 1) ? L"run" : L"edit");
    std::wstring s = std::wstring(L"openmode=") + omStr + L"\r\n";
    s += L"fontsize=" + std::to_wstring(g_fontPt) + L"\r\n";
    s += std::wstring(L"complete=") + (CompleteEnabled() ? L"on" : L"off") + L"\r\n";
    // 保留主题设置，别被覆盖掉
    int m = theme::LoadMode();
    switch (m) {
    case THEME_LIGHT: s += L"theme=light\r\n"; break;
    case THEME_DARK:  s += L"theme=dark\r\n"; break;
    case THEME_CUSTOM: s += L"theme=custom\r\n"; break;
    default: s += L"theme=system\r\n"; break;
    }
    if (m == THEME_CUSTOM) {
        COLORREF c = theme::LoadCustomColor();
        wchar_t buf[32];
        swprintf_s(buf, L"themecolor=%02X%02X%02X\r\n", GetRValue(c), GetGValue(c), GetBValue(c));
        s += buf;
    }
    theme::AppendExtraKeys(s);
    {
        std::string raw;
        ReadWholeFile(PrefsPath(), raw);
        std::wstring all = raw.empty() ? std::wstring()
                                       : BytesToWideUtf8(raw.data(), (int)raw.size());
        std::wstring merged;
        size_t pos = 0;
        while (pos <= all.size() && pos != std::wstring::npos) {
            size_t e = all.find(L'\n', pos);
            std::wstring line = (e == std::wstring::npos) ? all.substr(pos) : all.substr(pos, e - pos);
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            bool ours = false;
            const wchar_t* keys[] = { L"openmode=", L"fontsize=", L"complete=", L"theme=", L"themecolor=", L"accent=", L"corner=" };
            for (int k = 0; k < 7; k++) {
                if (line.rfind(keys[k], 0) == 0) { ours = true; break; }
            }
            if (!ours && !line.empty()) merged += line + L"\r\n";
            if (e == std::wstring::npos) break;
            pos = e + 1;
        }
        merged += s;
        WriteWholeFile(PrefsPath(), WideToUtf8(merged));
    }
}

static bool CompInstalled();
static bool OfflineMode();
static void RefreshInfo();

// 离线模式一开，所有要联网的东西直接灰掉：不是藏起来，是看得见但按不动，
// 一眼就知道「现在为什么点不了」。
static void ApplyGates() {
    bool off = OfflineMode();
    // 注意：「离线模式」(g_btns[19]) 自己绝不能被禁用，否则一开就永远关不回来！
    // 「更新后保持状态」(g_btns[20]) 是纯本地设置，离线也能改，保持可点。
    // 离线时只禁用真正联网的自动检查(17)与定时检查(18)。
    HWND keepAlways[] = { g_btns[19], g_btns[20], g_btns[15], g_btns[24], g_btns[25] };
    for (int i = 0; i < 5; i++) {
        HWND b = keepAlways[i];
        if (b && !IsWindowEnabled(b)) { EnableWindow(b, TRUE); InvalidateRect(b, NULL, TRUE); }
    }
    HWND netBtns[] = { g_btns[17], g_btns[18] };
    for (int i = 0; i < 2; i++) {
        HWND b = netBtns[i];
        if (!b) continue;
        BOOL wantEn = !off;
        if (IsWindowEnabled(b) != wantEn) { EnableWindow(b, wantEn); InvalidateRect(b, NULL, TRUE); }
    }
    if (off) {
        // 离线时提示这两项「暂停」，并明确离线模式本身仍然写着「开」可点关闭
        if (g_btns[17]) SetWindowTextW(g_btns[17], L"自动检查更新：暂停");
        if (g_btns[18]) SetWindowTextW(g_btns[18], L"定时检查：暂停");
        if (g_btns[19]) SetWindowTextW(g_btns[19], L"离线模式：开（点我关闭）");
        InvalidateRect(g_btns[17], NULL, TRUE);
        InvalidateRect(g_btns[18], NULL, TRUE);
        InvalidateRect(g_btns[19], NULL, TRUE);
    } else {
        // 17/18 的文字已由 RefreshInfo 按真实偏好写好，这里只恢复离线按钮自身文字
        if (g_btns[19]) SetWindowTextW(g_btns[19], L"离线模式：关");
        if (g_btns[17]) InvalidateRect(g_btns[17], NULL, TRUE);
        if (g_btns[18]) InvalidateRect(g_btns[18], NULL, TRUE);
    }
    // 代码块：装过就永远能点（卸掉不用网）；没装又断网，那就只能等联网再说
    if (g_btns[23]) {
        bool can = CompInstalled() || !off;
        if (IsWindowEnabled(g_btns[23]) != (BOOL)can) {
            EnableWindow(g_btns[23], can);
            InvalidateRect(g_btns[23], NULL, TRUE);
        }
    }
}

static bool CompInstalled();
static bool CompInstalled();   // 组件装没装：RefreshInfo 里要用来定按钮文案

// 代码补全开关存在 prefs.ini 的 complete 键里（缺省=开）
static bool CompleteEnabled() {
    std::string raw;
    if (!ReadWholeFile(PrefsPath(), raw)) return true;
    return raw.find("complete=off") == std::string::npos;
}
// ---------------- 定时检查：用系统任务计划按点拉起 Updater.exe ----------------
// 不常驻进程、不加开机项，任务计划到点自己唤醒更新器；用户删了任务这里也能看出来
static const wchar_t* kTimerTask = L"PyEditorAutoCheck";

static std::wstring SchtasksExePath() {
    wchar_t sysdir[MAX_PATH] = L"";
    GetSystemDirectoryW(sysdir, MAX_PATH);
    return std::wstring(sysdir) + L"\\schtasks.exe";
}

static int RunHiddenWait(const std::wstring& cmdline) {
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    // 直接把裸 schtasks 替换为 System32 全路径，防止 PATH 不含 System32 时 CreateProcess 找不到
    std::wstring c = cmdline;
    if (c.find(L"schtasks ") == 0) c = L"\"" + SchtasksExePath() + L"\"" + c.substr(8);
    if (!CreateProcessW(NULL, &c[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return -1;
    DWORD wr = WaitForSingleObject(pi.hProcess, 15000);
    DWORD code = 1;
    if (wr == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 1);
        GetExitCodeProcess(pi.hProcess, &code);
    } else {
        GetExitCodeProcess(pi.hProcess, &code);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)code;
}

static volatile LONG g_timedOn = -1;    // -1 还不知道，0 关，1 开（查询要跑 schtasks，很慢，不能卡在界面线程）
static volatile LONG g_timerBusy = 0;
#define WM_APP_TIMERDONE (WM_APP + 71)

static bool TimedUpdEnabled() {
    std::wstring q = L"schtasks /query /tn " + std::wstring(kTimerTask);
    return RunHiddenWait(q) == 0;
}

static DWORD WINAPI TimerQueryProc(LPVOID p) {
    LONG v = TimedUpdEnabled() ? 1 : 0;
    InterlockedExchange(&g_timedOn, v);
    PostMessageW((HWND)p, WM_APP_TIMERDONE, 2, 0);   // 2 = 只是刷新文案
    return 0;
}

static bool TimedUpdSet(bool on) {
    std::wstring cmd;
    std::wstring se = L"\"" + SchtasksExePath() + L"\" ";
    if (on) {
        // schtasks 的 /tr 参数必须整体一对引号包住，内部程序路径引号用 \" 转义：
        // 最终传给 schtasks 的 /tr 值形如 "C:\...\Updater.exe" /silent
        std::wstring tr = L"\"\\\"" + AppDirPath() + L"\\Updater.exe\\\" /silent\"";
        cmd = se + L"/create /f /tn \"" + std::wstring(kTimerTask) + L"\" /tr " + tr +
              L" /sc hourly /mo 6";
    } else {
        cmd = se + L"/delete /f /tn \"" + std::wstring(kTimerTask) + L"\"";
    }
    if (RunHiddenWait(cmd) != 0) return false;
    // 建完立即 query 复查一次，确认系统里真建出来了才算成功
    return TimedUpdEnabled();
}

// 自动检查更新（缺省=开，写了 autoupd=off 才是关）
static bool AutoUpdEnabled() {
    std::string raw;
    if (!ReadWholeFile(PrefsPath(), raw)) return true;
    return raw.find("autoupd=off") == std::string::npos;
}

// 离线模式（缺省=关）：开了之后主程序、更新器都不再联网查版本
static bool OfflineMode() {
    std::string raw;
    if (!ReadWholeFile(PrefsPath(), raw)) return false;
    return raw.find("offline=on") != std::string::npos;
}

// 更新后保持当前状态（缺省=开）：装完自动把会话/标签恢复回来
static bool KeepStateEnabled() {
    std::string raw;
    if (!ReadWholeFile(PrefsPath(), raw)) return true;
    return raw.find("keepstate=off") == std::string::npos;
}

// 更新后恢复原窗口（默认关）：打开后更新会记住主程序/设置哪些开着，装完按原样恢复
static bool RestoreUiEnabled() {
    std::string raw;
    if (!ReadWholeFile(PrefsPath(), raw)) return false;
    return raw.find("restoreui=on") != std::string::npos;
}

static bool WritePrefBool(const char* key, bool on) {
    return theme::SetPrefKey(key, on ? "on" : "off");
}

// 切换主题：写 prefs → 重算颜色 → 重建背景刷 → 重绘
static void SaveTheme(const wchar_t* mode, COLORREF custColor) {
    const wchar_t* omStr = (g_modeKind == 2) ? L"pyrun" : ((g_modeKind == 1) ? L"run" : L"edit");
    std::wstring s = std::wstring(L"openmode=") + omStr + L"\r\n";
    s += L"fontsize=" + std::to_wstring(g_fontPt) + L"\r\n";
    s += std::wstring(L"complete=") + (CompleteEnabled() ? L"on" : L"off") + L"\r\n";
    s += L"theme=" + std::wstring(mode) + L"\r\n";
    if (_wcsicmp(mode, L"custom") == 0) {
        wchar_t buf[32];
        swprintf_s(buf, L"themecolor=%02X%02X%02X", GetRValue(custColor), GetGValue(custColor), GetBValue(custColor));
        theme::SetPrefKey("themecolor", WideToUtf8(buf));
    }
    // 只逐键写主题相关项，绝不整文件重写冲掉 updatechan / offline / autoupd / keepstate 等其它设置
    theme::SetPrefKey("openmode", WideToUtf8(omStr));
    theme::SetPrefKey("fontsize", std::to_string(g_fontPt));
    theme::SetPrefKey("complete", CompleteEnabled() ? "on" : "off");
    theme::SetPrefKey("theme", WideToUtf8(mode));

    ApplyThemeColors();
    if (g_brBg) { DeleteObject(g_brBg); g_brBg = NULL; }
    g_brBg = CreateSolidBrush(C_BG);
    RefreshInfo();
    // 背景变了，但按钮是自绘的、静态文本也不会自己重绘 —— 必须逐个 invalidate，
    // 否则只有背景换色、控件还挂着旧配色（看起来像“点了没反应”）
    theme::ApplyDarkTitle(g_main, !theme::EffectiveLight(theme::LoadMode()));
    RepaintAll();
}


// ---------------- 开机自启（只挂托盘，不偷偷跑主程序） ----------------
static bool AutoRunEnabled() {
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

static bool SetAutoRun(bool on) {
    HKEY k = NULL;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                        0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) != ERROR_SUCCESS)
        return false;
    bool ok = true;
    if (on) {
        std::wstring v = L"\"" + AppDirPath() + L"\\PyEditLaunch.exe\" --tray";
        ok = RegSetValueExW(k, L"PyEditTray", 0, REG_SZ, (const BYTE*)v.c_str(),
                            (DWORD)((v.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
        if (ok) {
            std::wstring cmd = L"\"" + AppDirPath() + L"\\PyEditLaunch.exe\" --tray";
            STARTUPINFOW si; ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
            PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof(pi));
            std::vector<wchar_t> b(cmd.begin(), cmd.end()); b.push_back(L'\0');
            if (CreateProcessW(NULL, b.data(), NULL, NULL, FALSE, 0, NULL,
                               AppDirPath().c_str(), &si, &pi)) {
                CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
            }
        }
    } else {
        RegDeleteValueW(k, L"PyEditTray");
    }
    RegCloseKey(k);
    return ok;
}

static void RefreshAfterPrefChange() {
    ApplyThemeColors();
    if (g_brBg) { DeleteObject(g_brBg); g_brBg = NULL; }
    g_brBg = CreateSolidBrush(C_BG);
    // 窗口类背景刷也跟着换：否则拉伸/重绘那一瞬间会闪一下上一套底色
    if (g_main) SetClassLongPtrW(g_main, GCLP_HBRBACKGROUND, (LONG_PTR)g_brBg);
    theme::ApplyDarkTitle(g_main, !theme::EffectiveLight(theme::LoadMode()));
    RefreshInfo();
    RepaintAll();
}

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
    BOOL ok = CreateProcessW(NULL, &mutableCmd[0], NULL, NULL, TRUE, CREATE_NO_WINDOW,
                             NULL, g_cwd.empty() ? NULL : g_cwd.c_str(), &si, &pi);
    CloseHandle(hW);
    if (!ok) {
        CloseHandle(hR);
        return false;
    }
    std::string acc;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(hR, buf, sizeof(buf), &got, NULL) && got > 0) acc.append(buf, got);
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
    for (int hive = 0; hive < 2; hive++) {
        HKEY root = (hive == 0) ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE;
        HKEY hk = NULL;
        if (RegOpenKeyExW(root, L"Software\\Python\\PythonCore", 0, KEY_READ, &hk) != ERROR_SUCCESS) continue;
        wchar_t ver[64];
        DWORD vi = 0, vsz = sizeof(ver), idx = 0;
        while (RegEnumKeyExW(hk, idx++, ver, &vsz, NULL, NULL, NULL, NULL) == ERROR_SUCCESS) {
            std::wstring sub = L"Software\\Python\\PythonCore\\" + std::wstring(ver) + L"\\InstallPath";
            HKEY hk2 = NULL;
            if (RegOpenKeyExW(root, sub.c_str(), 0, KEY_READ, &hk2) == ERROR_SUCCESS) {
                wchar_t val[MAX_PATH * 2];
                DWORD sz = sizeof(val), type = 0;
                if (RegQueryValueExW(hk2, L"ExecutablePath", NULL, &type, (LPBYTE)val, &sz) == ERROR_SUCCESS &&
                    type == REG_SZ && val[0] && FileExistsW(val)) {
                    RegCloseKey(hk2);
                    RegCloseKey(hk);
                    return val;
                }
                sz = sizeof(val);
                if (RegQueryValueExW(hk2, NULL, NULL, &type, (LPBYTE)val, &sz) == ERROR_SUCCESS && type == REG_SZ) {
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
    return std::wstring();
}

static std::wstring BundledPythonPath() {
    return AppDirPath() + L"\\python\\python.exe";
}
static bool BundledPythonEnabled() {
    std::wstring f = AppDirPath() + L"\\builtin_python.txt";
    if (!FileExistsW(f)) return true;    // 默认就用内置 Python（没文件也算开）
    std::string raw;
    if (!ReadWholeFile(f, raw)) return true;
    std::string s;
    for (size_t i = 0; i < raw.size(); i++) {
        char c = raw[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        s.push_back(c);
    }
    if (s.empty()) return true;
    if (s == "0" || s == "off" || s == "false" || s == "no" || s == "close" || s == "disable") return false;
    return true;
}

// 只找系统 Python，不碰内置的（没装系统 Python 就返回空）
static std::wstring FindSystemPython() {
    std::wstring p = PythonFromRegistry();
    if (!p.empty()) return p;

    wchar_t buf[MAX_PATH * 2];
    DWORD n = SearchPathW(NULL, L"python.exe", NULL, MAX_PATH * 2, buf, NULL);
    if (n > 0) return buf;

    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    for (int v = 313; v >= 37; v--) {
        std::wstring exe = std::wstring(lad) + L"\\Programs\\Python\\Python" + std::to_wstring(v) + L"\\python.exe";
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

static std::wstring FindPython() {
    std::wstring bundled = BundledPythonPath();
    bool hasBundled = FileExistsW(bundled);
    if (hasBundled && BundledPythonEnabled()) return bundled;
    std::wstring sys = FindSystemPython();
    if (!sys.empty()) return sys;
    if (hasBundled) return bundled;
    return std::wstring();
}

static std::wstring PythonVersion(const std::wstring& py) {
    if (py.empty()) return std::wstring();
    std::wstring out;
    if (!CaptureCmd(L"\"" + py + L"\" -c \"import sys;print('%d.%d.%d' % sys.version_info[:3])\"", out))
        return std::wstring();
    std::wstring t = TrimW(out);
    size_t nl = t.find(L'\n');
    if (nl != std::wstring::npos) t = TrimW(t.substr(0, nl));
    return t;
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

// 按钮右上角的小图标：线条画，不占资源、跟随主题色
// kind 0=更新(回转箭头) 1=反馈(对话气泡) 2=自动(时钟)
static void DrawCornerIcon(HDC dc, const RECT& rc, int kind, COLORREF col) {
    int sz = 13;
    int x1 = rc.right - 11, x0 = x1 - sz;
    int y0 = rc.top + 9, y1 = y0 + sz;
    if (x0 < rc.left + 4) return;
    HPEN pen = CreatePen(PS_SOLID, 2, col);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    switch (kind) {
    case 0: {   // 圆环 + 箭头
        Arc(dc, x0, y0, x1, y1, x1 - 1, (y0 + y1) / 2, (x0 + x1) / 2, y0);
        POINT a[3] = { { x0 + 1, y0 + 1 }, { x0 + 6, y0 + 1 }, { x0 + 2, y0 + 6 } };
        HBRUSH bb = CreateSolidBrush(col);
        HGDIOBJ obb = SelectObject(dc, bb);
        Polygon(dc, a, 3);
        SelectObject(dc, obb);
        DeleteObject(bb);
        break;
    }
    case 1: {   // 对话气泡
        RoundRect(dc, x0, y0, x1, y1 - 4, 4, 4);
        MoveToEx(dc, x0 + 3, y1 - 4, NULL);
        LineTo(dc, x0 + 3, y1);
        LineTo(dc, x0 + 8, y1 - 4);
        break;
    }
    default: {  // 时钟
        Ellipse(dc, x0, y0, x1, y1);
        int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
        MoveToEx(dc, cx, cy, NULL);
        LineTo(dc, cx, cy - 4);
        MoveToEx(dc, cx, cy, NULL);
        LineTo(dc, cx + 3, cy + 2);
        break;
    }
    }
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
}

static void DrawButton(DRAWITEMSTRUCT* dis) {
    // 隐藏按钮：跟窗口底色一模一样，什么也不画，肉眼完全看不见
    if (dis->CtlID == 1199) {
        HBRUSH gb = CreateSolidBrush(C_BG);
        FillRect(dis->hDC, &dis->rcItem, gb);
        DeleteObject(gb);
        return;
    }
    bool disabled = IsWindowEnabled(dis->hwndItem) == FALSE;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool hover = (g_hovBtn == dis->hwndItem) && !pressed && !disabled;
    COLORREF fill = pressed ? C_PANEL_HI : (hover ? C_PANEL_HI : C_PANEL);
    if (pressed) fill = C_BORDER;                 // 按下去压暗一格，手感更实
    COLORREF border = (hover || pressed) ? C_ACCENT : C_BORDER;
    COLORREF text = C_TEXT;
    if (disabled) {
        // 不能按的要一眼看出来：底色压平、边框收掉、字退成灰
        fill = C_BG;
        border = C_BORDER;
        text = C_BORDER;
    }

    int rad = theme::LoadRound() ? 8 : 0;
    // 圆角裁掉的四角先擦成窗口底色。这里现建现用，不依赖缓存的背景刷：
    // 切主题后如果刷子还没重建，旧刷子会把四角涂成上一套配色（看着就是四个白角）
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

    const bool focused = (GetFocus() == dis->hwndItem);
    const bool isAccent = ((UINT)dis->CtlID == (UINT)ID_BTN_ACCENT);

    wchar_t label[64];
    GetWindowTextW(dis->hwndItem, label, 64);
    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC, text);
    SelectObject(dis->hDC, g_fontUI);
    RECT rc = dis->rcItem;

    if (isAccent) {
        // 强调色按钮左边放一个实心色点：光看文字「强调色：蓝」看不出到底是多蓝
        int cy = (rc.top + rc.bottom) / 2, cx = rc.left + 16;
        HBRUSH ab = CreateSolidBrush(C_ACCENT);
        HGDIOBJ ob2 = SelectObject(dis->hDC, ab);
        HGDIOBJ op2 = SelectObject(dis->hDC, GetStockObject(NULL_PEN));
        Ellipse(dis->hDC, cx - 5, cy - 5, cx + 5, cy + 5);
        SelectObject(dis->hDC, op2);
        SelectObject(dis->hDC, ob2);
        DeleteObject(ab);
        rc.left += 22;
    }

    DrawTextW(dis->hDC, label, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // 「检查更新 / 反馈 / 自动检查更新」右上角补个小图标：光一排文字太空
    {
        UINT cid = (UINT)dis->CtlID;
        int kind = -1;
        if (cid == (UINT)ID_BTN_UPDATE || cid == (UINT)ID_BTN_FEEDBACK ||
            cid == (UINT)ID_BTN_AUTOUPD || cid == (UINT)ID_BTN_TIMEDUPD ||
            cid == (UINT)ID_BTN_OFFLINE || cid == (UINT)ID_BTN_KEEPSTATE || cid == (UINT)ID_BTN_COMP) {
            kind = (cid == (UINT)ID_BTN_UPDATE) ? 0 : (cid == (UINT)ID_BTN_FEEDBACK ? 1 : 2);
        }
        if (kind >= 0) {
            bool on = (cid == (UINT)ID_BTN_AUTOUPD) ? AutoUpdEnabled()
                    : (cid == (UINT)ID_BTN_OFFLINE) ? OfflineMode()
                    : (cid == (UINT)ID_BTN_KEEPSTATE) ? KeepStateEnabled() : true;
            COLORREF ic = pressed ? C_ACCENT : (on ? C_DIM : C_BORDER);
            if (hover) ic = C_ACCENT;
            if (disabled) ic = C_BORDER;
            DrawCornerIcon(dis->hDC, dis->rcItem, kind, ic);
        }
    }

    if (focused) {
        // Tab 走到哪颗按钮要看得见，不然键盘操作等于盲走
        RECT fr = dis->rcItem;
        InflateRect(&fr, -3, -3);
        HPEN fp = CreatePen(PS_SOLID, 1, C_ACCENT);
        HGDIOBJ ofp = SelectObject(dis->hDC, fp);
        HGDIOBJ ofb = SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
        RoundRect(dis->hDC, fr.left, fr.top, fr.right, fr.bottom, rad, rad);
        SelectObject(dis->hDC, ofb);
        SelectObject(dis->hDC, ofp);
        DeleteObject(fp);
    }
}


// ---------------- 「更新」标题旁的 ⓘ ----------------
// 定时检查这名字看不出是干嘛的，旁边放一个圆圈感叹号，鼠标移上去才说明，移开就没。
static HWND g_tipWnd = NULL;
static TOOLINFOW g_ti;
static bool g_tiAdded = false;
static RECT g_circleRc = {0, 0, 0, 0};

static const wchar_t* kTipText =
    L"定时检查：让 Windows 任务计划每 6 小时拉起一次更新器，"
    L"替你查有没有新版本。\n关掉也没关系——程序每次启动还会自己查一次。";

static void EnsureTip(HWND owner) {
    if (!g_tipWnd) {
        g_tipWnd = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL,
                                   WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                   CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                   owner, NULL, g_inst, NULL);
        if (!g_tipWnd) return;
        ZeroMemory(&g_ti, sizeof(g_ti));
        g_ti.cbSize = sizeof(g_ti);
        g_ti.uFlags = TTF_TRACK | TTF_ABSOLUTE;
        g_ti.hwnd = owner;
        g_ti.uId = 1;
        g_ti.lpszText = (LPWSTR)kTipText;
        SendMessageW(g_tipWnd, TTM_ADDTOOLW, 0, (LPARAM)&g_ti);
        SendMessageW(g_tipWnd, TTM_SETMAXTIPWIDTH, 0, (LPARAM)300);
        g_tiAdded = true;
    }
}

static void TipShow(bool show) {
    if (!g_tipWnd) { if (!show) return; }
    if (show) {
        EnsureTip(g_main);
        if (!g_tipWnd) return;
        POINT p;
        p.x = g_circleRc.right + 6;
        p.y = g_circleRc.bottom + 2;
        ClientToScreen(g_main, &p);
        SendMessageW(g_tipWnd, TTM_TRACKPOSITION, 0, MAKELPARAM(p.x, p.y));
        SendMessageW(g_tipWnd, TTM_TRACKACTIVATE, TRUE, (LPARAM)&g_ti);
    } else if (g_tipWnd) {
        SendMessageW(g_tipWnd, TTM_TRACKACTIVATE, FALSE, (LPARAM)&g_ti);
    }
}

// 在「更新」标题右边画一个 15px 的圆，里面一个感叹号
static void DrawSecInfoDot(HDC dc, HWND sec, COLORREF col) {
    (void)sec;
    if (IsRectEmpty(&g_secRc[3])) return;
    RECT r = g_secRc[3];
    HDC mem = NULL;
    SIZE sz = {0, 0};
    SelectObject(dc, g_fontUI);
    GetTextExtentPoint32W(dc, L"更新", 2, &sz);
    int cx = r.left + sz.cx + 12;
    int cy = r.top + (r.bottom - r.top) / 2;
    int rad = 8;
    g_circleRc.left = cx - rad;
    g_circleRc.right = cx + rad;
    g_circleRc.top = cy - rad;
    g_circleRc.bottom = cy + rad;

    HPEN pen = CreatePen(PS_SOLID, 1, col);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, g_circleRc.left, g_circleRc.top, g_circleRc.right + 1, g_circleRc.bottom + 1);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);

    SelectObject(dc, g_fontUI);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, col);
    RECT tr = g_circleRc;
    // 圈里那颗 i 用固定 8pt 粗体：以前借用设置字号，字号一调大，字比圈还高，
    // 「i」直接糊在圈线上，看着像画糊了
    static HFONT fDot = NULL;
    if (!fDot) fDot = MakeFont(8, FW_BOLD, L"Segoe UI");
    HGDIOBJ od = SelectObject(dc, fDot ? fDot : g_fontUI);
    DrawTextW(dc, L"i", -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, od);
    (void)mem;
}


// ---------------- 字号滑块 ----------------
// 字号用 +/− 一颗颗点太累，改成两条能拖的滑块：
//   上面一条管主程序（编辑器），下面一条只管这个设置窗口。
static RECT g_sldRc[2] = { {0,0,0,0}, {0,0,0,0} };
static int  g_sldDrag = -1;
static HWND g_sldEdit[2] = { NULL, NULL };   // 滑块右边的数字框，打字比拖准
static bool g_sldSync = false;               // 程序改数字时别回头当成用户输入

static void RebuildUiFonts(HWND hWnd) {
    HFONT of = g_fontUI, ot = g_fontTitle, om = g_fontMono;
    g_fontUI = MakeFont(BtnPt(), FW_NORMAL, L"Microsoft YaHei UI");
    g_fontTitle = MakeFont(BtnPt() + 4, FW_SEMIBOLD, L"Microsoft YaHei UI");
    g_fontMono = MakeFont(g_uiPt, FW_NORMAL, L"Consolas");
    if (g_fontBtn) DeleteObject(g_fontBtn);
    g_fontBtn = MakeFont(BtnPt(), FW_NORMAL, L"Microsoft YaHei UI");
    if (g_title) SendMessageW(g_title, WM_SETFONT, (WPARAM)g_fontTitle, TRUE);
    if (g_info) SendMessageW(g_info, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
    for (int i = 0; i < 26; i++)
        if (g_btns[i]) SendMessageW(g_btns[i], WM_SETFONT, (WPARAM)(g_fontBtn ? g_fontBtn : g_fontUI), TRUE);
    for (int i = 0; i < 4; i++)
        if (g_hTabs[i]) SendMessageW(g_hTabs[i], WM_SETFONT, (WPARAM)(g_fontBtn ? g_fontBtn : g_fontUI), TRUE);
    for (int i = 0; i < 4; i++)
        if (g_sec[i]) SendMessageW(g_sec[i], WM_SETFONT, (WPARAM)(g_fontBtn ? g_fontBtn : g_fontUI), TRUE);
    for (int i = 0; i < 2; i++)
        if (g_sldEdit[i]) SendMessageW(g_sldEdit[i], WM_SETFONT, (WPARAM)g_fontUI, TRUE);
    if (of) DeleteObject(of);
    if (ot) DeleteObject(ot);
    if (om) DeleteObject(om);
    (void)hWnd;
}

static void DrawSlider(HDC dc, const RECT& r, const wchar_t* label, int v, int lo, int hi) {
    if (IsRectEmpty(&r)) return;
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_fontUI);
    SetTextColor(dc, C_DIM);
    RECT rt = r;
    DrawTextW(dc, label, -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // 数字交给右边的输入框，这里只画轨道
    // 轨道
    int lx = r.left + 96, rx = r.right - 58;
    if (rx - lx < 40) { lx = r.left + 60; rx = r.right - 52; }
    if (rx <= lx) return;
    int cy = (r.top + r.bottom) / 2;
    int th = 4;
    HBRUSH tb = CreateSolidBrush(C_BORDER);
    RECT track = { lx, cy - th / 2, rx, cy + th / 2 };
    HRGN tr = CreateRoundRectRgn(track.left, track.top, track.right + 1, track.bottom + 1, th, th);
    SelectClipRgn(dc, tr);
    FillRect(dc, &track, tb);
    SelectClipRgn(dc, NULL);
    DeleteObject(tr);

    int kn = (v - lo) * 100 / (hi - lo);
    if (kn < 0) kn = 0;
    if (kn > 100) kn = 100;
    int kx = lx + (rx - lx) * kn / 100;

    // 已填充的一段
    HBRUSH ab = CreateSolidBrush(C_ACCENT);
    RECT fill = { lx, cy - th / 2, kx, cy + th / 2 };
    if (fill.right > fill.left) {
        HRGN fr = CreateRoundRectRgn(fill.left, fill.top, fill.right + 1, fill.bottom + 1, th, th);
        SelectClipRgn(dc, fr);
        FillRect(dc, &fill, ab);
        SelectClipRgn(dc, NULL);
        DeleteObject(fr);
    }
    DeleteObject(ab);
    DeleteObject(tb);

    // 圆钮
    HBRUSH kb = CreateSolidBrush(C_ACCENT);
    HGDIOBJ ob = SelectObject(dc, kb);
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, kx - 7, cy - 7, kx + 7, cy + 7);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(kb);
}

// commit=false：拖动过程中只改数值、局部重画，不重建字体也不重排窗口。
// 以前拖一下就走整套重排，字号一大整窗跟着重画，看着就是「闪 + 背景突然变白」。
static void SliderSetValue(int which, int v, bool commit = true);
// 数字框：回车/失焦就把值落下去（这时候才重建字体、重排一次）
static LRESULT CALLBACK SldEditProc(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR)
{
    if (m == WM_MOUSEWHEEL) {
        HWND p = GetParent(h);
        if (p) return SendMessageW(p, WM_MOUSEWHEEL, wp, lp);
    }
    int which = (int)(id - 300);
    if (m == WM_KEYDOWN && wp == VK_RETURN) {
        wchar_t b[8] = L"";
        GetWindowTextW(h, b, 8);
        int v = _wtoi(b);
        if (v > 0) SliderSetValue(which, v, true);
        SetFocus(g_main);
        return 0;
    }
    if (m == WM_KEYDOWN && wp == VK_ESCAPE) {
        wchar_t b[8]; swprintf_s(b, L"%d", which == 0 ? g_fontPt : g_uiPt);
        g_sldSync = true; SetWindowTextW(h, b); g_sldSync = false;
        SetFocus(g_main);
        return 0;
    }
    if (m == WM_KILLFOCUS) {
        wchar_t b[8] = L"";
        GetWindowTextW(h, b, 8);
        int v = _wtoi(b);
        if (v > 0) SliderSetValue(which, v, true);
        else { wchar_t t[8]; swprintf_s(t, L"%d", which == 0 ? g_fontPt : g_uiPt);
               g_sldSync = true; SetWindowTextW(h, t); g_sldSync = false; }
        return 0;
    }
    return DefSubclassProc(h, m, wp, lp);
}

static void SliderSetValue(int which, int v, bool commit) {
    if (which == 0) {
        if (v < 6) v = 6;
        if (v > 72) v = 72;
        if (v == g_fontPt) return;
        g_fontPt = v;
        SavePrefs();
        if (!commit) {
            InvalidateRect(g_main, &g_sldRc[0], FALSE);
            if (g_sldEdit[0]) { g_sldSync = true; wchar_t b[8]; swprintf_s(b, L"%d", g_fontPt); SetWindowTextW(g_sldEdit[0], b); g_sldSync = false; }
            return;
        }
        RefreshInfo();
        if (g_sldEdit[0]) { g_sldSync = true; wchar_t b[8]; swprintf_s(b, L"%d", g_fontPt); SetWindowTextW(g_sldEdit[0], b); g_sldSync = false; }
    } else {
        if (v < 8) v = 8;
        if (v > 40) v = 40;
        if (v == g_uiPt) return;
        g_uiPt = v;
        char buf[16];
        sprintf_s(buf, "%d", g_uiPt);
        theme::SetPrefKey("uifont", buf);
        if (g_sldEdit[1]) { g_sldSync = true; wchar_t b[8]; swprintf_s(b, L"%d", g_uiPt); SetWindowTextW(g_sldEdit[1], b); g_sldSync = false; }
        if (!commit) {
            InvalidateRect(g_main, &g_sldRc[1], FALSE);
            return;
        }
        RebuildUiFonts(g_main);
        RefreshInfo();
        // 行高跟字号走，得重新排一遍位置
        {
            RECT rc;
            GetClientRect(g_main, &rc);
            SendMessageW(g_main, WM_SIZE, SIZE_RESTORED, MAKELPARAM(rc.right, rc.bottom));
        }
        RepaintAll();
    }
    InvalidateRect(g_main, NULL, FALSE);
}

// 拖完了才应用：重建字体 + 重排一次，拖动过程中一次都不碰
static void SliderCommit(int which) {
    if (which == 0) {
        RefreshInfo();
        InvalidateRect(g_main, &g_sldRc[0], FALSE);
        return;
    }
    RebuildUiFonts(g_main);
    RefreshInfo();
    RECT rc;
    GetClientRect(g_main, &rc);
    SendMessageW(g_main, WM_SIZE, SIZE_RESTORED, MAKELPARAM(rc.right, rc.bottom));
    RepaintAll();
}

static bool SliderHit(int which, POINT pt, int* outVal) {
    RECT r = g_sldRc[which];
    if (IsRectEmpty(&r)) return false;
    if (pt.y < g_viewTop || pt.y > g_viewBottom) return false;
    if (!PtInRect(&r, pt)) return false;
    int lx = r.left + 96, rx = r.right - 58;
    if (rx - lx < 40) { lx = r.left + 60; rx = r.right - 52; }
    int v = 0;
    if (rx > lx) {
        int kn = (pt.x - lx) * 100 / (rx - lx);
        if (kn < 0) kn = 0;
        if (kn > 100) kn = 100;
        int lo = (which == 0) ? 6 : 8, hi = (which == 0) ? 72 : 40;
        v = lo + (hi - lo) * kn / 100;
    }
    if (outVal) *outVal = v;
    return true;
}

static void RefreshInfo() {
    if (!g_info) return;
    std::wstring s = L"Python 编辑器  版本 " + std::wstring(APP_VER_TEXT) + L"      ";
    if (g_python.empty()) {
        s += L"Python 未检测到";
    } else {
        bool isBundled = (g_python.find(AppDirPath() + L"\\python\\") == 0);
        s += L"Python " + g_pyVer + (isBundled ? L"（内置）" : L"（系统）");
    }
    if (!g_verArg.empty() && g_verArg != std::wstring(APP_VER))
        s += L"   ⚠ 组件版本不一致，请重装安装包";
    else if (!PathFileExistsW((AppDirPath() + L"\\Updater.exe").c_str()))
        s += L"   ⚠ 缺 Updater.exe";
    SetWindowTextW(g_info, s.c_str());
    if (g_btns[6]) {
        const wchar_t* mt = (g_modeKind == 2) ? L"默认打开方式：Python 直跑（不经启动器）"
                                             : ((g_modeKind == 1) ? L"默认打开方式：运行" : L"默认打开方式：编辑");
        SetWindowTextW(g_btns[6], mt);
    }
    if (g_btns[19]) SetWindowTextW(g_btns[19], OfflineMode() ? L"离线模式：开" : L"离线模式：关");
    if (g_btns[20]) SetWindowTextW(g_btns[20], KeepStateEnabled() ? L"更新后保持状态：开" : L"更新后保持状态：关");
    if (g_btns[25]) SetWindowTextW(g_btns[25], RestoreUiEnabled() ? L"更新后恢复原窗口：开" : L"更新后恢复原窗口：关");
    if (g_btns[7]) {
        int m = theme::LoadMode();
        // 当前生效的那一项前面打勾，点没点上能一眼看出来
        SetWindowTextW(g_btns[7],  m == THEME_SYSTEM ? L"✓ 跟随系统" : L"跟随系统");
        SetWindowTextW(g_btns[8],  m == THEME_LIGHT  ? L"✓ 白色"      : L"白色");
        SetWindowTextW(g_btns[9],  m == THEME_DARK   ? L"✓ 黑色"      : L"黑色");
        COLORREF cc = theme::LoadCustomColor();
        wchar_t buf[64];
        if (m == THEME_CUSTOM)
            swprintf_s(buf, L"✓ 自定义  #%02X%02X%02X", GetRValue(cc), GetGValue(cc), GetBValue(cc));
        else
            swprintf_s(buf, L"自定义  #%02X%02X%02X", GetRValue(cc), GetGValue(cc), GetBValue(cc));
        SetWindowTextW(g_btns[10], buf);
    }
    if (g_btns[11]) {
        std::wstring t = std::wstring(L"高亮色：") + theme::AccentLabel();
        SetWindowTextW(g_btns[11], t.c_str());
    }
    if (g_btns[12])
        SetWindowTextW(g_btns[12], theme::LoadRound() ? L"界面：圆角" : L"界面：直角");
    if (g_btns[13])
        SetWindowTextW(g_btns[13], CompleteEnabled() ? L"代码补全：开" : L"代码补全：关");
    if (g_btns[14])
        SetWindowTextW(g_btns[14], AutoRunEnabled() ? L"开机自启：开" : L"开机自启：关");
    if (g_btns[17])
        SetWindowTextW(g_btns[17], AutoUpdEnabled() ? L"自动检查更新：开" : L"自动检查更新：关");
    if (g_btns[18]) {
        LONG t = g_timedOn;
        SetWindowTextW(g_btns[18], t == 1 ? L"定时检查：开" : (t == 0 ? L"定时检查：关" : L"定时检查：…"));
    }
    // 组件那颗：装没装直接站在按钮上，别让人点一下才知道自己已经装过了
    if (g_btns[23]) {
        SetWindowTextW(g_btns[23], CompInstalled() ? L"代码块组件：已装（点一下卸掉）" : L"安装「代码块」组件");
        InvalidateRect(g_btns[23], NULL, TRUE);
    }
    ApplyGates();
}


// ---------------- 分类标签页布局（固定标签栏 + 可滚内容区 + 固定底部版本栏） ----------------
static int LayoutPagePass(bool place, int pad, int gap, int rowH, int secH,
                          int viewTop, int viewBottom, int contentW, int W) {
    int y = 0;
    if (g_btnGhost) MoveWindow(g_btnGhost, W - 3, viewBottom + 4, 2, 2, FALSE);
    for (int i = 0; i < 4; i++) SetRectEmpty(&g_secRc[i]);
    SetRectEmpty(&g_sldRc[0]);
    SetRectEmpty(&g_sldRc[1]);

    int halfW = (contentW - gap) / 2;
    auto btn = [&](int i, int col, int cols) {
        if (i < 0 || i >= 26) return;
        int cw = (cols == 1) ? contentW : halfW;
        int cx = pad + col * (cw + gap);
        if (place) {
            RECT r = { cx, viewTop + y - g_scrollY, cx + cw, viewTop + y - g_scrollY + rowH };
            bool onTab = (BtnTabIndex(i) == g_curTab);
            bool vis = onTab && r.top >= viewTop - 1 && r.bottom <= viewBottom + 1;
            if (vis) {
                MoveWindow(g_btns[i], r.left, r.top, r.right - r.left, r.bottom - r.top, TRUE);
                ShowWindow(g_btns[i], SW_SHOW);
            } else {
                ShowWindow(g_btns[i], SW_HIDE);
                MoveWindow(g_btns[i], cx, -2000, cw, rowH, FALSE);
            }
        }
    };
    auto advanceRow = [&]() { y += rowH + gap; };

    if (g_curTab == 0) {
        if (place) g_secRc[1] = { pad, viewTop + y - g_scrollY, pad + contentW, viewTop + y - g_scrollY + secH };
        y += secH;
        for (int k = 0; k < 2; k++) {
            if (place) {
                RECT r = { pad, viewTop + y - g_scrollY, pad + contentW, viewTop + y - g_scrollY + rowH };
                g_sldRc[k] = r;
                int ew = 50, eh = rowH - 8; if (eh < 22) eh = 22;
                if (g_sldEdit[k]) {
                    MoveWindow(g_sldEdit[k], r.right - ew, r.top + (rowH - eh) / 2, ew, eh, TRUE);
                    if (r.top >= viewTop - 1 && r.bottom <= viewBottom + 1) ShowWindow(g_sldEdit[k], SW_SHOW);
                    else ShowWindow(g_sldEdit[k], SW_HIDE);
                }
            }
            advanceRow();
        }
        y += 4;
        for (int rr = 0; rr < 2; rr++) {
            btn(7 + rr * 2, 0, 2); btn(8 + rr * 2, 1, 2); advanceRow();
        }
        btn(11, 0, 2); btn(12, 1, 2); advanceRow();
    } else if (g_curTab == 1) {
        if (place) g_secRc[0] = { pad, viewTop + y - g_scrollY, pad + contentW, viewTop + y - g_scrollY + secH };
        y += secH;
        btn(0, 0, 2); btn(1, 1, 2); advanceRow();
        btn(2, 0, 2); btn(3, 1, 2); advanceRow();
    } else if (g_curTab == 2) {
        if (place) g_secRc[2] = { pad, viewTop + y - g_scrollY, pad + contentW, viewTop + y - g_scrollY + secH };
        y += secH;
        btn(13, 0, 2); btn(14, 1, 2); advanceRow();
        btn(6, 0, 1); advanceRow();
        btn(23, 0, 1); advanceRow();
        if (g_pybcUnlock && g_hPybcBtn) {
            if (place) {
                RECT r = { pad, viewTop + y - g_scrollY, pad + contentW, viewTop + y - g_scrollY + rowH };
                if (r.top >= viewTop - 1 && r.bottom <= viewBottom + 1) {
                    MoveWindow(g_hPybcBtn, pad, r.top, contentW, rowH, TRUE);
                    ShowWindow(g_hPybcBtn, SW_SHOW);
                } else {
                    ShowWindow(g_hPybcBtn, SW_HIDE);
                    MoveWindow(g_hPybcBtn, pad, -2000, contentW, rowH, FALSE);
                }
            }
            advanceRow();
        }
    } else {
        if (place) g_secRc[3] = { pad, viewTop + y - g_scrollY, pad + contentW, viewTop + y - g_scrollY + secH };
        y += secH;
        btn(15, 0, 2); btn(16, 1, 2); advanceRow();
        btn(17, 0, 2); btn(18, 1, 2); advanceRow();
        btn(19, 0, 2); btn(20, 1, 2); advanceRow();   // 19 离线模式，20 更新后保持状态
        btn(25, 0, 2); btn(24, 1, 2); advanceRow();    // 25 更新后恢复原窗口，24 更新源设置…
    }
    return y + 4;
}

static void LayoutSettingsPage() {
    if (!g_main) return;
    RECT rc; GetClientRect(g_main, &rc);
    int W = rc.right, H = rc.bottom;
    int pad = 18, gap = 10;
    int fullW = W - pad * 2;
    int rowH = (BtnPt() > 9) ? 38 : 36;
    int secH = 30;
    int footH = 54;
    MoveWindow(g_title, pad, 10, fullW - 210, 32, TRUE);
    int tabY = 48, tabH = 36;
    int tabW = (fullW - gap * 3) / 4;
    for (int i = 0; i < 4; i++) {
        if (g_hTabs[i]) {
            MoveWindow(g_hTabs[i], pad + i * (tabW + gap), tabY, tabW, tabH, TRUE);
            ShowWindow(g_hTabs[i], SW_SHOW);
        }
    }
    int viewTop = tabY + tabH + 10;
    int viewBottom = H - footH - 8;
    if (viewBottom < viewTop + 60) viewBottom = viewTop + 60;
    g_viewTop = viewTop; g_viewBottom = viewBottom;

    if (g_info) {
        MoveWindow(g_info, pad, H - footH + 4, fullW - 14, footH - 10, TRUE);
        ShowWindow(g_info, SW_SHOW);
    }

    for (int i = 0; i < 26; i++) if (g_btns[i]) ShowWindow(g_btns[i], SW_HIDE);
    for (int i = 0; i < 2; i++) if (g_sldEdit[i]) ShowWindow(g_sldEdit[i], SW_HIDE);
    if (g_hPybcBtn) ShowWindow(g_hPybcBtn, SW_HIDE);

    int contentW = fullW - 16;
    int contentH = LayoutPagePass(false, pad, gap, rowH, secH, viewTop, viewBottom, contentW, W);
    int visH = viewBottom - viewTop;
    g_maxScroll = contentH - visH;
    if (g_maxScroll < 0) g_maxScroll = 0;
    if (g_scrollY > g_maxScroll) g_scrollY = g_maxScroll;
    if (g_scrollY < 0) g_scrollY = 0;
    LayoutPagePass(true, pad, gap, rowH, secH, viewTop, viewBottom, contentW, W);

    int sbX = W - pad - 8;
    g_vsbTrack = { sbX, viewTop, sbX + 8, viewBottom };
    if (g_maxScroll > 0 && visH > 40) {
        int th = visH * visH / (visH + g_maxScroll);
        if (th < 30) th = 30;
        int maxT = visH - th;
        int ty = viewTop + (maxT > 0 ? (g_scrollY * maxT / g_maxScroll) : 0);
        g_vsbThumb = { sbX, ty, sbX + 8, ty + th };
    } else {
        SetRectEmpty(&g_vsbThumb);
    }
    InvalidateRect(g_main, NULL, FALSE);
}

static void DrawTabButton(DRAWITEMSTRUCT* dis) {
    int idx = dis->CtlID - ID_TAB_BASE;
    bool sel = (idx == g_curTab);
    bool hov = (g_hovBtn == dis->hwndItem);
    HDC dc = dis->hDC;
    RECT rc = dis->rcItem;
    HBRUSH bb = CreateSolidBrush(C_BG);
    FillRect(dc, &rc, bb); DeleteObject(bb);
    RECT body = { rc.left, rc.top + 2, rc.right, rc.bottom - 2 };
    COLORREF fill = sel ? C_PANEL : (hov ? C_PANEL_HI : C_BG);
    HBRUSH bf = CreateSolidBrush(fill);
    FillRect(dc, &body, bf); DeleteObject(bf);
    if (sel) {
        RECT bar = { rc.left + 8, rc.bottom - 4, rc.right - 8, rc.bottom - 1 };
        HBRUSH ba = CreateSolidBrush(C_ACCENT);
        FillRect(dc, &bar, ba); DeleteObject(ba);
    }
    wchar_t txt[64] = L"";
    GetWindowTextW(dis->hwndItem, txt, 63);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, sel ? C_TEXT : C_DIM);
    SelectObject(dc, g_fontBtn ? g_fontBtn : g_fontUI);
    DrawTextW(dc, txt, -1, &body, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static HWND g_paramDlg = NULL;
static bool g_paramOk = false;
static std::wstring g_paramInput;
static HWND g_paramEdit = NULL;

static LRESULT CALLBACK ParamDlgProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        HFONT f = g_fontUI ? g_fontUI : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        HWND tip = CreateWindowExW(0, L"STATIC", L"请输入更新源设置参数（哈希参数，或参数口令）：",
                                   WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                                   16, 14, 436, 24, h, NULL, g_inst, NULL);
        SendMessageW(tip, WM_SETFONT, (WPARAM)f, TRUE);
        g_paramEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                      16, 44, 436, 28, h, (HMENU)5001, g_inst, NULL);
        SendMessageW(g_paramEdit, WM_SETFONT, (WPARAM)f, TRUE);
        HWND okB = CreateWindowExW(0, L"BUTTON", L"确定", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                   264, 86, 88, 30, h, (HMENU)5002, g_inst, NULL);
        HWND noB = CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                   364, 86, 88, 30, h, (HMENU)5003, g_inst, NULL);
        SendMessageW(okB, WM_SETFONT, (WPARAM)f, TRUE);
        SendMessageW(noB, WM_SETFONT, (WPARAM)f, TRUE);
        return 0;
    }
    case WM_COMMAND: {
        int cid = LOWORD(w);
        if (cid == 5002 || cid == 1) {
            wchar_t b[256] = L"";
            if (g_paramEdit) GetWindowTextW(g_paramEdit, b, 255);
            g_paramInput = b; g_paramOk = true;
            DestroyWindow(h);
        } else if (cid == 5003 || cid == 2) {
            g_paramOk = false; DestroyWindow(h);
        }
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)w, TRANSPARENT); SetTextColor((HDC)w, C_TEXT);
        return (LRESULT)g_brBg;
    case WM_ERASEBKGND: {
        RECT rc; GetClientRect(h, &rc); FillRect((HDC)w, &rc, g_brBg); return 1;
    }
    case WM_CLOSE:
        g_paramOk = false; DestroyWindow(h); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static std::string Sha256HexOfStr(const std::string& data) {
    HCRYPTPROV prov = 0; HCRYPTHASH hh = 0; std::string out;
    if (!CryptAcquireContextW(&prov, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return out;
    if (CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hh)) {
        if (CryptHashData(hh, (const BYTE*)data.data(), (DWORD)data.size(), 0)) {
            BYTE d[32]; DWORD len = 32;
            if (CryptGetHashParam(hh, HP_HASHVAL, d, &len, 0) && len == 32) {
                const char* hx = "0123456789abcdef";
                for (int i = 0; i < 32; i++) { out.push_back(hx[d[i] >> 4]); out.push_back(hx[d[i] & 15]); }
            }
        }
        CryptDestroyHash(hh);
    }
    CryptReleaseContext(prov, 0);
    return out;
}

static bool PromptAndOpenUpdChanCfg(HWND owner) {
    // 参数内置在程序内：从设置页点击「更新源设置…」直接用内置参数哈希打开，不再要求手动输入。
    // 命令行 Updater.exe --updcfg=<参数或哈希> 的外部打开方式仍然保留可用。
    std::wstring upd = AppDirPath() + L"\\Updater.exe";
    if (!PathFileExistsW(upd.c_str())) {
        MessageBoxW(owner, L"安装目录里没有 Updater.exe，请先重装一次安装包。", L"更新源设置", MB_OK | MB_ICONWARNING);
        return false;
    }
    ShellExecuteW(owner, L"open", upd.c_str(),
                  L"--updcfg=06f4a08e7ee6a19dc209faa266a789a19bdd46a2181bfc0beb0bfbb31fa6f4f3",
                  AppDirPath().c_str(), SW_SHOWNORMAL);
    return true;
}

static DWORD WINAPI DetectProc(LPVOID) {
    std::wstring py = FindPython();
    std::wstring ver = PythonVersion(py);
    static std::wstring s_py, s_ver;
    s_py = py;
    s_ver = ver;
    PostMessageW(g_main, WM_APP_PYDONE, 0, 0);
    return 0;
}

static void DoDetect() {
    if (InterlockedExchange(&g_busy, 1) != 0) return;
    SetWindowTextW(g_info, L"正在检测 Python…");
    if (!RunDetachedThread(DetectProc, NULL)) InterlockedExchange(&g_busy, 0);
}

static void OpenPath(const std::wstring& p) {
    if (!p.empty()) ShellExecuteW(NULL, L"open", p.c_str(), NULL, NULL, SW_SHOWNORMAL);
}

static std::wstring g_themeSig;
// 主题可能被别的进程改掉（主程序里切、库管理里切），这里轮询一次就同步
static void ReloadThemeIfChanged() {
    if (!g_main) return;
    wchar_t sig[96];
    swprintf_s(sig, L"%d|%d|%d|%d", theme::LoadMode(), theme::EffectiveLight(theme::LoadMode()) ? 1 : 0,
               (int)theme::LoadAccent(), theme::LoadRound() ? 1 : 0);
    if (g_themeSig == sig) return;
    g_themeSig = sig;
    ApplyThemeColors();
    if (g_brBg) { DeleteObject(g_brBg); g_brBg = NULL; }
    g_brBg = CreateSolidBrush(C_BG);
    RefreshInfo();
    theme::ApplyDarkTitle(g_main, !theme::EffectiveLight(theme::LoadMode()));
    RepaintAll();
}

// ---------------- 反馈窗 ----------------
// 内容加密后直接写进仓库 feedback 分支的 反馈.txt。
// 写权限和密钥通过编译宏注入（仓库源码里是空串），没注入的构建自动退回「打开 GitHub 提交页」。
#ifndef PYEDIT_FB_TOKEN_A
#define PYEDIT_FB_TOKEN_A ""
#endif
#ifndef PYEDIT_FB_TOKEN_B
#define PYEDIT_FB_TOKEN_B ""
#endif
#ifndef PYEDIT_FB_KEY_A
#define PYEDIT_FB_KEY_A ""
#endif
#ifndef PYEDIT_FB_KEY_B
#define PYEDIT_FB_KEY_B ""
#endif

static HWND g_hFb = NULL, g_hFbEdit = NULL, g_hFbSend = NULL, g_hFbCancel = NULL;

static const char* kFbTokA = PYEDIT_FB_TOKEN_A;
static const char* kFbTokB = PYEDIT_FB_TOKEN_B;
static const char* kFbKeyA = PYEDIT_FB_KEY_A;
static const char* kFbKeyB = PYEDIT_FB_KEY_B;

#define WM_FB_DONE (WM_APP + 90)   // wParam: 1 成功 / 0 失败；lParam = new std::wstring(提示)

static std::string B64Enc(const std::string& in) {
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    o.reserve((in.size() + 2) / 3 * 4);
    size_t i = 0;
    while (i + 3 <= in.size()) {
        unsigned v = ((unsigned char)in[i] << 16) | ((unsigned char)in[i + 1] << 8) | (unsigned char)in[i + 2];
        o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += t[v & 63];
        i += 3;
    }
    if (i + 1 == in.size()) {
        unsigned v = ((unsigned char)in[i] << 16);
        o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63]; o += "==";
    } else if (i + 2 == in.size()) {
        unsigned v = ((unsigned char)in[i] << 16) | ((unsigned char)in[i + 1] << 8);
        o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63]; o += t[(v >> 6) & 63]; o += '=';
    }
    return o;
}

static std::string B64Dec(const std::string& in) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::string o;
    int buf = 0, bits = 0;
    for (char c : in) {
        if (c == '=' || c == '\r' || c == '\n' || c == ' ') continue;
        int v = val(c);
        if (v < 0) continue;
        buf = (buf << 6) | v; bits += 6;
        if (bits >= 8) { bits -= 8; o += (char)((buf >> bits) & 0xFF); }
    }
    return o;
}

static std::string MaskBytes(const std::string& in, const std::string& key) {
    if (key.empty()) return in;
    std::string o(in.size(), 0);
    for (size_t i = 0; i < in.size(); i++)
        o[i] = (char)(in[i] ^ key[i % key.size()] ^ (char)((0x5B + i * 31) & 0xFF));
    return o;
}

static bool SplitUrl(const std::wstring& url, std::wstring& host, std::wstring& path) {
    const std::wstring pre = L"https://";
    if (url.compare(0, pre.size(), pre) != 0) return false;
    std::wstring rest = url.substr(pre.size());
    size_t sl = rest.find(L'/');
    if (sl == std::wstring::npos) { host = rest; path = L"/"; return true; }
    host = rest.substr(0, sl);
    path = rest.substr(sl);
    return true;
}

// 把网络层的失败原因记一笔，用户那边连不上的时候有据可查
static void NetLog(const char* tag, const char* url, int err) {
    wchar_t p[MAX_PATH * 2] = L"";
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH * 2)) return;
    std::wstring dir = std::wstring(p) + L"\\PyEditor";
    CreateDirectoryW(dir.c_str(), NULL);
    std::wstring f = dir + L"\\netlog.txt";
    HANDLE h = CreateFileW(f.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    char line[512];
    int n = sprintf_s(line, sizeof(line), "%04d-%02d-%02d %02d:%02d:%02d [%s] err=%d %s\r\n",
                      st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                      tag, err, url ? url : "");
    if (n > 0) { DWORD wr = 0; WriteFile(h, line, (DWORD)n, &wr, NULL); }
    CloseHandle(h);
}

// 返回 HTTP 状态码；网络层失败返回 0
static int HttpReq(const wchar_t* method, const std::wstring& url, const std::string& body,
                   const std::string& token, std::string& out) {
    out.clear();
    std::wstring host, path;
    if (!SplitUrl(url, host, path)) return 0;
    std::string urlA = WideToUtf8(url);
    HINTERNET inet = InternetOpenW(L"PyEdit/1.0", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!inet) { NetLog("InternetOpen", urlA.c_str(), (int)GetLastError()); return 0; }
    // 断网别耗人：WinINet 默认连 60 秒、收 30 秒，一台连着 WiFi 但没外网的机器
    // 能让「同步中…」转到几分钟。这里压到「连 6 秒、收发 12 秒」，没网就立刻报没网。
    {
        DWORD toConnect = 6000, toIO = 12000;
        InternetSetOptionW(inet, INTERNET_OPTION_CONNECT_TIMEOUT, &toConnect, sizeof(toConnect));
        InternetSetOptionW(inet, INTERNET_OPTION_SEND_TIMEOUT, &toIO, sizeof(toIO));
        InternetSetOptionW(inet, INTERNET_OPTION_RECEIVE_TIMEOUT, &toIO, sizeof(toIO));
    }
    int code = 0;
    HINTERNET conn = InternetConnectW(inet, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT,
                                      NULL, NULL, INTERNET_SERVICE_HTTP, 0, 0);
    if (!conn) NetLog("Connect", urlA.c_str(), (int)GetLastError());
    if (conn) {
        HINTERNET req = HttpOpenRequestW(conn, method, path.c_str(), NULL, NULL, NULL,
                                         INTERNET_FLAG_SECURE | INTERNET_FLAG_RELOAD |
                                         INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_UI, 0);
        if (req) {
            std::string hdr = "Accept: application/vnd.github+json\r\nContent-Type: application/json\r\n";
            if (!token.empty()) hdr += "Authorization: token " + token + "\r\n";
            std::wstring wh(hdr.begin(), hdr.end());
            // 真凶在系统这边：WinINet 的 HttpSendRequestW 一旦在自定义头里看到
            // Authorization，就直接返回 12150（ERROR_HTTP_HEADER_NOT_FOUND），
            // 连接和 TLS 都是好的，所以 curl 通、程序不通。改成先用
            // HttpAddRequestHeadersW 把整个头挂到请求上，再用「无头」方式发送。
            HttpAddRequestHeadersW(req, wh.c_str(), (DWORD)-1,
                                   HTTP_ADDREQ_FLAG_ADD | HTTP_ADDREQ_FLAG_REPLACE);
            BOOL ok = HttpSendRequestW(req, NULL, 0,
                                       body.empty() ? NULL : (LPVOID)body.data(), (DWORD)body.size());
            if (ok) {
                DWORD sc = 0, sl2 = sizeof(sc);
                if (!HttpQueryInfoW(req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER,
                                    &sc, &sl2, NULL))
                    NetLog("QueryStatus", urlA.c_str(), (int)GetLastError());
                code = (int)sc;
                if (code == 0) NetLog("Send", urlA.c_str(), 0);
                char buf[4096];
                DWORD rd = 0;
                while (InternetReadFile(req, buf, sizeof(buf), &rd) && rd > 0)
                    out.append(buf, rd);
            } else {
                NetLog("SendRequest", urlA.c_str(), (int)GetLastError());
            }
            InternetCloseHandle(req);
        }
        InternetCloseHandle(conn);
    }
    InternetCloseHandle(inet);
    return code;
}

static std::string JsonStrField(const std::string& js, const char* key) {
    std::string k = std::string("\"") + key + "\"";
    size_t p = js.find(k);
    if (p == std::string::npos) return "";
    p = js.find(':', p + k.size());
    if (p == std::string::npos) return "";
    p++;
    while (p < js.size() && (js[p] == ' ' || js[p] == '\t' || js[p] == '\r' || js[p] == '\n')) p++;
    if (p >= js.size() || js[p] != '"') return "";
    p++;
    std::string o;
    while (p < js.size() && js[p] != '"') {
        if (js[p] == '\\' && p + 1 < js.size()) {
            // GitHub 的 content 字段是按 60 字符一段、用 \n 隔开的，
            // 以前把 \n 当成字母 n 塞回去，base64 就被污染了，解出来是乱码
            char e = js[p + 1];
            if (e == 'n') o += '\n';
            else if (e == 'r') o += '\r';
            else if (e == 't') o += '\t';
            else if (e == 'u' && p + 5 < js.size()) {
                char hx[5] = { js[p + 2], js[p + 3], js[p + 4], js[p + 5], 0 };
                int cp = (int)strtol(hx, NULL, 16);
                o += (cp > 0 && cp < 128) ? (char)cp : '?';
                p += 6;
                continue;
            } else o += e;
            p += 2;
        }
        else o += js[p++];
    }
    return o;
}

static std::wstring JsonEscW(const std::string& s) {
    std::wstring o;
    for (char c : s) {
        if (c == '"' || c == '\\') { o += L'\\'; o += (wchar_t)c; }
        else if (c == '\n') o += L"\\n";
        else if (c == '\r') continue;
        else o += (wchar_t)(unsigned char)c;
    }
    return o;
}

// ---------------- 本地反馈库 feedback.db ----------------
// 一行一条，制表符分隔：id \t 时间 \t 版本 \t 系统 \t 状态(0 未修 / 1 已修) \t 内容
static std::wstring FbDbPath() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH * 2);
    std::wstring dir = std::wstring(p) + L"\\PyEditor";
    CreateDirectoryW(dir.c_str(), NULL);
    return dir + L"\\feedback.db";
}

static std::string FbEsc(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c == '\r') continue;
        else if (c == '\t') o += "\\t";
        else o += c;
    }
    return o;
}

static std::string FbUnesc(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char n = s[++i];
            if (n == 'n') o += '\n';
            else if (n == 't') o += '\t';
            else o += n;
        } else o += s[i];
    }
    return o;
}

static std::string ReadAllFileA(const std::wstring& path) {
    std::string out;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return out;
    char buf[8192];
    DWORD rd = 0;
    while (ReadFile(f, buf, sizeof(buf), &rd, NULL) && rd > 0) out.append(buf, rd);
    CloseHandle(f);
    return out;
}

static bool WriteRawFileA(const std::wstring& path, const std::string& data) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                           NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    bool ok = (WriteFile(f, data.data(), (DWORD)data.size(), &wr, NULL) != 0) &&
              (wr == (DWORD)data.size());
    CloseHandle(f);
    return ok;
}

// 先写 .tmp 再整份换上去：写到一半断电、或者杀软正盯着文件，
// 原来的 CREATE_ALWAYS 会把 feedback.db 截成空文件，之前的反馈就全没了
static bool WriteAllFileA(const std::wstring& path, const std::string& data) {
    std::wstring tmp = path + L".tmp";
    if (WriteRawFileA(tmp, data)) {
        if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        DeleteFileW(tmp.c_str());   // 换不过去（目标被占用之类）就走老路
    }
    return WriteRawFileA(path, data);
}

struct FbRow { int id; std::string ts, ver, os, text; int st; std::string img; std::string vid; };

static std::vector<FbRow> FbParse(const std::string& db) {
    std::vector<FbRow> rows;
    size_t p = 0;
    while (p < db.size()) {
        size_t e = db.find('\n', p);
        if (e == std::string::npos) e = db.size();
        std::string ln = db.substr(p, e - p);
        p = e + 1;
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        if (ln.empty() || ln[0] == '#') continue;
        std::vector<std::string> f;
        size_t q = 0;
        for (;;) {
            size_t t = ln.find('\t', q);
            if (t == std::string::npos) { f.push_back(ln.substr(q)); break; }
            f.push_back(ln.substr(q, t - q));
            q = t + 1;
        }
        if (f.size() < 6) continue;
        FbRow r;
        r.id = atoi(f[0].c_str());
        r.ts = f[1]; r.ver = f[2]; r.os = f[3];
        r.st = atoi(f[4].c_str());
        r.text = FbUnesc(f[5]);
        if (f.size() >= 7) r.img = f[6];
        if (f.size() >= 8) r.vid = f[7];
        if (r.id > 0) rows.push_back(r);
    }
    return rows;
}

static std::string FbRowsText(const std::vector<FbRow>& rows) {
    std::string out;
    for (size_t i = 0; i < rows.size(); i++) {
        const FbRow& r = rows[i];
        out += std::to_string(r.id) + "\t" + r.ts + "\t" + r.ver + "\t" + r.os + "\t" +
               std::to_string(r.st) + "\t" + FbEsc(r.text) + "\t" + r.img + "\t" + r.vid + "\r\n";
    }
    return out;
}

static int FbDbAdd(const std::string& ver, const std::string& os, const std::string& text) {
    std::wstring path = FbDbPath();
    std::vector<FbRow> rows = FbParse(ReadAllFileA(path));
    int maxId = 0;
    for (size_t i = 0; i < rows.size(); i++) if (rows[i].id > maxId) maxId = rows[i].id;
    SYSTEMTIME st; GetLocalTime(&st);
    char ts[32];
    sprintf_s(ts, "%04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay,
              st.wHour, st.wMinute, st.wSecond);
    FbRow r;
    r.id = maxId + 1; r.ts = ts; r.ver = ver; r.os = os; r.st = 0; r.text = text;
    rows.push_back(r);
    // 落盘失败要如实告诉调用方（返回 0），别嘴上说"已存进本地反馈库"、其实一条没写
    if (!WriteAllFileA(path, FbRowsText(rows))) return 0;
    return r.id;
}

// 已修的从库里删掉，没修的原样保留
static int FbDbPurge(const std::vector<int>& ids) {
    if (ids.empty()) return 0;
    std::wstring path = FbDbPath();
    std::vector<FbRow> all = FbParse(ReadAllFileA(path));
    std::vector<FbRow> keep;
    int n = 0;
    for (size_t i = 0; i < all.size(); i++) {
        bool kill = false;
        for (size_t j = 0; j < ids.size(); j++) if (ids[j] == all[i].id) { kill = true; break; }
        if (kill) n++; else keep.push_back(all[i]);
    }
    if (n) WriteAllFileA(path, FbRowsText(keep));
    return n;
}

static std::wstring FbImgDir() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH * 2);
    std::wstring dir = std::wstring(p) + L"\\PyEditor\\fbimg";
    CreateDirectoryW(dir.c_str(), NULL);
    return dir;
}

// 给某一号反馈挂一张图片（文件名形如 img12.png）
static bool FbDbSetImg(int id, const std::string& img) {
    std::wstring path = FbDbPath();
    std::vector<FbRow> rows = FbParse(ReadAllFileA(path));
    bool hit = false;
    for (size_t i = 0; i < rows.size(); i++) if (rows[i].id == id) { rows[i].img = img; hit = true; }
    if (hit) WriteAllFileA(path, FbRowsText(rows));
    return hit;
}

static int FbDbPending() {
    int n = 0;
    std::vector<FbRow> all = FbParse(ReadAllFileA(FbDbPath()));
    for (size_t i = 0; i < all.size(); i++) if (all[i].st == 0) n++;
    return n;
}

// 库里有没有一条「同样的内容、还没发出去」的：断网时用户习惯性猛点发送，
// 以前每点一次就多一条一模一样的，一个没网的晚上能攒出十几条重复反馈。
// 只认一小时内那几条——真过了一阵子又碰到同一个 bug，还是该记一笔新时间。
static long long FbTsSec(const std::string& ts) {
    int Y = 0, M = 0, D = 0, h = 0, mi = 0, s = 0;
    if (sscanf_s(ts.c_str(), "%d-%d-%d %d:%d:%d", &Y, &M, &D, &h, &mi, &s) != 6) return -1;
    struct tm t;
    ZeroMemory(&t, sizeof(t));
    t.tm_year = Y - 1900; t.tm_mon = M - 1; t.tm_mday = D;
    t.tm_hour = h; t.tm_min = mi; t.tm_sec = s; t.tm_isdst = -1;
    return (long long)mktime(&t);
}

static int FbDbFindPending(const std::string& text) {
    std::vector<FbRow> all = FbParse(ReadAllFileA(FbDbPath()));
    long long now = (long long)time(NULL);
    for (size_t i = all.size(); i-- > 0;) {
        if (all[i].st != 0 || all[i].text != text) continue;
        long long t = FbTsSec(all[i].ts);
        if (t > 0 && now >= t && now - t <= 3600) return all[i].id;
    }
    return 0;
}

static const std::wstring kFbDbApi  = L"https://api.github.com/repos/1lbh1/python-editor/contents/feedback.db";
static const std::wstring kFbFixApi = L"https://api.github.com/repos/1lbh1/python-editor/contents/fixed.txt";

// 覆盖式写一个文本文件到 feedback 分支
static int GhPutText(const std::wstring& api, const std::string& text,
                     const std::string& msg, const std::string& token, bool skipIfExists = false) {
    std::string bodyOut;
    int code = HttpReq(L"GET", api + L"?ref=feedback", "", token, bodyOut);
    std::string sha;
    if (code == 200) {
        if (skipIfExists) return 200;   // 图片传过一次就不用再传
        sha = JsonStrField(bodyOut, "sha");
    } else if (code != 404) return code;
    std::string payload = "{\"message\":\"" + msg + "\",\"content\":\"" + B64Enc(text) +
                          "\",\"branch\":\"feedback\"";
    if (!sha.empty()) payload += ",\"sha\":\"" + sha + "\"";
    payload += "}";
    bodyOut.clear();
    return HttpReq(L"PUT", api, payload, token, bodyOut);
}

// 先按 fixed.txt 把已修的条目删掉，再把整库传上去
// 删除本地待发送队列里指定 id 的行（发送成功后调用）；removeAtt=true 时顺带清理本地缓存附件
static void FbDbRemoveIds(const std::vector<int>& ids, bool removeAtt) {
    if (ids.empty()) return;
    std::wstring path = FbDbPath();
    std::vector<FbRow> all = FbParse(ReadAllFileA(path));
    std::vector<FbRow> keep;
    for (size_t i = 0; i < all.size(); i++) {
        bool hit = false;
        for (size_t j = 0; j < ids.size(); j++) if (ids[j] == all[i].id) { hit = true; break; }
        if (!hit) { keep.push_back(all[i]); continue; }
        if (removeAtt) {
            if (!all[i].img.empty()) {
                std::wstring p = FbImgDir() + L"\\" + std::wstring(all[i].img.begin(), all[i].img.end());
                DeleteFileW(p.c_str());
            }
            if (!all[i].vid.empty()) {
                std::wstring p = FbImgDir() + L"\\" + std::wstring(all[i].vid.begin(), all[i].vid.end());
                DeleteFileW(p.c_str());
            }
        }
    }
    WriteAllFileA(path, FbRowsText(keep));
}

static bool FbDbSetAtt(int id, const std::string& img, const std::string& vid) {
    std::wstring path = FbDbPath();
    std::vector<FbRow> rows = FbParse(ReadAllFileA(path));
    bool hit = false;
    for (size_t i = 0; i < rows.size(); i++) if (rows[i].id == id) { rows[i].img = img; rows[i].vid = vid; hit = true; }
    if (hit) WriteAllFileA(path, FbRowsText(rows));
    return hit;
}

// 本地 feedback.db 现在只当「待发送队列」：发一条成功就从本地删一条，成功的不留在本地
static bool FbLocalQueueEmpty() {
    return FbParse(ReadAllFileA(FbDbPath())).empty();
}

// 内容哈希做附件云端固定名：重试时名字不变，已传过的附件直接跳过，不会重复传大视频
static std::string FbAttHashName(const std::string& data, const std::string& ext) {
    unsigned long long h = 14695981039346656037ULL;
    for (size_t i = 0; i < data.size(); i++) {
        h ^= (unsigned char)data[i];
        h *= 1099511628211ULL;
    }
    char hexs[32];
    sprintf_s(hexs, "%llx", h);
    return std::string("att_") + hexs + ext;
}

static bool FbCopyAtt(const std::wstring& srcPath, const std::wstring& dstPath) {
    if (srcPath.empty()) return true;
    return CopyFileW(srcPath.c_str(), dstPath.c_str(), FALSE) != 0;
}

// 合并追加到云端 feedback.db（绝不拿本地剩余队列覆盖云端，防止把已发的其它反馈顶掉）
static std::string FbSyncNow(bool upload) {
    (void)upload;
    if (FbLocalQueueEmpty()) {
        // 本地没有待发反馈时（如双击同步反馈.bat），仍按 fixed.txt 清理云端已解决的反馈，已解决的从库里删掉
        std::string tok2 = std::string(kFbTokA) + kFbTokB;
        if (tok2.empty()) return "NOBUILD";
        std::string bo;
        int fc2 = HttpReq(L"GET", kFbFixApi + L"?ref=feedback", "", tok2, bo);
        if (fc2 == 0) return "NET";
        if (fc2 != 200) return "OK";
        std::string fx = B64Dec(JsonStrField(bo, "content"));
        std::vector<int> fids;
        size_t p2 = 0;
        while (p2 < fx.size()) {
            size_t e2 = fx.find_first_of("\r\n", p2);
            std::string ln = fx.substr(p2, (e2 == std::string::npos ? fx.size() : e2) - p2);
            p2 = (e2 == std::string::npos) ? fx.size() : e2 + 1;
            if (ln.empty() || ln[0] == '#') continue;
            int id = atoi(ln.c_str());
            if (id > 0) fids.push_back(id);
        }
        bo.clear();
        int gc2 = HttpReq(L"GET", kFbDbApi + L"?ref=feedback", "", tok2, bo);
        if (gc2 == 200 && !fids.empty()) {
            std::vector<FbRow> cr = FbParse(B64Dec(JsonStrField(bo, "content")));
            std::vector<FbRow> keep;
            for (size_t i = 0; i < cr.size(); i++) {
                bool kill = false;
                for (size_t j = 0; j < fids.size(); j++) if (fids[j] == cr[i].id) { kill = true; break; }
                if (!kill) keep.push_back(cr[i]);
            }
            if (keep.size() != cr.size()) {
                int pc = GhPutText(kFbDbApi, FbRowsText(keep), "feedback-db-clean-fixed", tok2);
                if (pc == 200 || pc == 201) return "OK";
                return (pc == 0) ? "NET" : "REMAIN";
            }
        }
        return "OK";
    }
    std::string token = std::string(kFbTokA) + kFbTokB;
    if (token.empty()) return "NOBUILD";
    std::string bodyOut;
    int fc = HttpReq(L"GET", kFbFixApi + L"?ref=feedback", "", token, bodyOut);
    if (fc == 0) return "NET";
    std::vector<int> fixedIds;
    if (fc == 200) {
        std::string txt = B64Dec(JsonStrField(bodyOut, "content"));
        size_t p = 0;
        while (p < txt.size()) {
            size_t e = txt.find_first_of("\r\n", p);
            std::string ln = txt.substr(p, (e == std::string::npos ? txt.size() : e) - p);
            p = (e == std::string::npos) ? txt.size() : e + 1;
            if (ln.empty() || ln[0] == '#') continue;
            int id = atoi(ln.c_str());
            if (id > 0) fixedIds.push_back(id);
        }
    }

    // 拉云端现有库做合并基底
    bodyOut.clear();
    int gc = HttpReq(L"GET", kFbDbApi + L"?ref=feedback", "", token, bodyOut);
    std::vector<FbRow> cloudRows;
    if (gc == 200) {
        std::string cloudTxt = B64Dec(JsonStrField(bodyOut, "content"));
        cloudRows = FbParse(cloudTxt);
    } else if (gc == 404) {
        cloudRows.clear();
    } else if (gc == 0) {
        return "NET";
    } else {
        return "HTTP" + std::to_string(gc);
    }

    int maxId = 0;
    for (size_t i = 0; i < cloudRows.size(); i++) if (cloudRows[i].id > maxId) maxId = cloudRows[i].id;
    for (size_t i = 0; i < fixedIds.size(); i++) if (fixedIds[i] > maxId) maxId = fixedIds[i];

    // 云端已修条目顺手在云端库清掉
    if (!fixedIds.empty()) {
        std::vector<FbRow> keepC;
        for (size_t i = 0; i < cloudRows.size(); i++) {
            bool kill = false;
            for (size_t j = 0; j < fixedIds.size(); j++) if (fixedIds[j] == cloudRows[i].id) { kill = true; break; }
            if (!kill) keepC.push_back(cloudRows[i]);
        }
        cloudRows = keepC;
    }

    std::vector<FbRow> localRows = FbParse(ReadAllFileA(FbDbPath()));
    std::vector<FbRow> toAppend;
    std::vector<int> localIdsToRemove;     // 本轮结束后本地应移除的原 id（附件字段要换成原附件路径来删本地文件）
    std::vector<std::string> localImgsToClean, localVidsToClean;
    bool netBreak = false, putFail = false;

    for (size_t i = 0; i < localRows.size(); i++) {
        const FbRow& lr = localRows[i];
        // 防重：云端已有同时间同内容的条目（例如上次本地删库前已传过），本地直接销账
        bool alreadyCloud = false;
        for (size_t j = 0; j < cloudRows.size(); j++) {
            if (cloudRows[j].text == lr.text && cloudRows[j].ts == lr.ts) { alreadyCloud = true; break; }
        }
        if (alreadyCloud) {
            localIdsToRemove.push_back(lr.id);
            localImgsToClean.push_back(lr.img); localVidsToClean.push_back(lr.vid);
            continue;
        }

        FbRow nr = lr;
        int newId = ++maxId;
        nr.id = newId;
        bool rowOk = true;

        if (!lr.img.empty()) {
            size_t dot = lr.img.find_last_of('.');
            std::wstring lp = FbImgDir() + L"\\" + std::wstring(lr.img.begin(), lr.img.end());
            std::string bin = ReadAllFileA(lp);
            if (!bin.empty()) {
                std::string cname = FbAttHashName(bin, (dot != std::string::npos) ? lr.img.substr(dot) : std::string(".png"));
                std::wstring wname(cname.begin(), cname.end());
                std::wstring api = L"https://api.github.com/repos/1lbh1/python-editor/contents/fbimg/" + wname;
                int ic = GhPutText(api, bin, "feedback-image", token, true);
                if (ic == 200 || ic == 201) nr.img = cname;
                else { rowOk = false; putFail = true; if (ic == 0) netBreak = true; }
            }
        }
        if (!rowOk && netBreak) break;

        if (rowOk && !lr.vid.empty()) {
            std::string ext;
            size_t dot = lr.vid.find_last_of('.');
            if (dot != std::string::npos) ext = lr.vid.substr(dot);
            std::wstring lp = FbImgDir() + L"\\" + std::wstring(lr.vid.begin(), lr.vid.end());
            std::string bin = ReadAllFileA(lp);
            if (!bin.empty()) {
                std::string cname = FbAttHashName(bin, ext);
                std::wstring wname(cname.begin(), cname.end());
                std::wstring api = L"https://api.github.com/repos/1lbh1/python-editor/contents/fbvideo/" + wname;
                int vc = GhPutText(api, bin, "feedback-video", token, true);
                if (vc == 200 || vc == 201) nr.vid = cname;
                else { rowOk = false; putFail = true; if (vc == 0) netBreak = true; }
            }
        }
        if (!rowOk) {
            if (netBreak) break;
            continue;
        }
        toAppend.push_back(nr);
    }

    bool dbSaved = false;
    if (!netBreak && !toAppend.empty()) {
        std::vector<FbRow> merged = cloudRows;
        for (size_t i = 0; i < toAppend.size(); i++) {
            merged.push_back(toAppend[i]);
            // 本地队列里原 id 对应行，成功传上去后本地删除
        }
        int c = GhPutText(kFbDbApi, FbRowsText(merged), "feedback-db", token);
        if (c == 200 || c == 201) {
            dbSaved = true;
            for (size_t i = 0; i < localRows.size(); i++) {
                const FbRow& lr = localRows[i];
                // 已存在云端的在上面已加进 localIdsToRemove；这里把本次成功 append 的本地原行也加进去
                bool inRemove = false;
                for (size_t j = 0; j < localIdsToRemove.size(); j++) if (localIdsToRemove[j] == lr.id) { inRemove = true; break; }
                if (inRemove) continue;
                bool matched = false;
                for (size_t j = 0; j < toAppend.size(); j++) {
                    if (toAppend[j].text == lr.text && toAppend[j].ts == lr.ts) { matched = true; break; }
                }
                if (matched) {
                    localIdsToRemove.push_back(lr.id);
                    localImgsToClean.push_back(lr.img); localVidsToClean.push_back(lr.vid);
                }
            }
        } else {
            if (c == 0) netBreak = true;
        }
    } else if (toAppend.empty() && !putFail && !netBreak) {
        // 没有需要新传的（可能全是已存在云端的重复项）
        dbSaved = true;
    }

    if (!localIdsToRemove.empty()) {
        FbDbRemoveIds(localIdsToRemove, false);
        for (size_t i = 0; i < localImgsToClean.size(); i++) {
            if (localImgsToClean[i].empty()) continue;
            std::wstring p = FbImgDir() + L"\\" + std::wstring(localImgsToClean[i].begin(), localImgsToClean[i].end());
            DeleteFileW(p.c_str());
        }
        for (size_t i = 0; i < localVidsToClean.size(); i++) {
            if (localVidsToClean[i].empty()) continue;
            std::wstring p = FbImgDir() + L"\\" + std::wstring(localVidsToClean[i].begin(), localVidsToClean[i].end());
            DeleteFileW(p.c_str());
        }
    }

    if (FbLocalQueueEmpty()) return "OK";
    if (netBreak) return "NET";
    return "REMAIN";
}

// 后台三档自动重试（独立隐藏进程 PySettings.exe /fbsend，关反馈窗也不中断）
// 档 1：10 秒一次最多 100 次；档 2：400 秒一次最多 100 次；档 3：1800 秒一次最多 100 次；
// 三档全部不行才弹一次「网络错误」。期间全程零弹窗；用户再点发送会唤醒立即重试。
static void KickFeedbackWorker();

static int FbWorkerMain() {
    HANDLE hMutex = CreateMutexW(NULL, TRUE, L"Local\\PyEditFbWorkerMutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }
    HANDLE hKick = CreateEventW(NULL, FALSE, FALSE, L"Local\\PyEditFbKickEvent");
    const DWORD intervals[3] = { 10000, 400000, 1800000 };
    int tier = 0, triesInTier = 0;

    while (!FbLocalQueueEmpty()) {
        FbSyncNow(true);
        if (FbLocalQueueEmpty()) break;      // 成功：本地已删干净，直接静默退出
        triesInTier++;
        if (triesInTier >= 100) {
            if (tier < 2) { tier++; triesInTier = 0; }
            else {
                MessageBoxW(NULL, L"网络错误：反馈自动重试三档后仍未上传成功。\n\n内容已保存在本地待发送队列，网络恢复后点发送会再次自动补发。",
                            L"反馈", MB_ICONWARNING | MB_TOPMOST);
                if (hKick) CloseHandle(hKick);
                ReleaseMutex(hMutex); CloseHandle(hMutex);
                return 1;
            }
        }
        if (hKick) {
            DWORD wr = WaitForSingleObject(hKick, intervals[tier]);
            if (wr == WAIT_OBJECT_0) { tier = 0; triesInTier = 0; }  // 新反馈来了，立刻重试并从头走档
        } else {
            Sleep(intervals[tier]);
        }
    }
    if (hKick) CloseHandle(hKick);
    ReleaseMutex(hMutex); CloseHandle(hMutex);
    return 0;
}

static void KickFeedbackWorker() {
    // 先尝试唤醒已在后台睡觉的 worker，让它马上带着最新队列去传
    HANDLE hEv = OpenEventW(EVENT_MODIFY_STATE, FALSE, L"Local\\PyEditFbKickEvent");
    if (hEv) { SetEvent(hEv); CloseHandle(hEv); }
    std::wstring exe = AppDirPath() + L"\\PySettings.exe";
    if (GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    STARTUPINFOW si; ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof(pi));
    std::wstring cmd = L"\"" + exe + L"\" /fbsend";
    if (CreateProcessW(exe.c_str(), &cmd[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, AppDirPath().c_str(), &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
}

static void EnsureLegacyLocalQueueCleaned() {
    // 旧版会把已发成功的反馈一直留在本地 feedback.db 里（那些早已同步到云端）；
    // 新版本地只放「待重试队列」，首次升级时把已同步的旧本地队列清掉，避免重复补发。
    if (theme::GetPrefKey("fbq_clean_v1") == "1") return;
    WriteAllFileA(FbDbPath(), "");
    theme::SetPrefKey("fbq_clean_v1", "1");
}

// 安装目录里备一个「同步反馈.bat」：程序传不上去的时候双击它就补传一次
static void EnsureSyncBat() {
    std::wstring bat = AppDirPath() + L"\\同步反馈.bat";
    if (GetFileAttributesW(bat.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    std::string t = "@echo off\r\ncd /d \"%~dp0\"\r\nstart \"\" \"PySettings.exe\" /syncfb\r\n";
    WriteAllFileA(bat, t);
}

static void CurVerOs(std::string& ver, std::string& os) {
    char v[32];
#if VER_REV > 0
    sprintf_s(v, "%d.%d.%d.%d", VER_MAJOR, VER_MINOR, VER_PATCH, VER_REV);
#else
    sprintf_s(v, "%d.%d.%d", VER_MAJOR, VER_MINOR, VER_PATCH);
#endif
    ver = v;
    char osv[128] = "";
    HKEY k;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                      0, KEY_READ, &k) == ERROR_SUCCESS) {
        wchar_t b[128] = L"";
        DWORD sz = sizeof(b), ty = 0;
        if (RegQueryValueExW(k, L"ProductName", NULL, &ty, (LPBYTE)b, &sz) == ERROR_SUCCESS) {
            std::string t = WideToUtf8(b);
            strncpy_s(osv, t.c_str(), sizeof(osv) - 1);
        }
        RegCloseKey(k);
    }
    os = osv;
}

// 装东西的时候给个沙漏，别让人以为没反应
struct CursorWait {
    HCURSOR old;
    explicit CursorWait(bool) { old = SetCursor(LoadCursor(NULL, IDC_WAIT)); }
    void Stop() { SetCursor(old); }
};

// ---------------- 「代码块」组件：从 GitHub 拉清单装进安装目录 ----------------
// 组件只是一个小清单文件，真正的积木界面在主程序里；装了它主程序才多出「代码块」按钮。
// 只认官方：清单里那句 sig 是写死在程序里的口令，别人照着抄一份也能有按钮，但改内容对不上就装不上。
static std::wstring CompDir() { return AppDirPath() + L"\\components\\blocks"; }
static std::wstring CompManifest() { return CompDir() + L"\\manifest.json"; }
static bool CompInstalled() {
    return GetFileAttributesW(CompManifest().c_str()) != INVALID_FILE_ATTRIBUTES;
}

static const char* kCompSig = "BLCK-1lbh1-official-9f2a";
static const wchar_t* kCompApi =
    L"https://api.github.com/repos/1lbh1/python-editor/contents/components/blocks/manifest.json";

// 装：拉清单 → 校验 sig → 写文件。返回空串表示成功
static std::wstring CompInstall() {
    std::string token = std::string(kFbTokA) + kFbTokB;
    std::string body;
    int code = HttpReq(L"GET", kCompApi, "", token, body);
    if (code != 200) return L"连不上 GitHub（" + std::to_wstring(code) + L"）";
    std::string txt = B64Dec(JsonStrField(body, "content"));
    if (txt.empty()) return L"清单内容是空的";
    if (txt.find("\"id\":\"blocks\"") == std::string::npos) return L"清单里的组件 id 不对";
    if (txt.find(kCompSig) == std::string::npos) return L"清单签名对不上，不是官方那份";
    SHCreateDirectoryExW(NULL, CompDir().c_str(), NULL);
    WriteAllFileA(CompManifest(), txt);
    return L"";
}

// 卸：连目录一起删掉，主程序下次启动就少那个按钮
static void CompRemove() {
    std::wstring d = CompDir();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            DeleteFileW((d + L"\\" + fd.cFileName).c_str());
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(d.c_str());
    RemoveDirectoryW((AppDirPath() + L"\\components").c_str());
}

static HWND g_hFbImgBtn = NULL, g_hFbImgTip = NULL;
static std::wstring g_fbImgFile;      // 这条反馈要附的图片（完整路径）

static void PickImage(HWND h) {
    wchar_t buf[MAX_PATH] = L"";
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = h;
    ofn.lpstrFilter = L"图片\0*.png;*.jpg;*.jpeg;*.bmp;*.gif\0所有文件\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;
    g_fbImgFile = buf;
    if (g_hFbImgTip) SetWindowTextW(g_hFbImgTip, (L"图片：" + g_fbImgFile.substr(g_fbImgFile.rfind(L'\\') + 1)).c_str());
}

static bool g_fbClassDone = false;
static HWND g_hFbVidBtn = NULL;
static std::wstring g_fbVidFile;

static void PickVideo(HWND h) {
    wchar_t buf[MAX_PATH] = L"";
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = h;
    ofn.lpstrFilter = L"视频文件\0*.mp4;*.mov;*.avi;*.wmv;*.mkv;*.webm\0所有文件\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;
    HANDLE hf = CreateFileW(buf, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    bool tooBig = false;
    if (hf != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER sz2; sz2.QuadPart = 0;
        if (GetFileSizeEx(hf, &sz2) && sz2.QuadPart > (unsigned long long)20 * 1024 * 1024) tooBig = true;
        CloseHandle(hf);
    }
    if (tooBig) {
        MessageBoxW(h, L"视频太大了：单个视频请控制在 20MB 以内（太长的话先剪短或压缩一下再附）。", L"附视频", MB_ICONINFORMATION);
        return;
    }
    g_fbVidFile = buf;
    std::wstring tip = L"视频：" + g_fbVidFile.substr(g_fbVidFile.rfind(L'\\') + 1);
    if (!g_fbImgFile.empty()) tip = L"已附图 + 视频";
    if (g_hFbImgTip) SetWindowTextW(g_hFbImgTip, tip.c_str());
}

static void RefreshFbAttTip() {
    if (!g_hFbImgTip) return;
    std::wstring s;
    if (!g_fbImgFile.empty()) s += L"图片：" + g_fbImgFile.substr(g_fbImgFile.rfind(L'\\') + 1);
    if (!g_fbVidFile.empty()) {
        if (!s.empty()) s += L"  ";
        s += L"视频：" + g_fbVidFile.substr(g_fbVidFile.rfind(L'\\') + 1);
    }
    if (s.empty()) s = L"可附图片 / 视频（≤20MB）；点发送直接提交，不弹窗";
    SetWindowTextW(g_hFbImgTip, s.c_str());
}

static bool EnqueueFeedbackAndKick(const std::string& u8, const std::wstring& imgPath, const std::wstring& vidPath) {
    std::string ver, os;
    CurVerOs(ver, os);
    int id = FbDbAdd(ver, os, u8);
    if (id <= 0) {
        MessageBoxW(NULL, L"本地待发送文件写不进去（磁盘满、没权限或被占用），这条暂时没存上，请检查磁盘后重发。", L"反馈", MB_ICONWARNING);
        return false;
    }
    std::string imgA, vidA;
    if (!imgPath.empty()) {
        std::wstring ext;
        size_t d = imgPath.rfind(L'.'); if (d != std::wstring::npos) ext = imgPath.substr(d);
        std::wstring nm = L"img" + std::to_wstring(id) + L"_" + std::to_wstring(GetTickCount()) + ext;
        std::wstring dst = FbImgDir() + L"\\" + nm;
        if (CopyFileW(imgPath.c_str(), dst.c_str(), FALSE)) imgA.assign(nm.begin(), nm.end());
    }
    if (!vidPath.empty()) {
        std::wstring ext;
        size_t d = vidPath.rfind(L'.'); if (d != std::wstring::npos) ext = vidPath.substr(d);
        std::wstring nm = L"vid" + std::to_wstring(id) + L"_" + std::to_wstring(GetTickCount()) + ext;
        std::wstring dst = FbImgDir() + L"\\" + nm;
        if (CopyFileW(vidPath.c_str(), dst.c_str(), FALSE)) vidA.assign(nm.begin(), nm.end());
    }
    if (!imgA.empty() || !vidA.empty()) FbDbSetAtt(id, imgA, vidA);
    KickFeedbackWorker();
    return true;
}

static void SubmitFeedback(HWND h) {
    int n = GetWindowTextLengthW(g_hFbEdit);
    std::wstring w((size_t)(n > 0 ? n : 0) + 1, L'\0');
    if (n > 0) GetWindowTextW(g_hFbEdit, &w[0], n + 1);
    w.resize((size_t)(n > 0 ? n : 0));
    std::string u8 = WideToUtf8(w);
    if (u8.empty() && g_fbImgFile.empty() && g_fbVidFile.empty()) return;   // 空的没内容直接忽略，不弹窗

    if (EnqueueFeedbackAndKick(u8, g_fbImgFile, g_fbVidFile)) {
        // 用户要求：点发送后自动发送，不弹任何窗口；成功不存本地、失败后台三档自动重试
        if (g_hFbEdit) SetWindowTextW(g_hFbEdit, L"");
        g_fbImgFile.clear(); g_fbVidFile.clear();
        DestroyWindow(h);
    }
}

static LRESULT CALLBACK FbProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_hFbEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
            0, 0, 10, 10, h, (HMENU)1301, NULL, NULL);
        int fbPt = g_uiPt > 12 ? 12 : g_uiPt;
        if (fbPt < 9) fbPt = 9;
        if (!g_fontFb) g_fontFb = MakeFont(fbPt, FW_NORMAL, L"Microsoft YaHei UI");
        if (!g_fontFbBtn) g_fontFbBtn = MakeFont(10, FW_NORMAL, L"Microsoft YaHei UI");
        SendMessageW(g_hFbEdit, WM_SETFONT, (WPARAM)g_fontFb, TRUE);
        SetWindowSubclass(g_hFbEdit, EditCtrlSubProc, 0, 0);
        g_hFbImgBtn = CreateWindowW(L"BUTTON", L"附图片",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                    0, 0, 10, 10, h, (HMENU)ID_FB_IMG, NULL, NULL);
        g_hFbVidBtn = CreateWindowW(L"BUTTON", L"附视频",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                    0, 0, 10, 10, h, (HMENU)ID_FB_VID, NULL, NULL);
        g_hFbSend = CreateWindowW(L"BUTTON", L"发送",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW | BS_DEFPUSHBUTTON,
                                  0, 0, 10, 10, h, (HMENU)ID_FB_SEND, NULL, NULL);
        g_hFbCancel = CreateWindowW(L"BUTTON", L"取消",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                    0, 0, 10, 10, h, (HMENU)ID_FB_CANCEL, NULL, NULL);
        g_hFbImgTip = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                                    0, 0, 10, 10, h, (HMENU)1302, NULL, NULL);
        SendMessageW(g_hFbImgBtn, WM_SETFONT, (WPARAM)g_fontFbBtn, TRUE);
        SendMessageW(g_hFbVidBtn, WM_SETFONT, (WPARAM)g_fontFbBtn, TRUE);
        SendMessageW(g_hFbSend, WM_SETFONT, (WPARAM)g_fontFbBtn, TRUE);
        SendMessageW(g_hFbCancel, WM_SETFONT, (WPARAM)g_fontFbBtn, TRUE);
        SendMessageW(g_hFbImgTip, WM_SETFONT, (WPARAM)g_fontFbBtn, TRUE);
        SetWindowSubclass(g_hFbImgBtn, (SUBCLASSPROC)BtnHoverProc, 1, 0);
        SetWindowSubclass(g_hFbVidBtn, (SUBCLASSPROC)BtnHoverProc, 4, 0);
        SetWindowSubclass(g_hFbSend, (SUBCLASSPROC)BtnHoverProc, 2, 0);
        SetWindowSubclass(g_hFbCancel, (SUBCLASSPROC)BtnHoverProc, 3, 0);
        g_fbImgFile.clear(); g_fbVidFile.clear();
        RefreshFbAttTip();
        SetFocus(g_hFbEdit);
        return 0;
    }
    case WM_SIZE: {
        int W = LOWORD(l), H = HIWORD(l), pad = 14, bh = 34, bw = 84;
        if (g_hFbEdit) MoveWindow(g_hFbEdit, pad, pad, W - pad * 2, H - pad * 2 - bh - 14, TRUE);
        int by = H - pad - bh;
        if (g_hFbImgBtn) MoveWindow(g_hFbImgBtn, pad, by, bw, bh, TRUE);
        if (g_hFbVidBtn) MoveWindow(g_hFbVidBtn, pad + bw + 8, by, bw, bh, TRUE);
        if (g_hFbSend) MoveWindow(g_hFbSend, W - pad - bw, by, bw, bh, TRUE);
        if (g_hFbCancel) MoveWindow(g_hFbCancel, W - pad - bw * 2 - 8, by, bw, bh, TRUE);
        int tipX = pad + bw * 2 + 16;
        int tipW = (W - pad - bw * 2 - 20) - tipX - 8;
        if (g_hFbImgTip) MoveWindow(g_hFbImgTip, tipX, by + 8, tipW > 60 ? tipW : 60, bh - 12, TRUE);
        return 0;
    }
    case WM_ERASEBKGND: {
        HDC dc = (HDC)w;
        RECT rc;
        GetClientRect(h, &rc);
        HBRUSH b = CreateSolidBrush(C_BG);
        FillRect(dc, &rc, b);
        DeleteObject(b);
        return 1;
    }
    case WM_DRAWITEM:
        DrawButton((DRAWITEMSTRUCT*)l);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == ID_FB_SEND) { SubmitFeedback(h); return 0; }
        if (LOWORD(w) == ID_FB_IMG) { PickImage(h); RefreshFbAttTip(); return 0; }
        if (LOWORD(w) == ID_FB_VID) { PickVideo(h); RefreshFbAttTip(); return 0; }
        if (LOWORD(w) == ID_FB_CANCEL || LOWORD(w) == IDCANCEL) { DestroyWindow(h); return 0; }
        break;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)w;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_PANEL);
        static HBRUSH b = NULL;
        if (!b) b = CreateSolidBrush(C_PANEL);
        return (LRESULT)b;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)w;
        SetTextColor(dc, C_DIM);
        SetBkColor(dc, C_BG);
        static HBRUSH b = NULL;
        if (!b) b = CreateSolidBrush(C_BG);
        return (LRESULT)b;
    }
    case WM_FB_DONE:
        return 0;   // 新发送流程直接后台重试，不再有任何成功/失败弹窗
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY:
        g_hFb = NULL; g_hFbEdit = NULL; g_hFbSend = NULL;
        g_hFbCancel = NULL; g_hFbImgBtn = NULL; g_hFbImgTip = NULL; g_hFbVidBtn = NULL;
        if (!(g_main && IsWindow(g_main))) PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static void OpenFeedback(HWND owner) {
    if (g_hFb && IsWindow(g_hFb)) { SetForegroundWindow(g_hFb); return; }
    if (!g_fbClassDone) {
        WNDCLASSW c; ZeroMemory(&c, sizeof(c));
        c.lpfnWndProc = FbProc;
        c.hInstance = GetModuleHandleW(NULL);
        c.hCursor = LoadCursor(NULL, IDC_ARROW);
        c.hbrBackground = g_brBg ? g_brBg : (HBRUSH)(COLOR_WINDOW + 1);
        c.hIcon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
        c.lpszClassName = L"PyFbWnd";
        RegisterClassW(&c);
        g_fbClassDone = true;
    }
    (void)owner;
    g_hFb = CreateWindowExW(WS_EX_APPWINDOW, L"PyFbWnd", L"反馈",
                            WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT,
                            680, 540, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!g_hFb) return;
    theme::ApplyDarkTitle(g_hFb, !theme::EffectiveLight(theme::LoadMode()));
    ShowWindow(g_hFb, SW_SHOW);
    UpdateWindow(g_hFb);
}

// ---------------- Beta 专属：使用一段时间后邀请填写调查问卷 ----------------
static HWND g_hSurvey = NULL, g_svEdit = NULL, g_svLbl3 = NULL, g_svOpt[3] = { NULL, NULL, NULL };
static int g_svChoice = 2;   // 0=有 1=没有 2=说不清
static bool g_svClassDone = false;
#define ID_SV_SEND   1411
#define ID_SV_CANCEL 1412
#define ID_SV_OPT1   1421

static void UpdateSurveyVis() {
        bool hasBug = (g_svChoice == 0);   // 只有选「有」才展开填写具体 bug
        if (g_svLbl3) {
            SetWindowTextW(g_svLbl3, hasBug ? L"请填一下有哪些 bug（说不上来也可以直接点确定）：" : L"");
            ShowWindow(g_svLbl3, hasBug ? SW_SHOW : SW_HIDE);
        }
        if (g_svEdit) ShowWindow(g_svEdit, hasBug ? SW_SHOW : SW_HIDE);
    }
static void UpdateSurveyOpts() {
    const wchar_t* marks[3] = { L"○  有", L"○  没有", L"○  说不清" };
    const wchar_t* ons[3]  = { L"●  有", L"●  没有", L"●  说不清" };
    for (int i = 0; i < 3; i++) {
        if (g_svOpt[i]) SetWindowTextW(g_svOpt[i], (i == g_svChoice) ? ons[i] : marks[i]);
    }
    UpdateSurveyVis();
}

static LRESULT CALLBACK SurveyProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        HFONT fUI = MakeFont(11, FW_NORMAL, L"Microsoft YaHei UI");
        HFONT fT  = MakeFont(14, FW_SEMIBOLD, L"Microsoft YaHei UI");
        CreateWindowExW(0, L"STATIC", L"简短调查问卷（Beta 版）", WS_CHILD | WS_VISIBLE | SS_LEFT,
                        0, 0, 10, 10, h, (HMENU)1501, NULL, NULL);
        CreateWindowExW(0, L"STATIC", L"1. 是否遇到非常明显的 bug？（单选）", WS_CHILD | WS_VISIBLE | SS_LEFT,
                        0, 0, 10, 10, h, (HMENU)1502, NULL, NULL);
        for (int i = 0; i < 3; i++) {
            g_svOpt[i] = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                         0, 0, 10, 10, h, (HMENU)(INT_PTR)(ID_SV_OPT1 + i), NULL, NULL);
            SetWindowSubclass(g_svOpt[i], (SUBCLASSPROC)BtnHoverProc, 20 + i, 0);
        }
        g_svLbl3 = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT,
                        0, 0, 10, 10, h, (HMENU)1503, NULL, NULL);
        g_svEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL,
            0, 0, 10, 10, h, (HMENU)1504, NULL, NULL);
        HWND b1 = CreateWindowExW(0, L"BUTTON", L"确定", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                  0, 0, 10, 10, h, (HMENU)ID_SV_SEND, NULL, NULL);
        HWND b2 = CreateWindowExW(0, L"BUTTON", L"暂不填写", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                  0, 0, 10, 10, h, (HMENU)ID_SV_CANCEL, NULL, NULL);
        SetWindowSubclass(b1, (SUBCLASSPROC)BtnHoverProc, 24, 0);
        SetWindowSubclass(b2, (SUBCLASSPROC)BtnHoverProc, 25, 0);
        SendMessageW(b1, WM_SETFONT, (WPARAM)fUI, TRUE);
        SendMessageW(b2, WM_SETFONT, (WPARAM)fUI, TRUE);
        SendMessageW(g_svEdit, WM_SETFONT, (WPARAM)fUI, TRUE);
        SetWindowSubclass(g_svEdit, EditCtrlSubProc, 0, 0);
        for (int i = 0; i < 3; i++) SendMessageW(g_svOpt[i], WM_SETFONT, (WPARAM)fUI, TRUE);
        for (int id = 1501; id <= 1503; id++) {
            HWND st = GetDlgItem(h, id);
            if (st) SendMessageW(st, WM_SETFONT, (WPARAM)(id == 1501 ? fT : fUI), TRUE);
        }
        UpdateSurveyOpts();
        return 0;
    }
    case WM_SIZE: {
        int W = LOWORD(l), H = HIWORD(l);
        RECT rc; GetClientRect(h, &rc); (void)rc;
        HWND st;
        st = GetDlgItem(h, 1501); if (st) MoveWindow(st, 24, 20, W - 48, 30, TRUE);
        st = GetDlgItem(h, 1502); if (st) MoveWindow(st, 24, 66, W - 48, 24, TRUE);
        for (int i = 0; i < 3; i++) if (g_svOpt[i]) MoveWindow(g_svOpt[i], 24 + i * 170, 98, 156, 34, TRUE);
        st = GetDlgItem(h, 1503); if (st) MoveWindow(st, 24, 146, W - 48, 24, TRUE);
        if (g_svEdit) MoveWindow(g_svEdit, 24, 176, W - 48, H - 176 - 76, TRUE);
        HWND b1 = GetDlgItem(h, ID_SV_SEND), b2 = GetDlgItem(h, ID_SV_CANCEL);
        if (b1) MoveWindow(b1, W - 24 - 120, H - 58, 120, 36, TRUE);
        if (b2) MoveWindow(b2, W - 24 - 250, H - 58, 120, 36, TRUE);
        return 0;
    }
    case WM_ERASEBKGND: {
        RECT rc; GetClientRect(h, &rc);
        HBRUSH b = CreateSolidBrush(C_BG); FillRect((HDC)w, &rc, b); DeleteObject(b);
        return 1;
    }
    case WM_DRAWITEM:
        DrawButton((DRAWITEMSTRUCT*)l);
        return TRUE;
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)w; SetTextColor(dc, C_TEXT); SetBkColor(dc, C_BG);
        static HBRUSH bs = NULL; if (!bs) bs = CreateSolidBrush(C_BG);
        return (LRESULT)bs;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)w; SetTextColor(dc, C_TEXT); SetBkColor(dc, C_PANEL);
        static HBRUSH be = NULL; if (!be) be = CreateSolidBrush(C_PANEL);
        return (LRESULT)be;
    }
    case WM_COMMAND: {
        int id = LOWORD(w);
        if (id >= ID_SV_OPT1 && id < ID_SV_OPT1 + 3) { g_svChoice = id - ID_SV_OPT1; UpdateSurveyOpts(); return 0; }
        if (id == ID_SV_CANCEL || id == IDCANCEL) {
            // 没作答点暂不填写/关掉：暂时不弹（3 天冷却），不标 survey_done
            theme::SetPrefKey("last_survey_ts", std::to_string((long long)time(NULL)));
            DestroyWindow(h); return 0;
        }
        if (id == ID_SV_SEND) {
            // 作答点确定：以后永远不再弹调查问卷（survey_done=1）
            theme::SetPrefKey("survey_done", "1");
            theme::SetPrefKey("last_survey_ts", std::to_string((long long)time(NULL)));
            const wchar_t* names[3] = { L"有", L"没有", L"说不清" };
            wchar_t buf[2048] = L"";
            if (g_svEdit && g_svChoice == 0) GetWindowTextW(g_svEdit, buf, 2040);
            std::wstring txt = L"[调查问卷] 是否遇到非常明显的bug：";
            txt += names[g_svChoice];
            std::wstring extra = buf;
            // 去掉首尾空白判断有没有写具体 bug
            size_t b0 = extra.find_first_not_of(L" \t\r\n");
            if (g_svChoice == 0 && b0 != std::wstring::npos) {
                txt += L"\n具体bug：";
                txt += extra;
            }
            EnqueueFeedbackAndKick(WideToUtf8(txt), L"", L"");
            DestroyWindow(h);   // 直接提交关闭，不弹窗
            return 0;
        }
        break;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY:
        g_hSurvey = NULL; g_svEdit = NULL; g_svLbl3 = NULL; g_svOpt[0] = g_svOpt[1] = g_svOpt[2] = NULL;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static void OpenSurvey() {
    if (!g_svClassDone) {
        WNDCLASSW c; ZeroMemory(&c, sizeof(c));
        c.lpfnWndProc = SurveyProc; c.hInstance = GetModuleHandleW(NULL);
        c.hCursor = LoadCursor(NULL, IDC_ARROW); c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        c.hIcon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
        c.lpszClassName = L"PySurveyWnd";
        RegisterClassW(&c); g_svClassDone = true;
    }
    g_svChoice = 2;
    g_hSurvey = CreateWindowExW(WS_EX_APPWINDOW, L"PySurveyWnd", L"调查问卷（PyEdit Beta）",
                                WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                                CW_USEDEFAULT, CW_USEDEFAULT, 580, 420, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!g_hSurvey) return;
    theme::ApplyDarkTitle(g_hSurvey, !theme::EffectiveLight(theme::LoadMode()));
    ShowWindow(g_hSurvey, SW_SHOW); UpdateWindow(g_hSurvey);
}

static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_brBg = CreateSolidBrush(C_BG);
        g_uiPt = LoadUiPt();
        g_fontUI = MakeFont(g_uiPt, FW_NORMAL, L"Microsoft YaHei UI");
        g_fontTitle = MakeFont(g_uiPt + 5, FW_SEMIBOLD, L"Microsoft YaHei UI");
        g_fontMono = MakeFont(g_uiPt, FW_NORMAL, L"Consolas");

        g_title = CreateWindowExW(0, L"STATIC", L"设置", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                  0, 0, 10, 10, hWnd, (HMENU)ID_TITLE, g_inst, NULL);
        SendMessageW(g_title, WM_SETFONT, (WPARAM)g_fontTitle, TRUE);

        g_info = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOTIFY | SS_NOPREFIX,
                                 0, 0, 10, 10, hWnd, (HMENU)ID_INFO, g_inst, NULL);
        SendMessageW(g_info, WM_SETFONT, (WPARAM)g_fontUI, TRUE);

        struct { const wchar_t* text; int id; } defs[26] = {
            { L"重新检测 Python", ID_BTN_DET },
            { L"安装 / 重装 Python", ID_BTN_PY },
            { L"打开程序目录", ID_BTN_APP },
            { L"打开日志目录", ID_BTN_LOG },
            { L"界面字号 +", ID_BTN_BIG },
            { L"界面字号 -", ID_BTN_SMALL },
            { L"默认打开方式：编辑", ID_BTN_MODE },
            { L"主题：跟随系统", ID_BTN_T_SYS },
            { L"主题：白色", ID_BTN_T_LIGHT },
            { L"主题：黑色", ID_BTN_T_DARK },
            { L"主题：自定义色", ID_BTN_T_CUST },
            { L"强调色：蓝", ID_BTN_ACCENT },
            { L"界面：圆角", ID_BTN_CORNER },
            { L"代码补全：开", ID_BTN_CMPTGL },
            { L"开机自启：关", ID_BTN_AUTORUN },
            { L"检查更新", ID_BTN_UPDATE },
            { L"反馈", ID_BTN_FEEDBACK },
            { L"自动检查更新：开", ID_BTN_AUTOUPD },
            { L"定时检查：关", ID_BTN_TIMEDUPD },
            { L"离线模式：关", ID_BTN_OFFLINE },
            { L"更新后保持状态：开", ID_BTN_KEEPSTATE },
            { L"主程序字号 +", ID_BTN_FUP },
            { L"主程序字号 -", ID_BTN_FDN },
            { L"安装「代码块」组件", ID_BTN_COMP },
            { L"更新源设置…", ID_BTN_UPDCHAN },
            { L"更新后恢复原窗口：关", ID_BTN_RESTOREUI },
        };
        for (int i = 0; i < 26; i++) {
            g_btns[i] = CreateWindowExW(0, L"BUTTON", defs[i].text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                        0, 0, 10, 10, hWnd, (HMENU)(INT_PTR)defs[i].id, g_inst, NULL);
            SendMessageW(g_btns[i], WM_SETFONT, (WPARAM)(g_fontBtn ? g_fontBtn : g_fontUI), TRUE);
        }
        const wchar_t* tabNames[4] = { L"外观", L"Python 环境", L"行为", L"更新" };
        for (int i = 0; i < 4; i++) {
            g_hTabs[i] = CreateWindowExW(0, L"BUTTON", tabNames[i], WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                                         0, 0, 10, 10, hWnd, (HMENU)(INT_PTR)(ID_TAB_BASE + i), g_inst, NULL);
            SendMessageW(g_hTabs[i], WM_SETFONT, (WPARAM)g_fontUI, TRUE);
            SetWindowSubclass(g_hTabs[i], (SUBCLASSPROC)BtnHoverProc, 400 + i, 0);
        }

        g_hPybcBtn = CreateWindowExW(0, L"BUTTON", L"字节码工坊（转换 .py 模式）",
                                     WS_CHILD | WS_TABSTOP | BS_OWNERDRAW,
                                     0, 0, 10, 10, hWnd, (HMENU)(INT_PTR)ID_BTN_PYBC, g_inst, NULL);
        SendMessageW(g_hPybcBtn, WM_SETFONT, (WPARAM)(g_fontBtn ? g_fontBtn : g_fontUI), TRUE);

        // 分组小标题：16 颗按钮平铺在一起本来像一堵墙，加上标题才知道哪几颗是一类
        {
            const wchar_t* secText[4] = { L"Python 环境", L"外观", L"行为", L"更新" };
            for (int i = 0; i < 4; i++) {
                g_sec[i] = CreateWindowExW(0, L"STATIC", secText[i], WS_CHILD | WS_VISIBLE | SS_LEFT,
                                           0, 0, 10, 10, hWnd, (HMENU)(INT_PTR)(1200 + i), g_inst, NULL);
                SendMessageW(g_sec[i], WM_SETFONT, (WPARAM)(g_fontBtn ? g_fontBtn : g_fontUI), TRUE);
            }
        }
        // 只隐藏被滑块替代的旧 +/- 按钮；19(离线模式) 与 20(更新后保持状态) 正常显示，修掉按钮串号
        for (int i = 0; i < 26; i++)
            if (i == 4 || i == 5 || i == 21 || i == 22) ShowWindow(g_btns[i], SW_HIDE);
        for (int i = 0; i < 26; i++)
            SetWindowSubclass(g_btns[i], (SUBCLASSPROC)BtnHoverProc, 100 + i, 0);
        // 分组标题是普通 STATIC，主题换了不会自己变；也挂同一个子类拿焦点/悬停刷新
        for (int i = 0; i < 4; i++)
            SetWindowSubclass(g_sec[i], (SUBCLASSPROC)BtnHoverProc, 200 + i, 0);
        // 标题改成父窗口自绘（字不会被按钮压住，也能跟着字号变），STATIC 只当占位
        for (int i = 0; i < 4; i++) ShowWindow(g_sec[i], SW_HIDE);

        // 隐藏按钮：2×2，无文字，和背景同色，命中率几乎为 0
        g_btnGhost = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                     0, 0, 2, 2, hWnd, (HMENU)(INT_PTR)ID_BTN_GHOST, g_inst, NULL);

        // 滑块右边的数字框：直接打字改字号，没有上下箭头那种
        {
            for (int i = 0; i < 2; i++) {
                g_sldEdit[i] = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                               ES_NUMBER | ES_CENTER | WS_BORDER,
                                               0, 0, 10, 10, hWnd, (HMENU)(INT_PTR)(2001 + i), g_inst, NULL);
                SendMessageW(g_sldEdit[i], WM_SETFONT, (WPARAM)g_fontUI, TRUE);
                SendMessageW(g_sldEdit[i], EM_SETLIMITTEXT, 3, 0);
                SetWindowSubclass(g_sldEdit[i], (SUBCLASSPROC)SldEditProc, 300 + i, 0);
            }
        }

        LoadPrefs();
        if (g_sldEdit[0]) { wchar_t b[8]; swprintf_s(b, L"%d", g_fontPt); SetWindowTextW(g_sldEdit[0], b); }
        if (g_sldEdit[1]) { wchar_t b[8]; swprintf_s(b, L"%d", g_uiPt); SetWindowTextW(g_sldEdit[1], b); }
        g_python = FindPython();
        g_pyVer = PythonVersion(g_python);
        RefreshInfo();
        // 首帧先强制重画一遍，避免刚打开时只看到灰块、要激活窗口后才出字
        InvalidateRect(hWnd, NULL, TRUE);
        UpdateWindow(hWnd);
        {
            wchar_t sig[96];
            swprintf_s(sig, L"%d|%d|%d|%d", theme::LoadMode(), theme::EffectiveLight(theme::LoadMode()) ? 1 : 0,
                       (int)theme::LoadAccent(), theme::LoadRound() ? 1 : 0);
            g_themeSig = sig;
        }
        SetTimer(hWnd, 7, 1200, NULL);
        LayoutSettingsPage();
        // 定时检查的状态要跑 schtasks 才知道，放后台问，界面先显示「…」
        {
            HANDLE th = CreateThread(NULL, 0, TimerQueryProc, (LPVOID)hWnd, 0, NULL);
            if (th) CloseHandle(th);
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc; GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brBg);
        {
            RECT r = { rc.right - 224, 12, rc.right - 18, 42 };
            SetBkMode(dc, TRANSPARENT); SetTextColor(dc, C_ACCENT);
            SelectObject(dc, g_fontBtn ? g_fontBtn : g_fontUI);
            DrawTextW(dc, CurrentChanLabel().c_str(), -1, &r, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
        {
            HBRUSH bl = CreateSolidBrush(C_BORDER);
            RECT l1 = { 18, 84, rc.right - 18, 85 };
            RECT l2 = { 18, rc.bottom - 62, rc.right - 18, rc.bottom - 61 };
            FillRect(dc, &l1, bl); FillRect(dc, &l2, bl); DeleteObject(bl);
        }
        HRGN clip = CreateRectRgn(0, g_viewTop, rc.right, g_viewBottom);
        SelectClipRgn(dc, clip);
        const wchar_t* secText[4] = { L"Python 环境", L"外观", L"行为与组件", L"更新与反馈" };
        SelectObject(dc, g_fontUI);
        for (int i = 0; i < 4; i++) {
            RECT r = g_secRc[i];
            if (IsRectEmpty(&r)) continue;
            if (r.bottom < g_viewTop || r.top > g_viewBottom) continue;
            int bh = (r.bottom - r.top) * 40 / 100;
            if (bh < 6) bh = 6;
            RECT bar = { r.left, (r.top + r.bottom) / 2 - bh / 2, r.left + 3, (r.top + r.bottom) / 2 + bh / 2 };
            HBRUSH bb = CreateSolidBrush(C_ACCENT);
            FillRect(dc, &bar, bb); DeleteObject(bb);
            SetBkMode(dc, TRANSPARENT); SetTextColor(dc, C_DIM);
            RECT tr = { r.left + 10, r.top, r.right, r.bottom };
            DrawTextW(dc, secText[i], -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
        DrawSlider(dc, g_sldRc[0], L"主程序字号", g_fontPt, 6, 72);
        DrawSlider(dc, g_sldRc[1], L"设置字号", g_uiPt, 8, 40);
        SelectClipRgn(dc, NULL);
        DeleteObject(clip);
        if (g_maxScroll > 0 && !IsRectEmpty(&g_vsbTrack)) {
            HBRUSH tb = CreateSolidBrush(C_BORDER);
            HRGN tr = CreateRoundRectRgn(g_vsbTrack.left, g_vsbTrack.top, g_vsbTrack.right + 1, g_vsbTrack.bottom + 1, 8, 8);
            SelectClipRgn(dc, tr); FillRect(dc, &g_vsbTrack, tb);
            SelectClipRgn(dc, NULL); DeleteObject(tr); DeleteObject(tb);
            if (!IsRectEmpty(&g_vsbThumb)) {
                HBRUSH hb = CreateSolidBrush(C_ACCENT);
                HRGN hr = CreateRoundRectRgn(g_vsbThumb.left, g_vsbThumb.top, g_vsbThumb.right + 1, g_vsbThumb.bottom + 1, 8, 8);
                SelectClipRgn(dc, hr); FillRect(dc, &g_vsbThumb, hb);
                SelectClipRgn(dc, NULL); DeleteObject(hr); DeleteObject(hb);
            }
        }
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_SHOWWINDOW:
        if (wParam) {
            InvalidateRect(hWnd, NULL, TRUE);
            UpdateWindow(hWnd);
        }
        return 0;
    case WM_SIZE: {
        LayoutSettingsPage();
        return 0;
    }
    case WM_APP_TIMERDONE: {
        InterlockedExchange(&g_timerBusy, 0);
        if (wParam == 1) {
            MessageBoxW(hWnd, L"系统任务计划已经改好了：每 6 小时让更新器自己查一次。\n\n"
                              L"想看或删它，到「任务计划程序」里找 PyEditorAutoCheck。",
                        L"定时检查", MB_OK | MB_ICONINFORMATION);
        } else if (wParam == 0) {
            MessageBoxW(hWnd, L"系统拦截了计划任务修改（组策略或安全软件限制），请稍后再试。",
                        L"定时检查", MB_OK | MB_ICONWARNING);
        }
        RefreshInfo();
        RepaintAll();
        return 0;
    }
    case WM_TIMER:
        if (wParam == 7) { ReloadThemeIfChanged(); return 0; }
        break;
    case WM_ERASEBKGND: {
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brBg);
        return 1;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_PANEL);
        static HBRUSH eb = NULL;
        if (!eb) eb = CreateSolidBrush(C_PANEL);
        return (LRESULT)eb;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        SetBkMode(dc, TRANSPARENT);
        SetBkColor(dc, C_BG);
        // 标题用正文色，说明文字用次要色：原来两个分支都写 C_TEXT，正文和标题一样亮，
        // 整页糊成一片，看不出主次
        SetTextColor(dc, ((HWND)lParam == g_title) ? C_TEXT : C_DIM);
        if (IsWindow((HWND)lParam)) {
            for (int i = 0; i < 4; i++)
                if ((HWND)lParam == g_sec[i]) SetTextColor(dc, C_DIM);
        }
        return (LRESULT)g_brBg;
    }
    case WM_LBUTTONDOWN: {
        POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
        for (int i = 0; i < 2; i++) {
            int v = 0;
            if (SliderHit(i, pt, &v)) {
                g_sldDrag = i;
                SetCapture(hWnd);
                SliderSetValue(i, v, false);
                return 0;
            }
        }
        if (g_maxScroll > 0) {
            if (!IsRectEmpty(&g_vsbThumb) && PtInRect(&g_vsbThumb, pt)) {
                g_vsbDrag = true; g_vsbDragY0 = pt.y; g_vsbScroll0 = g_scrollY;
                SetCapture(hWnd);
                return 0;
            }
            if (PtInRect(&g_vsbTrack, pt)) {
                int viewH = g_viewBottom - g_viewTop;
                int mid = (g_vsbThumb.top + g_vsbThumb.bottom) / 2;
                g_scrollY += (pt.y < mid) ? -viewH : viewH;
                if (g_scrollY < 0) g_scrollY = 0;
                if (g_scrollY > g_maxScroll) g_scrollY = g_maxScroll;
                LayoutSettingsPage();
                return 0;
            }
        }
        break;
    }
    case WM_CAPTURECHANGED:
        if (g_vsbDrag) g_vsbDrag = false;
        if (g_sldDrag >= 0) {
            int which = g_sldDrag;
            g_sldDrag = -1;
            SliderCommit(which);
        }
        return 0;
    case WM_LBUTTONUP:
        if (g_vsbDrag) { g_vsbDrag = false; ReleaseCapture(); return 0; }
        if (g_sldDrag >= 0) {
            int which = g_sldDrag;
            g_sldDrag = -1;
            ReleaseCapture();
            SliderCommit(which);
        }
        return 0;
    case WM_SETCURSOR: {
        if (LOWORD(lParam) == HTCLIENT) {
            POINT sp; GetCursorPos(&sp);
            POINT cp = sp; ScreenToClient(hWnd, &cp);
            auto hitHwnd = [&](HWND b) -> bool {
                if (!b || !IsWindowVisible(b)) return false;
                RECT r; GetWindowRect(b, &r);
                return PtInRect(&r, sp) != 0;
            };
            for (int i = 0; i < 26; i++) {
                if (i == 4 || i == 5 || i == 21 || i == 22) continue;
                if (hitHwnd(g_btns[i])) {
                    SetCursor(LoadCursorW(NULL, IsWindowEnabled(g_btns[i]) ? IDC_HAND : IDC_NO));
                    return TRUE;
                }
            }
            for (int i = 0; i < 4; i++) {
                if (hitHwnd(g_hTabs[i])) { SetCursor(LoadCursorW(NULL, IDC_HAND)); return TRUE; }
            }
            if (hitHwnd(g_hPybcBtn)) {
                SetCursor(LoadCursorW(NULL, IsWindowEnabled(g_hPybcBtn) ? IDC_HAND : IDC_NO)); return TRUE;
            }
            if (hitHwnd(g_info)) { SetCursor(LoadCursorW(NULL, IDC_HAND)); return TRUE; }
            if (g_curTab == 0) {
                for (int i = 0; i < 2; i++) {
                    if (!IsRectEmpty(&g_sldRc[i]) && PtInRect(&g_sldRc[i], cp)) {
                        SetCursor(LoadCursorW(NULL, IDC_HAND)); return TRUE;
                    }
                }
            }
        }
        SetCursor(LoadCursorW(NULL, IDC_ARROW));
        return TRUE;
    }
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        if (g_maxScroll > 0 && delta != 0) {
            int ns = g_scrollY - delta;
            if (ns < 0) ns = 0;
            if (ns > g_maxScroll) ns = g_maxScroll;
            if (ns != g_scrollY) { g_scrollY = ns; LayoutSettingsPage(); }
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
        if (g_vsbDrag) {
            int span = (g_vsbTrack.bottom - g_vsbTrack.top) - (g_vsbThumb.bottom - g_vsbThumb.top);
            if (span > 0) {
                int ns = g_vsbScroll0 + (pt.y - g_vsbDragY0) * g_maxScroll / span;
                if (ns < 0) ns = 0;
                if (ns > g_maxScroll) ns = g_maxScroll;
                if (ns != g_scrollY) { g_scrollY = ns; LayoutSettingsPage(); }
            }
            return 0;
        }
        if (g_sldDrag >= 0) {
            int v = 0;
            if (SliderHit(g_sldDrag, pt, &v)) SliderSetValue(g_sldDrag, v, false);
            return 0;
        }
        bool in = PtInRect(&g_circleRc, pt) && !IsRectEmpty(&g_circleRc);
        static bool shown = false;
        if (in != shown) {
            shown = in;
            TipShow(in);
        }
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hWnd;
        TrackMouseEvent(&tme);
        break;
    }
    case WM_MOUSELEAVE:
        TipShow(false);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wParam) != WA_INACTIVE) InvalidateRect(hWnd, NULL, FALSE); {
        // 切走再切回来时清掉悬停按钮，不然它会用悬停色一直亮着
        if (g_hovBtn) {
            HWND old = g_hovBtn;
            g_hovBtn = NULL;
            InvalidateRect(old, NULL, FALSE);
        }
        return 0;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lParam;
        if (dis->CtlID >= ID_TAB_BASE && dis->CtlID < ID_TAB_BASE + 4) DrawTabButton(dis);
        else DrawButton(dis);
        return TRUE;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id >= ID_TAB_BASE && id < ID_TAB_BASE + 4 && HIWORD(wParam) == BN_CLICKED) {
            int nt = id - ID_TAB_BASE;
            if (nt != g_curTab) {
                g_curTab = nt; g_scrollY = 0;
                {
                    wchar_t lad[MAX_PATH] = L"";
                    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
                    std::wstring dir = std::wstring(lad) + L"\\PyEditor";
                    CreateDirectoryW(dir.c_str(), NULL);
                    HANDLE hf = CreateFileW((dir + L"\\settab.txt").c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                            NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                    if (hf != INVALID_HANDLE_VALUE) {
                        char tb[8]; int tn = sprintf(tb, "%d", g_curTab);
                        DWORD wr = 0; WriteFile(hf, tb, tn, &wr, NULL);
                        CloseHandle(hf);
                    }
                }
                if (g_sldDrag >= 0) { g_sldDrag = -1; ReleaseCapture(); }
                LayoutSettingsPage();
                RepaintAll();
            }
            return 0;
        }
        if (id == ID_INFO && HIWORD(wParam) == STN_CLICKED) {
            static DWORD lastClickTick = 0;
            DWORD now = GetTickCount();
            if (now - lastClickTick < 900) {
                lastClickTick = 0;
                theme::SetPrefKey("pybcunlock", "1");
                bool wasOn = g_pybcUnlock;
                g_pybcUnlock = true;
                if (g_hPybcBtn) ShowWindow(g_hPybcBtn, SW_SHOW);
                SendMessageW(hWnd, WM_SIZE, 0, 0);
                InvalidateRect(hWnd, NULL, TRUE);
                if (!wasOn)
                    MessageBoxW(hWnd, L"已开启隐藏模式：字节码工坊。\n\n"
                                      L"「行为」标签页里多出了一颗「字节码工坊」按钮；主程序顶部工具栏和「运行」菜单里也会自动多出对应入口（不用重启）。",
                                L"字节码工坊", MB_OK | MB_ICONINFORMATION);
            } else {
                lastClickTick = now;
            }
            return 0;
        }
        if (id == ID_BTN_PYBC) {
            HWND hEd = FindWindowW(L"PyEditorMain", NULL);
            if (hEd) {
                ShowWindow(hEd, SW_RESTORE);
                SetForegroundWindow(hEd);
                PostMessageW(hEd, (WM_APP + 77), 0, 0);
            } else {
                std::wstring pyExe = AppDirPath() + L"\\PyEditor.exe";
                std::wstring dir = AppDirPath();
                HINSTANCE r = ShellExecuteW(NULL, L"open", pyExe.c_str(), L"--pybc", dir.c_str(), SW_SHOWNORMAL);
                if ((INT_PTR)r <= 32)
                    MessageBoxW(hWnd, L"没找到安装目录里的 PyEditor.exe，请确认主程序已安装。", L"字节码工坊", MB_ICONWARNING);
            }
            return 0;
        }
        switch (id) {
        case ID_BTN_DET: DoDetect(); break;
        case ID_BTN_PY:
            if (MessageBoxW(hWnd, L"将打开 Python 官方下载页面，装 Python 3 后再回来点「重新检测 Python」。\n\n要现在打开吗？",
                            L"安装 Python", MB_YESNO | MB_ICONQUESTION) == IDYES)
                OpenPath(L"https://www.python.org/downloads/");
            break;
        case ID_BTN_UPDATE: {
            // 离线模式开着的时候联网检查是没意义的，先说清楚
            if (OfflineMode()) {
                MessageBoxW(hWnd, L"现在是离线模式，不会联网检查更新。\n\n"
                                  L"要检查的话，先把本页下方的「离线模式」关掉。",
                            L"检查更新", MB_OK | MB_ICONINFORMATION);
                break;
            }
            // 只负责把 Updater.exe 拉起来；检测、下载、安装全在它那边
            std::wstring upd = AppDirPath() + L"\\Updater.exe";
            if (PathFileExistsW(upd.c_str())) {
                ShellExecuteW(hWnd, L"open", upd.c_str(), NULL, AppDirPath().c_str(), SW_SHOWNORMAL);
            } else {
                MessageBoxW(hWnd, L"安装目录里没有 Updater.exe，没法自动检查更新。\n\n重装一次安装包就能补上（个人文件不会丢）。",
                            L"检查更新", MB_OK | MB_ICONWARNING);
            }
            break;
        }
        case ID_BTN_FEEDBACK: OpenFeedback(hWnd); break;
        case ID_BTN_UPDCHAN:
            PromptAndOpenUpdChanCfg(hWnd);
            InvalidateRect(hWnd, NULL, FALSE);
            break;
        case ID_BTN_TIMEDUPD: {
            if (InterlockedExchange(&g_timerBusy, 1)) break;   // 正在处理，别叠着点
            SetWindowTextW(g_btns[18], L"定时检查：处理中…");
            SetWindowLongPtrW(hWnd, GWLP_USERDATA, 0);
            {
                struct Arg { HWND h; };
                static HWND s_h;
                s_h = hWnd;
                HANDLE th = CreateThread(NULL, 0, [](LPVOID) -> DWORD {
                    bool on = TimedUpdEnabled();
                    bool ok = TimedUpdSet(!on);
                    InterlockedExchange(&g_timedOn, ok ? (!on ? 1 : 0) : on);
                    PostMessageW(s_h, WM_APP_TIMERDONE, ok ? 1 : 0, 0);
                    return 0;
                }, NULL, 0, NULL);
                if (th) CloseHandle(th);
                else { InterlockedExchange(&g_timerBusy, 0); RefreshInfo(); }
            }
            break;
        }
        case ID_BTN_AUTOUPD: {
            // 主程序启动时会读这个键：off 就不拉 Updater.exe 的 /silent
            bool on = AutoUpdEnabled();
            if (WritePrefBool("autoupd", !on)) {
                if (on) { std::wstring st = PrefsPath(); DeleteFileW((st.substr(0, st.rfind(L'\\')) + L"\\update.state").c_str()); }
                RefreshAfterPrefChange();
            }
            break;
        }
        case ID_BTN_COMP: {
            if (CompInstalled()) {
                if (MessageBoxW(hWnd, L"卸掉「代码块」组件？主程序那边那个按钮会一起消失。",
                                L"组件", MB_OKCANCEL | MB_ICONQUESTION) == IDOK) {
                    CompRemove();
                    MessageBoxW(hWnd, L"卸掉了。主程序那边那个按钮两秒内自己就收掉。", L"组件", MB_OK);
                    RefreshInfo(); RepaintAll();
                }
            } else {
                CursorWait cw(true);
                std::wstring err = CompInstall();
                cw.Stop();
                if (err.empty()) {
                    std::wstring dllp = AppDirPath() + L"\\components\\blocks\\blocks.dll";
                    if (GetFileAttributesW(dllp.c_str()) == INVALID_FILE_ATTRIBUTES) {
                        MessageBoxW(hWnd, L"清单装上了，但还缺 blocks.dll（积木本体）。\n\n"
                                          L"重装一次安装包就会补上，装完这里再点一下就好。",
                                    L"代码块组件", MB_OK | MB_ICONWARNING);
                    } else {
                        MessageBoxW(hWnd, L"装好了。不用重启、不用点确定——两秒内主程序右上角就会自己多出「代码块」按钮。\n\n"
                                          L"点它，编辑区那块直接换成积木画布，标签页、工具栏、输出区都在原位。",
                                    L"代码块组件", MB_OK | MB_ICONINFORMATION);
                    }
                } else {
                    std::wstring m = L"没装上：" + err;
                    MessageBoxW(hWnd, m.c_str(), L"组件", MB_OK | MB_ICONWARNING);
                }
                RefreshInfo(); RepaintAll();
            }
            break;
        }
        case ID_BTN_OFFLINE: {
            bool on = OfflineMode();
            // 切的时候给个明确回话，不然点了跟没点一样
            SetWindowTextW(g_btns[19], L"正在切换离线模式…");
            UpdateWindow(g_btns[19]);
            bool want = !on;
            bool ok = WritePrefBool("offline", want) && (OfflineMode() == want);
            if (!ok) {
                MessageBoxW(hWnd, L"离线模式没切换成功：prefs.ini 写不进去。\n\n"
                                  L"看看是不是被别的程序锁住了，或者装在只读目录：\n"
                                  L"%LOCALAPPDATA%\\PyEditor\\prefs.ini",
                            L"离线模式", MB_OK | MB_ICONERROR);
            } else if (want) {
                MessageBoxW(hWnd, L"已经切到离线模式。\n\n从现在起整个编辑器不联网："
                                  L"检查更新、自动检查、定时检查、反馈全停，断网也照常写代码跑脚本。\n"
                                  L"要联网回设置里点一下「离线模式」就恢复。",
                            L"离线模式", MB_OK | MB_ICONINFORMATION);
            } else {
                MessageBoxW(hWnd, L"已退出离线模式，之后会照常检查更新。", L"离线模式", MB_OK | MB_ICONINFORMATION);
            }
            RefreshInfo();
            RepaintAll();
            break;
        }
        case ID_BTN_KEEPSTATE: {
            bool on = KeepStateEnabled();
            if (WritePrefBool("keepstate", !on)) { RefreshInfo(); RepaintAll(); }
            break;
        }
        case ID_BTN_RESTOREUI: {
            bool on = RestoreUiEnabled();
            if (WritePrefBool("restoreui", !on)) { RefreshInfo(); RepaintAll(); }
            break;
        }
        case ID_BTN_APP: OpenPath(AppDirPath()); break;
        case ID_BTN_LOG: {
            SHCreateDirectoryExW(NULL, LogDirPath().c_str(), NULL);
            OpenPath(LogDirPath());
            break;
        }
        case ID_BTN_FUP:
        case ID_BTN_FDN: {
            // 主程序（编辑器）字号：改 prefs 里的 fontsize，编辑器下次刷新就跟着走
            int d = (id == ID_BTN_FUP) ? 1 : -1;
            int nv = g_fontPt + d;
            if (nv < 6) nv = 6;
            if (nv > 72) nv = 72;
            if (nv == g_fontPt) break;
            g_fontPt = nv;
            SavePrefs();
            RefreshInfo();
            break;
        }
        case ID_BTN_BIG:
        case ID_BTN_SMALL: {
            // 设置窗口自己的字号：只影响这个窗口，上下限 8~40（再大按钮就装不下了）
            int d = (id == ID_BTN_BIG) ? 1 : -1;
            int nv = g_uiPt + d;
            if (nv < 8) nv = 8;
            if (nv > 40) nv = 40;
            if (nv == g_uiPt) break;
            g_uiPt = nv;
            char buf[16];
            sprintf_s(buf, "%d", g_uiPt);
            theme::SetPrefKey("uifont", buf);
            // 重建字体并挂回去
            if (g_fontUI) DeleteObject(g_fontUI);
            if (g_fontTitle) DeleteObject(g_fontTitle);
            if (g_fontMono) DeleteObject(g_fontMono);
            g_fontUI = MakeFont(g_uiPt, FW_NORMAL, L"Microsoft YaHei UI");
            g_fontTitle = MakeFont(g_uiPt + 5, FW_SEMIBOLD, L"Microsoft YaHei UI");
            g_fontMono = MakeFont(g_uiPt, FW_NORMAL, L"Consolas");
            SendMessageW(g_title, WM_SETFONT, (WPARAM)g_fontTitle, TRUE);
            SendMessageW(g_info, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
            for (int i = 0; i < 26; i++)
                if (g_btns[i]) SendMessageW(g_btns[i], WM_SETFONT, (WPARAM)(g_fontBtn ? g_fontBtn : g_fontUI), TRUE);
            if (g_hPybcBtn) SendMessageW(g_hPybcBtn, WM_SETFONT, (WPARAM)(g_fontBtn ? g_fontBtn : g_fontUI), TRUE);
            for (int i = 0; i < 4; i++)
                if (g_sec[i]) SendMessageW(g_sec[i], WM_SETFONT, (WPARAM)(g_fontBtn ? g_fontBtn : g_fontUI), TRUE);
            RefreshInfo();
            RepaintAll();
            break;
        }
        case ID_BTN_MODE:
            g_modeKind = (g_modeKind + 1) % 3;
            g_modeRun = (g_modeKind == 1);
            SavePrefs();
            RefreshInfo();
            break;
        case ID_BTN_ACCENT: {
            std::string cur = theme::AccentName();
            const char* order[6] = { "blue", "teal", "green", "amber", "violet", "rose" };
            int k = 0;
            for (int i = 0; i < 6; i++) if (cur == order[i]) k = i;
            theme::SetPrefKey("accent", order[(k + 1) % 6]);
            RefreshAfterPrefChange();
            break;
        }
        case ID_BTN_CMPTGL: {
            // 写进 prefs.ini 的 complete 键，编辑器那边热重载会跟着变
            bool on = CompleteEnabled();
            if (WritePrefBool("complete", !on)) RefreshAfterPrefChange();
            break;
        }
        case ID_BTN_AUTORUN: {
            bool want = !AutoRunEnabled();
            if (want) {
                MessageBoxW(hWnd,
                            L"会在开机时挂一个托盘小图标（PyEditLaunch.exe --tray），"
                            L"占一两 MB，双击才打开编辑器。\n\n"
                            L"关掉这个开关，托盘图标会自己退出。",
                            L"开机自启", MB_OK | MB_ICONINFORMATION);
            }
            if (SetAutoRun(want)) RefreshAfterPrefChange();
            break;
        }
        case ID_BTN_CORNER: {
            theme::SetPrefKey("corner", theme::LoadRound() ? "flat" : "round");
            RefreshAfterPrefChange();
            break;
        }
        case ID_BTN_GHOST: {
            // 这是那个几乎点不到的暗门：切换「内置 Python / 系统 Python」
            // 没装系统 Python 时按钮不起作用：既不切换，也不弹任何东西
            if (!FileExistsW(BundledPythonPath())) break;
            if (FindSystemPython().empty()) break;
            std::wstring f = AppDirPath() + L"\\builtin_python.txt";
            bool on = BundledPythonEnabled();
            WriteWholeFile(f, on ? "0" : "1");
            g_python = FindPython();
            g_pyVer = PythonVersion(g_python);
            RefreshInfo();
            break;
        }
        case ID_BTN_T_SYS:   SaveTheme(L"system", 0); break;
        case ID_BTN_T_LIGHT: SaveTheme(L"light", 0); break;
        case ID_BTN_T_DARK:  SaveTheme(L"dark", 0); break;
        case ID_BTN_T_CUST: {
            COLORREF cur = theme::LoadCustomColor();
            COLORREF rgb[16];
            ZeroMemory(rgb, sizeof(rgb));
            rgb[0] = cur;
            CHOOSECOLORW cc;
            ZeroMemory(&cc, sizeof(cc));
            cc.lStructSize = sizeof(cc);
            cc.hwndOwner = hWnd;
            cc.rgbResult = cur;
            cc.lpCustColors = rgb;
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            if (ChooseColorW(&cc)) SaveTheme(L"custom", cc.rgbResult);
            break;
        }
        }
        return 0;
    }
    case WM_APP_PYDONE: {
        InterlockedExchange(&g_busy, 0);
        g_python = FindPython();
        g_pyVer = PythonVersion(g_python);
        RefreshInfo();
        return 0;
    }
    case WM_GETMINMAXINFO: {
        // 允许拉伸，但别小到把按钮文字挤断
        MINMAXINFO* m = (MINMAXINFO*)lParam;
        m->ptMinTrackSize.x = 580;
        m->ptMinTrackSize.y = 540;
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hWnd, 7);
        g_main = NULL;
        // 反馈窗还开着就别退进程，等它自己关
        if (!(g_hFb && IsWindow(g_hFb))) PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void ParseVerArg(LPWSTR cmdLine) {
    if (!cmdLine) return;
    std::wstring cl = cmdLine;
    size_t pos = cl.find(L"/ver");
    if (pos == std::wstring::npos) pos = cl.find(L"/VER");
    if (pos == std::wstring::npos) return;
    pos += 4;
    while (pos < cl.size() && (cl[pos] == L' ' || cl[pos] == L'\t')) pos++;
    size_t end = pos;
    while (end < cl.size() && cl[end] != L' ' && cl[end] != L'\t' && cl[end] != L'"') end++;
    if (end > pos) g_verArg = cl.substr(pos, end - pos);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPWSTR cmdLine, int nShow) {
    (void)hPrev;
    ParseVerArg(cmdLine);
    if (cmdLine) {
        const wchar_t* tp = wcsstr(cmdLine, L"/tab=");
        if (tp) {
            int tv = _wtoi(tp + 5);
            if (tv >= 0 && tv < 4) g_initTab = tv;
        }
    }
    // 双击「同步反馈.bat」走这里：只同步反馈库，不开设置窗
    if (cmdLine && wcsstr(cmdLine, L"/fbsend")) {
        SetErrorMode(SEM_NOGPFAULTERRORBOX);
        EnsureLegacyLocalQueueCleaned();
        return FbWorkerMain();
    }
    if (cmdLine && wcsstr(cmdLine, L"/survey")) {
        g_inst = hInstance;
        SetErrorMode(SEM_NOGPFAULTERRORBOX);
        EnsureLegacyLocalQueueCleaned();
        ApplyThemeColors();
        OpenSurvey();
        if (!g_hSurvey) return 1;
        MSG msg;
        while (GetMessageW(&msg, NULL, 0, 0)) {
            if (g_hSurvey && IsWindow(g_hSurvey) && IsDialogMessageW(g_hSurvey, &msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return 0;
    }
    if (cmdLine && (wcsstr(cmdLine, L"/syncfb") || wcsstr(cmdLine, L"/SYNCFB"))) {
        HCURSOR oldCur = SetCursor(LoadCursor(NULL, IDC_WAIT));   // 没网要等几秒，别像死掉了
        std::string r = FbSyncNow(true);
        SetCursor(oldCur);
        std::wstring msg;
        if (r == "OK") msg = L"反馈库已同步。";
        else if (r == "NET") msg = L"连不上 GitHub，等会儿再双击一次。";
        else if (r == "NOBUILD") msg = L"这个构建没带上传凭据。";
        else msg = L"同步失败（" + std::wstring(r.begin(), r.end()) + L"）。";
        MessageBoxW(NULL, msg.c_str(), L"同步反馈", MB_ICONINFORMATION | MB_TOPMOST);
        return 0;
    }

    EnsureSyncBat();
    EnsureLegacyLocalQueueCleaned();

    // 设置只允许有一个：已经在开着就直接把那个提到前面，别再起一个
    {
        HWND exist = FindWindowW(L"PySettingsWnd", NULL);
        if (exist) {
            if (IsIconic(exist)) ShowWindow(exist, SW_RESTORE);
            SetForegroundWindow(exist);
            return 0;
        }
    }
    g_inst = hInstance;
    SetErrorMode(SEM_NOGPFAULTERRORBOX);

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    g_cwd = AppDirPath();
    ApplyThemeColors();

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
    wc.hIconSm = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, 16, 16, 0);
    wc.hbrBackground = g_brBg ? g_brBg : (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"PySettingsWnd";
    RegisterClassExW(&wc);

    int initW = 700, initH = 660;
    {
        RECT wa;
        if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0)) {
            int availH = wa.bottom - wa.top - 24;
            if (initH > availH) initH = availH > 540 ? availH : 540;
            int availW = wa.right - wa.left - 24;
            if (initW > availW) initW = availW > 580 ? availW : 580;
        }
    }
    g_main = CreateWindowExW(0, L"PySettingsWnd", (L"设置 — Python 编辑器 " + std::wstring(APP_VER_TEXT)).c_str(),
                             WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_THICKFRAME | WS_MAXIMIZEBOX | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT,
                             initW, initH, NULL, NULL, hInstance, NULL);
    if (!g_main) return 0;
    {
        SetWindowPos(g_main, NULL, 0, 0, initW, initH, SWP_NOMOVE | SWP_NOZORDER);
        RECT wr, wa;
        GetWindowRect(g_main, &wr);
        int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        int sw = (wa.right > wa.left) ? (wa.right - wa.left) : GetSystemMetrics(SM_CXSCREEN);
        int sh = (wa.bottom > wa.top) ? (wa.bottom - wa.top) : GetSystemMetrics(SM_CYSCREEN);
        int x = wa.left + (sw - ww) / 2, y = wa.top + (sh - wh) / 2 - 8;
        if (y < wa.top) y = wa.top + 4;
        SetWindowPos(g_main, NULL, x, y, ww, wh, SWP_NOZORDER);
    }
    theme::ApplyDarkTitle(g_main, !theme::EffectiveLight(theme::LoadMode()));
    if (g_initTab >= 0 && g_initTab < 4) { g_curTab = g_initTab; LayoutSettingsPage(); }
    ShowWindow(g_main, SW_SHOWNORMAL);   // 不让调用方用最大化把设置摊满屏
    UpdateWindow(g_main);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        // 按钮全是自绘的，Tab 不会自己动；交给 IsDialogMessage 在 WS_TABSTOP 控件间转移焦点
        if (g_main && IsWindow(g_main) && IsDialogMessageW(g_main, &msg)) continue;
        // 反馈窗也得走一遍：不给它 IsDialogMessage，Tab 不动、回车不触发「发送」
        if (g_hFb && IsWindow(g_hFb) && IsDialogMessageW(g_hFb, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
