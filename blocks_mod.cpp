// ============================================================
//  「代码块」组件 —— 独立模块（blocks.dll）
//  主程序只负责：LoadLibrary 进来、喂当前文件内容、把改完的内容收回去。
//  这里不碰主程序的任何全局变量，颜色/DPI/字号都由宿主传进来。
// ============================================================
#include <windows.h>
#include <commctrl.h>
#include <string>
#include <vector>
#include <cstring>

typedef void (WINAPI *BLK_CB)(int what, const wchar_t* text, int len, void* ctx);
// what: 0 = 内容变了（要回写代码）  1 = 请求切回编辑页

typedef struct {
    int      dpi;
    unsigned bg, panel, panelHi, accent, border, text, dim;
    int      round;          // 1 = 圆角界面
    void*    fontUI;         // HFONT
} BlkHost;

static BlkHost g_hs = { 96, 0x1E1E1E, 0x252526, 0x2D2D30, 0x3B82F6, 0x3F3F46, 0xD4D4D4, 0x8A8A8A, 1, NULL };
static COLORREF cBg, cPanel, cPanelHi, cAccent, cBorder, cText, cDim;
static int   g_dpi = 96, g_round = 1;
static HFONT g_fUI = NULL;
static HBRUSH g_brBack = NULL;
static BLK_CB g_cb = NULL;
static void* g_ctx = NULL;
static HWND  g_view = NULL;
static HINSTANCE g_inst = NULL;

static int S(int v) { return MulDiv(v, g_dpi, 96); }

static HFONT MkFont(int pt, int weight, const wchar_t* face) {
    LOGFONTW lf;
    ZeroMemory(&lf, sizeof(lf));
    lf.lfHeight = -MulDiv(pt, g_dpi, 72);
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lstrcpynW(lf.lfFaceName, face, 32);
    return CreateFontIndirectW(&lf);
}

#define MakeFont MkFont

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) g_inst = h;
    return TRUE;
}


// ================= 「代码块」组件 =================
// 组件装在 <安装目录>\components\blocks\manifest.json；装没装由设置页那边校验 sha256 后写文件，
// 这里只判断在不在（第三方没法冒充：清单里只认官方 id + 哈希）。
// 打开后它不是新窗口，就是把当前这个 .py 摊成一摞能拖的积木，改完立刻回写代码。

// 积木的类别：决定颜色，也决定它能不能「包住」下面的块
enum BlkKind { BK_RAW = 0, BK_PRINT, BK_ASSIGN, BK_IF, BK_ELIF, BK_ELSE,
               BK_FOR, BK_WHILE, BK_DEF, BK_RETURN, BK_IMPORT, BK_CLASS, BK_WITH };
static const int BK_NKIND = 13;

struct BlkRow {
    int blanks = 0;       // 这一块前面的空行数（编辑回写时不把用户排版的空行全吞掉）
    int depth;            // 缩进层级（4 空格 / 1 Tab 各一层）
    std::wstring code;    // 这一行的内容，不带前导缩进
    bool head;            // def/if/for/... 这种带子块的
    int kind;
};

static std::vector<BlkRow> g_blkRows;
static bool g_blkTruncated = false;
static bool g_blkTruncWarned = false;
static int  g_blkTailBlanks = 0;
static HFONT g_fontBlk = NULL;
static int   g_blkScroll = 0;
static int   g_blkDrag = -1;
static int   g_blkDragY = 0;
static int   g_blkDrop = -1;
static int   g_blkHover = -1;
static int   g_blkSel = -1;
static int   g_blkEditIdx = -1;
static HWND  g_hBlkEdit = NULL;
static std::vector<RECT> g_blkCards;
static std::vector<RECT> g_blkTplRect;
static POINT g_blkPt = { -1, -1 };
static bool  g_blkTplOpen = true;          // 左边构件栏收没收
static RECT  g_blkTplBtn = {0, 0, 0, 0};   // 构件栏开关那颗按钮
static RECT  g_blkGoBtn = {0, 0, 0, 0};
static RECT  g_blkFmtBtn = {0, 0, 0, 0};   // 「整理缩进」按钮
static bool  g_blkDown = false;            // 左键已按下但还没拖过阈值
static int   g_blkDownIdx = -1;
static POINT g_blkDownPt = {0, 0};
static int   g_dragOffX = 0, g_dragOffY = 0;
static int   g_dragCurX = 0, g_dragCurY = 0;
static int   g_dragDepth = 0;              // 拖动中预览/手动调出的缩进层级
static bool  g_dragDepthManual = false;

static int BlkIndent(const std::wstring& l) {
    int n = 0;
    for (size_t i = 0; i < l.size(); i++) {
        if (l[i] == L' ') n++;
        else if (l[i] == L'\t') n += 4;
        else break;
    }
    return n;
}

static std::wstring BlkLower(const std::wstring& c, int n) {
    std::wstring s;
    for (size_t i = 0; i < c.size() && (int)i < n; i++) {
        wchar_t ch = c[i];
        if (ch >= L'A' && ch <= L'Z') ch = (wchar_t)(ch - L'A' + L'a');
        s += ch;
    }
    return s;
}

static bool BlkIsHead(const std::wstring& c) {
    std::wstring s = BlkLower(c, 9);
    static const wchar_t* kw[] = { L"def ", L"class ", L"if ", L"elif ", L"else:", L"for ",
                                   L"while ", L"try:", L"except", L"finally:", L"with " };
    for (int i = 0; i < 11; i++) {
        size_t k = wcslen(kw[i]);
        if (s.size() >= k && s.compare(0, k, kw[i]) == 0) return true;
    }
    return false;
}

// 「公式」：代码行 → 积木类别
static int BlkKindOf(const std::wstring& c) {
    std::wstring s = BlkLower(c, 10);
    if (s.compare(0, 5, L"print") == 0) return BK_PRINT;
    if (s.compare(0, 3, L"def") == 0) return BK_DEF;
    if (s.compare(0, 5, L"class") == 0) return BK_CLASS;
    if (s.compare(0, 2, L"if") == 0 && s.size() > 2 && s[2] == L' ') return BK_IF;
    if (s.compare(0, 4, L"elif") == 0) return BK_ELIF;
    if (s.compare(0, 4, L"else") == 0) return BK_ELSE;
    if (s.compare(0, 3, L"for") == 0) return BK_FOR;
    if (s.compare(0, 5, L"while") == 0) return BK_WHILE;
    if (s.compare(0, 6, L"return") == 0) return BK_RETURN;
    if (s.compare(0, 6, L"import") == 0) return BK_IMPORT;
    if (s.compare(0, 4, L"from") == 0) return BK_IMPORT;
    if (s.compare(0, 4, L"with") == 0) return BK_WITH;
    size_t eq = c.find(L'=');
    if (eq != std::wstring::npos && eq > 0 && c[0] != L'=' &&
        (eq + 1 >= c.size() || (c[eq + 1] != L'=' && c[eq - 1] != L'!' && c[eq - 1] != L'<' && c[eq - 1] != L'>')))
        return BK_ASSIGN;
    return BK_RAW;
}

static COLORREF BlkColor(int k) {
    switch (k) {
    case BK_PRINT:  return RGB(64, 132, 214);
    case BK_ASSIGN: return RGB(206, 138, 52);
    case BK_IF: case BK_ELIF: case BK_ELSE: return RGB(176, 96, 190);
    case BK_FOR: case BK_WHILE: return RGB(88, 168, 92);
    case BK_DEF: case BK_CLASS: return RGB(204, 84, 84);
    case BK_RETURN: return RGB(120, 120, 200);
    case BK_IMPORT: return RGB(96, 148, 158);
    case BK_WITH:   return RGB(150, 120, 70);
    default:        return RGB(82, 108, 138);
    }
}

static const wchar_t* BlkKindName(int k) {
    switch (k) {
    case BK_PRINT:  return L"输出";
    case BK_ASSIGN: return L"变量";
    case BK_IF: case BK_ELIF: return L"判断";
    case BK_ELSE:   return L"分支";
    case BK_FOR:    return L"循环";
    case BK_WHILE:  return L"当循环";
    case BK_DEF:    return L"函数";
    case BK_CLASS:  return L"类";
    case BK_RETURN: return L"返回";
    case BK_IMPORT: return L"导入";
    case BK_WITH:   return L"上下文";
    default:        return L"语句";
    }
}

// 左侧面板：语句模板（这就是那套「公式」，把积木拼回 Python）
struct BlkTpl { const wchar_t* label; const wchar_t* code; };
static const BlkTpl g_tpls[] = {
    { L"打印",       L"print(____)" },
    { L"输入并赋值", L"____ = input(\"\")" },
    { L"赋值",       L"____ = ____" },
    { L"如果",       L"if ____:" },
    { L"否则如果",   L"elif ____:" },
    { L"否则",       L"else:" },
    { L"循环 N 次",  L"for ____ in range(____):" },
    { L"遍历",       L"for ____ in ____:" },
    { L"当……时",     L"while ____:" },
    { L"定义函数",   L"def ____():" },
    { L"返回",       L"return ____" },
    { L"导入",       L"import ____" },
};
static const int BLK_NTPL = 12;

// 把一段 Python 正文摊成块；空行记在每块前面的 blanks 上，回写时原样放回去
static bool BlocksLoadText(const wchar_t* src, int len) {
    g_blkTruncated = false;
    g_blkTruncWarned = false;
    g_blkTailBlanks = 0;
    g_blkDrag = -1;
    g_blkDrop = -1;
    g_blkHover = -1;
    g_blkSel = -1;
    g_blkEditIdx = -1;
    if (g_hBlkEdit) ShowWindow(g_hBlkEdit, SW_HIDE);
    if (!src) { g_blkRows.clear(); g_blkCards.clear(); return false; }
    std::wstring w(src, (size_t)(len < 0 ? 0 : len));
    g_blkRows.clear();
    g_blkCards.clear();
    g_blkRows.reserve(512);
    size_t p = 0;
    int pendBlank = 0;
    while (p < w.size()) {
        size_t e = w.find(L'\n', p);
        size_t endPos = (e == std::wstring::npos) ? w.size() : e;
        std::wstring line = w.substr(p, endPos - p);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        p = (e == std::wstring::npos) ? w.size() : e + 1;
        size_t b = line.find_first_not_of(L" \t");
        if (b == std::wstring::npos) { pendBlank++; continue; }
        if (g_blkRows.size() >= 20000) {
            // 超大文件超出积木展示上限：宁可提示只读预览，也绝不截掉第 20001 行之后的代码
            g_blkTruncated = true;
            break;
        }
        BlkRow r;
        r.blanks = pendBlank; pendBlank = 0;
        r.depth = BlkIndent(line) / 4;
        r.code = line.substr(b);
        r.head = BlkIsHead(r.code);
        r.kind = BlkKindOf(r.code);
        if (r.depth < 0) r.depth = 0;
        if (g_blkRows.empty()) r.depth = 0;
        else if (!g_blkRows.empty() && r.depth > g_blkRows.back().depth + 1)
            r.depth = g_blkRows.back().depth + 1;
        g_blkRows.push_back(r);
    }
    if (!g_blkTruncated) {
        // 文件末尾剩下的空行（包含纯空白文件时的所有空行）
        g_blkTailBlanks = pendBlank;
    }
    return true;
}

static std::wstring BlocksDump() {
    std::wstring o;
    for (size_t i = 0; i < g_blkRows.size(); i++) {
        for (int b = 0; b < g_blkRows[i].blanks; b++) o += L"\r\n";
        o.append((size_t)g_blkRows[i].depth * 4, L' ');
        o += g_blkRows[i].code;
        o += L"\r\n";
    }
    if (!g_blkRows.empty())
        for (int b = 0; b < g_blkTailBlanks; b++) o += L"\r\n";
    return o;
}

static int BlkSpan(int i) {
    if (i < 0 || i >= (int)g_blkRows.size()) return 0;
    int d = g_blkRows[i].depth, n = 1;
    for (int k = i + 1; k < (int)g_blkRows.size() && g_blkRows[k].depth > d; k++) n++;
    return n;
}

static void BlocksCommit() {
    if (g_blkTruncated) {
        if (!g_blkTruncWarned) {
            g_blkTruncWarned = true;
            MessageBoxW(g_view, L"这个文件超过 2 万行，画布只摊开了前面一部分。\n\n"
                                L"为了不把后半部分代码截掉，这次画布上的改动不会写回文件。请回编辑器里改。",
                        L"代码块画布", MB_OK | MB_ICONINFORMATION);
        }
        return;
    }
    std::wstring txt = BlocksDump();
    if (g_cb) g_cb(0, txt.c_str(), (int)txt.size(), g_ctx);
}

static int BlkRowH() { return S(32); }
static int BlkIndentW() { return S(22); }
static int BlkTplW() { return g_blkTplOpen ? S(132) : 0; }
static int BlkX0() { return S(8) + BlkTplW() + S(10); }

static void BlkRoundRect(HDC dc, const RECT& r, COLORREF fill, int rad);

// 积木块按文字宽度贴合尺寸，不再拉通成整行灰长条；起始位置避开顶部工具栏（修掉首块被裁掉的 bug）
static int BlocksLayoutRows(int width) {
    g_blkCards.clear();
    if (!g_fontBlk) g_fontBlk = MakeFont(10, FW_NORMAL, L"Consolas");
    HDC sdc = GetDC(NULL);
    HGDIOBJ of = sdc ? SelectObject(sdc, g_fontBlk) : NULL;
    int x0 = BlkX0();
    int y = S(46) - g_blkScroll;
    for (size_t i = 0; i < g_blkRows.size(); i++) {
        int x = x0 + g_blkRows[i].depth * BlkIndentW();
        int tw = S(120);
        if (sdc) {
            SIZE sz = {0, 0};
            GetTextExtentPoint32W(sdc, g_blkRows[i].code.c_str(), (int)g_blkRows[i].code.size(), &sz);
            tw = sz.cx;
        }
        int bw = tw + S(86);   // 左侧类别胶囊宽 + 左右内边距
        if (bw < S(168)) bw = S(168);
        int maxR = width - S(18);
        int right = x + bw;
        if (right > maxR) right = maxR;
        if (right < x + S(110)) right = x + S(110);
        RECT r = { x, y, right, y + BlkRowH() };
        g_blkCards.push_back(r);
        y += BlkRowH() + S(8);
    }
    if (sdc) { if (of) SelectObject(sdc, of); ReleaseDC(NULL, sdc); }
    return y + g_blkScroll - S(8) - S(8);
}

static COLORREF BlkShade(COLORREF c, int delta) {
    int r = GetRValue(c) + delta, g = GetGValue(c) + delta, b = GetBValue(c) + delta;
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (b < 0) b = 0; if (b > 255) b = 255;
    return RGB(r, g, b);
}

// 画一块彩色立体积木：类别色主体 + 深色类别胶囊 + 白字代码 + 顶部榫口小凸起
static void DrawOneBlock(HDC dc, const RECT& r, int kind, const std::wstring& code, bool drag, bool sel) {
    COLORREF kc = BlkColor(kind);
    if (drag) {
        RECT sh = { r.left + S(3), r.top + S(4), r.right + S(3), r.bottom + S(4) };
        BlkRoundRect(dc, sh, BlkShade(cBg, -18), S(7));
    }
    BlkRoundRect(dc, r, kc, S(7));
    // 描边：选中/拖动亮边，平时深色细边有积木厚度感
    {
        HPEN pen = CreatePen(PS_SOLID, (sel || drag) ? S(2) : S(1), (sel || drag) ? RGB(255, 255, 255) : BlkShade(kc, -45));
        HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        int rr = g_round ? S(7) : 0;
        RoundRect(dc, r.left, r.top, r.right, r.bottom, rr, rr);
        SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(pen);
    }
    // 顶部小凸榫（像积木卡口）
    if (r.right - r.left > S(120)) {
        RECT lug = { r.left + S(66), r.top - S(3), r.left + S(84), r.top + S(2) };
        BlkRoundRect(dc, lug, BlkShade(kc, 12), S(3));
    }
    // 左端深色胶囊写类别名
    RECT cap = { r.left + S(6), r.top + S(5), r.left + S(60), r.bottom - S(5) };
    if (cap.right > r.right - S(4)) cap.right = r.right - S(4);
    BlkRoundRect(dc, cap, BlkShade(kc, -48), S(5));
    HFONT oldF = (HFONT)SelectObject(dc, g_fUI ? g_fUI : g_fontBlk);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT cr = cap;
    DrawTextW(dc, BlkKindName(kind), -1, &cr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    // 代码正文
    if (r.right - r.left > S(76)) {
        SelectObject(dc, g_fontBlk ? g_fontBlk : g_fUI);
        RECT tr = { cap.right + S(8), r.top, r.right - S(10), r.bottom };
        DrawTextW(dc, code.c_str(), (int)code.size(), &tr,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    SelectObject(dc, oldF);
}

// ---------------- 整理缩进：辅助类在正式版 / 公开 Beta 完整实现 ----------------
class BlkIndentPlanner {
public:
    // 计算某一行整理后的合法深度（消除跳级缩进、保持子块在父块下一层）
    int PlanDepth(int idx, const std::vector<BlkRow>& rows) const {
        if (idx <= 0) return 0;
        if (idx >= (int)rows.size()) return 0;
        int prevD = rows[idx - 1].depth;
        int maxD = rows[idx - 1].head ? prevD + 1 : prevD;
        int d = rows[idx].depth;
        if (d > maxD) d = maxD;
        if (d < 0) d = 0;
        return d;
    }
};

class BlkChainGuard {
public:
    // 把超出前一层允许范围或负数的缩进链拉直
    void FixChain(std::vector<BlkRow>& rows) const {
        if (rows.empty()) return;
        rows[0].depth = 0;
        BlkIndentPlanner planner;
        for (size_t i = 1; i < rows.size(); i++) {
            rows[i].depth = planner.PlanDepth((int)i, rows);
        }
    }
};

static void BlocksTidyIndent() {
    if (g_blkRows.empty()) return;
    BlkChainGuard guard;
    guard.FixChain(g_blkRows);
    g_blkSel = -1;
    BlocksCommit();
    if (g_view) InvalidateRect(g_view, NULL, TRUE);
}

static void BlkRoundRect(HDC dc, const RECT& r, COLORREF fill, int rad) {
    HBRUSH b = CreateSolidBrush(fill);
    int rr = g_round ? rad : 0;
    HRGN rgn = CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, rr, rr);
    SelectClipRgn(dc, rgn);
    FillRect(dc, &r, b);
    SelectClipRgn(dc, NULL);
    DeleteObject(rgn);
    DeleteObject(b);
}

static void DrawBlocks(HDC dc, const RECT& rc) {
    FillRect(dc, &rc, g_brBack);
    SetBkMode(dc, TRANSPARENT);
    if (!g_fontBlk) g_fontBlk = MakeFont(10, FW_NORMAL, L"Consolas");
    HGDIOBJ of = SelectObject(dc, g_fontBlk ? g_fontBlk : g_fUI);

    int tplW = BlkTplW();
    int x0 = BlkX0();

    // 构件栏开关：一颗小小的「构件」按钮，点一下就收起来，再点放开
    {
        g_blkTplBtn.left = S(8);
        g_blkTplBtn.top = S(6);
        g_blkTplBtn.right = S(8) + S(60);
        g_blkTplBtn.bottom = S(32);
        BlkRoundRect(dc, g_blkTplBtn, g_blkTplOpen ? cAccent : cPanel, S(7));
        SetTextColor(dc, g_blkTplOpen ? RGB(255, 255, 255) : cText);
        RECT br = g_blkTplBtn;
        DrawTextW(dc, g_blkTplOpen ? L"构件 ◂" : L"构件 ▸", -1, &br,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    // ---- 左：语句面板 ----
    if (g_blkTplOpen) {
        RECT pr = { S(8), S(38), S(8) + tplW, rc.bottom - S(8) };
        BlkRoundRect(dc, pr, cPanel, S(10));
        RECT hd = { pr.left + S(10), pr.top + S(6), pr.right - S(8), pr.top + S(26) };
        SetTextColor(dc, cDim);
        DrawTextW(dc, L"构件（点一下放进画布）", -1, &hd, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

        g_blkTplRect.clear();
        int y = pr.top + S(30);
        int h = S(28);
        for (int i = 0; i < BLK_NTPL; i++) {
            RECT r = { pr.left + S(8), y, pr.right - S(8), y + h };
            if (r.bottom > pr.bottom - S(6)) break;
            int kind = BlkKindOf(g_tpls[i].code);
            bool hov = (PtInRect(&r, g_blkPt) && g_blkPt.x < x0);
            HBRUSH hb = CreateSolidBrush(BlkShade(BlkColor(kind), hov ? 20 : 0));
            int rr = g_round ? S(6) : 0;
            HRGN rgn = CreateRoundRectRgn(r.left, r.top, r.right + 1, r.bottom + 1, rr, rr);
            SelectClipRgn(dc, rgn);
            FillRect(dc, &r, hb);
            SelectClipRgn(dc, NULL);
            DeleteObject(rgn); DeleteObject(hb);
            RECT tr = r; tr.left += S(10);
            SetTextColor(dc, RGB(255, 255, 255));
            DrawTextW(dc, g_tpls[i].label, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            g_blkTplRect.push_back(r);
            y += h + S(4);
        }
    }

    // ---- 顶部：提示标题 + 「整理缩进」按钮 + 「一键转成代码」 ----
    {
        RECT tr = { x0, S(10), rc.right - S(250), S(34) };
        SetTextColor(dc, cDim);
        DrawTextW(dc, L"按住积木拖到新位置（左右拖调缩进），双击改内容", -1, &tr,
                  DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

        g_blkGoBtn.left = rc.right - S(142);
        g_blkGoBtn.top = S(6);
        g_blkGoBtn.right = rc.right - S(16);
        g_blkGoBtn.bottom = S(34);
        BlkRoundRect(dc, g_blkGoBtn, cAccent, S(8));
        SetTextColor(dc, RGB(255, 255, 255));
        RECT br = g_blkGoBtn;
        DrawTextW(dc, L"一键转成代码 →", -1, &br, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

        g_blkFmtBtn.right = g_blkGoBtn.left - S(10);
        g_blkFmtBtn.left = g_blkFmtBtn.right - S(92);
        g_blkFmtBtn.top = S(6);
        g_blkFmtBtn.bottom = S(34);
        bool fHov = PtInRect(&g_blkFmtBtn, g_blkPt);
        BlkRoundRect(dc, g_blkFmtBtn, fHov ? cPanelHi : cPanel, S(8));
        HPEN fp = CreatePen(PS_SOLID, 1, cBorder);
        HGDIOBJ fop = SelectObject(dc, fp), fob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, g_blkFmtBtn.left, g_blkFmtBtn.top, g_blkFmtBtn.right, g_blkFmtBtn.bottom, S(8), S(8));
        SelectObject(dc, fob); SelectObject(dc, fop); DeleteObject(fp);
        SetTextColor(dc, cText);
        RECT fr = g_blkFmtBtn;
        DrawTextW(dc, L"整理缩进", -1, &fr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    int top = S(44);
    BlocksLayoutRows(rc.right);
    // 裁剪在顶部工具栏下方：滚上去的积木不会盖住标题和按钮
    HRGN clipR = CreateRectRgn(x0 - S(4), top, rc.right, rc.bottom - S(4));
    SelectClipRgn(dc, clipR);
    for (size_t i = 0; i < g_blkCards.size(); i++) {
        if (g_blkDrag >= 0 && (int)i >= g_blkDrag && (int)i < g_blkDrag + BlkSpan(g_blkDrag)) continue;
        RECT r = g_blkCards[i];
        if (r.bottom < top || r.top > rc.bottom) continue;
        DrawOneBlock(dc, r, g_blkRows[i].kind, g_blkRows[i].code,
                     false, (int)i == g_blkSel || (int)i == g_blkHover);
        // 缩进层级引导细线（父子块之间看得见层级关系）
        if (g_blkRows[i].depth > 0) {
            int lx = x0 + (g_blkRows[i].depth - 1) * BlkIndentW() + S(6);
            HBRUSH lb = CreateSolidBrush(cBorder);
            RECT lnr = { lx, r.top - S(8), lx + S(2), r.top };
            FillRect(dc, &lnr, lb); DeleteObject(lb);
        }
    }

    // 拖动时：原处画虚线空位 + 目标插入处画积木形占位框 + 鼠标处画跟手浮动的积木块
    if (g_blkDrag >= 0 && g_blkDrag < (int)g_blkCards.size()) {
        int span = BlkSpan(g_blkDrag);
        // 原位置虚线空位（仅画首块轮廓示意）
        RECT orig = g_blkCards[g_blkDrag];
        if (orig.bottom >= top && orig.top <= rc.bottom) {
            HPEN dp = CreatePen(PS_DOT, 1, cDim);
            HGDIOBJ op = SelectObject(dc, dp), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            RoundRect(dc, orig.left, orig.top, orig.right, orig.bottom, S(7), S(7));
            SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(dp);
        }
        // 目标落点积木占位框
        if (g_blkDrop >= 0) {
            int gapY = top;
            if (g_blkDrop >= (int)g_blkCards.size()) {
                gapY = g_blkCards.empty() ? top : (g_blkCards.back().bottom + S(4));
            } else {
                int refTop = g_blkCards[g_blkDrop].top;
                // 如果目标是当前被拖 span 内的下标，找下一个未被拖块的位置
                int j = g_blkDrop;
                while (j < (int)g_blkCards.size() && j >= g_blkDrag && j < g_blkDrag + span) j++;
                if (j < (int)g_blkCards.size()) refTop = g_blkCards[j].top - S(4);
                else refTop = g_blkCards.back().bottom + S(4);
                gapY = refTop;
            }
            int px = x0 + g_dragDepth * BlkIndentW();
            RECT ph = { px, gapY, px + (orig.right - orig.left), gapY + BlkRowH() };
            if (ph.bottom >= top && ph.top <= rc.bottom) {
                BlkRoundRect(dc, ph, BlkShade(cBg, 22), S(7));
                HPEN ap = CreatePen(PS_DASH, 2, BlkColor(g_blkRows[g_blkDrag].kind));
                HGDIOBJ op = SelectObject(dc, ap), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
                RoundRect(dc, ph.left, ph.top, ph.right, ph.bottom, S(7), S(7));
                SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(ap);
            }
        }
    }
    SelectClipRgn(dc, NULL);
    DeleteObject(clipR);

    // 浮动积木画在最上层（不裁切，鼠标在哪积木跟到哪）
    if (g_blkDrag >= 0 && g_blkDrag < (int)g_blkCards.size()) {
        RECT orig = g_blkCards[g_blkDrag];
        int bw = orig.right - orig.left;
        RECT fr = { g_dragCurX, g_dragCurY, g_dragCurX + bw, g_dragCurY + BlkRowH() };
        DrawOneBlock(dc, fr, g_blkRows[g_blkDrag].kind, g_blkRows[g_blkDrag].code, true, true);
        int span = BlkSpan(g_blkDrag);
        if (span > 1) {
            wchar_t badge[64];
            swprintf_s(badge, L"+包含下方 %d 块一起搬", span - 1);
            RECT br = { fr.right + S(10), fr.top, fr.right + S(210), fr.bottom };
            if (br.right > rc.right - S(6)) { br.right = rc.right - S(6); br.left = br.right - S(180); }
            if (br.left > fr.right) {
                BlkRoundRect(dc, br, cAccent, S(7));
                SetTextColor(dc, RGB(255, 255, 255));
                DrawTextW(dc, badge, -1, &br, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
        }
    }

    if (g_blkRows.empty()) {
        RECT er = { x0 + S(20), S(70), rc.right - S(40), S(110) };
        SetTextColor(dc, cDim);
        DrawTextW(dc, L"这个文件还没有语句。左边点一个构件，从第一块开始拼。", -1, &er,
                  DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
    }
    SelectObject(dc, of);
}

static LRESULT CALLBACK BlkEditSub(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref);

static void BlkEditCommit(bool keep) {
    if (g_blkEditIdx < 0 || g_blkEditIdx >= (int)g_blkRows.size() || !g_hBlkEdit) return;
    int idx = g_blkEditIdx;
    g_blkEditIdx = -1;
    wchar_t buf[1024] = L"";
    GetWindowTextW(g_hBlkEdit, buf, 1024);
    std::wstring t = buf;
    size_t b = t.find_first_not_of(L" \t");
    if (b != std::wstring::npos) {
        g_blkRows[idx].code = t.substr(b);
        g_blkRows[idx].head = BlkIsHead(g_blkRows[idx].code);
        g_blkRows[idx].kind = BlkKindOf(g_blkRows[idx].code);
        BlocksCommit();
    }
    ShowWindow(g_hBlkEdit, SW_HIDE);
    if (!keep) SetFocus(g_view);
    if (g_view) InvalidateRect(g_view, NULL, TRUE);
}

static LRESULT CALLBACK BlkEditSub(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref) {
    if (m == WM_KEYDOWN) {
        if (wp == VK_RETURN) { BlkEditCommit(false); return 0; }
        if (wp == VK_ESCAPE) { g_blkEditIdx = -1; ShowWindow(h, SW_HIDE); SetFocus(g_view); return 0; }
    }
    if (m == WM_KILLFOCUS) { if (g_blkEditIdx >= 0) BlkEditCommit(true); }
    return DefSubclassProc(h, m, wp, lp);
}

static void BlocksBeginEdit(int idx) {
    if (idx < 0 || idx >= (int)g_blkCards.size()) return;
    if (!g_hBlkEdit) {
        g_hBlkEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL,
                                     0, 0, 10, 10, g_view, (HMENU)9001, g_inst, NULL);
        if (!g_hBlkEdit) return;
        SetWindowSubclass(g_hBlkEdit, BlkEditSub, 77, 0);
        SendMessageW(g_hBlkEdit, WM_SETFONT, (WPARAM)(g_fontBlk ? g_fontBlk : g_fUI), TRUE);
    }
    g_blkEditIdx = idx;
    RECT r = g_blkCards[idx];
    r.left += S(20);
    r.right -= S(8);
    SetWindowTextW(g_hBlkEdit, g_blkRows[idx].code.c_str());
    MoveWindow(g_hBlkEdit, r.left, r.top + S(2), r.right - r.left, r.bottom - r.top - S(4), TRUE);
    ShowWindow(g_hBlkEdit, SW_SHOW);
    SetFocus(g_hBlkEdit);
    // 光标停在第一个空格子上，直接就能填
    int a = (int)g_blkRows[idx].code.find(L"____");
    if (a >= 0) SendMessageW(g_hBlkEdit, EM_SETSEL, a, a + 4);
    else SendMessageW(g_hBlkEdit, EM_SETSEL, 0, -1);
}

// 点面板里那个构件：插在选中块后面，同层；没选中就放最后
static void BlocksAddTpl(int t) {
    if (t < 0 || t >= BLK_NTPL) return;
    BlkRow r;
    r.code = g_tpls[t].code;
    r.head = BlkIsHead(r.code);
    r.kind = BlkKindOf(r.code);
    int at = (int)g_blkRows.size();
    int d = 0;
    if (g_blkSel >= 0 && g_blkSel < (int)g_blkRows.size()) {
        at = g_blkSel + BlkSpan(g_blkSel);
        d = g_blkRows[g_blkSel].head ? g_blkRows[g_blkSel].depth + 1 : g_blkRows[g_blkSel].depth;
    } else if (!g_blkRows.empty()) {
        d = g_blkRows.back().head ? g_blkRows.back().depth + 1 : g_blkRows.back().depth;
    }
    r.depth = d;
    if (at < 0 || at > (int)g_blkRows.size()) at = (int)g_blkRows.size();
    g_blkRows.insert(g_blkRows.begin() + at, r);
    g_blkSel = at;
    BlocksCommit();
    if (at >= (int)g_blkRows.size()) at = (int)g_blkRows.size() - 1;
    if (at < 0) { if (g_view) InvalidateRect(g_view, NULL, TRUE); return; }
    if (!g_blkCards.size() && g_view) { InvalidateRect(g_view, NULL, TRUE); UpdateWindow(g_view); }
    if (g_view) { InvalidateRect(g_view, NULL, TRUE); UpdateWindow(g_view); }
    BlocksBeginEdit(at);
}

static LRESULT CALLBACK BlocksProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ ob = SelectObject(mem, bm);
        DrawBlocks(mem, rc);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob);
        DeleteObject(bm);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int d = (short)HIWORD(wp);
        g_blkScroll -= d / WHEEL_DELTA * S(60);
        RECT rc;
        GetClientRect(h, &rc);
        int total = BlocksLayoutRows(rc.right);
        int maxS = total - (rc.bottom - S(44));
        if (g_blkScroll < 0) g_blkScroll = 0;
        if (maxS < 0) maxS = 0;
        if (g_blkScroll > maxS) g_blkScroll = maxS;
        InvalidateRect(h, NULL, TRUE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT pt = { (int)(short)LOWORD(lp), (int)(short)HIWORD(lp) };
        g_blkPt = pt;
        int hit = -1;
        for (size_t i = 0; i < g_blkCards.size(); i++) {
            if (g_blkDrag >= 0 && (int)i >= g_blkDrag && (int)i < g_blkDrag + BlkSpan(g_blkDrag)) continue;
            RECT r = g_blkCards[i];
            if (pt.y >= r.top && pt.y < r.bottom && pt.x >= r.left && pt.x < r.right) { hit = (int)i; break; }
        }
        if (g_blkDown && g_blkDrag < 0) {
            if (abs(pt.x - g_blkDownPt.x) > S(5) || abs(pt.y - g_blkDownPt.y) > S(5)) {
                g_blkDrag = g_blkDownIdx;
                g_blkDrop = g_blkDrag;
                g_dragDepth = g_blkRows[g_blkDrag].depth;
                g_dragDepthManual = false;
            }
        }
        if (g_blkDrag >= 0) {
            int span = BlkSpan(g_blkDrag);
            g_dragCurX = pt.x - g_dragOffX;
            g_dragCurY = pt.y - g_dragOffY;
            // 在排除被拖块 span 之外的行里找插入点（落在间隙里时返回被拖块之后的原下标语义）
            int drop = (int)g_blkCards.size();
            bool found = false;
            for (size_t i = 0; i < g_blkCards.size(); i++) {
                if ((int)i >= g_blkDrag && (int)i < g_blkDrag + span) continue;
                int midY = (g_blkCards[i].top + g_blkCards[i].bottom) / 2;
                if (pt.y < midY) {
                    drop = (int)i;
                    // 若插入点在被拖块后面，转成「从原数组 remove 后插入」兼容的原下标区间外值
                    if ((int)i > g_blkDrag + span - 1) drop = (int)i;  // WM_LBUTTONUP 里统一换算
                    found = true;
                    break;
                }
            }
            if (!found) drop = (int)g_blkCards.size();
            // 把「原下标落点」换算成原代码惯用的 g_blkDrop（保持原插入逻辑：跳过自身区间）
            g_blkDrop = drop;

            // 左右拖动计算缩进预览：横向移动超过 S(12) 视为手动调整层级
            if (abs(pt.x - g_blkDownPt.x) > S(12)) {
                g_dragDepthManual = true;
                int x0 = BlkX0();
                int nd = (g_dragCurX - x0 + BlkIndentW() / 2) / BlkIndentW();
                if (nd < 0) nd = 0;
                if (nd > 16) nd = 16;
                g_dragDepth = nd;
            }
        } else {
            g_blkHover = hit;
        }
        InvalidateRect(h, NULL, TRUE);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        SetFocus(h);
        if (g_blkEditIdx >= 0) BlkEditCommit(false);
        POINT pt = { (int)(short)LOWORD(lp), (int)(short)HIWORD(lp) };

        // 构件栏收/放
        if (PtInRect(&g_blkTplBtn, pt)) {
            g_blkTplOpen = !g_blkTplOpen;
            InvalidateRect(h, NULL, TRUE);
            return 0;
        }
        // 一键转成代码
        if (g_blkGoBtn.right > g_blkGoBtn.left && PtInRect(&g_blkGoBtn, pt)) {
            BlocksCommit();
            if (g_cb) g_cb(1, NULL, 0, g_ctx);
            return 0;
        }
        // 整理缩进
        if (g_blkFmtBtn.right > g_blkFmtBtn.left && PtInRect(&g_blkFmtBtn, pt)) {
            BlocksTidyIndent();
            return 0;
        }
        // 左侧构件面板
        for (size_t t = 0; t < g_blkTplRect.size(); t++) {
            if (PtInRect(&g_blkTplRect[t], pt)) { BlocksAddTpl((int)t); return 0; }
        }
        g_blkDrag = -1;
        g_blkDrop = -1;
        g_blkDown = false;
        g_blkDownIdx = -1;
        for (size_t i = 0; i < g_blkCards.size(); i++) {
            RECT r = g_blkCards[i];
            if (pt.y >= r.top && pt.y < r.bottom && pt.x >= r.left && pt.x < r.right) {
                g_blkDown = true;
                g_blkDownIdx = (int)i;
                g_blkDownPt = pt;
                g_dragOffX = pt.x - r.left;
                g_dragOffY = pt.y - r.top;
                g_blkSel = (int)i;
                break;
            }
        }
        if (g_blkDown) SetCapture(h);
        InvalidateRect(h, NULL, TRUE);
        return 0;
    }
    case WM_LBUTTONUP: {
        ReleaseCapture();
        if (g_blkDrag >= 0 && g_blkDrop >= 0) {
            int nRows = (int)g_blkRows.size();
            int from = g_blkDrag;
            int span = BlkSpan(from);
            if (from < nRows && span > 0 && from + span <= nRows) {
                // 先把原下标落点换算成「移除被拖 span 后」的插入位置 toRemove
                int targetAfter = g_blkDrop;
                // 在 DrawBlocks 预览与这里统一：找到原数组中落在鼠标下方的第一个非 span 块下标 targetAfter
                int toRemove = targetAfter;
                if (toRemove > from + span) toRemove -= span;   // 在被拖块之后时减回被移除的行数
                // 若落点本来就在被拖 span 内部（原位置附近），不移动
                bool insideSelf = (targetAfter >= from && targetAfter <= from + span);
                if (!insideSelf || g_dragDepthManual) {
                    std::vector<BlkRow> moved(g_blkRows.begin() + from, g_blkRows.begin() + from + span);
                    g_blkRows.erase(g_blkRows.begin() + from, g_blkRows.begin() + from + span);
                    int to = toRemove;
                    if (to < 0) to = 0;
                    if (to > (int)g_blkRows.size()) to = (int)g_blkRows.size();
                    int oldD = moved[0].depth;
                    int newD = 0;
                    if (to > 0 && to < (int)g_blkRows.size())
                        newD = g_blkRows[to - 1].head ? g_blkRows[to - 1].depth + 1 : g_blkRows[to - 1].depth;
                    else if (to >= (int)g_blkRows.size() && !g_blkRows.empty())
                        newD = g_blkRows.back().head ? g_blkRows.back().depth + 1 : g_blkRows.back().depth;
                    if (g_dragDepthManual) {
                        int capD = 16;
                        if (to > 0) {
                            int maxAllowed = g_blkRows[to - 1].head ? g_blkRows[to - 1].depth + 1 : g_blkRows[to - 1].depth;
                            if (maxAllowed < capD) capD = maxAllowed;
                        }
                        newD = g_dragDepth;
                        if (newD > capD) newD = capD;
                        if (newD < 0) newD = 0;
                    }
                    int delta = newD - oldD;
                    for (size_t k = 0; k < moved.size(); k++) {
                        int nd = moved[k].depth + delta;
                        if (nd < 0) nd = 0;
                        moved[k].depth = nd;
                    }
                    g_blkRows.insert(g_blkRows.begin() + to, moved.begin(), moved.end());
                    if (!g_blkRows.empty()) g_blkRows[0].depth = 0;
                    if (to >= 0 && to < (int)g_blkRows.size()) g_blkSel = to;
                    BlocksCommit();
                } else if (g_blkDrag >= 0 && g_blkDrag < (int)g_blkRows.size()) {
                    g_blkSel = g_blkDrag;
                }
            }
        }
        g_blkDrag = -1;
        g_blkDrop = -1;
        g_blkDown = false;
        g_blkDownIdx = -1;
        g_dragDepthManual = false;
        InvalidateRect(h, NULL, TRUE);
        return 0;
    }
    case WM_CAPTURECHANGED:
        g_blkDrag = -1; g_blkDrop = -1; g_blkDown = false; g_blkDownIdx = -1; g_dragDepthManual = false;
        InvalidateRect(h, NULL, TRUE);
        return 0;
    case WM_LBUTTONDBLCLK: {
        POINT pt = { (int)(short)LOWORD(lp), (int)(short)HIWORD(lp) };
        for (size_t i = 0; i < g_blkCards.size(); i++) {
            RECT r = g_blkCards[i];
            if (pt.y >= r.top && pt.y < r.bottom && pt.x >= r.left && pt.x < r.right) {
                g_blkSel = (int)i;
                BlocksBeginEdit((int)i);
                return 0;
            }
        }
        return 0;
    }
    case WM_KEYDOWN: {
        // 键盘：Delete 删块，Tab 让块缩进去，Shift+Tab 退出来
        if (g_hBlkEdit && IsWindowVisible(g_hBlkEdit)) break;   // 正在输入框里打字，别把 Tab/Delete 当画布快捷键
        if (g_blkSel < 0 || g_blkSel >= (int)g_blkRows.size()) break;
        if (wp == VK_DELETE) {
            int span = BlkSpan(g_blkSel);
            if (span > 0 && g_blkSel + span <= (int)g_blkRows.size()) {
                g_blkRows.erase(g_blkRows.begin() + g_blkSel, g_blkRows.begin() + g_blkSel + span);
                if (g_blkSel >= (int)g_blkRows.size()) g_blkSel = (int)g_blkRows.size() - 1;
                if (!g_blkRows.empty()) g_blkRows[0].depth = 0;
                BlocksCommit();
                InvalidateRect(h, NULL, TRUE);
            }
            return 0;
        }
        if (wp == VK_TAB) {
            bool back = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            int span = BlkSpan(g_blkSel);
            int d0 = g_blkRows[g_blkSel].depth;
            if (!back) {
                // 往里缩一层：不能超过「上一块的合法子层级」（第一块本身不能缩进）
                int maxD = (g_blkSel <= 0) ? 0
                           : (g_blkRows[g_blkSel - 1].depth + (g_blkRows[g_blkSel - 1].head ? 1 : 0));
                if (d0 >= maxD) return 0;
            } else {
                if (d0 <= 0) return 0;
            }
            for (int k = 0; k < span && (g_blkSel + k) < (int)g_blkRows.size(); k++) {
                int& d = g_blkRows[g_blkSel + k].depth;
                d += back ? -1 : 1;
                if (d < 0) d = 0;
            }
            if (!g_blkRows.empty()) g_blkRows[0].depth = 0;
            BlocksCommit();
            InvalidateRect(h, NULL, TRUE);
            return 0;
        }
        break;
    }
    case WM_SIZE:
        if (g_hBlkEdit && g_blkEditIdx >= 0) BlkEditCommit(true);
        else if (g_hBlkEdit) ShowWindow(g_hBlkEdit, SW_HIDE);
        InvalidateRect(h, NULL, TRUE);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

// 切文件 / 切回代码块时，把新内容重新摊一遍
static void BlocksActivateImpl() {
    g_blkScroll = 0;
    g_blkDrag = -1;
    g_blkDrop = -1;
    g_blkHover = -1;
    g_blkSel = -1;
    if (g_hBlkEdit) { g_blkEditIdx = -1; ShowWindow(g_hBlkEdit, SW_HIDE); }
    if (g_view) InvalidateRect(g_view, NULL, TRUE);
}


// ---------------- 导出接口 ----------------
extern "C" {

__declspec(dllexport) int WINAPI BlkVersion() { return 1; }

__declspec(dllexport) void WINAPI BlkInit(const BlkHost* h) {
    if (!h) return;
    g_hs = *h;
    g_dpi = h->dpi > 0 ? h->dpi : 96;
    g_round = h->round;
    cBg = (COLORREF)h->bg;
    cPanel = (COLORREF)h->panel;
    cPanelHi = (COLORREF)h->panelHi;
    cAccent = (COLORREF)h->accent;
    cBorder = (COLORREF)h->border;
    cText = (COLORREF)h->text;
    cDim = (COLORREF)h->dim;
    // 宿主给的字体留着当参考，但字号得按这边 DPI 重新算，直接借来的 HFONT 跨模块不安全
    {
        LOGFONTW lf;
        ZeroMemory(&lf, sizeof(lf));
        if (h->fontUI && GetObjectW((HFONT)h->fontUI, sizeof(lf), &lf) > 0) {
            lf.lfHeight = MulDiv(lf.lfHeight, g_dpi, 96);
            if (g_fUI) DeleteObject(g_fUI);
            g_fUI = CreateFontIndirectW(&lf);
        }
    }
    if (!g_fUI) g_fUI = MkFont(10, FW_NORMAL, L"Microsoft YaHei UI");
    if (g_brBack) DeleteObject(g_brBack);
    g_brBack = CreateSolidBrush(cBg);
    if (g_view) InvalidateRect(g_view, NULL, TRUE);
}

__declspec(dllexport) HWND WINAPI BlkCreate(HWND parent, const wchar_t* code, int len,
                                            BLK_CB cb, void* ctx) {
    g_cb = cb;
    g_ctx = ctx;
    static bool cls = false;
    if (!cls) {
        WNDCLASSW c;
        ZeroMemory(&c, sizeof(c));
        c.lpfnWndProc = BlocksProc;
        c.hInstance = g_inst;
        c.hCursor = LoadCursor(NULL, IDC_ARROW);
        c.lpszClassName = L"PyBlocksView2";
        RegisterClassW(&c);
        cls = true;
    }
    BlocksLoadText(code, len);
    g_view = CreateWindowExW(0, L"PyBlocksView2", L"", WS_CHILD | WS_CLIPCHILDREN,
                             0, 0, 100, 100, parent, NULL, g_inst, NULL);
    if (!g_view) return NULL;
    g_blkScroll = 0;
    return g_view;
}

__declspec(dllexport) void WINAPI BlkLoad(HWND view, const wchar_t* code, int len) {
    if (view) g_view = view;
    BlocksLoadText(code, len);
    BlocksActivateImpl();
}

__declspec(dllexport) void WINAPI BlkDestroy() {
    if (g_hBlkEdit) { DestroyWindow(g_hBlkEdit); g_hBlkEdit = NULL; }
    if (g_view) { DestroyWindow(g_view); g_view = NULL; }
    g_blkRows.clear();
    g_blkCards.clear();
}
}
