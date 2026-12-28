// PyLibMgr 1.0.6 —— 库管理（控制台式界面）
// 单窗口：顶栏 / 工具条 / 四张指标卡 / 表格 + 详情抽屉 / 安装队列 / 状态栏
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <cwctype>
#include "libcache.h"
#include "theme.h"
#include "version.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shlwapi.lib")

// ── 颜色（青与陶）────────────────────────────────────────────
static COLORREF C_PAGE   = RGB(0xE9, 0xEE, 0xED);
static COLORREF C_PANEL  = RGB(0xFF, 0xFF, 0xFF);
static COLORREF C_SOFT   = RGB(0xF1, 0xF5, 0xF4);
static COLORREF C_BORDER = RGB(0xDD, 0xE5, 0xE3);
static COLORREF C_INK    = RGB(0x0F, 0x23, 0x22);
static COLORREF C_INK2   = RGB(0x44, 0x5A, 0x57);
static COLORREF C_DIM    = RGB(0x5C, 0x6B, 0x69);
static COLORREF C_ACC    = RGB(0x17, 0x6C, 0x6B);
static COLORREF C_ACC_S  = RGB(0xE3, 0xEF, 0xEE);
static COLORREF C_WARN   = RGB(0xA6, 0x6D, 0x0F);
static COLORREF C_WARN_S = RGB(0xF7, 0xEF, 0xDF);
static COLORREF C_DOWN   = RGB(0xC0, 0x45, 0x3C);
static COLORREF C_UP     = RGB(0x2C, 0x7A, 0x62);

extern HBRUSH g_brPanel;
HBRUSH g_brPanel = NULL;
HBRUSH g_brPage  = NULL;
static void ApplyTheme(int mode);
static void CheckThemeReload();
static void RepaintAll();

// ── 布局 ─────────────────────────────────────────────────────
#define TOP_H      56
#define BAR_H      52
#define KPI_H      84
#define GAP        10
#define DRAWER_W   300
#define QUEUE_H    92
#define FOOT_H     28
#define MIN_W      1040
#define MAX_SEARCH_ROWS 300
#define MIN_H      720

// ── 控件 ID ──────────────────────────────────────────────────
#define IDC_SEARCH   2001
#define IDC_TAB_INST 2002
#define IDC_TAB_ALL  2003
#define IDC_TAB_UP   2004
#define IDC_BTN_SYNC 2005
#define IDC_BTN_UPALL 2006
#define IDC_BTN_MIRROR 2007
#define IDC_TABLE    2010
#define IDC_DRAWER   2011
#define IDC_D_NAME   2012
#define IDC_D_META   2013
#define IDC_D_SUM    2014
#define IDC_D_DL     2015
#define IDC_D_LIC    2016
#define IDC_D_SIZE   2017
#define IDC_D_DATE   2018
#define IDC_D_DEPS   2019
#define IDC_D_VER    2020
#define IDC_D_ACT1   2021
#define IDC_D_ACT2   2022
#define IDC_D_ACT3   2023
#define IDC_Q_LABEL  2030
#define IDC_Q_PROG   2031
#define IDC_Q_TEXT   2032
#define IDC_Q_BTN    2033
#define IDC_BTN_REFRESH 2040
#define IDC_BTN_MIN  2041

// 消息
#define WM_APP_INSTOK   (WM_APP + 1)
#define WM_APP_JOBDONE  (WM_APP + 2)
#define WM_APP_JOBPCT   (WM_APP + 3)
#define WM_APP_IDXOK    (WM_APP + 4)
#define WM_APP_JOBTXT   (WM_APP + 5)

// ── 全局 ─────────────────────────────────────────────────────
static HINSTANCE g_hInst;
static HWND g_main, g_search, g_tab1, g_tab2, g_tab3, g_btnSync, g_btnUpAll, g_btnMirror;
static HWND g_table, g_drawer, g_bFoot, g_tabHost;
static HWND g_dName, g_dMeta, g_dSum, g_dDL, g_dLic, g_dSize, g_dDate, g_dDeps, g_dVer;
static HWND g_dAct1, g_dAct2, g_dAct3;
static HWND g_qLabel, g_qProg, g_qText, g_qBtn;
static HWND g_hTip;

static HFONT g_fUI, g_fUIb, g_fH1, g_fNum, g_fMono, g_fSmall;
static std::wstring g_python, g_cwd, g_index;
static std::vector<libcache::Installed> g_installed;
static std::vector<std::wstring> g_featured;
static std::vector<std::string> g_fullIndex;
static bool g_fullLoaded = false;

// 行模型
struct Row {
    std::wstring name;
    std::wstring ver;       // 已装版本，空 = 未安装
    std::wstring latest;    // 最新版本（缓存里没有就空）
    int status;             // 0 最新 1 可升级 2 未安装
    int sizeKB;             // 体积（估）
};
static std::vector<Row> g_rows;      // 当前视图
static int g_tab = 0;                // 0 已安装 1 全部可下载 2 可升级
static int g_sel = -1;               // 选中行（在 g_rows 里）
static std::wstring g_selName;
static std::vector<libcache::Installed> g_latestMap;  // 已装包的最新版本

// 队列
struct Job {
    std::wstring name, ver, kind;    // kind: install / uninstall
    int pct;
    int state;                       // 0 等待 1 运行 2 成功 3 失败
    std::wstring msg;
    std::wstring cmd;
};
static std::vector<Job> g_jobs;
static CRITICAL_SECTION g_jobCS;
static volatile LONG g_jobRunning = 0;
static int g_jobCur = -1;

// ── 小工具 ───────────────────────────────────────────────────
static HFONT MakeFont(int pt, int weight, const wchar_t* face) {
    return CreateFontW(-pt * 96 / 72, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH, face);
}
static std::wstring GetTextOf(HWND h) {
    if (!h) return L"";
    int n = GetWindowTextLengthW(h);
    std::wstring s((size_t)n + 1, L'\0');
    GetWindowTextW(h, &s[0], n + 1);
    s.resize((size_t)n);
    return s;
}
static std::map<HWND, std::wstring> g_textCache;
static void SetText(HWND h, const std::wstring& s) {
    if (!h) return;
    auto it = g_textCache.find(h);
    if (it != g_textCache.end() && it->second == s) return;   // 内容没变就别重写，重写会触发整块重绘 → 闪
    g_textCache[h] = s;
    SetWindowTextW(h, s.c_str());
}
static std::wstring NumFmt(long long v) {
    wchar_t b[32]; swprintf_s(b, L"%lld", v);
    std::wstring s = b, out;
    int c = 0;
    for (int i = (int)s.size() - 1; i >= 0; i--) {
        out.insert(out.begin(), s[i]);
        if (++c % 3 == 0 && i > 0) out.insert(out.begin(), L',');
    }
    return out;
}
static std::wstring Lower(const std::wstring& s) {
    std::wstring o = s;
    for (auto& ch : o) ch = (wchar_t)towlower(ch);
    return o;
}

// ── Python 定位 ──────────────────────────────────────────────
static bool FileExists(const std::wstring& p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
static std::wstring FindPython() {
    wchar_t buf[MAX_PATH];
    std::wstring local;
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, buf))) local = buf;
    const wchar_t* vers[] = { L"312", L"311", L"313", L"310", L"39", L"38" };
    for (auto v : vers) {
        std::wstring p = local + L"\\Programs\\Python\\Python" + v + L"\\python.exe";
        if (FileExists(p)) return p;
    }
    // 注册表：HKCU/HKLM 的 PythonCore
    HKEY roots[2] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    const wchar_t* sub = L"Software\\Python\\PythonCore";
    for (int ri = 0; ri < 2; ri++) {
        HKEY core = NULL;
        if (RegOpenKeyExW(roots[ri], sub, 0, KEY_READ, &core) != ERROR_SUCCESS) continue;
        wchar_t ver[64];
        for (DWORD i = 0; RegEnumKeyW(core, i, ver, 64) == ERROR_SUCCESS; i++) {
            HKEY ip = NULL;
            std::wstring p = std::wstring(sub) + L"\\" + ver + L"\\InstallPath";
            if (RegOpenKeyExW(roots[ri], p.c_str(), 0, KEY_READ, &ip) == ERROR_SUCCESS) {
                wchar_t val[MAX_PATH] = { 0 };
                DWORD sz = sizeof(val), type = 0;
                if (RegQueryValueExW(ip, NULL, NULL, &type, (LPBYTE)val, &sz) == ERROR_SUCCESS) {
                    std::wstring d = val;
                    std::wstring exe = d + (d.empty() || d.back() == L'\\' ? L"" : L"\\") + L"python.exe";
                    RegCloseKey(ip);
                    if (FileExists(exe)) { RegCloseKey(core); return exe; }
                } else RegCloseKey(ip);
            }
        }
        RegCloseKey(core);
    }
    // where python
    std::string raw;
    libcache::RunCapture(L"where python", L"", raw, 8000);
    std::wstring w = libcache::BytesToWide(raw.c_str(), (int)raw.size());
    size_t nl = w.find(L'\n');
    if (nl != std::wstring::npos) w.resize(nl);
    w = libcache::TrimW(w);
    if (!w.empty() && FileExists(w)) return w;
    return L"";
}

static void UpdateDrawer();
static void RefreshQueueUi();
static void LayoutAll(HWND hw, int w, int h);

// ── 数据刷新 ─────────────────────────────────────────────────
static void LoadFeatured() {
    libcache::Featured(g_featured);
}
static void BuildRows() {
    g_rows.clear();
    std::wstring q = Lower(libcache::TrimW(GetTextOf(g_search)));
    if (g_tab == 0 || g_tab == 2) {
        for (size_t i = 0; i < g_installed.size(); i++) {
            Row r;
            r.name = g_installed[i].name;
            r.ver = g_installed[i].ver;
            r.latest = L"";
            r.status = 0;
            r.sizeKB = 0;
            for (auto& m : g_latestMap)
                if (m.name == r.name) { r.latest = m.ver; r.status = 1; break; }
            if (!q.empty() && Lower(r.name).find(q) == std::wstring::npos) continue;
            if (g_tab == 2 && r.status != 1) continue;
            g_rows.push_back(r);
        }
    } else {
        if (q.empty()) {
            for (size_t i = 0; i < g_featured.size(); i++) {
                Row r; r.name = g_featured[i]; r.status = 2; r.sizeKB = 0;
                g_rows.push_back(r);
            }
        } else {
            if (!g_fullLoaded) { g_fullLoaded = true; libcache::LoadIndex(g_fullIndex); }
            for (size_t i = 0; i < g_fullIndex.size() && g_rows.size() < 300; i++) {
                std::wstring n = libcache::BytesToWide(g_fullIndex[i].data(), (int)g_fullIndex[i].size());
                if (Lower(n).find(q) != std::wstring::npos) {
                    Row r; r.name = n; r.status = 2; r.sizeKB = 0;
                    g_rows.push_back(r);
                }
            }
        }
    }
}

// ── 表格（ListView 自绘）─────────────────────────────────────
static void SetupColumns(HWND lv) {
    struct Col { const wchar_t* t; int w; } cols[] = {
        { L"包名", 0 }, { L"已装版本", 100 }, { L"最新", 92 },
        { L"体积", 78 }, { L"状态", 88 }, { L"操作", 78 }
    };
    LVCOLUMNW c = { 0 };
    c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
    c.fmt = LVCFMT_LEFT;
    for (int i = 0; i < 6; i++) {
        c.pszText = (LPWSTR)cols[i].t;
        c.cx = cols[i].w;
        ListView_InsertColumn(lv, i, &c);
    }
}
static void FillTable() {
    if (!g_table) return;
    SendMessageW(g_table, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_table);
    for (size_t i = 0; i < g_rows.size(); i++) {
        LVITEMW it = { 0 };
        it.mask = LVIF_TEXT | LVIF_PARAM;
        it.iItem = (int)i;
        it.pszText = (LPWSTR)g_rows[i].name.c_str();
        it.lParam = (LPARAM)i;
        ListView_InsertItem(g_table, &it);
        auto setSub = [&](int col, const std::wstring& v) {
            ListView_SetItemText(g_table, (int)i, col, (LPWSTR)v.c_str());
        };
        Row& r = g_rows[i];
        setSub(1, r.ver.empty() ? L"—" : r.ver);
        setSub(2, r.latest.empty() ? (r.ver.empty() ? L"" : r.ver) : r.latest);
        setSub(3, r.sizeKB > 0 ? (NumFmt(r.sizeKB / 1024) + L" MB") : L"—");
        setSub(4, r.status == 1 ? L"可升级" : (r.status == 2 ? L"未安装" : L"最新"));
        setSub(5, r.status == 1 ? L"升级" : (r.status == 2 ? L"安装" : L"卸载"));
    }
    // 自适应包名列
    RECT rc; GetClientRect(g_table, &rc);
    int fixed = 100 + 92 + 78 + 88 + 78 + 40;
    int w0 = rc.right - fixed;
    if (w0 < 160) w0 = 160;
    ListView_SetColumnWidth(g_table, 0, w0);
    SendMessageW(g_table, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_table, NULL, FALSE);
    if (g_rows.empty()) {
        LVITEMW it = { 0 };
        it.mask = LVIF_TEXT | LVIF_PARAM;
        it.iItem = 0;
        it.pszText = (LPWSTR)L" ";
        it.lParam = (LPARAM)-1;
        ListView_InsertItem(g_table, &it);
        g_sel = -1;
    } else if (g_sel < 0 || g_sel >= (int)g_rows.size()) g_sel = 0;
    UpdateDrawer();
}

// ── 绘制辅助 ─────────────────────────────────────────────────
static void FillRound(HDC dc, RECT r, int rad, COLORREF fill, COLORREF line) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, line);
    HBRUSH ob = (HBRUSH)SelectObject(dc, br);
    HPEN op = (HPEN)SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, rad * 2, rad * 2);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pen);
}
static void DrawTx(HDC dc, const std::wstring& s, RECT r, HFONT f, COLORREF c,
                   UINT fmt = DT_LEFT | DT_VCENTER | DT_SINGLELINE) {
    HFONT of = (HFONT)SelectObject(dc, f);
    COLORREF oc = SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s.c_str(), (int)s.size(), &r, fmt);
    SetTextColor(dc, oc); SelectObject(dc, of);
}
static void DotTag(HDC dc, RECT r, const std::wstring& text, COLORREF fg, COLORREF bg) {
    HBRUSH br = CreateSolidBrush(bg);
    HPEN pen = CreatePen(PS_SOLID, 1, bg);
    HBRUSH ob = (HBRUSH)SelectObject(dc, br);
    HPEN op = (HPEN)SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, (r.bottom - r.top), (r.bottom - r.top));
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pen);
    // 圆点
    HBRUSH d = CreateSolidBrush(fg);
    Ellipse(dc, r.left + 6, (r.top + r.bottom) / 2 - 3, r.left + 12, (r.top + r.bottom) / 2 + 3);
    DeleteObject(d);
    RECT t = r; t.left += 16;
    DrawTx(dc, text, t, g_fSmall, fg, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

// ── 按钮外观（owner-draw）────────────────────────────────────
enum BtnKind { BK_PRIMARY, BK_GHOST, BK_DANGER, BK_TAB, BK_TAB_ON };
static BtnKind KindOf(int id) {
    switch (id) {
    case IDC_BTN_UPALL: return BK_PRIMARY;
    case IDC_D_ACT1:    return BK_PRIMARY;
    case IDC_D_ACT2:    return BK_GHOST;
    case IDC_D_ACT3:    return BK_GHOST;
    case IDC_TAB_INST: case IDC_TAB_ALL: case IDC_TAB_UP:
        return (g_tab == (id == IDC_TAB_INST ? 0 : id == IDC_TAB_ALL ? 1 : 2)) ? BK_TAB_ON : BK_TAB;
    default: return BK_GHOST;
    }
}
static void DrawOwnerBtn(LPDRAWITEMSTRUCT di) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    BtnKind k = KindOf((int)di->CtlID);
    bool pressed = (di->itemState & ODS_SELECTED) != 0;
    bool disabled = (di->itemState & ODS_DISABLED) != 0;

    COLORREF fill, line, txt;
    switch (k) {
    case BK_PRIMARY: fill = pressed ? RGB(0x10, 0x55, 0x54) : C_ACC; line = fill; txt = RGB(255, 255, 255); break;
    case BK_DANGER:  fill = C_PANEL; line = RGB(0xE6, 0xBD, 0xB8); txt = C_DOWN; break;
    case BK_TAB_ON:  fill = C_PANEL; line = C_BORDER; txt = C_INK; break;
    case BK_TAB:     fill = C_SOFT; line = C_SOFT; txt = C_DIM; break;
    default:         fill = C_PANEL; line = C_BORDER; txt = C_INK2; break;
    }
    if (disabled) { fill = C_SOFT; txt = C_DIM; line = C_BORDER; }
    {
        // 先整块铺一遍底色（父窗口底色），圆角外的四个角也填上，别留黑
        RECT fb = r;
        HBRUSH bb = CreateSolidBrush(C_PAGE);
        FillRect(dc, &fb, bb);
        DeleteObject(bb);
    }
    FillRound(dc, r, 6, fill, line);
    std::wstring s = GetTextOf(di->hwndItem);
    DrawTx(dc, s, r, (k == BK_TAB || k == BK_TAB_ON) ? g_fUI : g_fUIb, txt, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

// ── 表格自绘 ─────────────────────────────────────────────────
static int ColX(HWND lv, int col) {
    int x = 0;
    for (int i = 0; i < col; i++) x += ListView_GetColumnWidth(lv, i);
    return x;
}
static void DrawTableRow(LPDRAWITEMSTRUCT di) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    int idx = (int)di->itemID;
    if (idx < 0 || idx >= (int)g_rows.size()) {
        HBRUSH wb = CreateSolidBrush(C_PANEL);
        FillRect(dc, &r, wb);
        DeleteObject(wb);
        RECT t = r; t.left += 16;
        DrawTx(dc, L"正在读取 site-packages…（第一次启动要几秒）", t, g_fUI, C_DIM);
        return;
    }
    Row& row = g_rows[idx];
    bool sel = (di->itemState & ODS_SELECTED) != 0;
    COLORREF bg = sel ? C_ACC_S : C_PANEL;
    HBRUSH br = CreateSolidBrush(bg);
    FillRect(dc, &r, br);
    DeleteObject(br);
    if (sel) {
        HPEN pen = CreatePen(PS_SOLID, 3, C_ACC);
        HPEN op = (HPEN)SelectObject(dc, pen);
        MoveToEx(dc, r.left, r.top, NULL); LineTo(dc, r.left, r.bottom);
        SelectObject(dc, op); DeleteObject(pen);
    }
    HPEN bpen = CreatePen(PS_SOLID, 1, C_BORDER);
    HPEN ob = (HPEN)SelectObject(dc, bpen);
    MoveToEx(dc, r.left, r.bottom - 1, NULL); LineTo(dc, r.right, r.bottom - 1);
    SelectObject(dc, ob); DeleteObject(bpen);

    auto cell = [&](int col) {
        RECT c = r;
        c.left = r.left + ColX(g_table, col);
        c.right = c.left + ListView_GetColumnWidth(g_table, col);
        c.left += 14; c.right -= 8;
        return c;
    };
    // 包名 + 字形块
    RECT c0 = cell(0);
    wchar_t g[3] = { (wchar_t)towupper(row.name.empty() ? L'?' : row.name[0]), 0, 0 };
    if (row.name.size() > 1) g[1] = (wchar_t)towupper(row.name[1]);
    std::wstring glyph = g;
    RECT gr = c0; gr.left += 2; gr.right = gr.left + 22;
    gr.top = (r.top + r.bottom) / 2 - 11; gr.bottom = gr.top + 22;
    FillRound(dc, gr, 5, sel ? C_PANEL : C_ACC_S, sel ? C_BORDER : C_ACC_S);
    DrawTx(dc, glyph, gr, g_fSmall, C_ACC, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    RECT nr = c0; nr.left = gr.right + 9;
    DrawTx(dc, row.name, nr, g_fUIb, C_INK);

    DrawTx(dc, row.ver.empty() ? L"—" : row.ver, cell(1), g_fMono, C_INK2);
    DrawTx(dc, row.latest.empty() ? (row.ver.empty() ? L"" : row.ver) : row.latest,
           cell(2), g_fMono, row.status == 1 ? C_WARN : C_DIM);
    DrawTx(dc, row.sizeKB > 0 ? (std::wstring(NumFmt(row.sizeKB / 1024)) + L" MB") : L"—",
           cell(3), g_fMono, C_DIM);

    // 状态徽标
    std::wstring st = row.status == 1 ? L"可升级" : (row.status == 2 ? L"未安装" : L"最新");
    COLORREF fg = row.status == 1 ? C_WARN : (row.status == 2 ? C_DIM : C_UP);
    COLORREF sb = row.status == 1 ? C_WARN_S : (row.status == 2 ? C_SOFT : C_ACC_S);
    RECT sr = cell(4);
    sr.right = sr.left + 64; sr.top = (r.top + r.bottom) / 2 - 10; sr.bottom = sr.top + 20;
    DotTag(dc, sr, st, fg, sb);

    // 操作按钮（画成按钮样式；点击在 NM_CLICK 里处理）
    std::wstring act = row.status == 1 ? L"升级" : (row.status == 2 ? L"安装" : L"卸载");
    RECT ar = cell(5);
    ar.right = ar.left + 58; ar.top = (r.top + r.bottom) / 2 - 11; ar.bottom = ar.top + 22;
    BtnKind k = row.status == 0 ? BK_DANGER : BK_GHOST;
    COLORREF af = C_PANEL, al = C_BORDER, at = C_INK2;
    if (k == BK_DANGER) { al = RGB(0xE6, 0xBD, 0xB8); at = C_DOWN; }
    if (sel) af = C_PANEL;
    FillRound(dc, ar, 5, af, al);
    DrawTx(dc, act, ar, g_fSmall, at, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

// ── 主窗口绘制：KPI / 面板 ───────────────────────────────────
struct Kpi { std::wstring label, value, sub; COLORREF vcol; };
static void GetKpis(Kpi out[4]) {
    int total = (int)g_installed.size();
    int up = 0;
    long long kb = 0;
    for (auto& p : g_rows) if (p.status == 1) up++;
    out[0] = { L"已安装的库", NumFmt(total), L"site-packages", C_INK };
    out[1] = { L"可升级", NumFmt(up), L"点行尾升级即可", up ? C_WARN : C_UP };
    int done = 0, fail = 0;
    for (auto& j : g_jobs) { if (j.state == 2) done++; if (j.state == 3) fail++; }
    out[2] = { L"安装队列", NumFmt(done) + L" / " + NumFmt((long long)g_jobs.size()),
               fail ? (NumFmt(fail) + L" 项失败") : L"同时只跑一个", fail ? C_DOWN : C_DIM };
    std::wstring mir = L"PyPI 官方";
    if (g_index.find(L"tuna") != std::wstring::npos) mir = L"清华 TUNA";
    else if (g_index.find(L"aliyun") != std::wstring::npos) mir = L"阿里云";
    else if (g_index.find(L"tencent") != std::wstring::npos) mir = L"腾讯云";
    out[3] = { L"索引包数", g_fullLoaded ? NumFmt((long long)g_fullIndex.size()) : L"—",
               L"含精选 · " + mir, C_INK };
}
static void PaintMain(HWND hw, HDC dc, RECT rc) {
    HBRUSH bg = CreateSolidBrush(C_PAGE);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    int x0 = 18, top = TOP_H + 6 + 46 + 10;
    // 顶栏
    RECT hb = { 0, 0, rc.right, TOP_H };
    HBRUSH hbg = CreateSolidBrush(C_PANEL);
    FillRect(dc, &hb, hbg);
    DeleteObject(hbg);
    RECT cr = { x0, 6, x0 + 260, TOP_H - 6 };
    DrawTx(dc, L"Python 编辑器  /  库管理", cr, g_fH1, C_INK);
    // 解释器 pill
    std::wstring py = g_python.empty() ? L"没找到 Python" : g_python;
    int pw = (int)py.size() * 7 + 36;
    if (pw > rc.right - x0 * 2 - 280) pw = rc.right - x0 * 2 - 280;
    RECT pr = { x0 + 270, 10, x0 + 270 + pw, TOP_H - 8 };
    FillRound(dc, pr, 14, g_python.empty() ? C_WARN_S : C_SOFT,
              g_python.empty() ? RGB(0xE8, 0xD6, 0xB4) : C_BORDER);
    HBRUSH pd = CreateSolidBrush(g_python.empty() ? C_WARN : C_UP);
    Ellipse(dc, pr.left + 12, (pr.top + pr.bottom) / 2 - 3, pr.left + 18, (pr.top + pr.bottom) / 2 + 3);
    DeleteObject(pd);
    RECT pt = pr; pt.left += 24;
    DrawTx(dc, py, pt, g_fSmall, C_INK2);
    int wAvail = rc.right - x0 * 2;

    // KPI 四卡
    Kpi k[4]; GetKpis(k);
    int gap = 12, cw = (wAvail - gap * 3) / 4;
    for (int i = 0; i < 4; i++) {
        RECT r = { x0 + i * (cw + gap), top, x0 + i * (cw + gap) + cw, top + KPI_H };
        FillRound(dc, r, 7, C_PANEL, C_BORDER);
        RECT lr = r; lr.left += 14; lr.top += 10; lr.right -= 10; lr.bottom = lr.top + 18;
        DrawTx(dc, k[i].label, lr, g_fSmall, C_DIM);
        RECT vr = r; vr.left += 14; vr.top += 28; vr.right -= 10; vr.bottom = vr.top + 34;
        DrawTx(dc, k[i].value, vr, (i == 3 ? g_fNum : g_fNum), k[i].vcol, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT sr = r; sr.left += 14; sr.top = r.bottom - 22; sr.right -= 10; sr.bottom = r.bottom - 6;
        DrawTx(dc, k[i].sub, sr, g_fSmall, C_DIM);
    }

    // 下方主面板外框（表 + 抽屉 + 队列）
    int y = top + KPI_H + GAP;
    int footY = rc.bottom - FOOT_H;
    RECT tbl = { x0, y, rc.right - x0 - DRAWER_W - GAP, footY - QUEUE_H - GAP };
    FillRound(dc, tbl, 7, C_PANEL, C_BORDER);
    RECT drw = { tbl.right + GAP, y, rc.right - x0, footY - QUEUE_H - GAP };
    FillRound(dc, drw, 7, C_PANEL, C_BORDER);
    RECT que = { x0, footY - QUEUE_H, rc.right - x0, footY };
    FillRound(dc, que, 7, C_PANEL, C_BORDER);

    // 表头带（表标题）
    RECT th = { tbl.left + 16, tbl.top + 12, tbl.right - 16, tbl.top + 38 };
    DrawTx(dc, L"已安装的库", th, g_fUIb, C_INK);
    if (g_rows.empty()) {
        RECT er = { tbl.left + 16, tbl.top + 70, tbl.right - 16, tbl.top + 96 };
        DrawTx(dc, g_installed.empty() ? L"正在读取 site-packages…" : L"没有匹配的库，换个关键词",
               er, g_fUI, C_DIM);
    }
    RECT th2 = th; th2.left += 96;
    DrawTx(dc, NumFmt((long long)g_rows.size()) + L" 项", th2, g_fSmall, C_DIM);

    // 队列标题
    RECT qh = { que.left + 16, que.top + 10, que.right - 16, que.top + 32 };
    DrawTx(dc, L"安装队列", qh, g_fUIb, C_INK);

    // 底栏
    RECT fr = { x0, footY, rc.right - x0, rc.bottom - 6 };
    HBRUSH fb = CreateSolidBrush(C_PANEL);
    FillRect(dc, &fr, fb);
    DeleteObject(fb);
    RECT fd = { x0 + 12, footY + 4, x0 + 160, rc.bottom - 6 };
    std::wstring pyState = g_python.empty() ? L"没找到 Python" : L"解释器就绪";
    COLORREF pc = g_python.empty() ? C_DOWN : C_UP;
    // 小圆点
    HBRUSH dot = CreateSolidBrush(pc);
    Ellipse(dc, fd.left, (fd.top + fd.bottom) / 2 - 3, fd.left + 6, (fd.top + fd.bottom) / 2 + 3);
    DeleteObject(dot);
    RECT ft = fd; ft.left += 12;
    DrawTx(dc, pyState, ft, g_fSmall, C_INK2);
    RECT f2 = { x0 + 170, footY + 4, rc.right - x0, rc.bottom - 6 };
    std::wstring path = g_python.empty() ? std::wstring() : g_python;
    DrawTx(dc, path, f2, g_fMono, C_DIM);
}

// ── 抽屉内容 ─────────────────────────────────────────────────
static void UpdateDrawer() {
    if (g_sel < 0 || g_sel >= (int)g_rows.size()) {
        SetText(g_dName, L"选一个包");
        SetText(g_dMeta, L"");
        SetText(g_dSum, L"点左边任意一行，这里显示它的版本、体积、依赖和可做的动作。");
        SetText(g_dDL, L"—"); SetText(g_dLic, L"—"); SetText(g_dSize, L"—"); SetText(g_dDate, L"—");
        SetText(g_dDeps, L"");
        EnableWindow(g_dAct1, FALSE); EnableWindow(g_dAct2, FALSE); EnableWindow(g_dAct3, FALSE);
        return;
    }
    Row& r = g_rows[g_sel];
    SetText(g_dName, r.name);
    SetText(g_dMeta, L"pypi.org/project/" + r.name);
    SetText(g_dSum, r.status == 2 ? L"从索引里查到的包名，安装前会再向镜像确认一次版本。"
                                  : L"已安装在本机 site-packages，升级与卸载都走同一条 pip 通道。");
    SetText(g_dSize, r.sizeKB > 0 ? NumFmt(r.sizeKB / 1024) + L" MB" : L"—");
    SetText(g_dDL, L"—");
    SetText(g_dLic, L"—");
    SetText(g_dDate, r.latest.empty() ? L"—" : r.latest);
    SetText(g_dDeps, L"依赖：安装完成后在这里列出（当前版本号未知时不猜）");
    std::wstring a1 = r.status == 1 ? L"升级" : (r.status == 2 ? L"安装" : L"重新安装");
    SetText(g_dAct1, a1);
    SetText(g_dAct2, L"卸载");
    SetText(g_dAct3, L"换版本");
    EnableWindow(g_dAct1, TRUE);
    EnableWindow(g_dAct2, r.status == 0 || r.status == 1);
    EnableWindow(g_dAct3, TRUE);
    if (g_dVer) {
        SendMessageW(g_dVer, CB_RESETCONTENT, 0, 0);
        if (!r.latest.empty()) {
            std::wstring s = r.latest + L"（最新）";
            SendMessageW(g_dVer, CB_ADDSTRING, 0, (LPARAM)s.c_str());
            SendMessageW(g_dVer, CB_SETCURSEL, 0, 0);
        } else {
            SendMessageW(g_dVer, CB_ADDSTRING, 0, (LPARAM)L"取最新版本");
            SendMessageW(g_dVer, CB_SETCURSEL, 0, 0);
        }
    }
}

// ── 后台：刷新已安装 + 查可升级 ──────────────────────────────
static std::vector<libcache::Installed> g_outdated;   // name -> latest 版本
static void ParseOutdated(const std::string& raw, std::vector<libcache::Installed>& out) {
    // pip list --outdated 的表：Package  Version  Latest  Type
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t nl = raw.find('\n', pos);
        std::wstring line = libcache::BytesToWide(raw.c_str() + pos, (int)((nl == std::string::npos ? raw.size() : nl) - pos));
        pos = (nl == std::string::npos) ? raw.size() : nl + 1;
        if (line.empty() || line[0] == L'-' || line.find(L"Package") == 0) continue;
        // 断行：name  version  latest
        std::vector<std::wstring> parts;
        std::wstring cur;
        for (size_t i = 0; i <= line.size(); i++) {
            if (i == line.size() || iswspace(line[i])) {
                if (!cur.empty()) { parts.push_back(cur); cur.clear(); }
            } else cur.push_back(line[i]);
        }
        if (parts.size() >= 3) out.push_back({ parts[0], parts[2] });
    }
}

static HANDLE g_hRefresh = NULL;
static DWORD WINAPI RefreshProc(LPVOID) {
    std::vector<libcache::Installed> tmp;
    bool ok = libcache::RefreshInstalled(g_python, tmp);
    if (ok) g_installed.swap(tmp);
    std::vector<libcache::Installed> od;
    std::string raw;
    if (libcache::RunCapture(L"\"" + g_python + L"\" -m pip list --outdated --disable-pip-version-check",
                             g_cwd, raw, 120000)) {
        ParseOutdated(raw, od);
    }
    EnterCriticalSection(&g_jobCS);
    g_latestMap = od;
    LeaveCriticalSection(&g_jobCS);
    PostMessageW(g_main, WM_APP_INSTOK, ok ? 1 : 0, 0);
    return 0;
}
static DWORD WINAPI IndexProc(LPVOID) {
    int count = 0;
    std::string err;
    bool ok = libcache::RefreshIndex(g_index, count, err);
    PostMessageW(g_main, WM_APP_IDXOK, ok ? 1 : 0, count);
    return 0;
}

// ── 队列：串行跑 pip ─────────────────────────────────────────
static std::wstring QueuePipCmd(const Job& j) {
    std::wstring idx = g_index;
    std::wstring base = L"\"" + g_python + L"\" -m pip ";
    if (j.kind == L"uninstall") {
        return base + L"uninstall -y \"" + j.name + L"\" --disable-pip-version-check";
    }
    std::wstring ver = j.ver;
    if (ver.size() >= 4 && ver.substr(ver.size() - 4) == L"（最新）") ver.resize(ver.size() - 4);
    if (ver.find(L'（') != std::wstring::npos) ver.clear();
    std::wstring spec = j.name + (ver.empty() ? L"" : L"==" + ver);
    std::wstring src = idx.empty() ? L"" : (L" --index-url \"" + idx + L"\"");
    return base + L"install \"" + spec + L"\"" + src + L" --disable-pip-version-check --no-input";
}

// 同步跑命令，边读输出边推进度（在工作线程里调用）
static bool RunPipStream(const std::wstring& cmd, const std::wstring& cwd, int* pct, std::wstring* latest) {
    SECURITY_ATTRIBUTES sa = { 0 };
    sa.nLength = sizeof(sa); sa.bInheritHandle = TRUE;
    HANDLE r = NULL, hw = NULL;
    if (!CreatePipe(&r, &hw, &sa, 0)) return false;
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si = { 0 };
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hw; si.hStdError = hw; si.hStdInput = NULL;
    PROCESS_INFORMATION pi = { 0 };
    std::wstring c = cmd;
    BOOL okp = CreateProcessW(NULL, (LPWSTR)c.c_str(), NULL, NULL, TRUE,
                              CREATE_NO_WINDOW, NULL, cwd.empty() ? NULL : cwd.c_str(), &si, &pi);
    CloseHandle(hw);
    if (!okp) { CloseHandle(r); return false; }

    std::string acc;
    char buf[512];
    DWORD rd = 0;
    int p = 5;
    while (ReadFile(r, buf, sizeof(buf) - 1, &rd, NULL) && rd) {
        buf[rd] = 0;
        acc += buf;
        std::wstring lw = libcache::BytesToWide(buf, (int)rd);
        if (lw.find(L"Collecting") != std::wstring::npos) p = std::max(p, 20);
        else if (lw.find(L"Installing collected") != std::wstring::npos) p = std::max(p, 60);
        else if (lw.find(L"Building wheel") != std::wstring::npos) p = std::max(p, 70);
        else if (lw.find(L"Successfully installed") != std::wstring::npos) p = 100;
        else if (lw.find(L"ERROR") != std::wstring::npos) p = p;
        if (pct) {
            if (p < 98) p += 1;
            PostMessageW(g_main, WM_APP_JOBPCT, (WPARAM)p, 0);
        }
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread); CloseHandle(r);

    // 从输出里挑一句能给人看的话
    std::wstring ws = libcache::BytesToWide(acc.c_str(), (int)acc.size());
    std::vector<std::wstring> lines;
    size_t pos = 0;
    while (pos < ws.size()) {
        size_t nl = ws.find(L'\n', pos);
        std::wstring line = ws.substr(pos, (nl == std::wstring::npos ? ws.size() : nl) - pos);
        line = libcache::TrimW(line);
        if (!line.empty()) lines.push_back(line);
        pos = (nl == std::wstring::npos) ? ws.size() : nl + 1;
        if (lines.size() > 60) break;
    }
    if (latest) {
        for (auto& line : lines)
            if (line.find(L"Successfully installed") != std::wstring::npos) { *latest = line; break; }
        if (latest->empty()) {
            for (auto& line : lines)
                if (line.find(L"ERROR") != std::wstring::npos || line.find(L"error:") != std::wstring::npos) {
                    *latest = line; break;
                }
        }
    }
    if (pct) PostMessageW(g_main, WM_APP_JOBPCT, (WPARAM)(code == 0 ? 100 : 99), 0);
    return code == 0;
}

static DWORD WINAPI JobProc(LPVOID) {
    while (true) {
        int idx = -1;
        EnterCriticalSection(&g_jobCS);
        for (size_t i = 0; i < g_jobs.size(); i++)
            if (g_jobs[i].state == 0) { idx = (int)i; g_jobs[i].state = 1; break; }
        LeaveCriticalSection(&g_jobCS);
        if (idx < 0) break;
        g_jobCur = idx;
        Job j;
        EnterCriticalSection(&g_jobCS); j = g_jobs[idx]; LeaveCriticalSection(&g_jobCS);
        std::wstring cmd = QueuePipCmd(j);
        { EnterCriticalSection(&g_jobCS); g_jobs[idx].cmd = cmd; LeaveCriticalSection(&g_jobCS); }
        std::wstring last;
        bool ok = RunPipStream(cmd, g_cwd, &j.pct, &last);
        EnterCriticalSection(&g_jobCS);
        g_jobs[idx].state = ok ? 2 : 3;
        g_jobs[idx].pct = ok ? 100 : 99;
        g_jobs[idx].msg = ok ? L"已安装" : (last.empty() ? L"失败，看下面的命令重跑一次" : last);
        LeaveCriticalSection(&g_jobCS);
        PostMessageW(g_main, WM_APP_JOBPCT, ok ? 100 : 99, 0);
        PostMessageW(g_main, WM_APP_JOBDONE, ok ? 1 : 0, 0);
    }
    g_jobCur = -1;
    InterlockedExchange(&g_jobRunning, 0);
    return 0;
}

static void Enqueue(const std::wstring& name, const std::wstring& ver, const std::wstring& kind) {
    EnterCriticalSection(&g_jobCS);
    Job j; j.name = name; j.ver = ver; j.kind = kind; j.pct = 0; j.state = 0;
    j.msg = L"排队中";
    g_jobs.push_back(j);
    LeaveCriticalSection(&g_jobCS);
    if (InterlockedCompareExchange(&g_jobRunning, 1, 0) == 0) {
        CreateThread(NULL, 0, JobProc, NULL, 0, NULL);
    }
    RefreshQueueUi();
}

// ── 队列界面刷新 ─────────────────────────────────────────────
static void RefreshQueueUi() {
    int done = 0, fail = 0, run = -1;
    std::wstring curName, curMsg;
    int curPct = 0;
    for (size_t i = 0; i < g_jobs.size(); i++) {
        if (g_jobs[i].state == 2) done++;
        if (g_jobs[i].state == 3) { fail++; if (run < 0) { run = (int)i; } }
        if (g_jobs[i].state == 1 && run < 0) run = (int)i;
    }
    if (run < 0) for (size_t i = 0; i < g_jobs.size(); i++) if (g_jobs[i].state == 0) run = (int)i;
    if (run >= 0) { curName = g_jobs[run].name; curMsg = g_jobs[run].msg; curPct = g_jobs[run].pct; }

    if (!g_jobs.empty()) {
        std::wstring lab = L" " + NumFmt(done) + L" / " + NumFmt((long long)g_jobs.size()) + L" 完成";
        SetText(g_qLabel, lab);
        SetText(g_qBtn, L"查看全部 " + NumFmt((long long)g_jobs.size()) + L" 项");
        if (!IsWindowEnabled(g_qBtn)) EnableWindow(g_qBtn, TRUE);
    } else {
        SetText(g_qLabel, L"");
        SetText(g_qBtn, L"队列空闲");
        if (IsWindowEnabled(g_qBtn)) EnableWindow(g_qBtn, FALSE);
    }
    if (run >= 0) {
        std::wstring t = curName;
        if (g_jobs[run].state == 3) t += L"  " + curMsg;
        else if (g_jobs[run].state == 1) t += L"  " + (curMsg.empty() ? std::wstring(L"正在跑") : curMsg);
        else t += L"  排队中";
        SetText(g_qText, t);
        static int lastPct = -1;
        if (lastPct != curPct) { lastPct = curPct; SendMessageW(g_qProg, PBM_SETPOS, (WPARAM)curPct, 0); }
        if (!IsWindowVisible(g_qProg)) ShowWindow(g_qProg, SW_SHOW);
    } else {
        SetText(g_qText, L"没有正在进行的任务");
        static int lastPct2 = -1;
        if (lastPct2 != 0) { lastPct2 = 0; SendMessageW(g_qProg, PBM_SETPOS, 0, 0); }
        if (IsWindowVisible(g_qProg)) ShowWindow(g_qProg, SW_HIDE);   // 空闲时整条收起，别留一条在那儿自绘
    }
    if (g_btnUpAll) {
        int up = 0;
        for (auto& k : g_rows) if (k.status == 1) up++;
        std::wstring s = up ? (L"升级全部 " + NumFmt(up) + L" 项") : L"升级全部";
        SetText(g_btnUpAll, s);
        if (!!IsWindowEnabled(g_btnUpAll) != (up > 0)) EnableWindow(g_btnUpAll, up > 0);
    }
}

// ── 布局 ─────────────────────────────────────────────────────
static void LayoutAll(HWND hw, int W, int H) {
    int x0 = 18;
    int barY = TOP_H + 6;
    int y = barY + 46 + KPI_H + GAP;
    int footY = H - FOOT_H;
    int tblRight = W - x0 - DRAWER_W - GAP;

    // 工具条：搜索 + 三个 tab + 镜像/同步/升级全部
    if (g_search) {
        int barY2 = TOP_H + 6;
        MoveWindow(g_search, x0, barY2, 300, BAR_H - 12, TRUE);
        int tx = x0 + 310;
        MoveWindow(g_tab1, tx, barY2, 92, BAR_H - 12, TRUE);
        MoveWindow(g_tab2, tx + 96, barY2, 112, BAR_H - 12, TRUE);
        MoveWindow(g_tab3, tx + 212, barY2, 92, BAR_H - 12, TRUE);
        int rx = W - x0;
        MoveWindow(g_btnUpAll, rx - 150, barY2, 150, BAR_H - 12, TRUE);
        MoveWindow(g_btnSync, rx - 150 - 8 - 104, barY2, 104, BAR_H - 12, TRUE);
        MoveWindow(g_btnMirror, rx - 150 - 8 - 104 - 8 - 132, barY2, 132, BAR_H - 12, TRUE);
    }

    // 表格
    if (g_table) {
        MoveWindow(g_table, x0 + 14, y + 42, tblRight - x0 - 28, (footY - QUEUE_H - GAP) - y - 54, TRUE);
    }
    // 抽屉内控件
    int dx = tblRight + GAP + 16;
    int dw = DRAWER_W - 32;
    if (g_dName) {
        MoveWindow(g_dName, dx, y + 14, dw, 26, TRUE);
        MoveWindow(g_dMeta, dx, y + 40, dw, 18, TRUE);
        MoveWindow(g_dSum, dx, y + 64, dw, 40, TRUE);
        MoveWindow(g_dSize, dx, y + 110, dw / 2 - 6, 22, TRUE);
        MoveWindow(g_dDate, dx + dw / 2 + 6, y + 110, dw / 2 - 6, 22, TRUE);
        MoveWindow(g_dDL, dx, y + 136, dw / 2 - 6, 22, TRUE);
        MoveWindow(g_dLic, dx + dw / 2 + 6, y + 136, dw / 2 - 6, 22, TRUE);
        MoveWindow(g_dDeps, dx, y + 164, dw, 34, TRUE);
        MoveWindow(g_dVer, dx, y + 202, dw, 26, TRUE);
        MoveWindow(g_dAct1, dx, y + 236, dw, 34, TRUE);
        MoveWindow(g_dAct2, dx, y + 276, (dw - 8) / 2, 32, TRUE);
        MoveWindow(g_dAct3, dx + (dw - 8) / 2 + 8, y + 276, (dw - 8) / 2, 32, TRUE);
    }
    // 队列
    int qy = footY - QUEUE_H;
    if (g_qLabel) {
        MoveWindow(g_qLabel, x0 + 96, qy + 8, 90, 22, TRUE);
        MoveWindow(g_qBtn, W - x0 - 140, qy + 8, 124, 24, TRUE);
        MoveWindow(g_qText, x0 + 16, qy + 34, 300, 24, TRUE);
        MoveWindow(g_qProg, x0 + 290, qy + 38, W - x0 * 2 - 320, 18, TRUE);
    }
}

// ── 创建子控件 ───────────────────────────────────────────────
static HWND MkStatic(HWND p, int id, HFONT f, DWORD style = SS_LEFT) {
    HWND h = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | style,
                            0, 0, 10, 10, p, (HMENU)(INT_PTR)id, g_hInst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)f, TRUE);
    return h;
}
static HWND MkBtn(HWND p, int id, const wchar_t* text, int w = 100) {
    HWND h = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                            0, 0, w, 30, p, (HMENU)(INT_PTR)id, g_hInst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)g_fUIb, TRUE);
    return h;
}
static void BuildUi(HWND hw) {
    g_search = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_BORDER,
                               0, 0, 300, 30, hw, (HMENU)IDC_SEARCH, g_hInst, NULL);
    SendMessageW(g_search, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    SendMessageW(g_search, EM_SETCUEBANNER, TRUE, (LPARAM)L"搜包名；回车在全部索引里找");

    g_tab1 = MkBtn(hw, IDC_TAB_INST, L"已安装", 90);
    g_tab2 = MkBtn(hw, IDC_TAB_ALL, L"全部可下载", 108);
    g_tab3 = MkBtn(hw, IDC_TAB_UP, L"可升级", 90);
    g_btnMirror = MkBtn(hw, IDC_BTN_MIRROR, L"镜像 清华 TUNA", 130);
    g_btnSync = MkBtn(hw, IDC_BTN_SYNC, L"同步索引", 104);
    g_btnUpAll = MkBtn(hw, IDC_BTN_UPALL, L"升级全部", 150);

    g_table = CreateWindowExW(0, WC_LISTVIEWW, L"",
                              WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_OWNERDRAWFIXED,
                              0, 0, 400, 300, hw, (HMENU)IDC_TABLE, g_hInst, NULL);
    ListView_SetExtendedListViewStyle(g_table, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    SendMessageW(g_table, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    SetupColumns(g_table);
    ListView_SetColumnWidth(g_table, 0, 320);

    g_dName = MkStatic(hw, IDC_D_NAME, g_fH1);
    g_dMeta = MkStatic(hw, IDC_D_META, g_fSmall);
    g_dSum = MkStatic(hw, IDC_D_SUM, g_fSmall);
    g_dSize = MkStatic(hw, IDC_D_SIZE, g_fMono);
    g_dDate = MkStatic(hw, IDC_D_DATE, g_fMono);
    g_dDL = MkStatic(hw, IDC_D_DL, g_fMono);
    g_dLic = MkStatic(hw, IDC_D_LIC, g_fMono);
    g_dDeps = MkStatic(hw, IDC_D_DEPS, g_fSmall);
    g_dVer = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                             0, 0, 200, 200, hw, (HMENU)IDC_D_VER, g_hInst, NULL);
    SendMessageW(g_dVer, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    g_dAct1 = MkBtn(hw, IDC_D_ACT1, L"安装", 200);
    g_dAct2 = MkBtn(hw, IDC_D_ACT2, L"卸载", 96);
    g_dAct3 = MkBtn(hw, IDC_D_ACT3, L"换版本", 96);

    g_qLabel = MkStatic(hw, IDC_Q_LABEL, g_fSmall);
    g_qBtn = MkBtn(hw, IDC_Q_BTN, L"队列空闲", 124);
    g_qText = MkStatic(hw, IDC_Q_TEXT, g_fUI, SS_LEFT);
    g_qProg = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE | PBS_SMOOTH,
                              0, 0, 200, 18, hw, (HMENU)IDC_Q_PROG, g_hInst, NULL);
    SendMessageW(g_qProg, PBM_SETBKCOLOR, 0, (LPARAM)C_SOFT);
    SendMessageW(g_qProg, PBM_SETBARCOLOR, 0, (LPARAM)C_ACC);
}

// ── 主题（跟设置里的浅/深色走）─────────────────────────────────
static void ApplyTheme(int mode) {
    bool dark = !theme::EffectiveLight(mode);
    if (dark) {
        C_PAGE = RGB(0x0F,0x16,0x15); C_PANEL = RGB(0x17,0x20,0x1F); C_SOFT = RGB(0x1D,0x27,0x26);
        C_BORDER = RGB(0x2A,0x35,0x33); C_INK = RGB(0xED,0xF4,0xF3); C_INK2 = RGB(0xB9,0xC6,0xC4);
        C_DIM = RGB(0x93,0xA3,0xA1); C_ACC = RGB(0x4F,0xB3,0xAA); C_ACC_S = RGB(0x1C,0x38,0x35);
        C_WARN = RGB(0xD9,0xA2,0x4A); C_WARN_S = RGB(0x3A,0x2E,0x19);
        C_DOWN = RGB(0xE0,0x81,0x76); C_UP = RGB(0x57,0xB8,0x92);
    } else {
        C_PAGE = RGB(0xE9,0xEE,0xED); C_PANEL = RGB(0xFF,0xFF,0xFF); C_SOFT = RGB(0xF1,0xF5,0xF4);
        C_BORDER = RGB(0xDD,0xE5,0xE3); C_INK = RGB(0x0F,0x23,0x22); C_INK2 = RGB(0x44,0x5A,0x57);
        C_DIM = RGB(0x5C,0x6B,0x69); C_ACC = RGB(0x17,0x6C,0x6B); C_ACC_S = RGB(0xE3,0xEF,0xEE);
        C_WARN = RGB(0xA6,0x6D,0x0F); C_WARN_S = RGB(0xF7,0xEF,0xDF);
        C_DOWN = RGB(0xC0,0x45,0x3C); C_UP = RGB(0x2C,0x7A,0x62);
    }
    // 旧刷子不删：控件/窗口类可能仍持有句柄，删了会画出黑块（主题切换不频繁，留着无妨）
    g_brPanel = CreateSolidBrush(C_PANEL);
    g_brPage = CreateSolidBrush(C_PAGE);
    if (g_main) SetClassLongPtrW(g_main, GCLP_HBRBACKGROUND, (LONG_PTR)g_brPage);
    if (g_table) {
        ListView_SetBkColor(g_table, C_PANEL);
        ListView_SetTextBkColor(g_table, C_PANEL);
        ListView_SetTextColor(g_table, C_INK);
        // 深色下表格与表头都跟着变，不留白条
        theme::ApplyDarkTitle(g_table, dark);
        // 空白区（行以下 / 右侧）用面板色擦除，别留白底
        SetClassLongPtrW(g_table, GCLP_HBRBACKGROUND, (LONG_PTR)g_brPanel);
        HWND hdr = ListView_GetHeader(g_table);
        if (hdr) theme::ApplyDarkTitle(hdr, dark);
    }
    if (g_dVer) theme::ApplyDarkTitle(g_dVer, dark);
    if (g_search) theme::ApplyDarkTitle(g_search, dark);
    if (g_qProg) {
        SendMessageW(g_qProg, PBM_SETBKCOLOR, 0, (LPARAM)C_SOFT);
        SendMessageW(g_qProg, PBM_SETBARCOLOR, 0, (LPARAM)C_ACC);
    }
}

static void RepaintAll() {
    if (!g_main) return;
    if (g_table) InvalidateRect(g_table, NULL, TRUE);
    if (g_qProg) InvalidateRect(g_qProg, NULL, TRUE);
    RedrawWindow(g_main, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

static FILETIME g_thStamp = {0, 0};
static bool g_thStampOk = false;
static void CheckThemeReload() {
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(theme::PrefsPathW().c_str(), GetFileExInfoStandard, &fad)) return;
    if (g_thStampOk && fad.ftLastWriteTime.dwLowDateTime == g_thStamp.dwLowDateTime &&
        fad.ftLastWriteTime.dwHighDateTime == g_thStamp.dwHighDateTime) return;
    g_thStamp = fad.ftLastWriteTime;
    g_thStampOk = true;
    ApplyTheme(theme::LoadMode());
    UpdateDrawer();
    RepaintAll();
}

// ── 行为 ─────────────────────────────────────────────────────
static void DoRefresh(bool withOutdated) {
    if (g_hRefresh) return;
    g_hRefresh = CreateThread(NULL, 0, RefreshProc, NULL, 0, NULL);
}
static void StartInstallForSel() {
    if (g_sel < 0 || g_sel >= (int)g_rows.size()) return;
    Row& r = g_rows[g_sel];
    std::wstring ver = r.latest.empty() ? r.ver : r.latest;
    if (r.status == 0) Enqueue(r.name, r.ver, L"uninstall");
    else Enqueue(r.name, ver, L"install");
}
static void ClickActionColumn(int row) {
    if (row < 0 || row >= (int)g_rows.size()) return;
    g_sel = row;
    g_selName = g_rows[row].name;
    Row& r = g_rows[row];
    if (r.status == 0) Enqueue(r.name, r.ver, L"uninstall");
    else Enqueue(r.name, r.latest.empty() ? r.ver : r.latest, L"install");
    UpdateDrawer();
}
static void UpgradeAll() {
    std::vector<Row> ups;
    for (auto& r : g_rows) if (r.status == 1) ups.push_back(r);
    for (auto& r : ups) Enqueue(r.name, r.latest, L"install");
}

// ── 消息处理 ─────────────────────────────────────────────────
static LRESULT CALLBACK WndProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_main = hw;
        ApplyTheme(theme::LoadMode());
        CheckThemeReload();   // 记住时间戳，避免下次 tick 白刷一遍
        CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0, hw, (HMENU)1, g_hInst, NULL);
        BuildUi(hw);
        g_textCache.clear();
        RECT rc; GetClientRect(hw, &rc);
        LayoutAll(hw, rc.right, rc.bottom);
        UpdateDrawer();
        RefreshQueueUi();
        SetTimer(hw, 1, 900, NULL);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mi = (MINMAXINFO*)lp;
        mi->ptMinTrackSize.x = MIN_W;
        mi->ptMinTrackSize.y = MIN_H;
        return 0;
    }
    case WM_SIZE: {
        RECT rc; GetClientRect(hw, &rc);
        LayoutAll(hw, rc.right, rc.bottom);
        InvalidateRect(hw, NULL, FALSE);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, C_INK2);
        return (LRESULT)(g_brPanel ? g_brPanel : GetStockObject(WHITE_BRUSH));
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, C_PANEL);
        SetTextColor(dc, C_INK);
        return (LRESULT)(g_brPanel ? g_brPanel : GetStockObject(WHITE_BRUSH));
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hw, &ps);
        RECT rc; GetClientRect(hw, &rc);
        // 双缓冲，避免缩放时闪
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HBITMAP ob = (HBITMAP)SelectObject(mem, bmp);
        PaintMain(hw, mem, rc);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hw, &ps);
        return 0;
    }
    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT di = (LPDRAWITEMSTRUCT)lp;
        if (di->CtlType == ODT_BUTTON) { DrawOwnerBtn(di); return TRUE; }
        if (di->CtlType == ODT_LISTVIEW) { DrawTableRow(di); return TRUE; }
        return FALSE;
    }
    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT* mi = (MEASUREITEMSTRUCT*)lp;
        if (mi->CtlType == ODT_LISTVIEW) { mi->itemHeight = 30; return TRUE; }
        break;
    }
    case WM_NOTIFY: {
        LPNMHDR nh = (LPNMHDR)lp;
        if (nh->code == NM_CUSTOMDRAW) {
            LPNMLVCUSTOMDRAW cd = (LPNMLVCUSTOMDRAW)lp;
            if (nh->idFrom == IDC_TABLE) {
                if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
                if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                    cd->clrTextBk = (cd->nmcd.uItemState & CDIS_SELECTED) ? C_ACC_S : C_PANEL;
                    cd->clrText = C_INK;
                    return CDRF_NEWFONT;
                }
                if (cd->nmcd.dwDrawStage == CDDS_POSTPAINT) {
                    // 行以下/右侧的空白也压成面板色（系统默认会填白）
                    RECT rc;
                    GetClientRect(g_table, &rc);
                    RECT ry = { 0, 0, 0, 0 };
                    int n = ListView_GetItemCount(g_table);
                    int bottom = 0;
                    if (n > 0) {
                        ListView_GetItemRect(g_table, n - 1, &ry, LVIR_BOUNDS);
                        bottom = ry.bottom;
                    }
                    if (bottom < rc.bottom) {
                        RECT rest = { 0, bottom, rc.right, rc.bottom };
                        HBRUSH br = CreateSolidBrush(C_PANEL);
                        FillRect(cd->nmcd.hdc, &rest, br);
                        DeleteObject(br);
                    }
                }
                return CDRF_DODEFAULT;
            }
            // 表头控件：压成面板色，深色下不留白条
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
                HDC dc = cd->nmcd.hdc;
                RECT r = cd->nmcd.rc;
                HBRUSH b = CreateSolidBrush(C_PANEL);
                FillRect(dc, &r, b);
                DeleteObject(b);
            }
            return CDRF_DODEFAULT;
        }
        if (nh->idFrom == IDC_TABLE) {
            if (nh->code == NM_CLICK) {
                LPNMITEMACTIVATE ia = (LPNMITEMACTIVATE)lp;
                int row = ia->iItem;
                if (row >= 0 && row < (int)g_rows.size()) {
                    int col = -1, x = 0;
                    for (int c = 0; c < 6; c++) {
                        int w = ListView_GetColumnWidth(g_table, c);
                        if (ia->ptAction.x >= x && ia->ptAction.x < x + w) { col = c; break; }
                        x += w;
                    }
                    g_sel = row;
                    g_selName = g_rows[row].name;
                    UpdateDrawer();
                    if (col == 5) ClickActionColumn(row);
                }
            } else if (nh->code == LVN_ITEMCHANGED) {
                LPNMITEMACTIVATE ia = (LPNMITEMACTIVATE)lp;
                if (ia->iItem >= 0 && (ia->uNewState & LVIS_SELECTED)) {
                    g_sel = ia->iItem;
                    g_selName = g_rows[g_sel].name;
                    UpdateDrawer();
                }
            }
        }
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == IDC_SEARCH && HIWORD(wp) == EN_CHANGE) { BuildRows(); FillTable(); return 0; }
        switch (id) {
        case IDC_TAB_INST: g_tab = 0; BuildRows(); FillTable(); RefreshQueueUi(); InvalidateRect(hw, NULL, FALSE); break;
        case IDC_TAB_ALL:  g_tab = 1; BuildRows(); FillTable(); RefreshQueueUi(); InvalidateRect(hw, NULL, FALSE); break;
        case IDC_TAB_UP:   g_tab = 2; BuildRows(); FillTable(); RefreshQueueUi(); InvalidateRect(hw, NULL, FALSE); break;
        case IDC_BTN_SYNC: CreateThread(NULL, 0, IndexProc, NULL, 0, NULL); break;
        case IDC_BTN_UPALL: UpgradeAll(); break;
        case IDC_D_ACT1: StartInstallForSel(); break;
        case IDC_D_ACT2:
            if (g_sel >= 0) Enqueue(g_rows[g_sel].name, g_rows[g_sel].ver, L"uninstall");
            break;
        case IDC_Q_BTN: {
            std::wstring all;
            for (auto& j : g_jobs) {
                std::wstring st = j.state == 2 ? L"完成" : j.state == 3 ? L"失败" : (j.state == 1 ? L"进行中" : L"排队");
                all += j.name + L"  " + st + L"\n";
            }
            MessageBoxW(hw, all.empty() ? L"队列是空的" : all.c_str(), L"安装队列", MB_OK | MB_ICONINFORMATION);
            break;
        }
        default: break;
        }
        return 0;
    }
    case WM_TIMER: {
        CheckThemeReload();   // 设置里改了主题/字号，这里跟上
        // 队列进度与刷新线程回收；没任务时啥也不做，避免 0.9 秒一抖
        bool recycled = false;
        if (g_hRefresh && WaitForSingleObject(g_hRefresh, 0) == WAIT_OBJECT_0) {
            CloseHandle(g_hRefresh); g_hRefresh = NULL; recycled = true;
        }
        if (g_jobs.empty() && !recycled) return 0;
        RefreshQueueUi();
        return 0;
    }
    case WM_APP_INSTOK: {
        BuildRows();
        FillTable();
        RefreshQueueUi();
        return 0;
    }
    case WM_APP_JOBPCT: {
        if (g_jobCur >= 0 && g_jobCur < (int)g_jobs.size()) {
            EnterCriticalSection(&g_jobCS);
            g_jobs[g_jobCur].pct = (int)wp;
            LeaveCriticalSection(&g_jobCS);
            SendMessageW(g_qProg, PBM_SETPOS, wp, 0);
        }
        return 0;
    }
    case WM_APP_JOBDONE: {
        // 装完之后刷新列表，让人看见结果
        DoRefresh(false);
        RefreshQueueUi();
        return 0;
    }
    case WM_APP_IDXOK: {
        BuildRows();
        FillTable();
        return 0;
    }
    case WM_CLOSE: DestroyWindow(hw); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

// ── 入口 ─────────────────────────────────────────────────────
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int) {
    g_hInst = hi;
    InitializeCriticalSection(&g_jobCS);
    InitCommonControls();

    g_fUI   = MakeFont(9, FW_NORMAL, L"Microsoft YaHei UI");
    g_fUIb  = MakeFont(9, FW_SEMIBOLD, L"Microsoft YaHei UI");
    g_fH1   = MakeFont(13, FW_BOLD, L"Bahnschrift");
    g_fNum  = MakeFont(22, FW_BOLD, L"Bahnschrift");
    g_fMono = MakeFont(9, FW_NORMAL, L"Consolas");
    g_fSmall = MakeFont(8, FW_NORMAL, L"Microsoft YaHei UI");

    g_python = FindPython();
    wchar_t buf[MAX_PATH];
    GetModuleFileNameW(NULL, buf, MAX_PATH);
    g_cwd = buf;
    size_t sl = g_cwd.find_last_of(L'\\');
    if (sl != std::wstring::npos) g_cwd.resize(sl);
    g_index = libcache::ActiveIndexUrl();
    LoadFeatured();
    g_installed.clear();
    libcache::LoadInstalledCache(g_installed);
    BuildRows();

    WNDCLASSEXW wc = { 0 };
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = L"PyLibMgrCon";
    if (!g_brPage) g_brPage = CreateSolidBrush(C_PAGE);
    wc.hbrBackground = g_brPage;
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(101));
    RegisterClassExW(&wc);

    int sw = 1180, sh = 800;
    HWND hw = CreateWindowExW(0, wc.lpszClassName, L"Python 编辑器 · 库管理", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                              CW_USEDEFAULT, CW_USEDEFAULT, sw, sh, NULL, NULL, hi, NULL);
    if (!hw) return 1;
    theme::ApplyDarkTitle(hw, !theme::EffectiveLight(theme::LoadMode()));
    ShowWindow(hw, SW_SHOW);
    DoRefresh(true);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        if (IsDialogMessageW(hw, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    DeleteCriticalSection(&g_jobCS);
    return 0;
}
