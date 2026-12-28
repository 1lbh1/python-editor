import io, sys, re

P = 'editor.cpp'
src = io.open(P, encoding='utf-8').read()

def rep(old, new, tag):
    global src
    n = src.count(old)
    if n != 1:
        print('!! 匹配次数=%d  %s' % (n, tag))
        sys.exit(1)
    src = src.replace(old, new)
    print('OK %s' % tag)

# ---------- 1. 常量 ----------
rep('#define ID_INPUT       1006',
    '#define ID_INPUT       1006\n#define ID_TABS        1007', 'ID_TABS')

rep('#define IDM_FONT_SMALL 3018',
    '#define IDM_FONT_SMALL 3018\n#define IDM_CLOSETAB   3019\n#define WM_APP_TAB     (WM_APP + 12)', 'IDM_CLOSETAB')

# ---------- 2. 版本 0.5 ----------
rep('#define APP_VERSION        L"0.4"', '#define APP_VERSION        L"0.5"', 'ver1')
rep('#define APP_VERSION_FULL   L"0.4.0"', '#define APP_VERSION_FULL   L"0.5.0"', 'ver2')
rep('#define APP_VERSION_LABEL  L"0.4 测试版"', '#define APP_VERSION_LABEL  L"0.5 测试版"', 'ver3')
rep('#define APP_VER       L"0.4"', '#define APP_VER       L"0.5"', 'ver4')
rep('#define APP_VER_FULL  L"0.4.0"', '#define APP_VER_FULL  L"0.5.0"', 'ver5')
rep('#define APP_VER_TEXT  L"0.4 测试版"', '#define APP_VER_TEXT  L"0.5 测试版"', 'ver6')

# ---------- 3. 全局 ----------
rep('''static std::wstring g_filePath;
static bool g_modified = false;
static bool g_loading = false;''',
'''static std::wstring g_filePath;
static bool g_modified = false;
static bool g_loading = false;

// ---------------- 多标签文档 ----------------
struct Doc {
    std::wstring path;      // 空 = 还没保存过
    std::wstring name;      // 标签上显示的名字
    std::wstring text;      // 切走时缓存的正文
    bool  modified;
    LONG  selStart;
    LONG  selEnd;
    POINTL scroll;
};
static std::vector<Doc> g_docs;
static int  g_curDoc = -1;
static int  g_untitledSeq = 1;
static HWND g_hTabs = NULL;
static HICON g_hTabIcon = NULL;
static int  g_tabHover = -1;
static int  g_tabScroll = 0;
static std::vector<RECT> g_tabRects;
static std::vector<RECT> g_tabCloseRects;
static std::vector<int>  g_tabIndexMap;''', 'globals')

# ---------- 4. UpdateStatus 标题 ----------
rep('''    wchar_t title[600];
    const wchar_t* name = g_filePath.empty() ? L"未命名.py" : PathFindFileNameW(g_filePath.c_str());
    swprintf_s(title, L"%s%s  —  Python 编辑器 %s", name, g_modified ? L" *" : L"", APP_VERSION_LABEL);''',
'''    wchar_t title[600];
    std::wstring name = L"未命名.py";
    if (g_curDoc >= 0 && g_curDoc < (int)g_docs.size()) name = g_docs[g_curDoc].name;
    else if (!g_filePath.empty()) name = PathFindFileNameW(g_filePath.c_str());
    swprintf_s(title, L"%s%s  —  Python 编辑器 %s", name.c_str(), g_modified ? L" *" : L"", APP_VERSION_LABEL);''', 'title')

# ---------- 5. 多标签核心函数插入 ----------
marker = '''// ---------------- 文件 ----------------
static bool ConfirmDiscard();'''
funcs = r'''// ---------------- 多标签：核心操作 ----------------
static void TabInvalidate() { if (g_hTabs) InvalidateRect(g_hTabs, NULL, TRUE); }

static void SyncCurrentTab() {
    if (g_curDoc < 0 || g_curDoc >= (int)g_docs.size()) return;
    Doc& d = g_docs[g_curDoc];
    if (g_hEdit) {
        d.text = GetEditText();
        CHARRANGE cr;
        SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
        d.selStart = cr.cpMin;
        d.selEnd = cr.cpMax;
        POINTL sp;
        ZeroMemory(&sp, sizeof(sp));
        SendMessageW(g_hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&sp);
        d.scroll = sp;
    }
    d.path = g_filePath;
    d.modified = g_modified;
    if (!d.path.empty()) d.name = PathFindFileNameW(d.path.c_str());
}

static void PushDocToEditor(int idx) {
    if (idx < 0 || idx >= (int)g_docs.size() || !g_hEdit) return;
    Doc& d = g_docs[idx];
    g_loading = true;
    g_filePath = d.path;
    g_modified = d.modified;
    SendMessageW(g_hEdit, WM_SETTEXT, 0, (LPARAM)d.text.c_str());
    g_loading = false;
    SendMessageW(g_hEdit, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(g_hEdit, EM_SETMODIFY, FALSE, 0);
    CHARRANGE cr;
    cr.cpMin = d.selStart;
    cr.cpMax = d.selEnd;
    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(g_hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&d.scroll);
    ApplyBaseFormat();
    Highlight();
    UpdateStatus();
    TabInvalidate();
}

static void SwitchToDoc(int idx);

static int AddDoc(const std::wstring& path, const std::wstring& text, bool modified) {
    SyncCurrentTab();
    Doc d;
    d.path = path;
    wchar_t tmp[64];
    swprintf_s(tmp, L"未命名%d.py", g_untitledSeq++);
    d.name = path.empty() ? std::wstring(tmp) : std::wstring(PathFindFileNameW(path.c_str()));
    if (!path.empty()) {
        // 同一个文件已经打开过，就直接跳过去
        for (int i = 0; i < (int)g_docs.size(); i++) {
            if (!g_docs[i].path.empty() && _wcsicmp(g_docs[i].path.c_str(), path.c_str()) == 0) {
                g_curDoc = i;
                PushDocToEditor(i);
                return i;
            }
        }
    }
    d.text = text;
    d.modified = modified;
    d.selStart = 0;
    d.selEnd = 0;
    d.scroll.x = 0;
    d.scroll.y = 0;
    g_docs.push_back(d);
    g_curDoc = (int)g_docs.size() - 1;
    PushDocToEditor(g_curDoc);
    return g_curDoc;
}

static bool SaveDoc(int idx, bool saveAs) {
    if (idx < 0 || idx >= (int)g_docs.size()) return false;
    if (idx == g_curDoc) SyncCurrentTab();
    Doc& d = g_docs[idx];

    std::wstring target = d.path;
    if (saveAs || target.empty()) {
        wchar_t path[MAX_PATH] = L"";
        if (!d.path.empty()) wcsncpy_s(path, d.path.c_str(), _TRUNCATE);
        else wcsncpy_s(path, d.name.c_str(), _TRUNCATE);
        OPENFILENAMEW ofn;
        ZeroMemory(&ofn, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = g_hMain;
        ofn.lpstrFilter = L"Python 脚本 (*.py)\0*.py\0所有文件 (*.*)\0*.*\0";
        ofn.lpstrFile = path;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"py";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetSaveFileNameW(&ofn)) return false;
        target = path;
    }

    std::string utf8 = WideToUtf8(d.text);
    if (!WriteWholeFile(target, utf8)) {
        MessageBoxW(g_hMain, L"写入失败，请检查文件是否被占用或没有写入权限。", L"保存失败", MB_ICONERROR);
        return false;
    }
    d.path = target;
    d.name = PathFindFileNameW(target.c_str());
    d.modified = false;
    if (idx == g_curDoc) {
        g_filePath = target;
        g_modified = false;
        SendMessageW(g_hEdit, EM_SETMODIFY, FALSE, 0);
        UpdateStatus();
    }
    TabInvalidate();
    return true;
}

static bool CloseDoc(int idx) {
    if (idx < 0 || idx >= (int)g_docs.size()) return false;
    if (idx == g_curDoc) SyncCurrentTab();
    if (g_docs[idx].modified) {
        wchar_t msg[400];
        swprintf_s(msg, L"“%s” 还有没保存的修改，要保存吗？", g_docs[idx].name.c_str());
        int r = MessageBoxW(g_hMain, msg, L"关闭标签", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (r == IDCANCEL) return false;
        if (r == IDYES) { if (!SaveDoc(idx, false)) return false; }
    }
    bool wasCur = (idx == g_curDoc);
    g_docs.erase(g_docs.begin() + idx);
    if (g_docs.empty()) {
        // 永远留一个空白标签，别让窗口变成没头苍蝇
        Doc d;
        wchar_t tmp[64];
        swprintf_s(tmp, L"未命名%d.py", g_untitledSeq++);
        d.name = tmp;
        d.selStart = d.selEnd = 0;
        d.scroll.x = d.scroll.y = 0;
        g_docs.push_back(d);
        g_curDoc = 0;
        g_filePath.clear();
        g_modified = false;
        PushDocToEditor(0);
        SetFocus(g_hEdit);
        return true;
    }
    if (wasCur) {
        if (idx >= (int)g_docs.size()) idx = (int)g_docs.size() - 1;
        g_curDoc = idx;
        PushDocToEditor(idx);
        SetFocus(g_hEdit);
    } else if (idx < g_curDoc) {
        g_curDoc--;
    }
    UpdateStatus();
    TabInvalidate();
    return true;
}

static void SwitchToDoc(int idx) {
    if (idx < 0 || idx >= (int)g_docs.size() || idx == g_curDoc) return;
    SyncCurrentTab();
    g_curDoc = idx;
    PushDocToEditor(idx);
    SetFocus(g_hEdit);
}

static int TabWidthOf(HDC dc, const Doc& d) {
    SIZE sz;
    std::wstring t = d.name;
    GetTextExtentPoint32W(dc, t.c_str(), (int)t.size(), &sz);
    int w = S(10) + S(18) + S(6) + (int)sz.cx + S(10) + S(20) + S(10);
    if (w < S(112)) w = S(112);
    if (w > S(240)) w = S(240);
    return w;
}

static void DrawTabs(HDC dc, const RECT& rc) {
    FillRect(dc, &rc, g_brBg);
    SetBkMode(dc, TRANSPARENT);
    HFONT oldFont = (HFONT)SelectObject(dc, g_fontUI);
    g_tabRects.clear();
    g_tabCloseRects.clear();
    g_tabIndexMap.clear();

    int y = rc.top + S(4);
    int hgt = (rc.bottom - rc.top) - S(8);
    int x = S(8) - g_tabScroll;

    for (int i = 0; i < (int)g_docs.size(); i++) {
        int w = TabWidthOf(dc, g_docs[i]);
        RECT r;
        r.left = x; r.top = y; r.right = x + w; r.bottom = y + hgt;
        bool cur = (i == g_curDoc);
        bool hover = (i == g_tabHover);

        HBRUSH br = CreateSolidBrush(cur ? C_PANEL_HI : (hover ? C_PANEL : C_BG));
        FillRect(dc, &r, br);
        DeleteObject(br);

        if (cur) {
            RECT accent;
            accent.left = r.left + S(6);
            accent.right = r.right - S(6);
            accent.top = r.top;
            accent.bottom = r.top + S(2);
            HBRUSH ab = CreateSolidBrush(C_ACCENT);
            FillRect(dc, &accent, ab);
            DeleteObject(ab);
        } else {
            HPEN oldPen = (HPEN)SelectObject(dc, g_penBorder);
            MoveToEx(dc, r.left + S(6), r.bottom - 1, NULL);
            LineTo(dc, r.right - S(6), r.bottom - 1);
            SelectObject(dc, oldPen);
        }

        if (g_hTabIcon)
            DrawIconEx(dc, r.left + S(8), r.top + (hgt - S(15)) / 2, g_hTabIcon,
                       S(15), S(15), 0, NULL, DI_NORMAL);

        std::wstring label = g_docs[i].name;
        if (g_docs[i].modified) label += L" *";
        RECT tr;
        tr.left = r.left + S(28);
        tr.right = r.right - S(24);
        tr.top = r.top;
        tr.bottom = r.bottom;
        SetTextColor(dc, cur ? C_TEXT : C_DIM);
        DrawTextW(dc, label.c_str(), (int)label.size(), &tr,
                  DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS | DT_NOPREFIX);

        RECT xr;
        xr.left = r.right - S(22);
        xr.right = r.right - S(6);
        xr.top = r.top + S(2);
        xr.bottom = r.bottom - S(2);
        SetTextColor(dc, hover ? C_TEXT : C_DIM);
        DrawTextW(dc, L"×", 1, &xr, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);

        g_tabRects.push_back(r);
        RECT cr;
        cr.left = r.right - S(24);
        cr.right = r.right;
        cr.top = r.top;
        cr.bottom = r.bottom;
        g_tabCloseRects.push_back(cr);
        g_tabIndexMap.push_back(i);

        x += w + S(4);
    }

    // 右侧空余区不画东西，保持干净
    SelectObject(dc, oldFont);
}

static LRESULT CALLBACK TabsProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        DrawTabs(dc, rc);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int mx = (int)(short)LOWORD(lParam);
        int my = (int)(short)HIWORD(lParam);
        for (int k = 0; k < (int)g_tabRects.size(); k++) {
            RECT r = g_tabRects[k];
            if (mx >= r.left && mx < r.right && my >= r.top && my < r.bottom) {
                RECT c = g_tabCloseRects[k];
                int idx = g_tabIndexMap[k];
                if (mx >= c.left && mx <= c.right)
                    SendMessageW(g_hMain, WM_APP_TAB, 2, (LPARAM)idx);
                else
                    SendMessageW(g_hMain, WM_APP_TAB, 1, (LPARAM)idx);
                return 0;
            }
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        int mx = (int)(short)LOWORD(lParam);
        int my = (int)(short)HIWORD(lParam);
        int hover = -1;
        for (int k = 0; k < (int)g_tabRects.size(); k++) {
            RECT r = g_tabRects[k];
            if (mx >= r.left && mx < r.right && my >= r.top && my < r.bottom) hover = g_tabIndexMap[k];
        }
        if (hover != g_tabHover) {
            g_tabHover = hover;
            InvalidateRect(hWnd, NULL, TRUE);
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        g_tabScroll -= GET_WHEEL_DELTA_WPARAM(wParam);
        if (g_tabScroll < 0) g_tabScroll = 0;
        InvalidateRect(hWnd, NULL, TRUE);
        return 0;
    }
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// ---------------- 文件 ----------------
static bool ConfirmDiscard();'''
rep(marker, funcs, 'tabs-funcs')

io.open(P, 'w', encoding='utf-8').write(src)
print('patch-1 done')
