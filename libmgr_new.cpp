// PyLibMgr.exe —— 库管理（独立组件，动态链接 libstdc++/libgcc）
// 1.0.2：左右两栏列表（已安装 / 全部可下载）+ 后台预加载缓存 + 点一下直接 pip 安装（不再弹确认）
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <shlobj.h>
#include <shellapi.h>
#include <richedit.h>
#include <string>
#include <vector>
#include <cctype>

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
#include "libcache.h"

static COLORREF C_BG        = RGB(30, 32, 38);
static COLORREF C_PANEL     = RGB(44, 47, 56);
static COLORREF C_PANEL_HI  = RGB(56, 60, 71);
static COLORREF C_BORDER    = RGB(64, 68, 80);
static COLORREF C_TEXT      = RGB(220, 222, 228);
static COLORREF C_DIM       = RGB(140, 144, 155);
static COLORREF C_ACCENT    = RGB(74, 144, 226);
static COLORREF C_ACCENT_HI = RGB(96, 164, 240);
static COLORREF C_EDIT_BG   = RGB(36, 38, 46);
static COLORREF C_INST_BG   = RGB(36, 38, 46);
static COLORREF C_OUT_TEXT  = RGB(120, 200, 170);
static COLORREF C_ERR       = RGB(255, 110, 100);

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
        C_INST_BG = theme::Shade(c, light ? 10 : 10);
    } else if (light) {
        C_BG      = RGB(246, 247, 249);
        C_PANEL   = RGB(255, 255, 255);
        C_PANEL_HI= RGB(236, 239, 244);
        C_BORDER  = RGB(214, 219, 227);
        C_EDIT_BG = RGB(255, 255, 255);
        C_INST_BG = RGB(250, 251, 253);
    } else {
        C_BG      = RGB(30, 32, 38);
        C_PANEL   = RGB(44, 47, 56);
        C_PANEL_HI= RGB(56, 60, 71);
        C_BORDER  = RGB(64, 68, 80);
        C_EDIT_BG = RGB(36, 38, 46);
        C_INST_BG = RGB(36, 38, 46);
    }
    C_TEXT = light ? RGB(28, 32, 40) : RGB(220, 222, 228);
    C_DIM  = light ? RGB(116, 124, 138) : RGB(140, 144, 155);
    C_OUT_TEXT = light ? RGB(24, 108, 62) : RGB(120, 200, 170);
    C_ERR      = light ? RGB(190, 32, 32) : RGB(255, 110, 100);
}

// ---------------- 控件 ID ----------------
#define ID_TITLE      1001
#define ID_SEARCH     1002
#define ID_BTN_INSTALL 1003
#define ID_BTN_REFRESH 1004
#define ID_LBL_INST   1005
#define ID_LBL_ALL    1006
#define ID_LIST_INST  1007
#define ID_LIST_ALL   1008
#define ID_LOG        1009
#define ID_LBL_IDX    1010
#define ID_BTN_IDX    1011
#define ID_STATUS     1012

#define WM_APP_TEXT   (WM_APP + 1)
#define WM_APP_DONE   (WM_APP + 2)
#define WM_APP_INDEX  (WM_APP + 3)
#define WM_APP_INSTOK (WM_APP + 4)

static std::wstring FindPython();

static HINSTANCE g_inst = NULL;
static HWND g_main = NULL, g_title = NULL, g_search = NULL, g_btnInstall = NULL,
            g_btnRefresh = NULL, g_lblInst = NULL, g_lblAll = NULL,
            g_listInst = NULL, g_listAll = NULL, g_log = NULL,
            g_lblIdx = NULL, g_btnIdx = NULL, g_status = NULL;
static HBRUSH g_brBg = NULL, g_brEdit = NULL;
static HFONT g_fontUI = NULL, g_fontTitle = NULL, g_fontMono = NULL;
static std::wstring g_python, g_cwd, g_activeIndex;

static std::vector<libcache::Installed> g_installed;
static std::vector<std::wstring> g_allView;      // 右侧列表当前展示的
static std::vector<std::wstring> g_featured;
static std::vector<std::string> g_fullIndex;     // 全量包名（懒加载）
static bool g_fullLoaded = false;
static volatile LONG g_busy = 0;
static volatile LONG g_installing = 0;
static std::wstring g_installPkg;

#define MAX_SEARCH_ROWS 300

static HFONT MakeFont(int pt, int weight, const wchar_t* face) {
    HDC dc = GetDC(NULL);
    int h = -MulDiv(pt, GetDeviceCaps(dc, LOGPIXELSY), 72);
    ReleaseDC(NULL, dc);
    return CreateFontW(h, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, face);
}

static std::wstring GetTextOf(HWND h) {
    wchar_t buf[2048] = L"";
    if (h) GetWindowTextW(h, buf, 2048);
    return std::wstring(buf);
}

static void LogText(const std::wstring& s) {
    if (!g_log) return;
    long len = (long)SendMessageW(g_log, WM_GETTEXTLENGTH, 0, 0);
    if (len > 200000) { SetWindowTextW(g_log, L""); len = 0; }
    SendMessageW(g_log, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    std::wstring t = s;
    for (size_t i = 0; i < t.size(); i++)
        if (t[i] == L'\n' && (i == 0 || t[i - 1] != L'\r')) t.insert(i++, L"\r");
    SendMessageW(g_log, EM_REPLACESEL, FALSE, (LPARAM)t.c_str());
    SendMessageW(g_log, EM_SCROLLCARET, 0, 0);
}

// ---------------- 列表填充 ----------------
static void FillInstalledList() {
    if (!g_listInst) return;
    SendMessageW(g_listInst, WM_SETREDRAW, FALSE, 0);
    SendMessageW(g_listInst, LB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < g_installed.size(); i++) {
        std::wstring s = g_installed[i].name;
        if (!g_installed[i].ver.empty()) s += L"   " + g_installed[i].ver;
        SendMessageW(g_listInst, LB_ADDSTRING, 0, (LPARAM)s.c_str());
    }
    SendMessageW(g_listInst, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_listInst, NULL, TRUE);
    wchar_t buf[128];
    swprintf_s(buf, L"已安装的库（%d）", (int)g_installed.size());
    SetWindowTextW(g_lblInst, buf);
}

static void FillAllList() {
    if (!g_listAll) return;
    SendMessageW(g_listAll, WM_SETREDRAW, FALSE, 0);
    SendMessageW(g_listAll, LB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < g_allView.size(); i++)
        SendMessageW(g_listAll, LB_ADDSTRING, 0, (LPARAM)g_allView[i].c_str());
    SendMessageW(g_listAll, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_listAll, NULL, TRUE);
    wchar_t buf[160];
    std::wstring q = GetTextOf(g_search);
    if (!q.empty()) swprintf_s(buf, L"搜索结果（%d）", (int)g_allView.size());
    else swprintf_s(buf, L"全部可下载的库（%d 个精选，上面搜索找更多）", (int)g_allView.size());
    SetWindowTextW(g_lblAll, buf);
}

static void ApplySearch() {
    std::wstring q = libcache::TrimW(GetTextOf(g_search));
    g_allView.clear();
    if (q.empty()) {
        g_allView = g_featured;
        FillAllList();
        return;
    }
    // 全量索引懒加载（几十万个名字，先读进内存再筛）
    if (!g_fullLoaded) {
        g_fullLoaded = true;
        libcache::LoadIndex(g_fullIndex);
    }
    std::wstring lower;
    for (size_t i = 0; i < q.size(); i++) lower.push_back((wchar_t)towlower(q[i]));
    // 前缀命中的排前面，其次包含命中的
    std::vector<std::wstring> prefixHit, subHit;
    auto consider = [&](const std::wstring& name) {
        std::wstring l;
        for (size_t i = 0; i < name.size(); i++) l.push_back((wchar_t)towlower(name[i]));
        if (l.size() < lower.size()) return;
        if (l.compare(0, lower.size(), lower) == 0) {
            if (prefixHit.size() < MAX_SEARCH_ROWS) prefixHit.push_back(name);
        } else if (l.find(lower) != std::wstring::npos) {
            if (subHit.size() < MAX_SEARCH_ROWS) subHit.push_back(name);
        }
    };
    for (size_t i = 0; i < g_fullIndex.size(); i++) {
        consider(libcache::BytesToWide(g_fullIndex[i].data(), (int)g_fullIndex[i].size()));
        if (prefixHit.size() >= MAX_SEARCH_ROWS && subHit.size() >= MAX_SEARCH_ROWS) break;
    }
    if (prefixHit.empty() && subHit.empty()) {
        // 索引还没下来时，至少在精选里找
        for (size_t i = 0; i < g_featured.size(); i++) consider(g_featured[i]);
    }
    g_allView = prefixHit;
    for (size_t i = 0; i < subHit.size() && g_allView.size() < MAX_SEARCH_ROWS; i++) {
        bool dup = false;
        for (size_t k = 0; k < g_allView.size(); k++) if (g_allView[k] == subHit[i]) { dup = true; break; }
        if (!dup) g_allView.push_back(subHit[i]);
    }
    FillAllList();
}

static void RefreshIndexLabel() {
    if (!g_lblIdx) return;
    std::wstring s = L"镜像：" + g_activeIndex;
    SetWindowTextW(g_lblIdx, s.c_str());
}

// ---------------- 后台：刷已安装 / 拉索引 ----------------
static DWORD WINAPI RefreshInstalledProc(LPVOID) {
    std::vector<libcache::Installed> tmp;
    bool ok = libcache::RefreshInstalled(g_python, tmp);
    PostMessageW(g_main, WM_APP_INSTOK, ok ? 1 : 0, 0);
    return 0;
}

static DWORD WINAPI IndexProc(LPVOID) {
    int n = 0;
    std::string err;
    bool ok = libcache::RefreshIndex(g_activeIndex, n, err);
    PostMessageW(g_main, WM_APP_INDEX, ok ? (WPARAM)n : (WPARAM)0, ok ? 0 : (LPARAM)new std::string(err));
    return 0;
}

static void StartIndexFetch() {
    if (InterlockedExchange(&g_busy, 1) != 0) return;
    CreateThread(NULL, 0, IndexProc, NULL, 0, NULL);
}

// ---------------- 安装（直接跑 pip，不再弹确认框） ----------------
static void PostText(const std::wstring& s) {
    PostMessageW(g_main, WM_APP_TEXT, 0, (LPARAM)new std::wstring(s));
}

static DWORD WINAPI InstallProc(LPVOID) {
    std::wstring pkg = g_installPkg;
    std::wstring url = g_activeIndex;
    PostText(L"\r\n> pip install " + pkg + L"（镜像 " + url + L"）\r\n");

    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;
    HANDLE hR = NULL, hW = NULL;
    if (!CreatePipe(&hR, &hW, &sa, 0)) {
        PostText(L"[创建管道失败]\r\n");
        PostMessageW(g_main, WM_APP_DONE, 0, 0);
        return 0;
    }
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
    std::wstring cmd = L"\"" + g_python + L"\" -m pip install --disable-pip-version-check --index-url \"" +
                       url + L"\" " + pkg;
    std::wstring mutCmd = cmd;
    BOOL ok = CreateProcessW(NULL, &mutCmd[0], NULL, NULL, TRUE, CREATE_NO_WINDOW,
                             NULL, g_cwd.c_str(), &si, &pi);
    CloseHandle(hW);
    if (!ok) {
        PostText(L"[启动 pip 失败]\r\n");
        CloseHandle(hR);
        PostMessageW(g_main, WM_APP_DONE, 0, 0);
        return 0;
    }

    std::string acc;
    char buf[4096];
    DWORD got = 0;
    DWORD t0 = GetTickCount();
    for (;;) {
        DWORD avail = 0;
        if (PeekNamedPipe(hR, NULL, 0, NULL, &avail, NULL) && avail) {
            if (ReadFile(hR, buf, sizeof(buf), &got, NULL) && got > 0) {
                std::wstring w = libcache::BytesToWide(buf, (int)got);
                PostText(w);
            }
            continue;
        }
        if (WaitForSingleObject(pi.hProcess, 60) == WAIT_OBJECT_0) {
            while (ReadFile(hR, buf, sizeof(buf), &got, NULL) && got > 0)
                PostText(libcache::BytesToWide(buf, (int)got));
            break;
        }
        // 最长 10 分钟，防止死等
        if ((int)(GetTickCount() - t0) > 600000) {
            TerminateProcess(pi.hProcess, 0);
            PostText(L"[超时，已中断]\r\n");
            break;
        }
    }
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(hR);

    if (code == 0) PostText(L"\r\n[完成] " + pkg + L" 安装成功\r\n");
    else {
        PostText(L"\r\n[失败] " + pkg + L"，pip 返回码 " + std::to_wstring((int)code) + L"\r\n");
    }
    PostMessageW(g_main, WM_APP_DONE, code == 0 ? 1 : 0, 0);
    return 0;
}

static void InstallSelected() {
    if (!g_listAll) return;
    int sel = (int)SendMessageW(g_listAll, LB_GETCURSEL, 0, 0);
    if (sel < 0 || sel >= (int)g_allView.size()) {
        LogText(L"先在右边「全部可下载的库」里点一个库。\r\n");
        return;
    }
    if (InterlockedCompareExchange(&g_installing, 1, 0) != 0) {
        LogText(L"正在装上一个库，等它跑完再点。\r\n");
        return;
    }
    if (g_python.empty()) {
        LogText(L"没检测到 Python，装不了。\r\n");
        InterlockedExchange(&g_installing, 0);
        return;
    }
    g_installPkg = g_allView[sel];
    LogText(L"开始安装 " + g_installPkg + L"…\r\n");
    CreateThread(NULL, 0, InstallProc, NULL, 0, NULL);
}

// ---------------- 镜像设置小窗 ----------------
#define IDX_LIST  2001
#define IDX_ADD   2002
#define IDX_EDIT  2003
#define IDX_ACT   2004
#define IDX_CLOSE 2005

static HWND g_idxWnd = NULL, g_idxList = NULL;
static std::vector<libcache::IndexEntry> g_idxEntries;

static void FillIdxList() {
    if (!g_idxList) return;
    SendMessageW(g_idxList, LB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < g_idxEntries.size(); i++) {
        std::wstring s = (i == 0 ? L"[默认]  " : L"[自定义]  ");
        s += g_idxEntries[i].url;
        if (g_idxEntries[i].url == g_activeIndex) s = L"✓ " + s;
        SendMessageW(g_idxList, LB_ADDSTRING, 0, (LPARAM)s.c_str());
    }
}

// 简单输入小窗（模态），返回 true 表示确认
struct InputDlgState { std::wstring text; bool ok; bool done; HWND edit; };
static InputDlgState g_inp;

static void DoModalMessage(InputDlgState* st, HWND dlg) {
    MSG msg;
    while (!st->done) {
        if (!GetMessageW(&msg, NULL, 0, 0)) { PostQuitMessage(0); break; }
        if (dlg && IsDialogMessageW(dlg, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

static LRESULT CALLBACK InputProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        HFONT f = g_fontUI;
        HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                 WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                 16, 16, 500, 26, hWnd, (HMENU)1, g_inst, NULL);
        SendMessageW(e, WM_SETFONT, (WPARAM)f, TRUE);
        g_inp.edit = e;
        SetWindowTextW(e, g_inp.text.c_str());
        HWND ok = CreateWindowExW(0, L"BUTTON", L"确定", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                  300, 60, 100, 30, hWnd, (HMENU)2, g_inst, NULL);
        HWND cc = CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                  410, 60, 100, 30, hWnd, (HMENU)3, g_inst, NULL);
        SendMessageW(ok, WM_SETFONT, (WPARAM)f, TRUE);
        SendMessageW(cc, WM_SETFONT, (WPARAM)f, TRUE);
        SetFocus(e);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT_BG);
        static HBRUSH br = NULL;
        if (!br) br = CreateSolidBrush(C_EDIT_BG);
        return (LRESULT)br;
    }
    case WM_ERASEBKGND: {
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        HBRUSH b = CreateSolidBrush(C_PANEL);
        FillRect(dc, &rc, b);
        DeleteObject(b);
        return 1;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == 1 && HIWORD(wParam) == EN_CHANGE) return 0;
        if (id == 2) {
            wchar_t buf[1024] = L"";
            GetWindowTextW(g_inp.edit, buf, 1024);
            g_inp.text = buf;
            g_inp.ok = true;
            g_inp.done = true;
            DestroyWindow(hWnd);
            return 0;
        }
        if (id == 3) {
            g_inp.ok = false;
            g_inp.done = true;
            DestroyWindow(hWnd);
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        g_inp.ok = false;
        g_inp.done = true;
        DestroyWindow(hWnd);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static bool InputBox(HWND owner, const std::wstring& title, std::wstring& value) {
    static bool clsReg = false;
    if (!clsReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = InputProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = NULL;
        wc.lpszClassName = L"PyLibInput";
        RegisterClassExW(&wc);
        clsReg = true;
    }
    g_inp.text = value;
    g_inp.ok = false;
    g_inp.done = false;
    g_inp.edit = NULL;
    RECT r;
    GetWindowRect(owner, &r);
    HWND h = CreateWindowExW(WS_EX_DLGMODALFRAME, L"PyLibInput", title.c_str(),
                             WS_POPUP | WS_CAPTION | WS_SYSMENU,
                             r.left + 60, r.top + 80, 550, 130, owner, NULL, g_inst, NULL);
    if (!h) return false;
    EnableWindow(owner, FALSE);
    ShowWindow(h, SW_SHOW);
    SetForegroundWindow(h);
    DoModalMessage(&g_inp, h);
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    value = g_inp.text;
    return g_inp.ok;
}

static LRESULT CALLBACK IdxProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_idxList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                    WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY,
                                    16, 16, 560, 200, hWnd, (HMENU)IDX_LIST, g_inst, NULL);
        SendMessageW(g_idxList, WM_SETFONT, (WPARAM)g_fontMono, TRUE);
        struct { int id; const wchar_t* t; int x; int w; } b[] = {
            {IDX_ADD,   L"添加地址",   16,  110},
            {IDX_EDIT,  L"编辑选中",   136, 110},
            {IDX_ACT,   L"设为当前",   256, 110},
            {IDX_CLOSE, L"关闭",       420, 100},
        };
        for (int i = 0; i < 4; i++) {
            HWND hb = CreateWindowExW(0, L"BUTTON", b[i].t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                      b[i].x, 226, b[i].w, 32, hWnd, (HMENU)(INT_PTR)b[i].id, g_inst, NULL);
            SendMessageW(hb, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        }
        FillIdxList();
        return 0;
    }
    case WM_ERASEBKGND: {
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        HBRUSH b = CreateSolidBrush(C_PANEL);
        FillRect(dc, &rc, b);
        DeleteObject(b);
        return 1;
    }
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT_BG);
        return (LRESULT)g_brEdit;
    }
    case WM_CTLCOLORBTN:
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_PANEL);
        return (LRESULT)g_brBg;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDX_ADD) {
            std::wstring v = L"https://mirrors.aliyun.com/pypi/simple/";
            if (InputBox(hWnd, L"添加镜像地址（要写到 simple/ 这一层）", v) && !v.empty()) {
                std::vector<libcache::IndexEntry> list;
                libcache::LoadIndexes(list);
                libcache::IndexEntry e;
                e.isDefault = false;
                e.url = v;
                list.push_back(e);
                libcache::SaveIndexes(list);
                g_idxEntries = list;
                FillIdxList();
            }
            return 0;
        }
        if (id == IDX_EDIT) {
            int sel = (int)SendMessageW(g_idxList, LB_GETCURSEL, 0, 0);
            if (sel < 0) return 0;
            std::wstring v = g_idxEntries[sel].url;
            if (InputBox(hWnd, sel == 0 ? L"编辑默认镜像地址" : L"编辑这条镜像地址", v) && !v.empty()) {
                g_idxEntries[sel].url = v;
                libcache::SaveIndexes(g_idxEntries);
                FillIdxList();
                if (g_activeIndex == v || sel == 0) { /* 标签稍后刷新 */ }
                g_activeIndex = libcache::ActiveIndexUrl();
                RefreshIndexLabel();
            }
            return 0;
        }
        if (id == IDX_ACT) {
            int sel = (int)SendMessageW(g_idxList, LB_GETCURSEL, 0, 0);
            if (sel < 0) return 0;
            libcache::SetActiveIndex(g_idxEntries[sel].url);
            g_activeIndex = g_idxEntries[sel].url;
            RefreshIndexLabel();
            FillIdxList();
            LogText(L"镜像已切到：" + g_activeIndex + L"\r\n");
            return 0;
        }
        if (id == IDX_CLOSE || (id == IDX_LIST && HIWORD(wParam) == LBN_DBLCLK)) {
            if (id == IDX_CLOSE) { DestroyWindow(hWnd); return 0; }
            SendMessageW(hWnd, WM_COMMAND, IDX_ACT, 0);
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hWnd);
        return 0;
    case WM_DESTROY:
        g_idxWnd = NULL;
        g_idxList = NULL;
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void OpenIndexDialog() {
    if (g_idxWnd) { SetForegroundWindow(g_idxWnd); return; }
    static bool clsReg = false;
    if (!clsReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = IdxProc;
        wc.hInstance = g_inst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = NULL;
        wc.lpszClassName = L"PyLibIndexWnd";
        RegisterClassExW(&wc);
        clsReg = true;
    }
    libcache::LoadIndexes(g_idxEntries);
    RECT r;
    GetWindowRect(g_main, &r);
    g_idxWnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"PyLibIndexWnd", L"镜像地址", WS_POPUP | WS_CAPTION | WS_SYSMENU,
                               r.left + 80, r.top + 90, 610, 300, g_main, NULL, g_inst, NULL);
    if (!g_idxWnd) return;
    ShowWindow(g_idxWnd, SW_SHOW);
    SetForegroundWindow(g_idxWnd);
}

// ---------------- 主窗口 ----------------
static void DrawListItem(DRAWITEMSTRUCT* d) {
    bool sel = (d->itemState & ODS_SELECTED) != 0;
    COLORREF bg = sel ? C_ACCENT : C_INST_BG;
    HBRUSH b = CreateSolidBrush(bg);
    FillRect(d->hDC, &d->rcItem, b);
    DeleteObject(b);
    if (d->itemID == (UINT)-1) return;

    wchar_t text[512] = L"";
    SendMessageW(d->hwndItem, LB_GETTEXT, (WPARAM)d->itemID, (LPARAM)text);
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, sel ? RGB(255, 255, 255) : C_TEXT);
    SelectObject(d->hDC, g_fontUI);
    RECT rc = d->rcItem;
    rc.left += 8;
    DrawTextW(d->hDC, text, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}

static void DrawOwnButton(DRAWITEMSTRUCT* dis) {
    bool hover = (dis->itemState & ODS_SELECTED) != 0;
    bool primary = (dis->CtlID == ID_BTN_INSTALL);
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

static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_brBg = CreateSolidBrush(C_BG);
        g_brEdit = CreateSolidBrush(C_EDIT_BG);
        g_fontUI = MakeFont(10, FW_NORMAL, L"Microsoft YaHei UI");
        g_fontTitle = MakeFont(15, FW_SEMIBOLD, L"Microsoft YaHei UI");
        g_fontMono = MakeFont(9, FW_NORMAL, L"Consolas");

        g_title = CreateWindowExW(0, L"STATIC", L"库管理 · pip", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                  0, 0, 10, 10, hWnd, (HMENU)ID_TITLE, g_inst, NULL);
        SendMessageW(g_title, WM_SETFONT, (WPARAM)g_fontTitle, TRUE);

        g_search = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                   0, 0, 10, 10, hWnd, (HMENU)ID_SEARCH, g_inst, NULL);
        SendMessageW(g_search, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        SendMessageW(g_search, EM_SETCUEBANNER, TRUE, (LPARAM)L"搜索要下载的库，例如 requests、numpy");

        g_btnInstall = CreateWindowExW(0, L"BUTTON", L"安装选中", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                       0, 0, 10, 10, hWnd, (HMENU)ID_BTN_INSTALL, g_inst, NULL);
        g_btnRefresh = CreateWindowExW(0, L"BUTTON", L"刷新", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                       0, 0, 10, 10, hWnd, (HMENU)ID_BTN_REFRESH, g_inst, NULL);

        g_lblInst = CreateWindowExW(0, L"STATIC", L"已安装的库", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                    0, 0, 10, 10, hWnd, (HMENU)ID_LBL_INST, g_inst, NULL);
        SendMessageW(g_lblInst, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        g_lblAll = CreateWindowExW(0, L"STATIC", L"全部可下载的库", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                   0, 0, 10, 10, hWnd, (HMENU)ID_LBL_ALL, g_inst, NULL);
        SendMessageW(g_lblAll, WM_SETFONT, (WPARAM)g_fontUI, TRUE);

        g_listInst = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                     WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY | LBS_HASSTRINGS | LBS_OWNERDRAWFIXED,
                                     0, 0, 10, 10, hWnd, (HMENU)ID_LIST_INST, g_inst, NULL);
        g_listAll = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                     WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY | LBS_HASSTRINGS | LBS_OWNERDRAWFIXED,
                                     0, 0, 10, 10, hWnd, (HMENU)ID_LIST_ALL, g_inst, NULL);
        {
            HDC dc = GetDC(hWnd);
            HGDIOBJ old = SelectObject(dc, g_fontUI);
            TEXTMETRICW tm;
            GetTextMetricsW(dc, &tm);
            SelectObject(dc, old);
            ReleaseDC(hWnd, dc);
            int rowH = tm.tmHeight + 10;
            SendMessageW(g_listInst, LB_SETITEMHEIGHT, 0, rowH);
            SendMessageW(g_listAll, LB_SETITEMHEIGHT, 0, rowH);
        }

        g_log = CreateWindowExW(WS_EX_CLIENTEDGE, MSFTEDIT_CLASS, L"",
                                WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
                                0, 0, 10, 10, hWnd, (HMENU)ID_LOG, g_inst, NULL);
        SendMessageW(g_log, WM_SETFONT, (WPARAM)g_fontMono, TRUE);
        SendMessageW(g_log, EM_SETBKGNDCOLOR, 0, C_INST_BG);
        {
            CHARFORMAT2W cf;
            ZeroMemory(&cf, sizeof(cf));
            cf.cbSize = sizeof(cf);
            cf.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
            cf.crTextColor = C_OUT_TEXT;
            cf.yHeight = 180;
            wcscpy_s(cf.szFaceName, L"Consolas");
            SendMessageW(g_log, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
            CHARRANGE z = {0, 0};
            SendMessageW(g_log, EM_EXSETSEL, 0, (LPARAM)&z);
            SendMessageW(g_log, EM_SETCHARFORMAT, SCF_SELECTION | SCF_DEFAULT, (LPARAM)&cf);
        }

        g_lblIdx = CreateWindowExW(0, L"STATIC", L"镜像：", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                   0, 0, 10, 10, hWnd, (HMENU)ID_LBL_IDX, g_inst, NULL);
        SendMessageW(g_lblIdx, WM_SETFONT, (WPARAM)g_fontMono, TRUE);
        g_btnIdx = CreateWindowExW(0, L"BUTTON", L"镜像设置…", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                   0, 0, 10, 10, hWnd, (HMENU)ID_BTN_IDX, g_inst, NULL);

        g_status = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT,
                                   0, 0, 10, 10, hWnd, (HMENU)ID_STATUS, g_inst, NULL);
        SendMessageW(g_status, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        return 0;
    }
    case WM_SIZE: {
        RECT rc;
        GetClientRect(hWnd, &rc);
        int W = rc.right, H = rc.bottom, pad = 16;
        int titleH = 26, searchH = 28, gap = 8;
        MoveWindow(g_title, pad, 12, 240, titleH, TRUE);
        int statusH = 24;
        int idxH = 26;
        int logH = 90;
        int y = 12 + titleH + 6;

        // 搜索行：搜索框 + 安装选中 + 刷新
        int bw = 100, gw = 78;
        MoveWindow(g_search, pad, y, W - pad * 2 - bw - gw - gap * 2, searchH, TRUE);
        MoveWindow(g_btnInstall, W - pad - bw - gw - gap, y, bw, searchH, TRUE);
        MoveWindow(g_btnRefresh, W - pad - gw, y, gw, searchH, TRUE);
        y += searchH + 10;

        int bottom = H - statusH - idxH - logH - gap * 2 - 6;
        int listTop = y + 20;
        int listH = bottom - listTop;
        if (listH < 100) listH = 100;
        int half = (W - pad * 3) / 2;
        MoveWindow(g_lblInst, pad, y, half, 18, TRUE);
        MoveWindow(g_lblAll, pad * 2 + half, y, half, 18, TRUE);
        MoveWindow(g_listInst, pad, listTop, half, listH, TRUE);
        MoveWindow(g_listAll, pad * 2 + half, listTop, half, listH, TRUE);

        int logTop = bottom + gap;
        MoveWindow(g_log, pad, logTop, W - pad * 2, logH, TRUE);
        int idxTop = logTop + logH + 4;
        MoveWindow(g_lblIdx, pad, idxTop, W - pad * 2 - 110, idxH, TRUE);
        MoveWindow(g_btnIdx, W - pad - 100, idxTop, 100, idxH, TRUE);
        MoveWindow(g_status, pad, H - statusH, W - pad * 2, statusH, TRUE);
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
        SetTextColor(dc, GetDlgCtrlID(h) == ID_TITLE ? C_TEXT : C_DIM);
        return (LRESULT)g_brBg;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT_BG);
        return (LRESULT)g_brEdit;
    }
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_INST_BG);
        return (LRESULT)g_brEdit;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)lParam;
        if (d->CtlID == ID_LIST_INST || d->CtlID == ID_LIST_ALL) DrawListItem(d);
        else DrawOwnButton(d);
        return TRUE;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if (id == ID_BTN_INSTALL) { InstallSelected(); return 0; }
        if (id == ID_BTN_REFRESH) {
            if (InterlockedCompareExchange(&g_busy, 1, 0) == 0) {
                SetWindowTextW(g_status, L"正在读取已安装的库…");
                // 用户可能刚装完 Python，重新找一次
                g_python = FindPython();
                CreateThread(NULL, 0, RefreshInstalledProc, NULL, 0, NULL);
            }
            return 0;
        }
        if (id == ID_BTN_IDX) { OpenIndexDialog(); return 0; }
        if (id == ID_SEARCH && code == EN_CHANGE) { ApplySearch(); return 0; }
        if (id == ID_LIST_ALL && code == LBN_DBLCLK) { InstallSelected(); return 0; }
        return 0;
    }
    case WM_APP_TEXT: {
        std::wstring* s = (std::wstring*)lParam;
        if (s) { LogText(*s); delete s; }
        return 0;
    }
    case WM_APP_INSTOK: {
        InterlockedExchange(&g_busy, 0);
        libcache::LoadInstalledCache(g_installed);
        FillInstalledList();
        wchar_t buf[96];
        swprintf_s(buf, L"已扫描本机 Python：%d 个库", (int)g_installed.size());
        SetWindowTextW(g_status, buf);
        return 0;
    }
    case WM_APP_INDEX: {
        InterlockedExchange(&g_busy, 0);
        std::string* err = (std::string*)lParam;
        if ((int)wParam > 0) {
            wchar_t buf[128];
            swprintf_s(buf, L"索引已更新：%d 个可下载的库", (int)wParam);
            SetWindowTextW(g_status, buf);
            if (g_fullLoaded) { g_fullLoaded = false; g_fullIndex.clear(); }
            ApplySearch();
        } else if (err) {
            LogText(L"索引下载失败：" + libcache::BytesToWide(err->data(), (int)err->size()) + L"\r\n");
            SetWindowTextW(g_status, L"索引下载失败，先用内置精选列表");
        }
        if (err) delete err;
        return 0;
    }
    case WM_APP_DONE: {
        InterlockedExchange(&g_installing, 0);
        if (wParam != 0) {
            SetWindowTextW(g_status, L"安装完成，正在重扫已安装库…");
            InterlockedExchange(&g_busy, 1);
            CreateThread(NULL, 0, RefreshInstalledProc, NULL, 0, NULL);
        } else {
            SetWindowTextW(g_status, L"安装失败，详情看下面日志");
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// ---------------- 找 Python ----------------
static bool FileExistsW(const std::wstring& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    return GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d) &&
           !(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
}

static std::wstring FindPython() {
    for (int hive = 0; hive < 2; hive++) {
        HKEY root = (hive == 0) ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE;
        HKEY hk = NULL;
        if (RegOpenKeyExW(root, L"Software\\Python\\PythonCore", 0, KEY_READ, &hk) != ERROR_SUCCESS) continue;
        wchar_t ver[64];
        DWORD idx = 0, vsz = sizeof(ver);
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
                RegCloseKey(hk2);
            }
            vsz = sizeof(ver);
        }
        RegCloseKey(hk);
    }
    wchar_t buf[MAX_PATH * 2];
    if (SearchPathW(NULL, L"python.exe", NULL, MAX_PATH * 2, buf, NULL) > 0) return buf;
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    for (int v = 313; v >= 37; v--) {
        std::wstring exe = std::wstring(lad) + L"\\Programs\\Python\\Python" + std::to_wstring(v) + L"\\python.exe";
        if (FileExistsW(exe)) return exe;
    }
    std::string out;
    if (libcache::RunCapture(L"py -3 -c \"import sys;print(sys.executable)\"", L"", out, 8000)) {
        std::wstring t = libcache::TrimW(libcache::BytesToWide(out.data(), (int)out.size()));
        size_t nl = t.find(L'\n');
        if (nl != std::wstring::npos) t = libcache::TrimW(t.substr(0, nl));
        if (!t.empty() && FileExistsW(t)) return t;
    }
    return std::wstring();
}

static bool NeedRefreshIndex() {
    if (!libcache::HasIndexCache()) return true;
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(libcache::CachePath(L"allpkgs.txt").c_str(), GetFileExInfoStandard, &fad))
        return true;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER a, b;
    a.LowPart = fad.ftLastWriteTime.dwLowDateTime;
    a.HighPart = fad.ftLastWriteTime.dwHighDateTime;
    b.LowPart = now.dwLowDateTime;
    b.HighPart = now.dwHighDateTime;
    const ULONGLONG week = 7ULL * 24 * 3600 * 10000000ULL;
    return (b.QuadPart > a.QuadPart) && (b.QuadPart - a.QuadPart > week);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPWSTR cmdLine, int nShow) {
    (void)hPrev; (void)cmdLine;
    g_inst = hInstance;
    SetErrorMode(SEM_NOGPFAULTERRORBOX);

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    HMODULE rich = LoadLibraryW(L"Msftedit.dll");
    if (!rich) rich = LoadLibraryW(L"Riched20.dll");

    g_cwd = L"";
    {
        wchar_t exe[MAX_PATH * 2] = L"";
        GetModuleFileNameW(NULL, exe, MAX_PATH * 2);
        std::wstring p = exe;
        size_t pos = p.find_last_of(L'\\');
        if (pos != std::wstring::npos) g_cwd = p.substr(0, pos);
    }

    ApplyThemeColors();
    g_activeIndex = libcache::ActiveIndexUrl();
    libcache::Featured(g_featured);
    g_python = FindPython();

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"PyLibMgrWnd";
    wc.hIcon = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
    wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);

    g_main = CreateWindowExW(0, L"PyLibMgrWnd", (L"库管理 — Python 编辑器 " + std::wstring(APP_VER_TEXT)).c_str(),
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                             900, 640, NULL, NULL, hInstance, NULL);
    if (!g_main) return 0;

    // 先拿缓存把界面填满（没有缓存也不空着，直接用内置精选）
    libcache::LoadInstalledCache(g_installed);
    FillInstalledList();
    g_allView = g_featured;
    FillAllList();
    RefreshIndexLabel();

    ShowWindow(g_main, nShow);
    UpdateWindow(g_main);

    if (g_python.empty()) {
        SetWindowTextW(g_status, L"没检测到 Python，先装 Python 3");
        LogText(L"没检测到 Python。装好 Python 3 后点「刷新」。\r\n");
    } else {
        SetWindowTextW(g_status, L"正在后台读取已安装的库…");
        InterlockedExchange(&g_busy, 1);
        CreateThread(NULL, 0, RefreshInstalledProc, NULL, 0, NULL);
    }

    // 索引不是最新就在后台拉一份（第一次会稍慢，之后就是本地缓存）
    if (NeedRefreshIndex() && InterlockedCompareExchange(&g_busy, 0, 0) == 0) {
        StartIndexFetch();
    }

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
