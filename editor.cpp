// ============================================================
//  Python 编辑器 —— Win32 C++ 单文件实现，零外部依赖
//  编译：g++ -std=c++17 -O2 -s -municode -mwindows editor.cpp editor_res.o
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
#include <commctrl.h>
#include <commdlg.h>
#include <richedit.h>
#include <objbase.h>
#include <richole.h>
#include <tom.h>
#include <sys/stat.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdarg.h>
#include <string>
#include <vector>
#include <cwctype>
#include <cstring>
#include <wchar.h>
#include <cmath>
#include <cstdlib>
#include <algorithm>
#include <winver.h>
#include <wincrypt.h>

#include <knownfolders.h>

// ---------------- 配色 ----------------
#include "theme.h"
#include "updjson.h"
#include "verfile.h"
#include "hostsopt.h"
#include "logjanitor.h"
#include "startupcheck.h"
#include "integrity.h"
static COLORREF C_BG        = RGB(24, 25, 30);
static COLORREF C_PANEL     = RGB(32, 34, 41);
static COLORREF C_PANEL_HI  = RGB(45, 48, 58);
static COLORREF C_BORDER    = RGB(54, 58, 70);
static COLORREF C_TEXT      = RGB(214, 219, 229);
static COLORREF C_DIM       = RGB(124, 132, 150);
static COLORREF C_EDIT_BG   = RGB(30, 32, 39);
static COLORREF C_ACCENT    = RGB(59, 130, 246);
static COLORREF C_ACCENT_HI = RGB(80, 148, 255);
static COLORREF C_GUTTER    = RGB(26, 28, 34);
static COLORREF C_OUT_BG    = RGB(17, 18, 22);
static COLORREF C_OUT_TEXT  = RGB(120, 200, 170);   // 输出区正文色
static COLORREF C_ERR       = RGB(255, 110, 100);   // 报错标红色

// 语法高亮（随主题在深浅两套之间切换）
static COLORREF H_KEYWORD   = RGB(198, 120, 221);
static COLORREF H_BUILTIN   = RGB(86, 182, 194);
static COLORREF H_STRING    = RGB(206, 145, 120);
static COLORREF H_COMMENT   = RGB(106, 153, 85);
static COLORREF H_NUMBER    = RGB(181, 206, 168);
static COLORREF H_DECORATOR = RGB(224, 200, 130);
static COLORREF H_DEFNAME   = RGB(220, 220, 190);

static void SetHighlightColors(bool light) {
    if (light) {
        H_KEYWORD   = RGB(0, 92, 197);
        H_BUILTIN   = RGB(38, 127, 153);
        H_STRING    = RGB(163, 21, 21);
        H_COMMENT   = RGB(0, 128, 64);
        H_NUMBER    = RGB(9, 122, 82);
        H_DECORATOR = RGB(128, 90, 0);
        H_DEFNAME   = RGB(121, 94, 38);
        C_OUT_TEXT  = RGB(24, 108, 62);
        C_ERR       = RGB(190, 32, 32);
    } else {
        H_KEYWORD   = RGB(198, 120, 221);
        H_BUILTIN   = RGB(86, 182, 194);
        H_STRING    = RGB(206, 145, 120);
        H_COMMENT   = RGB(106, 153, 85);
        H_NUMBER    = RGB(181, 206, 168);
        H_DECORATOR = RGB(224, 200, 130);
        H_DEFNAME   = RGB(220, 220, 190);
        C_OUT_TEXT  = RGB(120, 200, 170);
        C_ERR       = RGB(255, 110, 100);
    }
}

// 按 prefs 里的主题设置重算整套颜色
static void ApplyThemeColors() {
    C_ACCENT    = theme::LoadAccent();
    C_ACCENT_HI = theme::Shade(C_ACCENT, 22);
    int mode = theme::LoadMode();
    if (mode == THEME_CUSTOM) {
        COLORREF c = theme::LoadCustomColor();
        bool light = theme::EffectiveLight(mode);
        C_BG = c;
        C_PANEL      = theme::Shade(c, light ? -10 : 14);
        C_PANEL_HI   = theme::Shade(c, light ? -20 : 26);
        C_BORDER     = theme::Shade(c, light ? -34 : 40);
        C_EDIT_BG    = theme::Shade(c, light ? 6 : 8);
        C_OUT_BG     = theme::Shade(c, light ? -8 : -6);
        C_GUTTER     = theme::Shade(c, light ? -14 : 4);
        C_TEXT       = light ? RGB(28, 32, 40) : RGB(230, 232, 238);
        C_DIM        = light ? RGB(110, 118, 130) : RGB(150, 156, 168);
        SetHighlightColors(light);
        return;
    }
    bool light = theme::EffectiveLight(mode);
    if (light) {
        C_BG        = RGB(246, 247, 249);
        C_PANEL     = RGB(255, 255, 255);
        C_PANEL_HI  = RGB(236, 239, 244);
        C_BORDER    = RGB(214, 219, 227);
        C_TEXT      = RGB(28, 32, 40);
        C_DIM       = RGB(116, 124, 138);
        C_EDIT_BG   = RGB(255, 255, 255);
        C_OUT_BG    = RGB(250, 251, 253);
        C_GUTTER    = RGB(240, 242, 246);
    } else {
        C_BG        = RGB(24, 25, 30);
        C_PANEL     = RGB(32, 34, 41);
        C_PANEL_HI  = RGB(45, 48, 58);
        C_BORDER    = RGB(54, 58, 70);
        C_TEXT      = RGB(214, 219, 229);
        C_DIM       = RGB(124, 132, 150);
        C_EDIT_BG   = RGB(30, 32, 39);
        C_OUT_BG    = RGB(17, 18, 22);
        C_GUTTER    = RGB(26, 28, 34);
    }
    SetHighlightColors(light);
}

// ---------------- 控件 ID ----------------
#define ID_EDIT        1001
#define ID_OUT         1002
#define ID_GUTTER      1003
#define ID_SPLIT       1004
#define ID_STATUS      1005
#define ID_INPUT       1006
#define ID_TABS        1007

// 页面容器
#define ID_PAGE_HOME   1101
#define ID_PAGE_LIB    1102
#define ID_PAGE_SET    1103

// 顶部右侧页面导航
#define ID_NAV_HOME    2011
#define ID_NAV_EDIT    2012
#define ID_NAV_LIB     2013
#define ID_NAV_SET     2014
#define ID_NAV_BLOCKS  2015   // 「代码块」组件装了才有这个按钮
#define ID_NAV_FIRST   2011
#define ID_NAV_LAST    2015

// 首页按钮
#define ID_HOME_NEW     2101
#define ID_HOME_OPEN    2102
#define ID_HOME_PACK    2103
#define ID_HOME_PY      2104

// 库页面
#define ID_LIB_LIST     2201
#define ID_LIB_REFRESH  2202
#define ID_LIB_NAME     2203
#define ID_LIB_INSTALL  2204

// 设置页面
#define ID_SET_PY       2301
#define ID_SET_DETECT   2302
#define ID_SET_OPENAPP  2303
#define ID_SET_OPENLOG  2304
#define ID_SET_BIG      2305
#define ID_SET_SMALL    2306
#define ID_SET_INFO     2307
#define ID_SET_MODE     2308
#define ID_CMPPANEL    1010
#define ID_PAGE_FIRST   2101
#define ID_PAGE_LAST    2399

#define IDM_PAGE_HOME   3030
#define IDM_PAGE_EDIT   3031
#define IDM_PAGE_LIB    3032
#define IDM_PAGE_SET    3033

#define WM_APP_LIBTEXT  (WM_APP + 16)
#define WM_APP_LIBDONE  (WM_APP + 17)

#define ID_BTN_NEW     2001
#define ID_BTN_OPEN    2002
#define ID_BTN_SAVE    2003
#define ID_BTN_RUN     2004
#define ID_BTN_STOP    2005
#define ID_BTN_CLEAR   2006
#define ID_BTN_PACK    2007
#define ID_BTN_TOEDIT  2008
#define ID_BTN_CMP     2009
#define ID_BTN_COPYLOG 2010
#define ID_BTN_COPYERR 2022
#define ID_ANNOUNCE    2030
#define ID_BTN_ENC     2020
#define ID_BTN_PYBC    2023
#define ID_BTN_FIRST   2001
#define ID_BTN_LAST    2023

#define IDM_NEW        3001
#define IDM_OPEN       3002
#define IDM_SAVE       3003
#define IDM_SAVEAS     3004
#define IDM_EXIT       3005
#define IDM_RUN        3006
#define IDM_STOP       3007
#define IDM_CLEAROUT   3008
#define IDM_ABOUT      3009
#define IDM_PYTHON     3010
#define IDM_UNDO       3011
#define IDM_REDO       3012
#define IDM_CUT        3013
#define IDM_COPY       3014
#define IDM_PASTE      3015
#define IDM_SELECTALL  3016
#define IDM_FONT_BIG   3017
#define IDM_FONT_SMALL 3018
#define IDM_CLOSETAB   3019
#define IDM_NEXTAB     3020
#define IDM_PACK       3021
#define IDM_INSTALLPY  3022
#define IDM_CMP        3023
#define IDM_PYVER      3024
#define IDM_TIDYVARS   3025
#define IDM_ENCTOGGLE  3026
#define IDM_CHECKUPDATE 3027
#define IDM_FIND       3028
#define IDM_REPLACE    3029
#define IDM_GOTO       3030
#define IDM_PYBC       3040
#define IDM_RUN_DIRECT 3041
#define WM_APP_PYBCOPEN (WM_APP + 77)
#define WM_APP_TAB     (WM_APP + 12)
#define WM_APP_HILITE  (WM_APP + 13)
#define WM_APP_CLEANMOD (WM_APP + 14)
#define WM_APP_PYDONE  (WM_APP + 15)

#include "version.h"
#define V_S1(x) #x
#define V_S(x) V_S1(x)          // 两级：先把 VER_MAJOR 展开成 1，再字符串化
#define V_W(x) L"" V_S(x)
static void ClearErrMark();
#define APP_VERSION PYEDIT_FULL_VER_W
#define APP_VERSION_FULL  APP_VERSION
#if VER_MAJOR == 0
#define APP_VERSION_LABEL APP_VERSION L"" " 测试版"
#define APP_VERSION_TAG   L"" "（测试版）"
#else
#define APP_VERSION_LABEL APP_VERSION
#define APP_VERSION_TAG   L""
#endif

#define APP_VER_ASCII PYEDIT_FULL_VER_A
#define APP_VER       APP_VERSION
#define APP_VER_FULL  APP_VERSION
#define APP_VER_TEXT  APP_VERSION_LABEL

#define WM_APP_OUTPUT  (WM_APP + 10)
#define WM_APP_DONE    (WM_APP + 11)
#define WM_APP_OUTLIMIT (WM_APP + 18)
#define IDT_HIGHLIGHT  100
#define IDT_PREFS      101
#define IDT_OUTFLUSH   103   // 输出刷新用定时器驱动，避免消息队列被日志挤爆
#define IDT_RUNFOLLOW  102   // 运行时每 200ms 把日志钉到最底部
#define IDT_SESS       104   // 会话定时落盘
#define IDT_SHOWFIX    105   // 启动后兜底把窗口从“意外最小化”里拉出来
#define IDT_UPDATE     106   // 启动 4 秒后自动查一次更新（24 小时内只查一次）
#define IDT_UPDSTATE   107   // 等 Updater.exe /silent 把结果写进 update.state
#define IDT_UPDWATCH   108
#define IDT_COMPWATCH  109   // 盯「代码块」组件在不在，装/卸了立刻反映到导航
#define IDT_SURVEY     111   // 每分钟检查是否该邀请填调查问卷（Beta 专属）
static void SurveyMaybePrompt(HWND hWnd);
#define IDT_SELFTEST   110   // /selftest：自检用独立编号（原 109 与 IDT_COMPWATCH 撞车，导致主窗口每 2.5 秒被当自检销毁）

// 自动更新：后台线程只做网络，界面相关的活全部 PostMessage 回主线程做
#define WM_UPD_FOUND  (WM_APP + 73)   // lParam = new std::string(json 文本)
#define WM_UPD_FAIL   (WM_APP + 74)   // 三个源一个都没连上
#define WM_UPD_READY  (WM_APP + 75)   // wParam = 1 下载成功；lParam = new std::wstring(安装包路径)
static bool  g_updInteractive = false;   // 这次是手动点的，还是启动后自动查的
static bool  g_updBusy = false;          // 正在查 / 正在下，别重复起线程
static bool  g_updDownloading = false;   // 已经进入下载阶段（这阶段不复位 busy）
static DWORD g_updBusyTick = 0;          // busy 是什么时候置上的，看门狗用
static DWORD g_updChildTick = 0;         // Updater.exe /silent 是什么时候拉起来的
static bool  g_selftest = false;         // 命令行带 /selftest：正常初始化，然后静默退出
static std::string  g_updUrl;            // 待下载的安装包地址
static std::string  g_updVer;            // 待安装的版本号
static std::string  g_updSha;            // 清单里的 sha256，空表示这版清单没带
static std::wstring g_updOldTitle;       // 下载期间被临时改掉的窗口标题
static void HandleUpdateJson(const std::string& plain, bool interactive);
static void ApplyDownloadedSetup(const std::wstring& file, bool ok);
static FILETIME g_prefsStamp = {0, 0};   // prefs.ini 的最后写入时间，用来热重载主题/字号
static bool g_prefsStampValid = false;

// ---------------- 全局 ----------------
static HINSTANCE g_hInst = NULL;
static HWND g_hMain = NULL;
static HWND g_hEdit = NULL;
static HWND g_hOut = NULL;
static HWND g_hGutter = NULL;
static HWND g_hSplit = NULL;
static HWND g_hStatus = NULL;
static HWND g_hInput = NULL;        // 运行时的"输入"行
static HANDLE g_inWrite = NULL;      // 子进程 stdin 的写端
static void PyTrimOld(HWND owner, bool ask);
static HWND g_hBtns[10] = {0};
static bool g_lastRunHadError = false;
static bool g_outputLimitShown = false;

// ---- 代码补全（手动选择）----
static HWND g_hCmp = NULL;        // 补全面板窗口
static bool g_cmpOpen = false;    // 面板是否展开
static bool g_cmpEnabled = true;   // 设置里可以整个关掉代码补全
static void CmpReposition();       // 把面板摆到光标下面（实现见文件后部）
static int  g_cmpTab = 0;         // 0=代码片段 1=名字
static int  g_cmpScroll = 0;      // 面板滚动行
static int  g_cmpHot = -1;        // 悬停行
static void CmpSetOpen(bool open);
static bool g_cmpUserNav = false;
static void CmpRefresh();
static void CmpMoveSel(int delta);
static void CmpInsertSelected();
static int  g_cmpCount = 0;      // 当前筛选出来的条数
static bool g_cmpSkipSpace = false;   // Ctrl+空格触发时把随之而来的空格字符吃掉

static HMENU  g_hMenu = NULL;
static HACCEL g_hAccel = NULL;

static HFONT g_fontUI = NULL;
static HFONT g_fontEditor = NULL;
static HFONT g_fontGutter = NULL;
static HFONT g_fontPlus = NULL;   // 标签栏那颗加号，比正文大一点才像个按钮
static HFONT g_fontOut = NULL;    // 日志区等宽字体：跟主程序字号走，但要能在 72 之前收住
static HFONT g_fontNav = NULL;    // 右上角「编辑器 / 库 / 设置」：比正文小两号，别喧宾夺主
static HBRUSH g_brBg = NULL;
static HWND   g_hBlocks = NULL;    // 「代码块」组件的块视图（组件装了才建）
static void   BlocksActivate();    // 切文件/进代码块时重新摊一遍积木
static void   BlocksEnsureWnd(HWND parent);
static HPEN   g_penBorder = NULL;
static HBRUSH g_brEditMain = NULL;   // 主窗口里 EDIT 的背景刷（热换主题时要重建）
static HBRUSH g_brPromptEdit = NULL; // 保存小窗里 EDIT 的背景刷
static HBRUSH g_brEditPage = NULL;   // 页面里 EDIT 的背景刷
static HICON  g_hIconBig = NULL;
static HICON  g_hIconSmall = NULL;

static WNDPROC g_oldEditProc = NULL;

static std::wstring g_filePath;
static bool g_modified = false;
static bool g_loading = false;

// ---------------- 多标签文档 ----------------
struct Doc {
    std::wstring path;      // 空 = 还没保存过
    std::wstring name;      // 标签上显示的名字
    std::wstring text;      // 切走时缓存的正文
    bool  modified;
    bool  encrypted;        // 这个标签对应的文件是否加密保存
    std::wstring password;  // 加密文件的密码（只在内存里）
    int pybcFmt = 0;         // 0=普通 .py，1=带标记源码（原生可读），2=字节码二进制（原生不可读）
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
static std::vector<int>  g_tabIndexMap;
// 标签栏末尾的「＋」按钮（跟资源管理器一样，最后一个标签后面跟一个加号）
static RECT g_tabAddRect = {0, 0, 0, 0};
static bool g_tabAddHover = false;

static std::wstring g_pythonPath;
static std::wstring FindPython();
static void DetectPython(bool verbose);
static bool BuildPybcFromSource(const std::string& srcUtf8, std::string& outRaw, std::wstring& errMsg);
static std::wstring g_pythonVer;

static int g_dpi = 96;
static int g_outHeight = 178;
static int g_fontPt = 11;
static int g_btnHover = 0;

// ---------------- 页面（首页 / 编辑器 / 库 / 设置） ----------------
static int   g_page = 0;              // 0=编辑器 1=首页 2=库 3=设置
static bool  g_runView = false;       // 运行视图：上半日志 / 下半输入
static bool  g_openModeRun = false;   // 默认打开方式：true=直接运行 false=编辑
static int   g_openModeKind = 0;      // 0=编辑，1=编辑器内运行，2=直连 Python 运行（不经启动器包装）
static bool  g_pybcUnlock = false;    // 隐藏开关：设置里版本号连点两次解锁「字节码工坊」
static bool  g_runDirectMode = false; // 运行菜单里可切：直连 python.exe 管道喂代码运行（不套临时包装脚本）
static bool  g_openPybcOnStart = false;
static bool  g_pybcWndOpen = false;
static HWND  g_hNav[4] = {0};
static HWND  g_hPgHome = NULL;
static HWND  g_hPgLib = NULL;
static HWND  g_hPgSet = NULL;
static HWND  g_hHomeTitle = NULL;
static HWND  g_hHomeSub = NULL;
static HWND  g_hHomeDesc = NULL;
static HWND  g_hHomeEnv = NULL;
static HWND  g_hLibList = NULL;
static HWND  g_hLibName = NULL;
static HWND  g_hLibHint = NULL;
static HWND  g_hSetInfo = NULL;
static volatile LONG g_libBusy = 0;
static bool  g_libLoaded = false;
static int   g_libMore = 0;           // 1=列表 2=安装
static std::wstring g_libPending;
static HWND  g_hHomeBtns[4] = {0};
static HWND  g_hLibBtns[3] = {0};
static HWND  g_hSetBtns[7] = {0};

static PROCESS_INFORMATION g_pi;
static bool g_running = false;
static void PumpUI();
static HANDLE g_hReadPipe = NULL;
static DWORD  g_runSeq = 0;           // 每次运行递增：上一轮的结束消息绝不能停掉这一轮

// ---------------- 小工具 ----------------
static void Log(const wchar_t* fmt, ...) {
    wchar_t path[MAX_PATH];
    GetTempPathW(MAX_PATH, path);
    wcscat_s(path, L"pyedit_log.txt");
    FILE* f = NULL;
    struct _stat64 st;
    if (_wstat64(path, &st) == 0 && st.st_size > 2 * 1024 * 1024) {
        // 临时诊断日志超过 2MB 就重开一份，别陪用户跑几年把盘吃满
        f = NULL;
        _wfopen_s(&f, path, L"w, ccs=UTF-8");
    } else {
        _wfopen_s(&f, path, L"a, ccs=UTF-8");
    }
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfwprintf(f, fmt, ap);
    va_end(ap);
    fwprintf(f, L"\n");
    fclose(f);
}

// 后台线程句柄用完立刻关：线程结束以后系统才能回收它的内核对象，别留着攒句柄
static bool RunDetached(LPTHREAD_START_ROUTINE fn, LPVOID arg) {
    HANDLE h = CreateThread(NULL, 0, fn, arg, 0, NULL);
    if (!h) return false;
    CloseHandle(h);
    return true;
}

static int S(int v) { return MulDiv(v, g_dpi, 96); }

static HFONT MakeFont(int pt, int weight, const wchar_t* face) {
    LOGFONTW lf;
    ZeroMemory(&lf, sizeof(lf));
    lf.lfHeight = -MulDiv(pt, g_dpi, 72);
    lf.lfWidth = 0;
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
    if (face && face[0]) wcsncpy_s(lf.lfFaceName, face, _TRUNCATE);
    else wcscpy_s(lf.lfFaceName, L"Segoe UI");
    return CreateFontIndirectW(&lf);
}

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    if (n <= 0) return std::string();
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, NULL, NULL);
    return s;
}

// 逐字符解码：管道里的数据是「边跑边来」的，随时可能停在半个汉字上。
// 以前整段交给 MultiByteToWideChar，一旦有一个坏字节就返回 0 —— 整批输出全没了，
// 界面上就是「循环打印却一个字都不出」；偶尔截在半个字上，就只剩一个乱码字。
// 现在坏字节只替换成 U+FFFD，前后正常内容照样显示。
static std::wstring BytesToWideUtf8(const char* p, int n) {
    if (n <= 0) return std::wstring();
    std::wstring out;
    out.reserve((size_t)n);
    int i = 0;
    while (i < n) {
        unsigned char c = (unsigned char)p[i];
        int need = 0;
        if (c < 0x80)            need = 1;
        else if ((c & 0xE0) == 0xC0) need = 2;
        else if ((c & 0xF0) == 0xE0) need = 3;
        else if ((c & 0xF8) == 0xF0) need = 4;
        else { out.push_back((wchar_t)0xFFFD); i++; continue; }
        if (i + need > n) { out.push_back((wchar_t)0xFFFD); break; }
        int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p + i, need, NULL, 0);
        if (len <= 0) { out.push_back((wchar_t)0xFFFD); i++; continue; }
        std::wstring t((size_t)len, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p + i, need, &t[0], len);
        out += t;
        i += need;
    }
    return out;
}

// 批次被切开时，末尾那个还没写完的多字节字符先存这儿，等下一批拼上再解码
static std::string g_outU8Tail;

// 从 cut 往前退到 UTF-8 字符边界，别把一个汉字劈两半
static size_t Utf8SafeCut(const std::string& s, size_t cut) {
    if (cut >= s.size()) return s.size();
    while (cut > 0 && ((unsigned char)s[cut] & 0xC0) == 0x80) cut--;
    return cut;
}

static std::wstring ACPToWide(const std::string& s, UINT cp) {
    if (s.empty()) return std::wstring();
    int len = MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), NULL, 0);
    if (len <= 0) return std::wstring();
    std::wstring w((size_t)len, L'\0');
    MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), &w[0], len);
    return w;
}

static bool ReadWholeFile(const std::wstring& path, std::string& out) {
    out.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0 ||
        sz.QuadPart > 32LL * 1024 * 1024) { CloseHandle(h); return false; }
    out.reserve((size_t)sz.QuadPart);
    char buf[65536];
    for (;;) {
        DWORD got = 0;
        if (!ReadFile(h, buf, sizeof(buf), &got, NULL)) {
            // 网络盘 / 同步盘读到一半出错时，绝不能让半截内容冒充整文件，回头把原文覆盖掉
            out.clear();
            CloseHandle(h);
            return false;
        }
        if (got == 0) break;
        out.append(buf, got);
        if (out.size() > 32u * 1024u * 1024u) { out.clear(); CloseHandle(h); return false; }
    }
    CloseHandle(h);
    return true;
}

static bool WriteWholeFile(const std::wstring& path, const std::string& data) {
    // 先写独立临时文件再原子替换：临时名带 PID + 线程号，两个窗口同时存盘互不抢 .tmp；
    // 必须核对写入字节数，写一半出错绝不 MoveFile 覆盖掉磁盘上的原文
    std::wstring tmp = path + L".tmp" + std::to_wstring(GetCurrentProcessId()) +
                       L"_" + std::to_wstring(GetCurrentThreadId());
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        BOOL ok = TRUE;
        size_t off = 0;
        while (off < data.size()) {
            DWORD chunk = (DWORD)((data.size() - off) > 1024u * 1024u ? 1024u * 1024u : (data.size() - off));
            written = 0;
            ok = WriteFile(h, data.data() + off, chunk, &written, NULL);
            if (!ok || written != chunk) { ok = FALSE; break; }
            off += written;
        }
        CloseHandle(h);
        if (!ok) { DeleteFileW(tmp.c_str()); return false; }
        if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
        // 目标被别的程序短暂占用时不拿半截文件冒险，清掉临时文件报失败
        DeleteFileW(tmp.c_str());
        return false;
    }
    // 临时文件建不出来（只读目录之类）才退回直接写，同样核对每个分块的字节数
    h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, NULL,
                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    size_t off = 0;
    while (off < data.size()) {
        DWORD chunk = (DWORD)((data.size() - off) > 1024u * 1024u ? 1024u * 1024u : (data.size() - off));
        DWORD written = 0;
        if (!WriteFile(h, data.data() + off, chunk, &written, NULL) || written != chunk) { ok = false; break; }
        off += written;
    }
    CloseHandle(h);
    return ok;
}

// ---------------- 加密文件（AES-256-CBC，文件头 PYENC01） ----------------
// 正常 .py 不会以这 8 个字节开头；打开时先扫文件头，命中就要求输密码解密
static const unsigned char kEncMagic[8] = {'P','Y','E','N','C','0','1',0x1A};

static bool IsEncryptedBytes(const std::string& raw) {
    return raw.size() >= 8 + 16 + 4 &&
           memcmp(raw.data(), kEncMagic, sizeof(kEncMagic)) == 0;
}

static bool InitAesKey(const std::wstring& password, const unsigned char* iv,
                       HCRYPTKEY& key, HCRYPTPROV& prov) {
    key = 0;
    prov = 0;
    if (!CryptAcquireContextW(&prov, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT))
        return false;
    HCRYPTHASH hash = 0;
    if (!CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hash)) {
        CryptReleaseContext(prov, 0);
        prov = 0;
        return false;
    }
    std::string pw = WideToUtf8(password);
    if (!CryptHashData(hash, (const BYTE*)pw.data(), (DWORD)pw.size(), 0) ||
        !CryptDeriveKey(prov, CALG_AES_256, hash, 0, &key)) {
        CryptDestroyHash(hash);
        CryptReleaseContext(prov, 0);
        prov = 0;
        key = 0;
        return false;
    }
    CryptDestroyHash(hash);
    if (!CryptSetKeyParam(key, KP_IV, iv, 0)) {
        CryptDestroyKey(key);
        CryptReleaseContext(prov, 0);
        prov = 0;
        key = 0;
        return false;
    }
    return true;
}

static bool EncryptBytes(const std::string& plain, const std::wstring& password, std::string& out) {
    if (password.empty()) return false;
    HCRYPTPROV prov = 0;
    if (!CryptAcquireContextW(&prov, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT))
        return false;
    unsigned char iv[16] = {0};
    bool ok = CryptGenRandom(prov, sizeof(iv), iv) != FALSE;
    if (ok) {
        HCRYPTKEY key = 0;
        HCRYPTPROV keyProv = 0;
        ok = InitAesKey(password, iv, key, keyProv);
        if (ok) {
            size_t need = 4 + plain.size();
            size_t padded = (need + 15) & ~(size_t)15;
            std::vector<BYTE> buf(padded + 16, 0);
            DWORD pfx = (DWORD)plain.size();
            memcpy(&buf[0], &pfx, 4);
            if (!plain.empty()) memcpy(&buf[4], plain.data(), plain.size());
            DWORD len = (DWORD)need;
            DWORD cap = (DWORD)buf.size();
            ok = CryptEncrypt(key, 0, TRUE, 0, &buf[0], &len, cap) != FALSE;
            if (ok) {
                out.assign((size_t)sizeof(kEncMagic), 0);
                memcpy(&out[0], kEncMagic, sizeof(kEncMagic));
                out.append((const char*)iv, sizeof(iv));
                out.append((const char*)&buf[0], (size_t)len);
            }
            CryptDestroyKey(key);
            CryptReleaseContext(keyProv, 0);
        }
    }
    CryptReleaseContext(prov, 0);
    return ok;
}

static bool DecryptBytes(const std::string& raw, const std::wstring& password, std::string& plain) {
    if (raw.size() < sizeof(kEncMagic) + 16 + 16) return false;
    const unsigned char* iv = (const unsigned char*)raw.data() + sizeof(kEncMagic);
    size_t clen = raw.size() - sizeof(kEncMagic) - 16;
    std::vector<BYTE> buf(clen + 16, 0);
    memcpy(&buf[0], raw.data() + sizeof(kEncMagic) + 16, clen);
    HCRYPTKEY key = 0;
    HCRYPTPROV prov = 0;
    if (!InitAesKey(password, iv, key, prov)) return false;
    DWORD len = (DWORD)clen;
    bool ok = CryptDecrypt(key, 0, TRUE, 0, &buf[0], &len) != FALSE;
    if (ok && len >= 4) {
        DWORD n = 0;
        memcpy(&n, &buf[0], 4);
        if (n <= len - 4 && n <= 32u * 1024u * 1024u) {
            plain.assign((const char*)&buf[4], (size_t)n);
        } else {
            ok = false;
        }
    } else {
        ok = false;
    }
    CryptDestroyKey(key);
    CryptReleaseContext(prov, 0);
    return ok;
}

// 看起来不像文本？加密后的密文就是这样：一堆 0 字节和乱码。
// 用来兜住“旧版加密过的文件（没有文件头）”——不能当源码打开，否则一保存就毁了
static bool LooksBinary(const std::string& raw) {
    if (raw.empty()) return false;
    size_t ctrl = 0;
    for (size_t i = 0; i < raw.size(); i++) {
        unsigned char c = (unsigned char)raw[i];
        if (c == 0) return true;                       // 正常文本不会有 0 字节
        if (c < 0x09 || (c > 0x0D && c < 0x20)) ctrl++;
    }
    // 再看 UTF-8 断得多不多：中文源码是完全合法的 UTF-8，密文基本没几个合法字符
    size_t bad = 0, pos = 0;
    while (pos < raw.size()) {
        unsigned char u = (unsigned char)raw[pos];
        int need;
        if (u < 0x80) need = 0;
        else if (u >= 0xC2 && u <= 0xDF) need = 1;
        else if (u >= 0xE0 && u <= 0xEF) need = 2;
        else if (u >= 0xF0 && u <= 0xF4) need = 3;
        else { bad++; pos++; continue; }
        if (pos + (size_t)need >= raw.size()) { bad++; break; }
        for (int k = 1; k <= need; k++)
            if (((unsigned char)raw[pos + k] & 0xC0) != 0x80) { bad++; break; }
        pos += (size_t)need + 1;
    }
    if (!(ctrl * 20 > raw.size() || bad * 100 > raw.size())) return false;
    // 还可能是 GBK 老文件：按 936 能完整解出来就是文本，不是密文
    int need = MultiByteToWideChar(936, MB_ERR_INVALID_CHARS, raw.data(),
                                   (int)raw.size(), NULL, 0);
    return need <= 0;
}

// 旧格式兜底：没有 PYENC01 头，直接从第 0 字节当 IV
static bool DecryptBytesRaw(const std::string& raw, const std::wstring& password, std::string& plain) {
    if (raw.size() < 16 + 16) return false;
    const unsigned char* iv = (const unsigned char*)raw.data();
    size_t clen = raw.size() - 16;
    std::vector<BYTE> buf(clen + 16, 0);
    memcpy(&buf[0], raw.data() + 16, clen);
    HCRYPTKEY key = 0;
    HCRYPTPROV prov = 0;
    if (!InitAesKey(password, iv, key, prov)) return false;
    DWORD len = (DWORD)clen;
    bool ok = CryptDecrypt(key, 0, TRUE, 0, &buf[0], &len) != FALSE;
    if (ok && len >= 4) {
        DWORD n = 0;
        memcpy(&n, &buf[0], 4);
        if (n <= len - 4 && n <= 32u * 1024u * 1024u) plain.assign((const char*)&buf[4], (size_t)n);
        else ok = false;
    } else {
        ok = false;
    }
    CryptDestroyKey(key);
    CryptReleaseContext(prov, 0);
    return ok;
}

// 带头的试一遍，不行再按旧的无头格式试一遍
static bool DecryptBytesAny(const std::string& raw, const std::wstring& password, std::string& plain) {
    if (IsEncryptedBytes(raw) && DecryptBytes(raw, password, plain)) return true;
    return DecryptBytesRaw(raw, password, plain);
}

static std::wstring GetEditText() {
    GETTEXTLENGTHEX gtl;
    gtl.flags = GTL_DEFAULT;
    gtl.codepage = 1200;
    int len = (int)SendMessageW(g_hEdit, EM_GETTEXTLENGTHEX, (WPARAM)&gtl, 0);
    if (len <= 0) return std::wstring();
    std::wstring buf((size_t)len + 2, L'\0');
    GETTEXTEX gt;
    ZeroMemory(&gt, sizeof(gt));
    gt.cb = (DWORD)(((size_t)len + 1) * sizeof(wchar_t));
    gt.flags = GT_DEFAULT;
    gt.codepage = 1200;
    LRESULT got = SendMessageW(g_hEdit, EM_GETTEXTEX, (WPARAM)&gt, (LPARAM)&buf[0]);
    if (got > 0) buf.resize((size_t)got); else buf.clear();
    return buf;
}

static void SetEditText(const std::wstring& text) {
    g_loading = true;
    SendMessageW(g_hEdit, WM_SETTEXT, 0, (LPARAM)text.c_str());
    g_loading = false;
}

// ---------------- 日志文件 ----------------
static HANDLE g_logFile = INVALID_HANDLE_VALUE;
static std::wstring g_logPath;
static size_t g_logBytes = 0;

static std::wstring ResolveLogDir() {
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    wchar_t* slash = wcsrchr(self, L'\\');
    if (slash) *slash = 0;

    std::wstring d1 = std::wstring(self) + L"\\logs";
    CreateDirectoryW(d1.c_str(), NULL);
    if (PathFileExistsW(d1.c_str())) {
        std::wstring probe = d1 + L"\\.probe";
        HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, NULL,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
            DeleteFileW(probe.c_str());
            return d1;
        }
    }
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring base = std::wstring(lad) + L"\\PyEditor";
    CreateDirectoryW(base.c_str(), NULL);
    std::wstring d2 = base + L"\\logs";
    CreateDirectoryW(d2.c_str(), NULL);
    return d2;
}

static std::wstring LocalPyEditDir() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring base = std::wstring(lad) + L"\\PyEditor";
    CreateDirectoryW(base.c_str(), NULL);
    return base;
}

static void AppendPlainLogLine(const wchar_t* fileName, const std::wstring& msg) {
    std::wstring dir = LocalPyEditDir() + L"\\logs";
    CreateDirectoryW(dir.c_str(), NULL);
    std::wstring path = dir + L"\\" + fileName;
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t head[64];
    swprintf_s(head, L"[%04d-%02d-%02d %02d:%02d:%02d] ", st.wYear, st.wMonth, st.wDay,
               st.wHour, st.wMinute, st.wSecond);
    std::wstring line = std::wstring(head) + msg + L"\r\n";
    int n = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), (int)line.size(), NULL, 0, NULL, NULL);
    if (n > 0) {
        std::string u8(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, line.c_str(), (int)line.size(), &u8[0], n, NULL, NULL);
        DWORD w = 0; WriteFile(h, u8.data(), (DWORD)u8.size(), &w, NULL);
    }
    CloseHandle(h);
}

static void MarkCleanExit() {
    DWORD pid = GetCurrentProcessId();
    std::wstring p = LocalPyEditDir() + L"\\last_exit.txt";
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        char b[128];
        int n = sprintf_s(b, "pid=%lu clean=1\r\n", (unsigned long)pid);
        DWORD w = 0; WriteFile(h, b, (DWORD)n, &w, NULL);
        CloseHandle(h);
    }
    wchar_t m[128];
    swprintf_s(m, L"正常退出 pid=%lu（本次日志已压缩归档 .gz）", (unsigned long)pid);
    AppendPlainLogLine(L"guard_exit.log", m);
}

// 未处理异常兜底：崩溃退出前先往 crash.log 留一行异常码和地址，不再无声秒退
static LONG WINAPI CrashLogFilter(EXCEPTION_POINTERS* ep) {
    wchar_t msg[256] = L"";
    DWORD code = (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionCode : 0;
    ULONG_PTR addr = (ep && ep->ExceptionRecord) ? (ULONG_PTR)ep->ExceptionRecord->ExceptionAddress : 0;
    swprintf_s(msg, L"主程序发生未处理异常崩溃！pid=%lu 异常码=0x%08lX 地址=0x%llX",
               (unsigned long)GetCurrentProcessId(), (unsigned long)code, (unsigned long long)addr);
    AppendPlainLogLine(L"crash.log", msg);
    AppendPlainLogLine(L"guard_exit.log", msg);
    if (g_logFile != INVALID_HANDLE_VALUE) {
        CloseHandle(g_logFile);
        g_logFile = INVALID_HANDLE_VALUE;
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

static void LaunchCrashGuard() {
    wchar_t self[MAX_PATH] = L"";
    GetModuleFileNameW(NULL, self, MAX_PATH);
    std::wstring dir = self;
    size_t k = dir.find_last_of(L'\\');
    if (k != std::wstring::npos) dir = dir.substr(0, k);
    std::wstring g = dir + L"\\PyEditGuard.exe";
    if (GetFileAttributesW(g.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    ShellExecuteW(NULL, L"open", g.c_str(), NULL, dir.c_str(), SW_HIDE);
}

static void InitLog() {
    std::wstring d = ResolveLogDir();
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t name[128];
    // 每次启动独立日志文件（带时分秒和 PID）：旧实例残留不会再往同一文件里接着写
    swprintf_s(name, L"PyEdit-%04d-%02d-%02d_%02d%02d%02d-p%lu.log",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
               (unsigned long)GetCurrentProcessId());
    g_logPath = d + L"\\" + name;
    g_logFile = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (g_logFile != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER sz;
        if (GetFileSizeEx(g_logFile, &sz)) g_logBytes = (size_t)sz.QuadPart;
    }
}

static std::string g_logPending;
static void FlushLogPending(bool force);

static void LogText(const std::wstring& text) {
    if (g_logFile == INVALID_HANDLE_VALUE || text.empty()) return;
    if (g_logBytes > 8u * 1024u * 1024u) return;   // 日志文件最多 8MB，超了就不再落盘
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t stamp[40];
    swprintf_s(stamp, L"[%02d:%02d:%02d] ", st.wHour, st.wMinute, st.wSecond);

    std::string out;
    size_t pos = 0;
    while (true) {
        size_t nl = text.find(L'\n', pos);
        std::wstring line = (nl == std::wstring::npos) ? text.substr(pos)
                                                       : text.substr(pos, nl - pos);
        if (!line.empty())
            out += WideToUtf8(std::wstring(stamp) + line + L"\r\n");
        if (nl == std::wstring::npos) break;
        pos = nl + 1;
        if (pos >= text.size()) break;
    }
    // 批量落盘：以前每行一次 WriteFile，脚本狂 print 时一秒几万次系统调用，
    // 主线程全耗在写盘上，界面直接冻住（点停止都没反应）
    g_logPending += out;
    FlushLogPending(false);
}

static void FlushLogPending(bool force) {
    if (g_logFile == INVALID_HANDLE_VALUE || g_logPending.empty()) return;
    if (!force && g_logPending.size() < 64u * 1024u) return;
    DWORD wrote = 0, want = (DWORD)g_logPending.size();
    if (WriteFile(g_logFile, g_logPending.data(), want, &wrote, NULL)) g_logBytes += wrote;
    if (wrote == want || force || g_logPending.size() > 1024u * 1024u)
        g_logPending.clear();
}



static DWORD g_outFollowHold = 0;   // 用户手动上翻时，暂停 2.5 秒自动跟随
// 本轮运行的完整输出（界面只留尾巴，复制日志用这份全的；日志文件里另有一份）
static std::wstring g_outAll;
static const size_t kOutAllMax = 512u * 1024;   // 最多留最近 512K 字符（约 1MB 内存），够复制报错栈了
static WNDPROC g_oldOutProc = NULL;
// 程序自己发起的滚动不算“用户在上翻”，否则每刷一次日志都会把自己锁住 2.5 秒不动
static volatile LONG g_outSelfScroll = 0;

static bool IsWine() {
    static int st = -1;
    if (st < 0) {
        HMODULE nt = GetModuleHandleW(L"ntdll.dll");
        st = (nt && GetProcAddress(nt, "wine_get_version")) ? 1 : 0;
    }
    return st == 1;
}

// 把日志区钉到最底部。RichEdit 只发 EM_SCROLLCARET 经常不买账
// （尤其只读、没焦点的时候），所以几招一起上，最后在真机上直接改滚动位置
static void OutScrollToBottom() {
    if (!g_hOut) return;
    InterlockedExchange(&g_outSelfScroll, 1);
    // 滚到底只发两条消息：插入符移到末尾，再把滚动位置设成「无穷远」（控件自己夹到末尾）。
    // 以前还额外算 EM_GETLINECOUNT / EM_GETFIRSTVISIBLELINE，再补一次大数值的
    // EM_LINESCROLL —— 刷屏时等于每批都做一次全文统计 + 大跨度滚动，主线程一忙，
    // 鼠标就显示成转圈、画面出拖影，有时还滚过头看不到新文字。
    long len = (long)SendMessageW(g_hOut, WM_GETTEXTLENGTH, 0, 0);
    SendMessageW(g_hOut, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    if (!IsWine()) {
        // 老老实实让控件把自己滚到底：插入符在末尾 → 先保证它可见，再补一条 SB_BOTTOM。
        // 以前用 EM_SETSCROLLPOS 把 y 设成 0x7FFFFFFF，部分 RichEdit 版本会把这个位置
        // 当成「内容以下」，直接给你一片空白 —— 用户看到的就是「文字突然消失，
        // 得手动往上滑一下才重新出现」，而且之后再也不跟着滚了。
        SendMessageW(g_hOut, EM_SCROLLCARET, 0, 0);
        SendMessageW(g_hOut, WM_VSCROLL, SB_BOTTOM, 0);
    } else {
        SendMessageW(g_hOut, EM_LINESCROLL, 0, 0x7FFF);
    }
    InterlockedExchange(&g_outSelfScroll, 0);
}

static void OutFollowTick() {
    if (!g_hOut || !g_running) return;
    if ((long)(g_outFollowHold - GetTickCount()) > 0) return;   // 用户正在上翻
    CHARRANGE cr;
    SendMessageW(g_hOut, EM_EXGETSEL, 0, (LPARAM)&cr);
    if (cr.cpMin != cr.cpMax) return;                          // 正选着字，别动
    SCROLLINFO si;
    ZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL;
    if (GetScrollInfo(g_hOut, SB_VERT, &si) && si.nMax > 0) {
        if (si.nPos + (int)si.nPage >= si.nMax - 1) return;    // 已经在最底部
    }
    OutScrollToBottom();
}

static LRESULT CALLBACK OutSubProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    // 只有用户真的在往上翻才暂停跟随；SB_BOTTOM / 滚轮向下这些不算
    if (!g_outSelfScroll) {
        if (m == WM_MOUSEWHEEL) {
            if ((short)HIWORD(w) > 0) g_outFollowHold = GetTickCount() + 2500;
        } else if (m == WM_VSCROLL) {
            // 只认真正的用户操作：lParam 非 0 表示消息来自滚动条那个子窗口（点箭头/拖滑块）。
            // 控件自己滚（lParam==0）以前也会被当成“用户在上翻”，于是刷日志时视图被
            // 自己锁死 2.5 秒不动，看起来就像“非得再点一下才继续往下输出”。
            UINT code = LOWORD(w);
            if (l != 0 && (code == SB_LINEUP || code == SB_PAGEUP || code == SB_TOP || code == SB_THUMBTRACK))
                g_outFollowHold = GetTickCount() + 2500;
        } else if (m == WM_KEYDOWN) {
            int k = (int)w;
            if (k == VK_UP || k == VK_PRIOR || k == VK_HOME) g_outFollowHold = GetTickCount() + 2500;
        }
    }
    return CallWindowProcW(g_oldOutProc, h, m, w, l);
}

static void AppendOutput(const std::wstring& text) {
    if (!g_hOut) return;
    LogText(text);
    g_outAll += text;
    // 攒到 1.25 倍才裁回上限：别每来一小批就搬 1MB 字符串（以前每次追加都在做 O(N) memmove）
    if (g_outAll.size() > kOutAllMax + kOutAllMax / 4) {
        size_t cut = g_outAll.size() - kOutAllMax;
        size_t nl = g_outAll.find(L'\n', cut);
        g_outAll.erase(0, (nl == std::wstring::npos) ? cut : nl + 1);
    }
    bool follow = ((long)(g_outFollowHold - GetTickCount()) <= 0);
    // 只有用户本来就停在最底部时才自动跟随；往上翻着看日志时不要把他拽回去
    SCROLLINFO si;
    ZeroMemory(&si, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL;
    GetScrollInfo(g_hOut, SB_VERT, &si);
    bool atBottom = (si.nPos + (int)si.nPage >= si.nMax - 1);
    long len = (long)SendMessageW(g_hOut, WM_GETTEXTLENGTH, 0, 0);
    // 界面只留最后一小段（约 64KB）：日志永远停在「最新的在下面」，
    // 不用依赖 RichEdit 的滚动 API，全量内容在 g_outAll 和日志文件里
    // 界面只留最近一段。以前是「一超过 64K，每插一批就删 32K」：
// 输出一长，之后每一批都要整段重排一次 RichEdit，界面开始卡、文字成段消失、
// 鼠标在按钮上疯狂闪成等待光标。现在攒到 2 倍上限才裁一次，一次裁回上限。
    const long kKeep = 96 * 1024;
    if (len > kKeep * 2) {
        // 先记住用户当前的选区：裁掉最老的半截之后，把选区按偏移量平移回去，
        // 否则用户正选着日志、或者光标停在中间时会被强行跳到别处
        CHARRANGE cr;
        SendMessageW(g_hOut, EM_EXGETSEL, 0, (LPARAM)&cr);
        long cut = len - kKeep;
        // 别把 UTF-16 代理对（emoji 之类）劈成两半
        wchar_t chk[2] = { 0, 0 };
        SendMessageW(g_hOut, EM_SETSEL, (WPARAM)cut, (LPARAM)(cut + 1));
        SendMessageW(g_hOut, WM_GETTEXT, 2, (LPARAM)chk);
        if (chk[0] >= 0xDC00 && chk[0] <= 0xDFFF) cut++;
        SendMessageW(g_hOut, EM_SETSEL, 0, (LPARAM)cut);
        SendMessageW(g_hOut, EM_REPLACESEL, FALSE, (LPARAM)L"");
        len = (long)SendMessageW(g_hOut, WM_GETTEXTLENGTH, 0, 0);
        long a = cr.cpMin - cut, b = cr.cpMax - cut;
        if (a < 0) a = 0; if (b < 0) b = 0;
        if (a > len) a = len; if (b > len) b = len;
        if (b < a) b = a;
        cr.cpMin = a; cr.cpMax = b;
        SendMessageW(g_hOut, EM_EXSETSEL, 0, (LPARAM)&cr);
    }
    // 用户正翻着往上读的时候，插入符一动 RichEdit 会把他拽回底部，先记下滚动位置
    POINTL keepSp;
    ZeroMemory(&keepSp, sizeof(keepSp));
    bool keepScroll = false;
    if (!(follow || atBottom) && !IsWine())
        keepScroll = (SendMessageW(g_hOut, EM_GETSCROLLPOS, 0, (LPARAM)&keepSp) != 0);

    SendMessageW(g_hOut, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(g_hOut, EM_REPLACESEL, FALSE, (LPARAM)text.c_str());
    if (follow || atBottom) {
        // 刷屏时每批都整段滚一次太贵（这是之前主线程卡、光标转圈的另一半原因）：
        // 60ms 内只滚一次，剩下的交给运行时的 IDT_RUNFOLLOW 兜底
        static DWORD s_lastScroll = 0;
        DWORD nowTick = GetTickCount();
        if (nowTick - s_lastScroll >= 60) {
            s_lastScroll = nowTick;
            OutScrollToBottom();
        }
    }
    else if (keepScroll) SendMessageW(g_hOut, EM_SETSCROLLPOS, 0, (LPARAM)&keepSp);
    InvalidateRect(g_hOut, NULL, FALSE);
}

// 输出先塞进共享缓冲，主线程一次取走整批，避免刷屏时消息队列堆成几千条把界面拖死
static CRITICAL_SECTION g_outLock;
static bool g_outLockReady = false;
static std::string g_outPending;
static volatile LONG g_outMsgQueued = 0;

static void OutLockInit() {
    if (!g_outLockReady) { InitializeCriticalSection(&g_outLock); g_outLockReady = true; }
}
// 待显示缓冲的硬上限：界面刷得再慢也不能让它无限涨，否则脚本刷屏几秒钟
// 就能把内存吃光（Wine 下实测涨到 3GB 直接被系统杀掉）
static const size_t kOutPendMax = 512u * 1024u;
static volatile LONG g_outDropped = 0;    // 丢掉多少字节，DrainOutput 里报一条提示

static void OutPush(const std::string& data) {
    OutLockInit();
    bool dropped = false;
    EnterCriticalSection(&g_outLock);
    g_outPending += data;
    if (g_outPending.size() > kOutPendMax) {
        // 只留最新的尾部，老的直接扔：终端也是这么干的，滚动记录有上限
        size_t cut = g_outPending.size() - kOutPendMax / 2;
        // 别从 UTF-8 多字节字符中间切开
        while (cut < g_outPending.size() && (g_outPending[cut] & 0xC0) == 0x80) cut++;
        g_outPending.erase(0, cut);
        dropped = true;
    }
    LeaveCriticalSection(&g_outLock);
    if (dropped) InterlockedExchangeAdd(&g_outDropped, 1);
    // 不走 PostMessage：刷屏时消息队列会堆几千条 WM_APP_OUTPUT，把鼠标和按钮消息
    // 全压在后面，界面看着就是“死了、得再点一下”。
    // 改成 WM_TIMER 驱动：定时器是低优先级消息，只在队列空的时候才投递，
    // 用户点按钮 / 滚轮永远排在前面。
    if (InterlockedCompareExchange(&g_outMsgQueued, 1, 0) == 0)
        SetTimer(g_hMain, IDT_OUTFLUSH, 40, NULL);
}

// 终端里 \r 是「回到行首覆盖」：进度条、倒计时都靠它刷新，别当成换行刷屏
static void ClearCurOutLine() {
    if (!g_hOut) return;
    long len = (long)SendMessageW(g_hOut, WM_GETTEXTLENGTH, 0, 0);
    if (len <= 0) return;
    long from = len - 4096;
    if (from < 0) from = 0;
    SendMessageW(g_hOut, EM_SETSEL, (WPARAM)from, (LPARAM)len);
    static wchar_t tbuf[4200];
    ZeroMemory(tbuf, sizeof(tbuf));
    int n = (int)SendMessageW(g_hOut, EM_GETSELTEXT, 0, (LPARAM)tbuf);
    if (n <= 0) return;
    std::wstring tail(tbuf, (size_t)n);
    // RichEdit 内部把换行存成 \r，也兼容 \n；两种都认，否则整段 4KB 会被当成"当前行"删掉
    size_t p = tail.find_last_of(L"\r\n");
    long start;
    if (p != std::wstring::npos) {
        start = from + (long)p + 1;
    } else {
        // 这 4KB 里根本没有换行：说明当前行比 4KB 还长，只回删这一批，别把前面内容一起吃掉
        start = from;
    }
    if (start < 0) start = 0;
    if (start > len) start = len;
    SendMessageW(g_hOut, EM_SETSEL, (WPARAM)start, (LPARAM)len);
    SendMessageW(g_hOut, EM_REPLACESEL, FALSE, (LPARAM)L"");
}

// 脚本输出走这里：剥掉 ANSI 颜色码，处理 \r 回行首覆盖
static void TermWrite(const std::wstring& in) {
    if (!g_hOut || in.empty()) return;
    std::wstring out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); i++) {
        wchar_t c = in[i];
        if (c == 0x1B) {
            if (i + 1 < in.size() && in[i + 1] == L'[') {
                size_t j = i + 2;
                while (j < in.size() && (in[j] < 0x40 || in[j] > 0x7E)) j++;
                if (j < in.size()) j++;
                i = j - 1;
                continue;
            }
            if (i + 1 < in.size()) i++;
            continue;
        }
        if (c == L'\r') {
            if (i + 1 < in.size() && in[i + 1] == L'\n') { out.push_back(L'\n'); i++; }
            else {
                if (!out.empty()) { AppendOutput(out); out.clear(); }
                ClearCurOutLine();
            }
            continue;
        }
        out.push_back(c);
    }
    if (!out.empty()) AppendOutput(out);
}

static void DrainOutput() {
    InterlockedExchange(&g_outMsgQueued, 0);
    std::string batch;
    OutLockInit();
    EnterCriticalSection(&g_outLock);
    batch.swap(g_outPending);
    LeaveCriticalSection(&g_outLock);
    // 上一批剩下的半个汉字先接回来
    if (!g_outU8Tail.empty()) {
        batch.insert(0, g_outU8Tail);
        g_outU8Tail.clear();
    }
    // 一次最多吃 16KB：脚本刷屏时整批吞下去会把消息循环占死，
    // 点“停止”都点不动（界面直接冻住）。剩下的放回缓冲，自己再排一条消息继续吃，
    // 中间留出空隙让鼠标、按钮消息能插进来。切点必须落在字符边界上。
    if (batch.size() > 16 * 1024) {
        size_t cut = Utf8SafeCut(batch, 16 * 1024);
        if (cut == 0) cut = batch.size();          // 整批是一个超长字符，别切
        std::string rest = batch.substr(cut);
        batch.resize(cut);
        EnterCriticalSection(&g_outLock);
        g_outPending.insert(0, rest);
        if (g_outPending.size() > kOutPendMax) {
            // 超上限还是只留尾部（跟 OutPush 一个口径）
            size_t cut = g_outPending.size() - kOutPendMax / 2;
            g_outPending.erase(0, cut);
            InterlockedIncrement(&g_outDropped);
        }
        LeaveCriticalSection(&g_outLock);
        SetTimer(g_hMain, IDT_OUTFLUSH, 30, NULL);
    } else {
        // 吃干净了就把定时器停掉，别空转
        KillTimer(g_hMain, IDT_OUTFLUSH);
        InterlockedExchange(&g_outMsgQueued, 0);
    }
    // 末尾要是半个汉字（这次恰好停在中间），留到下一批拼接后再解码
    if (batch.size() >= 2) {
        size_t i = batch.size();
        size_t back = 0;
        while (i > 0 && back < 3 && ((unsigned char)batch[i - 1] & 0xC0) == 0x80) { i--; back++; }
        if (i > 0) {
            unsigned char lead = (unsigned char)batch[i - 1];
            size_t need = 0;
            if ((lead & 0xE0) == 0xC0) need = 2;
            else if ((lead & 0xF0) == 0xE0) need = 3;
            else if ((lead & 0xF8) == 0xF0) need = 4;
            if (need != 0 && batch.size() - (i - 1) < need) {
                g_outU8Tail.assign(batch, i - 1, std::string::npos);
                batch.resize(i - 1);
                if (g_outU8Tail.size() > 6) g_outU8Tail.clear();   // 防备脏数据卡住
            }
        }
    }
    if (!batch.empty()) TermWrite(BytesToWideUtf8(batch.data(), (int)batch.size()));
    // 刷得太快、界面积压不下时丢过内容，明说一句，别让用户以为程序少输出了
    LONG drop = InterlockedExchange(&g_outDropped, 0);
    if (drop > 0 && g_hOut) {
        long len = (long)SendMessageW(g_hOut, WM_GETTEXTLENGTH, 0, 0);
        SendMessageW(g_hOut, EM_SETSEL, (WPARAM)len, (LPARAM)len);
        SendMessageW(g_hOut, EM_REPLACESEL, FALSE,
                     (LPARAM)L"\n[输出太快，界面来不及画，中间一段没显示（日志文件里是全的）]\n");
    }
}

// 运行结束后：把报错那段（Traceback）在日志里直接标红，一眼能看到
static size_t FindErrorStart(const std::wstring& txt) {
    size_t pos = txt.rfind(L"Traceback (most recent call last)");
    if (pos == std::wstring::npos) {
        size_t e = txt.rfind(L"Error:");
        pos = (e == std::wstring::npos) ? std::wstring::npos : txt.rfind(L'\n', e);
        if (pos != std::wstring::npos) pos += 1;
        else if (e != std::wstring::npos) pos = e;
    }
    if (pos == std::wstring::npos) return pos;
    size_t lineStart = txt.rfind(L'\n', pos);
    return (lineStart == std::wstring::npos) ? 0 : lineStart + 1;
}

// 复制日志：errorsOnly=true 时只复制 Traceback/报错那一段。
// 复制的是本轮完整输出（g_outAll），不受界面只显示尾巴的影响；界面里剩下的那份作兜底
static bool CopyOutputText(bool errorsOnly) {
    std::wstring txt = g_outAll;
    if (txt.empty() && g_hOut) {
        long len = (long)SendMessageW(g_hOut, WM_GETTEXTLENGTH, 0, 0);
        txt.resize((size_t)len + 1);
        SendMessageW(g_hOut, WM_GETTEXT, (WPARAM)(len + 1), (LPARAM)txt.data());
        txt.resize((size_t)len);
    }
    if (txt.empty()) return false;
    if (errorsOnly) {
        size_t p = FindErrorStart(txt);
        if (p == std::wstring::npos) return false;
        txt = txt.substr(p);
    }
    if (!OpenClipboard(g_hMain)) return false;
    EmptyClipboard();
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (txt.size() + 1) * sizeof(wchar_t));
    if (hg) {
        void* dst = GlobalLock(hg);
        if (dst) {
            memcpy(dst, txt.c_str(), (txt.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(hg);
            SetClipboardData(CF_UNICODETEXT, hg);
        } else {
            GlobalFree(hg);
        }
    }
    CloseClipboard();
    // 别把焦点从底部输入行抢走：正在 input() 等输入时点复制日志，焦点一跳就敲不进字了
    if (g_runView && !g_running && g_hOut) SetFocus(g_hOut);
    return true;
}

// 运行结束后：把报错那段（Traceback）在日志里直接标红，一眼能看到
static bool MarkRuntimeErrors() {
    if (!g_hOut) return false;
    std::wstring txt;
    long len = (long)SendMessageW(g_hOut, WM_GETTEXTLENGTH, 0, 0);
    if (len <= 0) return false;
    txt.resize((size_t)len + 1);
    SendMessageW(g_hOut, WM_GETTEXT, (WPARAM)(len + 1), (LPARAM)txt.data());
    txt.resize((size_t)len);

    size_t pos = FindErrorStart(txt);
    if (pos == std::wstring::npos) return false;

    CHARFORMAT2W cf;
    ZeroMemory(&cf, sizeof(cf));
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR | CFM_BOLD;
    cf.dwEffects = CFE_BOLD;
    cf.crTextColor = C_ERR;
    SendMessageW(g_hOut, EM_SETSEL, (WPARAM)pos, (LPARAM)len);
    SendMessageW(g_hOut, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);

    CHARFORMAT2W cn;
    ZeroMemory(&cn, sizeof(cn));
    cn.cbSize = sizeof(cn);
    cn.dwMask = CFM_COLOR | CFM_BOLD;
    cn.crTextColor = C_OUT_TEXT;
    SendMessageW(g_hOut, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(g_hOut, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cn);

    Log(L"[run] errors highlighted");
    return true;
}

static void UpdateStatus();
static bool g_statusForce = false;  // 需要立刻覆盖状态栏缓存时置位

// ---------------- 语法高亮 ----------------
static const wchar_t* kKeywords[] = {
    L"def", L"class", L"if", L"elif", L"else", L"for", L"while", L"break", L"continue",
    L"return", L"import", L"from", L"as", L"try", L"except", L"finally", L"with",
    L"lambda", L"global", L"nonlocal", L"pass", L"raise", L"yield", L"assert", L"del",
    L"in", L"is", L"not", L"and", L"or", L"None", L"True", L"False", L"async", L"await",
    L"match", L"case", L"self", L"cls"
};
static const wchar_t* kBuiltins[] = {
    L"print", L"len", L"range", L"int", L"str", L"float", L"list", L"dict", L"set",
    L"tuple", L"bool", L"input", L"open", L"sum", L"max", L"min", L"sorted", L"enumerate",
    L"zip", L"map", L"filter", L"super", L"isinstance", L"type", L"abs", L"round",
    L"format", L"repr", L"id", L"iter", L"next", L"hasattr", L"getattr", L"setattr",
    L"Exception", L"ValueError", L"TypeError", L"KeyError", L"IndexError"
};

static bool InList(const wchar_t* s, int n, const wchar_t** list, int count) {
    for (int i = 0; i < count; i++) {
        int len = (int)wcslen(list[i]);
        if (len == n && wcsncmp(s, list[i], (size_t)n) == 0) return true;
    }
    return false;
}

static bool IsIdentStart(wchar_t c) { return iswalpha(c) || c == L'_' || (unsigned)c > 0x2E7F; }
static bool IsIdentChar(wchar_t c) { return iswalnum(c) || c == L'_' || (unsigned)c > 0x2E7F; }

// RichEdit 直接 EM_SETCHARFORMAT 会把每次高亮的几十上百次改色全塞进撤销栈：
// 一是 Ctrl+Z 先撤销一堆颜色再轮到文字，二是长文档敲一会儿撤销栈就吃掉几十上百 MB。
// 通过 ITextDocument::Undo(tomFalse/tomTrue) 暂停撤销记录，颜色照改、撤销栈干净。
static ITextDocument* g_tom = NULL;
static size_t g_hlCacheSize = (size_t)-1;
static unsigned g_hlCacheHash = 0;
static void ResetHighlightCache() { g_hlCacheSize = (size_t)-1; }
static bool TomTryInit() {
    if (g_tom || !g_hEdit) return g_tom != NULL;
    IRichEditOle* ole = NULL;
    if (SendMessageW(g_hEdit, EM_GETOLEINTERFACE, 0, (LPARAM)&ole) == 0 || !ole) return false;
    static const GUID kIidTextDoc =
        {0x8cc497c0, 0xa1df, 0x11ce, {0x80, 0x98, 0x00, 0xaa, 0x00, 0x47, 0xbe, 0x5d}};
    ITextDocument* doc = NULL;
    HRESULT hr = ole->QueryInterface(kIidTextDoc, (void**)&doc);
    ole->Release();
    if (FAILED(hr) || !doc) return false;
    g_tom = doc;
    return true;
}

struct UndoSuspend {
    bool active;
    UndoSuspend() : active(false) {
        if (TomTryInit() && g_tom->Undo(tomFalse, NULL) == S_OK) active = true;
    }
    ~UndoSuspend() {
        if (active && g_tom) g_tom->Undo(tomTrue, NULL);
    }
};

static void ApplyColor(int a, int b, COLORREF col) {
    CHARRANGE cr;
    cr.cpMin = (LONG)a;
    cr.cpMax = (LONG)b;
    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
    CHARFORMAT2W cf;
    ZeroMemory(&cf, sizeof(cf));
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = col;
    SendMessageW(g_hEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
}

static void ApplyBaseFormat() {
    if (!g_hEdit) return;
    UndoSuspend uScope;
    SendMessageW(g_hEdit, WM_SETREDRAW, FALSE, 0);
    BOOL modSave = (BOOL)SendMessageW(g_hEdit, EM_GETMODIFY, 0, 0);
    CHARRANGE selSave;
    ZeroMemory(&selSave, sizeof(selSave));
    SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&selSave);
    POINTL scrollSave;
    ZeroMemory(&scrollSave, sizeof(scrollSave));
    SendMessageW(g_hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&scrollSave);
    CHARRANGE all;
    all.cpMin = 0;
    all.cpMax = -1;
    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&all);
    CHARFORMAT2W cf;
    ZeroMemory(&cf, sizeof(cf));
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR | CFM_BOLD | CFM_ITALIC;
    cf.dwEffects = 0;
    wcsncpy_s(cf.szFaceName, L"Consolas", _TRUNCATE);
    cf.yHeight = (LONG)(g_fontPt * 20);
    cf.crTextColor = C_TEXT;
    SendMessageW(g_hEdit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    SendMessageW(g_hEdit, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
    // SCF_ALL 前把整篇选了一遍，这里必须还原，否则一改主题/字号整篇文字都是选中态
    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&selSave);
    SendMessageW(g_hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&scrollSave);
    SendMessageW(g_hEdit, EM_SETMODIFY, modSave, 0);
    SendMessageW(g_hEdit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_hEdit, NULL, TRUE);
}

static volatile bool g_fmtBusy = false;
struct FmtGuard {
    bool prev;
    FmtGuard() { prev = g_fmtBusy; g_fmtBusy = true; }
    ~FmtGuard() { g_fmtBusy = prev; }
};

static void Highlight() {
    FmtGuard guard;
    if (!g_hEdit) return;
    std::wstring text = GetEditText();
    if (text.size() > 150000) return;
    if (text.empty()) return;
    UndoSuspend uScope;

    // 文本没变就别重新着色：光标移动、点选、滚动都会把高亮定时器叫起来，
    // 每次都整篇重刷字符格式，文档一长就卡、拖动时出残影。
    {
        size_t& s_hlSize = g_hlCacheSize;
        unsigned& s_hlHash = g_hlCacheHash;
        unsigned hh = 2166136261u;
        for (size_t k = 0; k < text.size(); k++) {
            hh ^= (unsigned)text[k];
            hh *= 16777619u;
        }
        // 主题换色后文本没变也得重刷：把配色一起混进指纹
        hh ^= (unsigned)C_TEXT * 2654435761u;
        hh ^= (unsigned)H_KEYWORD * 40503u;
        hh ^= (unsigned)H_STRING * 7919u;
        if (text.size() == s_hlSize && hh == s_hlHash) return;
        s_hlSize = text.size();
        s_hlHash = hh;
    }

    SendMessageW(g_hEdit, WM_SETREDRAW, FALSE, 0);
    BOOL modSave = (BOOL)SendMessageW(g_hEdit, EM_GETMODIFY, 0, 0);

    CHARRANGE selSave;
    SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&selSave);
    POINTL scrollSave;
    ZeroMemory(&scrollSave, sizeof(scrollSave));
    SendMessageW(g_hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&scrollSave);

    int n = (int)text.size();
    CHARRANGE all;
    all.cpMin = 0;
    all.cpMax = (LONG)n;
    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&all);
    CHARFORMAT2W cf;
    ZeroMemory(&cf, sizeof(cf));
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_COLOR;
    cf.crTextColor = C_TEXT;
    SendMessageW(g_hEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);

    int afterDef = -10;
    int i = 0;
    while (i < n) {
        wchar_t c = text[i];

        if (c == L'#') {
            int j = i;
            while (j < n && text[j] != L'\n') j++;
            ApplyColor(i, j, H_COMMENT);
            i = j;
            continue;
        }

        if (c == L'\'' || c == L'"') {
            wchar_t q = c;
            bool triple = (i + 2 < n && text[i + 1] == q && text[i + 2] == q);
            int j = i + (triple ? 3 : 1);
            while (j < n) {
                if (text[j] == L'\\') { j += 2; continue; }
                if (triple) {
                    if (j + 2 < n && text[j] == q && text[j + 1] == q && text[j + 2] == q) { j += 3; break; }
                } else {
                    if (text[j] == q) { j++; break; }
                    if (text[j] == L'\n') break;
                }
                j++;
            }
            if (j > n) j = n;
            ApplyColor(i, j, H_STRING);
            i = j;
            continue;
        }

        if (iswdigit(c)) {
            int j = i;
            while (j < n) {
                wchar_t d = text[j];
                if (iswalnum(d) || d == L'_') { j++; continue; }
                if (d == L'.') {
                    if (j + 1 < n && iswdigit(text[j + 1])) { j++; continue; }
                }
                break;
            }
            ApplyColor(i, j, H_NUMBER);
            i = j;
            continue;
        }

        if (c == L'@' && i + 1 < n && IsIdentStart(text[i + 1])) {
            int j = i + 1;
            while (j < n && (IsIdentChar(text[j]) || text[j] == L'.')) j++;
            ApplyColor(i, j, H_DECORATOR);
            i = j;
            continue;
        }

        if (IsIdentStart(c)) {
            int j = i;
            while (j < n && IsIdentChar(text[j])) j++;
            int len = j - i;
            if (InList(text.c_str() + i, len, kKeywords, (int)(sizeof(kKeywords) / sizeof(kKeywords[0]))) ||
                InList(text.c_str() + i, len, kBuiltins, (int)(sizeof(kBuiltins) / sizeof(kBuiltins[0]))) ) {
                ApplyColor(i, j, H_KEYWORD);
            } else if (afterDef == i) {
                ApplyColor(i, j, H_DEFNAME);
            }
            afterDef = (len == 3 && wcsncmp(text.c_str() + i, L"def", 3) == 0) ? j + 1 : -10;
            i = j;
            continue;
        }

        i++;
    }

    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&selSave);
    SendMessageW(g_hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&scrollSave);
    // 把“接下来输入的字”的默认格式压回基础色，避免粘贴/键入继承上一处的颜色
    {
        CHARRANGE cur = selSave;
        cur.cpMin = cur.cpMax;
        SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&cur);
        CHARFORMAT2W base;
        ZeroMemory(&base, sizeof(base));
        base.cbSize = sizeof(base);
        base.dwMask = CFM_COLOR;
        base.crTextColor = C_TEXT;
        SendMessageW(g_hEdit, EM_SETCHARFORMAT, SCF_SELECTION | SCF_DEFAULT, (LPARAM)&base);
        SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&selSave);
    }
    // 选回光标后 RichEdit 可能把视图滚回插入点；这里最后再压一次原滚动位置
    SendMessageW(g_hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&scrollSave);
    SendMessageW(g_hEdit, EM_SETMODIFY, modSave, 0);
    SendMessageW(g_hEdit, WM_SETREDRAW, TRUE, 0);
    // 颜色是逐字符改的，只 invalidate 脏区会留下旧色块（表现为文字闪烁/发花）
    RedrawWindow(g_hEdit, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
    if (g_hGutter) InvalidateRect(g_hGutter, NULL, FALSE);
}

// ---------------- 状态栏 ----------------
static void UpdateStatus() {
    if (!g_hStatus || !g_hEdit) return;
    static std::wstring lastStatus;
    static std::wstring lastTitle;
    CHARRANGE crStat;
    crStat.cpMin = 0;
    crStat.cpMax = 0;
    SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&crStat);
    long selStart = (long)crStat.cpMin;
    int line = (int)SendMessageW(g_hEdit, EM_EXLINEFROMCHAR, 0, (LPARAM)selStart);
    int lineStart = (int)SendMessageW(g_hEdit, EM_LINEINDEX, (WPARAM)line, 0);
    int col = (int)selStart - lineStart;
    int totalLines = (int)SendMessageW(g_hEdit, EM_GETLINECOUNT, 0, 0);

    wchar_t buf[400];
    if (g_runView && g_page == 0) {
        if (g_pythonPath.empty())
            swprintf_s(buf, L"运行视图      未检测到 Python（点“帮助 → 检测 Python”）");
        else
            swprintf_s(buf, L"运行视图      Python %s      %d 行", g_pythonVer.c_str(), totalLines);
    } else if (g_page != 0) {
        const wchar_t* pn = (g_page == 2) ? L"库（pip）" : L"设置";
        if (g_pythonPath.empty())
            swprintf_s(buf, L"%s      未检测到 Python（点“帮助 → 检测 Python”）", pn);
        else
            swprintf_s(buf, L"%s      Python %s", pn, g_pythonVer.c_str());
    } else if (g_pythonPath.empty())
        swprintf_s(buf, L"第 %d 行，第 %d 列      %d 行      未检测到 Python（点“帮助 → 检测 Python”）",
                   line + 1, col + 1, totalLines);
    else
        swprintf_s(buf, L"第 %d 行，第 %d 列      %d 行      Python %s",
                   line + 1, col + 1, totalLines, g_pythonVer.c_str());
    if (g_statusForce || lastStatus != buf) {
        g_statusForce = false;
        lastStatus = buf;
        SetWindowTextW(g_hStatus, buf);
    }

    wchar_t title[600];
    std::wstring name = L"未命名.py";
    if (g_curDoc >= 0 && g_curDoc < (int)g_docs.size()) name = g_docs[g_curDoc].name;
    else if (!g_filePath.empty()) name = PathFindFileNameW(g_filePath.c_str());
    bool curEnc = (g_curDoc >= 0 && g_curDoc < (int)g_docs.size() && g_docs[g_curDoc].encrypted);
    swprintf_s(title, L"%s%s%s  —  Python 编辑器 %s",
               name.c_str(), g_modified ? L" *" : L"",
               curEnc ? L"  [已加密]" : ((g_curDoc >= 0 && g_curDoc < (int)g_docs.size() && g_docs[g_curDoc].pybcFmt == 2) ? L"  [字节码]" : ((g_curDoc >= 0 && g_curDoc < (int)g_docs.size() && g_docs[g_curDoc].pybcFmt == 1) ? L"  [已标记]" : L"")),
               APP_VERSION_LABEL);
    if (lastTitle != title) {
        lastTitle = title;
        SetWindowTextW(g_hMain, title);
    }

    static int lastLines = -1;
    if (g_hGutter && lastLines != totalLines) {
        lastLines = totalLines;
        InvalidateRect(g_hGutter, NULL, FALSE);
    }
}

// ---------------- 多标签：核心操作 ----------------
static void TabInvalidate() { if (g_hTabs) InvalidateRect(g_hTabs, NULL, TRUE); }

static bool g_hlPending = false;

static void LayoutAll();

static void OnEditorChanged() {
    if (g_loading || g_fmtBusy) return;
    if (g_curDoc < 0 || g_curDoc >= (int)g_docs.size()) return;
    // 用 RichEdit 自己的修改标记判断，避免每次按键都把整篇文本复制一遍（长文件会卡）
    if (SendMessageW(g_hEdit, EM_GETMODIFY, 0, 0) == 0) return;
    if (!g_modified) {
        g_modified = true;
        UpdateStatus();
    }
    if (g_curDoc >= 0 && g_curDoc < (int)g_docs.size())
        g_docs[g_curDoc].modified = true;
    TabInvalidate();
    // 高亮必须等 RichEdit 把这次输入处理完再做，否则 EM_SETCHARFORMAT 会被吞掉
    if (!g_hlPending) {
        g_hlPending = true;
        PostMessageW(g_hMain, WM_APP_HILITE, 0, 0);
    }
    // 行数跨过位数（9→10、99→100、999→1000）行号区得跟着变宽，不然大字号下会被切掉
    {
        static int lastDigits = 0;
        int lines = g_hEdit ? (int)SendMessageW(g_hEdit, EM_GETLINECOUNT, 0, 0) : 1;
        if (lines < 1) lines = 1;
        int d = 1;
        for (int n = lines; n >= 10; n /= 10) d++;
        if (d != lastDigits) { lastDigits = d; LayoutAll(); }
    }
}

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
    ResetHighlightCache();
    SendMessageW(g_hEdit, WM_SETTEXT, 0, (LPARAM)d.text.c_str());
    SendMessageW(g_hEdit, EM_EMPTYUNDOBUFFER, 0, 0);
    SendMessageW(g_hEdit, EM_SETMODIFY, FALSE, 0);
    CHARRANGE cr;
    cr.cpMin = d.selStart;
    cr.cpMax = d.selEnd;
    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(g_hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&d.scroll);
    ApplyBaseFormat();
    Highlight();
    // 打开或切换标签后不要整篇选中：把光标/选区还原到标签自己的位置
    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(g_hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&d.scroll);
    g_loading = false;
    g_modified = d.modified;
    SendMessageW(g_hEdit, EM_SETMODIFY, FALSE, 0);
    UpdateStatus();
    TabInvalidate();
}

static void SwitchToDoc(int idx);

static int AddDoc(const std::wstring& path, const std::wstring& text, bool modified) {
    SyncCurrentTab();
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
    Doc d;
    d.path = path;
    if (path.empty()) {
        wchar_t tmp[64];
        swprintf_s(tmp, L"未命名%d.py", g_untitledSeq++);
        d.name = tmp;
    } else {
        d.name = PathFindFileNameW(path.c_str());
    }
    d.text = text;
    d.modified = modified;
    d.encrypted = false;
    d.password.clear();
    d.selStart = 0;
    d.selEnd = 0;
    d.scroll.x = 0;
    d.scroll.y = 0;
    g_docs.push_back(d);
    g_curDoc = (int)g_docs.size() - 1;
    PushDocToEditor(g_curDoc);
    return g_curDoc;
}


// ---------------- 保存 / 重命名 小窗 ----------------
#define IDPYBC_MODE1  4201
#define IDPYBC_MODE2  4202
#define IDPYBC_FMT1   4203
#define IDPYBC_FMT2   4204
#define IDPYBC_OK     4205
#define IDPYBC_CANCEL 4206
#define IDP_NAME    4001
#define IDP_BROWSE  4002
#define IDP_OK      4003
#define IDP_CANCEL  4004
#define IDP_DIRTXT  4005

static HWND g_hPrompt = NULL;
static HWND g_hPromptEdit = NULL;
static std::wstring g_promptDir;
static std::wstring g_promptOut;
static bool g_promptDone = false, g_promptAccepted = false;
static const wchar_t* g_promptTitle = L"保存脚本";
static bool g_promptRenameMode = false;
static HBRUSH g_brPromptBg = NULL;

static std::wstring DefaultSaveDir() {
    wchar_t p[MAX_PATH] = L"";
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, p)) && p[0])
        return p;
    return L"C:\\";
}

static std::wstring DirNameOf(const std::wstring& p) {
    size_t k = p.find_last_of(L"\\/");
    if (k == std::wstring::npos) return DefaultSaveDir();
    std::wstring d = p.substr(0, k);
    if (d.size() == 2 && d[1] == L':') d += L"\\";
    return d;
}

static void PromptRefreshDirLabel() {
    if (!g_hPrompt) return;
    HWND dt = GetDlgItem(g_hPrompt, IDP_DIRTXT);
    if (!dt) return;
    if (g_promptRenameMode) {
        SetWindowTextW(dt, L"只改名字，原文件和内容都不动");
        return;
    }
    std::wstring t = L"保存到：" + g_promptDir;
    SetWindowTextW(dt, t.c_str());
}

static LRESULT CALLBACK PromptEnterProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                        UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wParam == VK_RETURN) {
        SendMessageW(GetParent(hWnd), WM_COMMAND, IDP_OK, 0);
        return 0;
    }
    if (msg == WM_KEYDOWN && wParam == VK_ESCAPE) {
        SendMessageW(GetParent(hWnd), WM_COMMAND, IDP_CANCEL, 0);
        return 0;
    }
    return DefSubclassProc(hWnd, msg, wParam, lParam);
}

static void PromptAccept() {
    wchar_t buf[MAX_PATH] = L"";
    GetWindowTextW(g_hPromptEdit, buf, MAX_PATH);
    std::wstring name = buf;
    while (!name.empty() && (name.front() == L' ' || name.front() == L'\t')) name.erase(name.begin());
    while (!name.empty() && (name.back() == L' ' || name.back() == L'\t')) name.pop_back();
    if (name.empty()) {
        MessageBoxW(g_hPrompt, L"请先填写文件名。", g_promptTitle, MB_ICONINFORMATION);
        SetFocus(g_hPromptEdit);
        return;
    }
    if (name.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos) {
        MessageBoxW(g_hPrompt, L"文件名里不能出现 \\ / : * ? \" < > | 这些字符。", g_promptTitle, MB_ICONWARNING);
        SetFocus(g_hPromptEdit);
        return;
    }
    if (name.find(L'.') == std::wstring::npos) name += L".py";
    if (name.size() > 100) {
        MessageBoxW(g_hPrompt, L"文件名太长，请短一些（100 个字符以内）。", g_promptTitle, MB_ICONWARNING);
        return;
    }
    g_promptOut = g_promptDir + L"\\" + name;
    g_promptAccepted = true;
    g_promptDone = true;
}

static LRESULT CALLBACK PromptProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND: {
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brPromptBg);
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brPromptBg);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_CREATE: {
        HFONT f = g_fontUI ? g_fontUI : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        HWND st = CreateWindowExW(0, L"STATIC", L"文件名：", WS_CHILD | WS_VISIBLE | SS_LEFT,
            S(18), S(24), S(76), S(22), hWnd, NULL, g_hInst, NULL);
        SendMessageW(st, WM_SETFONT, (WPARAM)f, TRUE);
        g_hPromptEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            S(96), S(20), S(396), S(26), hWnd, (HMENU)IDP_NAME, g_hInst, NULL);
        SendMessageW(g_hPromptEdit, WM_SETFONT, (WPARAM)f, TRUE);
        SetWindowSubclass(g_hPromptEdit, PromptEnterProc, 7, 0);
        HWND dt = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
            S(18), S(54), S(474), S(22), hWnd, (HMENU)IDP_DIRTXT, g_hInst, NULL);
        SendMessageW(dt, WM_SETFONT, (WPARAM)f, TRUE);
        struct { int id; const wchar_t* txt; int x; int w; } btns[3] = {
            {IDP_BROWSE, L"换个位置…", 18,  110},
            {IDP_OK,     g_promptRenameMode ? L"重命名" : L"保存", 320, 88},
            {IDP_CANCEL, L"取消",       418, 88}
        };
        for (int i = 0; i < 3; i++) {
            // 重命名只是改文件名，不该有“换个位置”，也不再留一个空按钮
            if (g_promptRenameMode && btns[i].id == IDP_BROWSE) continue;
            HWND hb = CreateWindowExW(0, L"BUTTON", btns[i].txt,
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                S(btns[i].x), S(140), S(btns[i].w), S(34), hWnd,
                (HMENU)(INT_PTR)btns[i].id, g_hInst, NULL);
            SendMessageW(hb, WM_SETFONT, (WPARAM)f, TRUE);
        }
        SetWindowTextW(dt, g_promptRenameMode ? L"只改名字，原文件和内容都不动"
                                              : (L"保存到：" + g_promptDir).c_str());
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, (HWND)lParam == GetDlgItem(hWnd, IDP_DIRTXT) ? C_DIM : C_TEXT);
        return (LRESULT)g_brPromptBg;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT_BG);
        if (!g_brPromptEdit) g_brPromptEdit = CreateSolidBrush(C_EDIT_BG);
        return (LRESULT)g_brPromptEdit;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDP_OK) { PromptAccept(); return 0; }
        if (id == IDP_CANCEL) { g_promptAccepted = false; g_promptDone = true; return 0; }
        if (id == IDP_BROWSE) {
            wchar_t path[MAX_PATH] = L"";
            GetWindowTextW(g_hPromptEdit, path, MAX_PATH);
            OPENFILENAMEW ofn;
            ZeroMemory(&ofn, sizeof(ofn));
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hWnd;
            ofn.lpstrFilter = L"Python 脚本 (*.py)\0*.py\0所有文件 (*.*)\0*.*\0";
            ofn.lpstrFile = path;
            ofn.nMaxFile = MAX_PATH;
            ofn.lpstrInitialDir = g_promptDir.c_str();
            ofn.lpstrDefExt = L"py";
            ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
            if (GetSaveFileNameW(&ofn)) {
                std::wstring full = path;
                g_promptDir = DirNameOf(full);
                SetWindowTextW(g_hPromptEdit, PathFindFileNameW(full.c_str()));
                PromptRefreshDirLabel();
                InvalidateRect(hWnd, NULL, TRUE);
            }
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        g_promptAccepted = false;
        g_promptDone = true;
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static bool ShowSavePrompt(const std::wstring& defName, const std::wstring& defDir, std::wstring& out,
                           const wchar_t* title = L"保存脚本", bool renameMode = false) {
    g_promptTitle = title;
    g_promptRenameMode = renameMode;
    static bool clsReg = false;
    if (!clsReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = PromptProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = NULL;
        wc.lpszClassName = L"PySavePrompt";
        RegisterClassExW(&wc);
        clsReg = true;
    }
    if (!g_brPromptBg) g_brPromptBg = CreateSolidBrush(C_PANEL);

    g_promptDir = defDir.empty() ? DefaultSaveDir() : defDir;
    g_promptOut.clear();
    g_promptDone = false;
    g_promptAccepted = false;

    RECT adj = {0, 0, S(520), S(190)};
    AdjustWindowRectEx(&adj, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
    int w = adj.right - adj.left, h = adj.bottom - adj.top;
    RECT pr = {0, 0, 0, 0};
    if (g_hMain) GetWindowRect(g_hMain, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    g_hPrompt = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"PySavePrompt", g_promptTitle,
        WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, w, h, NULL, NULL, g_hInst, NULL);
    if (!g_hPrompt) return false;
    std::wstring shown = defName;
    if (shown.empty()) shown = L"未命名.py";
    SetWindowTextW(g_hPromptEdit, shown.c_str());
    SendMessageW(g_hPromptEdit, EM_SETSEL, 0, (LPARAM)((int)wcslen(shown.c_str()) - 3 > 0 ? (int)wcslen(shown.c_str()) - 3 : 0));

    EnableWindow(g_hMain, FALSE);
    ShowWindow(g_hPrompt, SW_SHOW);
    SetForegroundWindow(g_hPrompt);
    SetFocus(g_hPromptEdit);

    MSG msg;
    while (!g_promptDone) {
        if (!GetMessageW(&msg, NULL, 0, 0)) break;
        if (msg.hwnd == g_hPrompt && IsDialogMessageW(g_hPrompt, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    DestroyWindow(g_hPrompt);
    g_hPrompt = NULL;
    g_hPromptEdit = NULL;
    EnableWindow(g_hMain, TRUE);
    SetForegroundWindow(g_hMain);

    if (g_promptAccepted) { out = g_promptOut; return true; }
    return false;
}

// ---------------- 密码输入小窗 ----------------
#define IDPW_EDIT  4101
#define IDPW_OK    4102
#define IDPW_CANCEL 4103

static HWND g_hPass = NULL;
static HWND g_hPassEdit = NULL;
static bool g_passDone = false, g_passAccepted = false;
static std::wstring g_passOut;
static HBRUSH g_brPassBg = NULL;

static LRESULT CALLBACK PassEnterProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                      UINT_PTR, DWORD_PTR) {
    if (msg == WM_KEYDOWN && wParam == VK_RETURN) {
        SendMessageW(GetParent(hWnd), WM_COMMAND, IDPW_OK, 0);
        return 0;
    }
    if (msg == WM_KEYDOWN && wParam == VK_ESCAPE) {
        SendMessageW(GetParent(hWnd), WM_COMMAND, IDPW_CANCEL, 0);
        return 0;
    }
    return DefSubclassProc(hWnd, msg, wParam, lParam);
}

static LRESULT CALLBACK PassProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND: {
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brPassBg);
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brPassBg);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_CREATE: {
        HFONT f = g_fontUI ? g_fontUI : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        HWND st = CreateWindowExW(0, L"STATIC", L"密码：", WS_CHILD | WS_VISIBLE | SS_LEFT,
            S(18), S(26), S(70), S(24), hWnd, NULL, g_hInst, NULL);
        SendMessageW(st, WM_SETFONT, (WPARAM)f, TRUE);
        g_hPassEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,
            S(92), S(22), S(300), S(28), hWnd, (HMENU)IDPW_EDIT, g_hInst, NULL);
        SendMessageW(g_hPassEdit, WM_SETFONT, (WPARAM)f, TRUE);
        SetWindowSubclass(g_hPassEdit, PassEnterProc, 8, 0);
        HWND ok = CreateWindowExW(0, L"BUTTON", L"确定",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            S(226), S(78), S(80), S(32), hWnd, (HMENU)IDPW_OK, g_hInst, NULL);
        SendMessageW(ok, WM_SETFONT, (WPARAM)f, TRUE);
        HWND cancel = CreateWindowExW(0, L"BUTTON", L"取消",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            S(314), S(78), S(80), S(32), hWnd, (HMENU)IDPW_CANCEL, g_hInst, NULL);
        SendMessageW(cancel, WM_SETFONT, (WPARAM)f, TRUE);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, C_TEXT);
        return (LRESULT)g_brPassBg;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT_BG);
        if (!g_brPromptEdit) g_brPromptEdit = CreateSolidBrush(C_EDIT_BG);
        return (LRESULT)g_brPromptEdit;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDPW_OK) {
            wchar_t buf[256] = L"";
            GetWindowTextW(g_hPassEdit, buf, 256);
            g_passOut = buf;
            if (g_passOut.empty()) {
                MessageBoxW(hWnd, L"密码不能为空。", L"加密", MB_ICONWARNING);
                SetFocus(g_hPassEdit);
                return 0;
            }
            g_passAccepted = true;
            g_passDone = true;
            return 0;
        }
        if (id == IDPW_CANCEL) {
            g_passAccepted = false;
            g_passDone = true;
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        g_passAccepted = false;
        g_passDone = true;
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static bool AskPassword(const wchar_t* title, std::wstring& out) {
    static bool clsReg = false;
    if (!clsReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = PassProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = NULL;
        wc.lpszClassName = L"PyPassPrompt";
        RegisterClassExW(&wc);
        clsReg = true;
    }
    if (!g_brPassBg) g_brPassBg = CreateSolidBrush(C_PANEL);

    g_passOut.clear();
    g_passDone = false;
    g_passAccepted = false;

    RECT adj = {0, 0, S(416), S(126)};
    AdjustWindowRectEx(&adj, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
    int w = adj.right - adj.left, h = adj.bottom - adj.top;
    RECT pr = {0, 0, 0, 0};
    if (g_hMain) GetWindowRect(g_hMain, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    g_hPass = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"PyPassPrompt", title,
        WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, w, h, NULL, NULL, g_hInst, NULL);
    if (!g_hPass) return false;

    EnableWindow(g_hMain, FALSE);
    ShowWindow(g_hPass, SW_SHOW);
    SetForegroundWindow(g_hPass);
    SetFocus(g_hPassEdit);

    MSG msg;
    while (!g_passDone) {
        if (!GetMessageW(&msg, NULL, 0, 0)) break;
        if (msg.hwnd == g_hPass && IsDialogMessageW(g_hPass, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    DestroyWindow(g_hPass);
    g_hPass = NULL;
    g_hPassEdit = NULL;
    EnableWindow(g_hMain, TRUE);
    SetForegroundWindow(g_hMain);

    if (g_passAccepted) { out = g_passOut; return true; }
    return false;
}

static const wchar_t* kNativeTagLine = L"# PyEdit-Native-Mode: 1";

static bool IsPybcBytes(const std::string& raw) {
    return raw.size() >= 24 && raw.compare(0, 4, "PYB2", 4) == 0;
}

static bool ExtractPybc(const std::string& raw, std::wstring& outSrcW, std::string& outBc) {
    if (!IsPybcBytes(raw)) return false;
    auto rd32 = [&](size_t off) -> unsigned {
        const unsigned char* p = (const unsigned char*)raw.data() + off;
        return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
    };
    unsigned bcLen = rd32(8);
    if (bcLen == 0 || 12ull + bcLen + 4ull > raw.size()) return false;
    unsigned srcLen = rd32(12 + bcLen);
    if (12ull + bcLen + 4ull + srcLen > raw.size()) return false;
    outBc.assign(raw.data() + 12, bcLen);
    std::wstring w = BytesToWideUtf8(raw.data() + 16 + bcLen, (int)srcLen);
    std::wstring c; c.reserve(w.size() + 16);
    for (size_t k = 0; k < w.size(); k++) {
        if (w[k] == L'\r') { if (k + 1 < w.size() && w[k + 1] == L'\n') continue; c += L"\r\n"; }
        else if (w[k] == L'\n') c += L"\r\n";
        else c.push_back(w[k]);
    }
    outSrcW.swap(c);
    return true;
}

static bool IsTaggedNative(const std::wstring& text) {
    std::wstring head = text.substr(0, text.size() > 300 ? 300 : text.size());
    return head.find(kNativeTagLine) != std::wstring::npos;
}

static std::wstring TagNativeSource(const std::wstring& src) {
    if (IsTaggedNative(src)) return src;
    std::wstring norm;
    norm.reserve(src.size() + 64);
    for (size_t k = 0; k < src.size(); k++) {
        if (src[k] == L'\r') { if (k + 1 < src.size() && src[k + 1] == L'\n') continue; norm += L"\r\n"; }
        else if (src[k] == L'\n') norm += L"\r\n";
        else norm.push_back(src[k]);
    }
    return std::wstring(L"# -*- coding: utf-8 -*-\r\n") + kNativeTagLine + L"\r\n" + norm;
}


static bool SaveDoc(int idx, bool saveAs) {    if (idx < 0 || idx >= (int)g_docs.size()) return false;
    if (idx == g_curDoc) SyncCurrentTab();
    Doc& d = g_docs[idx];

    std::wstring target = d.path;
    if (saveAs || target.empty()) {
        std::wstring dir = d.path.empty() ? DefaultSaveDir() : DirNameOf(d.path);
        std::wstring out;
        if (!ShowSavePrompt(d.name, dir, out)) return false;
        target = out;
    }

    if (d.pybcFmt == 2 && d.encrypted) {
        MessageBoxW(g_hMain, L"这个文件同时设了加密密码和字节码格式，先取消加密再存成字节码。",
                    L"保存", MB_ICONWARNING);
        return false;
    }
    std::wstring saveText = (d.pybcFmt == 1 && !d.encrypted) ? TagNativeSource(d.text) : d.text;
    std::string utf8 = WideToUtf8(saveText);
    std::string outData;
    if (d.pybcFmt == 2 && !d.encrypted) {
        std::wstring err;
        if (!BuildPybcFromSource(utf8, outData, err)) {
            MessageBoxW(g_hMain, (L"字节码编译失败，原文件未改动：\n\n" + err).c_str(),
                        L"保存失败", MB_ICONERROR);
            return false;
        }
    } else if (d.encrypted) {
        if (d.password.empty()) {
            std::wstring pw;
            if (!AskPassword(L"输入加密密码", pw)) return false;
            d.password = pw;
        }
        if (!EncryptBytes(utf8, d.password, outData)) {
            MessageBoxW(g_hMain, L"加密失败：系统加密组件不可用。", L"保存失败", MB_ICONERROR);
            return false;
        }
    } else {
        outData = utf8;
    }
    if (!WriteWholeFile(target, outData)) {
            MessageBoxW(g_hMain, L"写入失败，请检查文件是否被占用或没有写入权限。", L"保存失败", MB_ICONERROR);
        return false;
    }
    d.path = target;
    d.name = PathFindFileNameW(target.c_str());
    d.text = saveText;
    d.modified = false;
    if (idx == g_curDoc) {
        g_filePath = target;
        g_modified = false;
        if (g_curDoc >= 0 && g_curDoc < (int)g_docs.size()) g_docs[g_curDoc].modified = false;
        SendMessageW(g_hEdit, EM_SETMODIFY, FALSE, 0);
        UpdateStatus();
    }
    TabInvalidate();
    PostMessageW(g_hMain, WM_APP_CLEANMOD, (WPARAM)idx, 0);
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

static void RenameTab(int idx) {
    if (idx < 0 || idx >= (int)g_docs.size()) return;
    if (idx == g_curDoc) SyncCurrentTab();
    Doc& d = g_docs[idx];
    std::wstring dir = d.path.empty() ? DefaultSaveDir() : DirNameOf(d.path);
    std::wstring out;
    if (!ShowSavePrompt(d.name, dir, out, L"重命名标签", true)) return;
    std::wstring newName = PathFindFileNameW(out.c_str());

    if (d.path.empty()) {
        // 还没保存：只改标签上显示的名字
        d.name = newName;
        TabInvalidate();
        return;
    }

    // 已保存：同目录下改名（内容不动）
    std::wstring newPath = DirNameOf(d.path) + L"\\" + newName;
    if (_wcsicmp(newPath.c_str(), d.path.c_str()) == 0) {
        d.name = newName;
        TabInvalidate();
        return;
    }
    if (!MoveFileW(d.path.c_str(), newPath.c_str())) {
        MessageBoxW(g_hMain, L"重命名失败，可能目标文件已存在或被占用。", L"重命名", MB_ICONWARNING);
        return;
    }
    d.path = newPath;
    d.name = newName;
    if (idx == g_curDoc) {
        g_filePath = newPath;
        UpdateStatus();
    }
    TabInvalidate();
    PostMessageW(g_hMain, WM_APP_CLEANMOD, (WPARAM)idx, 0);
}

static void RenameDoc(int idx) {
    if (idx < 0 || idx >= (int)g_docs.size()) return;
    if (idx == g_curDoc) SyncCurrentTab();
    Doc& d = g_docs[idx];
    std::wstring dir = d.path.empty() ? DefaultSaveDir() : DirNameOf(d.path);
    std::wstring out;
    if (!ShowSavePrompt(d.name, dir, out, L"另存为", false)) return;
    if (!d.path.empty() && _wcsicmp(d.path.c_str(), out.c_str()) == 0) return;
    std::string utf8 = WideToUtf8(d.text);
    if (!WriteWholeFile(out, utf8)) {
        MessageBoxW(g_hMain, L"写入失败，请检查目录权限或文件是否被占用。", L"保存失败", MB_ICONERROR);
        return;
    }
    std::wstring old = d.path;
    d.path = out;
    d.name = PathFindFileNameW(out.c_str());
    d.modified = false;
    // 另存为：保留原文件，不删
    if (idx == g_curDoc) {
        g_filePath = out;
        g_modified = false;
        SendMessageW(g_hEdit, EM_SETMODIFY, FALSE, 0);
        UpdateStatus();
    }
    TabInvalidate();
    PostMessageW(g_hMain, WM_APP_CLEANMOD, (WPARAM)idx, 0);
}

static void SwitchToDoc(int idx) {
    if (idx < 0 || idx >= (int)g_docs.size() || idx == g_curDoc) return;
    SyncCurrentTab();
    g_curDoc = idx;
    PushDocToEditor(idx);
    // 站在积木页里换文件：画布得跟着换，不然永远显示第一篇
    if (g_page == 4) { BlocksActivate(); return; }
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
    // 标签页的字用小两号的导航字体：主程序字号是给代码区看的，标签跟着一样大就太吵了
    HFONT oldFont = (HFONT)SelectObject(dc, g_fontNav ? g_fontNav : g_fontUI);
    g_tabRects.clear();
    g_tabCloseRects.clear();
    g_tabIndexMap.clear();
    g_tabAddRect.left = g_tabAddRect.right = g_tabAddRect.top = g_tabAddRect.bottom = 0;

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

        if (!cur) {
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

    // 当前标签跑出视野时自动滚回来，新建/切换标签后不会“看不见自己”
    {
        int curL = INT_MAX, curR = INT_MIN;
        for (int k = 0; k < (int)g_tabIndexMap.size(); k++) {
            if (g_tabIndexMap[k] == g_curDoc) {
                if (g_tabRects[k].left < curL) curL = g_tabRects[k].left;
                if (g_tabRects[k].right > curR) curR = g_tabRects[k].right;
            }
        }
        if (curL != INT_MAX) {
            int margin = S(8);
            bool changed = false;
            if (curR > rc.right - margin) {
                g_tabScroll += curR - (rc.right - margin);
                changed = true;
            } else if (curL < margin) {
                g_tabScroll -= margin - curL;
                if (g_tabScroll < 0) g_tabScroll = 0;
                changed = true;
            }
            // 偏移变了：再排一次重绘让标签落到正确位置（第二次进来已对齐，不会循环）
            if (changed && g_hTabs) InvalidateRect(g_hTabs, NULL, TRUE);
        }
    }

    // 最后一个标签后面的「＋」：点一下直接开一个新标签（跟资源管理器一个套路）
    {
        int wbtn = S(30);
        int bx = x + S(2);
        if (bx + wbtn > rc.right - S(6)) bx = rc.right - S(6) - wbtn;  // 标签太多挤不下就贴右边，保证永远点得到
        if (bx < S(2)) bx = S(2);
        RECT ar;
        ar.left = bx; ar.right = bx + wbtn; ar.top = y; ar.bottom = y + hgt;
        g_tabAddRect = ar;

        // 只留一个加号，不画任何边框：之前那个方框把它框成了一颗按钮，太笨重
        HBRUSH br = CreateSolidBrush(C_BG);
        FillRect(dc, &ar, br);
        DeleteObject(br);

        SetTextColor(dc, g_tabAddHover ? C_ACCENT : C_DIM);
        HGDIOBJ oldFont2 = SelectObject(dc, g_fontPlus);
        RECT tr2 = ar;
        tr2.top += S(1);          // 加号在字框里偏低，往上提一像素视觉上才居中
        DrawTextW(dc, L"+", 1, &tr2, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
        SelectObject(dc, oldFont2);
    }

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
        if (g_tabAddRect.right > g_tabAddRect.left &&
            mx >= g_tabAddRect.left && mx < g_tabAddRect.right &&
            my >= g_tabAddRect.top && my < g_tabAddRect.bottom) {
            SendMessageW(g_hMain, WM_COMMAND, IDM_NEW, 0);   // ＋ = 新建标签
            return 0;
        }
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
    case WM_LBUTTONDBLCLK: {
        int mx = (int)(short)LOWORD(lParam);
        int my = (int)(short)HIWORD(lParam);
        for (int k = 0; k < (int)g_tabRects.size(); k++) {
            RECT r = g_tabRects[k];
            if (mx >= r.left && mx < r.right && my >= r.top && my < r.bottom) {
                // 双击标签 = 重命名标签（另存为走右键菜单，别混）
                SendMessageW(g_hMain, WM_APP_TAB, 4, (LPARAM)g_tabIndexMap[k]);
                return 0;
            }
        }
        return 0;
    }
    case WM_RBUTTONUP: {
        int mx = (int)(short)LOWORD(lParam);
        int my = (int)(short)HIWORD(lParam);
        int idx = -1;
        for (int k = 0; k < (int)g_tabRects.size(); k++) {
            RECT r = g_tabRects[k];
            if (mx >= r.left && mx < r.right && my >= r.top && my < r.bottom) { idx = g_tabIndexMap[k]; break; }
        }
        HMENU m = CreatePopupMenu();
        if (idx >= 0) {
            AppendMenuW(m, MF_STRING, 4, L"重命名标签");
            AppendMenuW(m, MF_STRING, 5, L"另存为...");
            AppendMenuW(m, MF_STRING, 2, L"关闭这个标签");
            AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            AppendMenuW(m, MF_STRING, 3, L"新建标签");
        } else {
            AppendMenuW(m, MF_STRING, 3, L"新建标签");
        }
        POINT pt;
        GetCursorPos(&pt);
        SetForegroundWindow(g_hMain);
        int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_hMain, NULL);
        DestroyMenu(m);
        if (cmd == 3) SendMessageW(g_hMain, WM_COMMAND, IDM_NEW, 0);
        else if (cmd == 4 && idx >= 0) SendMessageW(g_hMain, WM_APP_TAB, 4, (LPARAM)idx);
        else if (cmd == 5 && idx >= 0) SendMessageW(g_hMain, WM_APP_TAB, 3, (LPARAM)idx);
        else if (cmd == 2 && idx >= 0) SendMessageW(g_hMain, WM_APP_TAB, 2, (LPARAM)idx);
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
        bool addHover = (g_tabAddRect.right > g_tabAddRect.left &&
                         mx >= g_tabAddRect.left && mx < g_tabAddRect.right &&
                         my >= g_tabAddRect.top && my < g_tabAddRect.bottom);
        if (hover != g_tabHover || addHover != g_tabAddHover) {
            g_tabHover = hover;
            g_tabAddHover = addHover;
            InvalidateRect(hWnd, NULL, TRUE);
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        g_tabScroll -= ((short)HIWORD(wParam));
        if (g_tabScroll < 0) g_tabScroll = 0;
        InvalidateRect(hWnd, NULL, TRUE);
        return 0;
    }
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// ---------------- 文件 ----------------
static bool ConfirmDiscard();

static void OpenSmart(const std::wstring& path);

// ══ 会话：关掉再开，标签、未保存内容、光标位置都还原 ═══════════
static std::wstring PrefsPath();
static void StartUpdateCheck(bool interactive);
static void AutoUpdateTick();
static void PollUpdState();
static std::wstring UpdStatePath();
static std::wstring UpdStampPath();
static std::wstring HttpGetTextTo(const std::wstring& url, const wchar_t* tmpName);
static void EnsureVersionFile();
static void SelfCheckInstall();
static void ShowPage(int p);

// 每个窗口实例认领一个“槽位”。槽位用独占句柄锁住：
// 进程一退出系统自动释放，下一个实例就能重新拿到这个槽。
// 这样开第二个窗口是空的、关掉第一个再开又能恢复第一个的数据；
// 安装器强杀/更新重装也不会丢——运行中每 20 秒自动落盘一次。
static std::wstring SessDir() {
    std::wstring p = PrefsPath();
    size_t k = p.find_last_of(L'\\');
    if (k != std::wstring::npos) p = p.substr(0, k);
    return p;
}
static std::wstring SlotDataPath(int i) {
    return SessDir() + L"\\sess-" + std::to_wstring(i) + L".dat";
}
static std::wstring SlotLockPath(int i) {
    return SessDir() + L"\\sess-" + std::to_wstring(i) + L".lock";
}

static int    g_sessSlot = 0;      // 本实例占的槽号，0 = 没占到
static HANDLE g_sessLock = NULL;   // 独占句柄，故意不关，进程结束由系统释放
static std::string g_sessLast;     // 上次落盘的内容，内容没变就不写盘

static int ClaimSessionSlot() {
    for (int i = 1; i <= 9; i++) {
        HANDLE h = CreateFileW(SlotLockPath(i).c_str(), GENERIC_WRITE, 0, NULL,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN, NULL);
        if (h == INVALID_HANDLE_VALUE) continue;   // 被别的实例占着
        g_sessLock = h;
        return i;
    }
    return 0;
}

// 老版本的 session.txt 迁移到 1 号槽，升级后第一次打开还能接上上次的现场
static void MigrateLegacySession() {
    std::wstring oldP = SessDir() + L"\\session.txt";
    if (!PathFileExistsW(oldP.c_str())) return;
    if (!PathFileExistsW(SlotDataPath(1).c_str())) CopyFileW(oldP.c_str(), SlotDataPath(1).c_str(), FALSE);
    DeleteFileW(oldP.c_str());
    DeleteFileW((SessDir() + L"\\clean.flag").c_str());
}

static void SaveSession(bool force = false) {
    SyncCurrentTab();
    std::string out = "PYEDSESSION1\n";
    char buf[192];
    sprintf(buf, "cur=%d\npage=%d\nn=%d\n", g_curDoc, (g_page == 1 ? 1 : 0), (int)g_docs.size());
    out += buf;
    for (size_t i = 0; i < g_docs.size(); i++) {
        const Doc& d = g_docs[i];
        std::string p8 = WideToUtf8(d.path);
        std::string n8 = WideToUtf8(d.name);
        // 磁盘上已有的干净文件恢复时直接从磁盘读：以前把全文塞进 session，再把整份 UTF-8
        // 留在 g_sessLast 里当比对缓存，十几个标签就白多吃一倍内存、每 20 秒全量编码一遍
        bool omitText = (!d.path.empty() && !d.modified && d.text.size() > 128u * 1024u);
        int trunc = 0;
        std::string t8;
        if (!omitText) {
            t8 = WideToUtf8(d.text);
            if (t8.size() > 4u * 1024 * 1024) { t8.clear(); trunc = 1; }  // 恢复时退回磁盘原文，绝不恢复成空白文件
        }
        out += "path=" + std::to_string((int)p8.size()) + "\n" + p8 + "\n";
        out += "name=" + std::to_string((int)n8.size()) + "\n" + n8 + "\n";
        sprintf(buf, "dirty=%d\nsel=%d,%d\nflags=%d,%d,%d\ntextlen=%d\n",
                (d.modified && !omitText) ? 1 : 0, (int)d.selStart, (int)d.selEnd,
                d.encrypted ? 1 : 0, trunc, d.pybcFmt, (int)t8.size());
        out += buf;
        out += t8;
        out += "\n";
    }
    if (g_sessSlot <= 0) return;
    std::wstring dst = SlotDataPath(g_sessSlot);

    bool trivial = g_docs.size() == 1 && g_docs[0].path.empty() &&
                   !g_docs[0].modified && g_docs[0].text.empty();
    if (trivial) {
        DeleteFileW(dst.c_str());
        g_sessLast.clear();
        return;
    }
    if (!force && out == g_sessLast) return;
    if (WriteWholeFile(dst, out)) {
        g_sessLast.swap(out);   // swap 不额外分配，旧字符串立刻释放
        SetFileAttributesW(dst.c_str(), FILE_ATTRIBUTE_HIDDEN);
    }
}

static int SessInt(const std::string& line, const char* key, int dv) {
    std::string k = std::string(key) + "=";
    if (line.rfind(k, 0) != 0) return dv;
    return atoi(line.c_str() + k.size());
}

static std::wstring DecodePlainForRestore(const std::string& raw) {
    if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB &&
        (unsigned char)raw[2] == 0xBF)
        return BytesToWideUtf8(raw.data() + 3, (int)raw.size() - 3);
    if (raw.size() >= 2 && (unsigned char)raw[0] == 0xFF && (unsigned char)raw[1] == 0xFE) {
        std::wstring w((raw.size() - 2) / 2, L'\0');
        if (!w.empty()) memcpy(&w[0], raw.data() + 2, w.size() * 2);
        return w;
    }
    if (raw.size() >= 2 && (unsigned char)raw[0] == 0xFE && (unsigned char)raw[1] == 0xFF) {
        size_t cnt = (raw.size() - 2) / 2;
        std::wstring w(cnt, L'\0');
        const unsigned char* p = (const unsigned char*)raw.data() + 2;
        for (size_t i = 0; i < cnt; i++) w[i] = (wchar_t)((p[i * 2] << 8) | p[i * 2 + 1]);
        return w;
    }
    // 严格 UTF-8 先试，含 BOM 以外的坏字节才按中文系统 GBK 兜底（跟 LoadFileFromPath 一致）
    int u8len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw.data(), (int)raw.size(), NULL, 0);
    std::wstring t;
    if (!raw.empty() && u8len > 0) {
        t.resize((size_t)u8len);
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw.data(), (int)raw.size(), &t[0], u8len);
    } else {
        t = ACPToWide(raw, 936);
    }
    std::wstring conv;
    conv.reserve(t.size() + 16);
    for (size_t k = 0; k < t.size(); k++) {
        if (t[k] == L'\r') {
            if (k + 1 < t.size() && t[k + 1] == L'\n') continue;
            conv += L"\r\n";
        } else if (t[k] == L'\n') conv += L"\r\n";
        else conv.push_back(t[k]);
    }
    return conv;
}

static bool RestoreSession() {
    if (g_sessSlot <= 0) return false;
    std::string raw;
    if (!ReadWholeFile(SlotDataPath(g_sessSlot), raw)) return false;
    if (raw.compare(0, 12, "PYEDSESSION1") != 0) return false;
    size_t pos = raw.find('\n');
    if (pos == std::string::npos) return false;
    pos++;
    auto line = [&](std::string& o) -> bool {
        if (pos >= raw.size()) return false;
        size_t e = raw.find('\n', pos);
        if (e == std::string::npos) return false;
        o = raw.substr(pos, e - pos);
        if (!o.empty() && o.back() == '\r') o.pop_back();
        pos = e + 1;
        return true;
    };
    auto blob = [&](int n, std::string& o) -> bool {
        if (n < 0 || (size_t)n > 16u * 1024u * 1024u || pos + (size_t)n > raw.size()) return false;
        o = raw.substr(pos, (size_t)n);
        pos += (size_t)n;
        if (pos < raw.size() && raw[pos] == '\n') pos++;
        return true;
    };
    std::string l;
    int cur = 0, page = 0, n = 0;
    if (!line(l)) return false; cur = SessInt(l, "cur", 0);
    if (!line(l)) return false; page = SessInt(l, "page", 0);
    if (!line(l)) return false; n = SessInt(l, "n", 0);
    if (n <= 0 || n > 200) return false;

    std::vector<Doc> parsed;
    bool bad = false;
    for (int i = 0; i < n; i++) {
        std::string p8, nm8, t8;
        int plen = 0, nlen = 0, dirty = 0, ss = 0, se = 0, tlen = 0, enc = 0, trunc = 0;
        if (!line(l)) { bad = true; break; } plen = SessInt(l, "path", -1);
        if (plen < 0 || !blob(plen, p8)) { bad = true; break; }
        if (!line(l)) { bad = true; break; } nlen = SessInt(l, "name", -1);
        if (nlen < 0 || !blob(nlen, nm8)) { bad = true; break; }
        if (!line(l)) { bad = true; break; } dirty = SessInt(l, "dirty", 0);
        if (!line(l)) { bad = true; break; }
        if (l.rfind("sel=", 0) == 0) sscanf_s(l.c_str() + 4, "%d,%d", &ss, &se);
        // 新版在 sel 后多一行 flags=enc,trunc；旧版直接是 textlen，这里兼容两种
        if (!line(l)) { bad = true; break; }
        int pfmt = 0;
        if (l.rfind("flags=", 0) == 0) {
            sscanf_s(l.c_str() + 6, "%d,%d,%d", &enc, &trunc, &pfmt);
            if (!line(l)) { bad = true; break; }
        }
        tlen = SessInt(l, "textlen", -1);
        if (tlen < 0 || !blob(tlen, t8)) { bad = true; break; }

        Doc d = {};
        d.path = p8.empty() ? std::wstring() : BytesToWideUtf8(p8.data(), (int)p8.size());
        d.name = nm8.empty() ? std::wstring() : BytesToWideUtf8(nm8.data(), (int)nm8.size());
        if (d.name.empty() && !d.path.empty()) d.name = PathFindFileNameW(d.path.c_str());
        if (d.name.empty()) d.name = L"未命名.py";
        d.modified = (dirty != 0);
        d.encrypted = (enc != 0);
        d.pybcFmt = (pfmt >= 0 && pfmt <= 2) ? pfmt : 0;
        d.selStart = ss; d.selEnd = se;
        d.scroll.x = 0; d.scroll.y = 0;

        bool haveText = false;
        if (dirty != 0 && trunc == 0) {
            // 有没保存的改动：会话里存的就是最新文本，绝不能用磁盘旧文件盖掉它
            d.text = BytesToWideUtf8(t8.data(), (int)t8.size());
            haveText = true;
        } else if (!d.path.empty()) {
            std::string disk;
            if (ReadWholeFile(d.path, disk)) {
                if (IsPybcBytes(disk)) {
                    std::wstring srcW;
                    std::string bcT;
                    if (ExtractPybc(disk, srcW, bcT)) {
                        d.text = srcW;
                        d.pybcFmt = 2;
                        haveText = true;
                    }
                } else if (IsEncryptedBytes(disk) || LooksBinary(disk)) {
                    d.encrypted = true;
                    std::wstring pw;
                    std::string plain;
                    if (AskPassword(L"恢复加密的标签页，输入密码解密（取消则跳过这个文件）", pw) &&
                        DecryptBytesAny(disk, pw, plain)) {
                        d.password = pw;
                        std::string conv = plain;
                        d.text = BytesToWideUtf8(conv.data(), (int)conv.size());
                        // 归一换行成 CRLF
                        std::wstring c; c.reserve(d.text.size() + 16);
                        for (size_t k = 0; k < d.text.size(); k++) {
                            if (d.text[k] == L'\r') { if (k + 1 < d.text.size() && d.text[k + 1] == L'\n') continue; c += L"\r\n"; }
                            else if (d.text[k] == L'\n') c += L"\r\n"; else c.push_back(d.text[k]);
                        }
                        d.text.swap(c);
                        haveText = true;
                    } else {
                        // 取消密码绝不把密文当源码塞进去（一旦保存会把原文件毁成乱码）
                        continue;
                    }
                } else {
                    d.text = DecodePlainForRestore(disk);
                    haveText = true;
                }
            }
        }
        if (!haveText) d.text = BytesToWideUtf8(t8.data(), (int)t8.size());

        int cap = (int)d.text.size();
        if (d.selStart < 0) d.selStart = 0; if (d.selStart > cap) d.selStart = cap;
        if (d.selEnd < 0) d.selEnd = 0; if (d.selEnd > cap) d.selEnd = cap;
        parsed.push_back(d);
    }
    // 半截损坏也只保留已经完整读出来的标签，不再把整组现场全清掉
    if (parsed.empty()) return false;
    g_docs.swap(parsed);
    g_untitledSeq = (int)g_docs.size() + 1;
    int k = cur < 0 ? 0 : cur;
    if (k >= (int)g_docs.size()) k = (int)g_docs.size() - 1;
    g_curDoc = k;
    PushDocToEditor(k);
    if (page == 1) ShowPage(1);
    return true;
}

static void ShowPage(int p);
static void LayoutAll();

// ---------------- 单实例：把打开的文件交给已运行的窗口 ----------------
#define PYE_SINGLE_MSG 0x50594731u   // WM_COPYDATA 的 dwData 标记

static std::wstring TempDirPath() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring dir = std::wstring(lad) + L"\\PyEditor\\temp";
    SHCreateDirectoryExW(NULL, dir.c_str(), NULL);
    return dir;
}

static std::wstring SanitizeFileName(const std::wstring& name) {
    std::wstring out = name;
    for (size_t i = 0; i < out.size(); i++) {
        wchar_t c = out[i];
        if (c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' ||
            c == L'"' || c == L'<' || c == L'>' || c == L'|') out[i] = L'_';
    }
    if (out.empty()) out = L"未命名.py";
    return out;
}

// 把“改了但没保存”的标签静默写进临时目录，切换/多开时不打断用户
static void BackupModifiedToTemp() {
    if (g_curDoc >= 0) SyncCurrentTab();
    if (g_docs.empty()) return;
    std::wstring dir = TempDirPath();
    int saved = 0;
    for (int i = 0; i < (int)g_docs.size(); i++) {
        if (!g_docs[i].modified) continue;
        std::wstring nm = g_docs[i].name.empty() ? L"未命名.py" : g_docs[i].name;
        nm = SanitizeFileName(nm);
        if (nm.size() < 4 || _wcsicmp(nm.c_str() + nm.size() - 3, L".py") != 0) nm += L".py";
        std::wstring p = dir + L"\\" + nm;
        if (WriteWholeFile(p, WideToUtf8(g_docs[i].text))) saved++;
    }
    if (saved > 0 && g_hOut) {
        AppendOutput(L"[改动已自动备份到临时目录：" + dir + L"]\n");
    }
}

// 启动时清掉临时目录里 3 天前的旧脚本，避免越堆越多
static void CleanOldTemp() {
    std::wstring dir = TempDirPath();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.py").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER u;
    u.LowPart = now.dwLowDateTime;
    u.HighPart = now.dwHighDateTime;
    const ULONGLONG keep = 3ULL * 24 * 3600 * 10000000ULL;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        ULARGE_INTEGER m;
        m.LowPart = fd.ftLastWriteTime.dwLowDateTime;
        m.HighPart = fd.ftLastWriteTime.dwHighDateTime;
        if (u.QuadPart > m.QuadPart && (u.QuadPart - m.QuadPart) > keep)
            DeleteFileW((dir + L"\\" + fd.cFileName).c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static bool ForwardToExisting(const std::wstring& path) {
    HWND hPrev = FindWindowW(L"PyEditorMain", NULL);
    if (!hPrev) return false;
    COPYDATASTRUCT cds;
    cds.dwData = PYE_SINGLE_MSG;
    cds.cbData = (DWORD)((path.size() + 1) * sizeof(wchar_t));
    cds.lpData = (void*)path.c_str();
    DWORD_PTR res = 0;
    SendMessageTimeoutW(hPrev, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_ABORTIFHUNG | SMTO_BLOCK, 2500, &res);
    return true;
}

static bool LoadFileFromPath(const std::wstring& path) {
    std::string raw;
    if (!ReadWholeFile(path, raw)) {
        MessageBoxW(g_hMain, L"无法读取这个文件。", L"打开失败", MB_ICONERROR);
        return false;
    }
    int detectedFmt = 0;
    bool isPybcDisk = IsPybcBytes(raw);
    if (isPybcDisk) {
        std::wstring srcW;
        std::string bcTmp;
        if (!ExtractPybc(raw, srcW, bcTmp)) {
            MessageBoxW(g_hMain, L"字节码 .py 文件头损坏或格式不完整，无法安全读取。",
                        L"打开失败", MB_ICONERROR);
            return false;
        }
        raw = WideToUtf8(srcW);
        detectedFmt = 2;
    }
    bool wasEncrypted = !isPybcDisk && IsEncryptedBytes(raw);
    // 没有文件头但看着就是密文（旧版本加密的文件）：也走解密，绝不把乱码当源码打开
    // （字节码二进制 .py 已在上面专门识别还原，不进密码询问）
    bool legacyEncrypted = !wasEncrypted && !isPybcDisk && LooksBinary(raw);
    std::wstring filePassword;
    if (wasEncrypted || legacyEncrypted) {
        std::wstring pw;
        const wchar_t* tip = legacyEncrypted
            ? L"这个文件不是普通文本（多半是加密过的），输入密码解密"
            : L"这个文件已加密，输入密码";
        if (!AskPassword(tip, pw)) return false;
        std::string plain;
        if (!DecryptBytesAny(raw, pw, plain)) {
            MessageBoxW(g_hMain, L"密码不对，或者文件已经损坏，打不开。\n\n（为了防止乱码被当成代码保存、把文件彻底弄坏，这次没有打开它。）",
                        L"解密失败", MB_ICONERROR);
            return false;
        }
        raw = plain;
        filePassword = pw;
    }
    std::wstring text;
    if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF) {
        text = BytesToWideUtf8(raw.data() + 3, (int)raw.size() - 3);
    } else if (raw.size() >= 2 && (unsigned char)raw[0] == 0xFF && (unsigned char)raw[1] == 0xFE) {
        size_t cnt = (raw.size() - 2) / 2;
        text.resize(cnt);
        if (cnt) memcpy(&text[0], raw.data() + 2, cnt * 2);
    } else {
        bool valid = true;
        size_t pos = 0;
        while (pos < raw.size()) {
            unsigned char u = (unsigned char)raw[pos];
            int need = 0;
            if (u < 0x80) need = 0;
            else if (u >= 0xC2 && u <= 0xDF) need = 1;
            else if (u >= 0xE0 && u <= 0xEF) need = 2;
            else if (u >= 0xF0 && u <= 0xF4) need = 3;
            else { valid = false; break; }
            if (need > 0) {
                if (pos + (size_t)need >= raw.size()) { valid = false; break; }
                bool contOk = true;
                for (int k = 1; k <= need; k++) {
                    unsigned char c2 = (unsigned char)raw[pos + k];
                    if (c2 < 0x80 || c2 > 0xBF) { contOk = false; break; }
                }
                if (!contOk) { valid = false; break; }
            }
            pos += need + 1;
        }
        if (valid) text = BytesToWideUtf8(raw.data(), (int)raw.size());
        else text = ACPToWide(raw, 936);
    }

    std::wstring conv;
    conv.reserve(text.size() + 32);
    for (size_t k = 0; k < text.size(); k++) {
        if (text[k] == L'\r') {
            if (k + 1 < text.size() && text[k + 1] == L'\n') continue;
            conv.push_back(L'\r');
            conv.push_back(L'\n');
        } else if (text[k] == L'\n') {
            conv.push_back(L'\r');
            conv.push_back(L'\n');
        } else {
            conv.push_back(text[k]);
        }
    }

    SyncCurrentTab();

    // 这个文件已经开着 → 直接切过去，避免同一个文件开两份
    for (int i = 0; i < (int)g_docs.size(); i++) {
        if (!g_docs[i].path.empty() && _wcsicmp(g_docs[i].path.c_str(), path.c_str()) == 0) {
            SwitchToDoc(i);
            return true;
        }
    }

    // 一律新开标签，原来那个标签（哪怕还是空的）原样保留
    if (detectedFmt == 0 && IsTaggedNative(conv)) detectedFmt = 1;
    int newIdx = AddDoc(path, conv, false);
    if (newIdx >= 0 && newIdx < (int)g_docs.size()) g_docs[newIdx].pybcFmt = detectedFmt;
    if (wasEncrypted && g_curDoc >= 0 && g_curDoc < (int)g_docs.size()) {
        g_docs[g_curDoc].encrypted = true;
        g_docs[g_curDoc].password = filePassword;
    }
    TabInvalidate();
    return true;
}

static bool SaveToPath(const std::wstring& path) {
    if (g_curDoc < 0) return false;
    SyncCurrentTab();
    g_docs[g_curDoc].path = path;
    g_docs[g_curDoc].name = PathFindFileNameW(path.c_str());
    return SaveDoc(g_curDoc, false);
}

static bool SaveFile(bool saveAs) {
    if (g_curDoc < 0) return false;
    return SaveDoc(g_curDoc, saveAs);
}

// 加密按钮：未加密 → 设密码并保存；已加密 → 确认后改回普通 .py
static void ToggleEncryptDoc() {
    if (g_curDoc < 0 || g_curDoc >= (int)g_docs.size()) return;
    SyncCurrentTab();
    Doc& d = g_docs[g_curDoc];
    if (d.encrypted) {
        if (MessageBoxW(g_hMain,
                L"这个文件现在是加密的。\n\n要继续保存成普通 .py（不再加密）吗？",
                L"取消加密", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
        d.encrypted = false;
        d.password.clear();
        d.modified = true;
        SaveDoc(g_curDoc, false);
        return;
    }
    std::wstring pw1, pw2;
    if (!AskPassword(L"设置加密密码", pw1)) return;
    if (!AskPassword(L"再输入一次密码", pw2)) return;
    if (pw1 != pw2) {
        MessageBoxW(g_hMain, L"两次输入的密码不一样，没有加密。", L"加密", MB_ICONWARNING);
        return;
    }
    if (MessageBoxW(g_hMain,
            L"加密后文件会带一个特殊文件头，只有本编辑器输对密码才能打开。\n"
            L"密码丢了就打不开了，确定继续吗？",
            L"加密", MB_YESNO | MB_ICONWARNING) != IDYES) return;
    d.password = pw1;
    d.encrypted = true;
    d.modified = true;
    if (!SaveDoc(g_curDoc, false)) {
        d.encrypted = false;
        d.password.clear();
    }
}

// ---------------- 字节码工坊（隐藏功能：设置里版本号连点两次解锁） ----------------
static HWND g_hPybcWnd = NULL;
static bool g_pybcDone = false, g_pybcAccepted = false;
static int g_pybcChoiceMode = 2;   // 1=直接改动原文件，2=新生成一个文件（默认新文件更安全）
static int g_pybcChoiceFmt = 2;    // 1=标记源码（原生可读），2=字节码二进制（原生读不了）
static HWND g_pybcFmtTip = NULL;
static HBRUSH g_brPybcBg = NULL;

static void PybcRefreshButtons(HWND hWnd) {
    struct { int id; bool sel; } items[4] = {
        { IDPYBC_MODE1, g_pybcChoiceMode == 1 },
        { IDPYBC_MODE2, g_pybcChoiceMode == 2 },
        { IDPYBC_FMT1,  g_pybcChoiceFmt == 1 },
        { IDPYBC_FMT2,  g_pybcChoiceFmt == 2 }
    };
    for (int i = 0; i < 4; i++) {
        HWND b = GetDlgItem(hWnd, items[i].id);
        if (!b) continue;
        const wchar_t* base = L"";
        switch (items[i].id) {
        case IDPYBC_MODE1: base = L"直接改动那个文件"; break;
        case IDPYBC_MODE2: base = L"新生成一个文件"; break;
        case IDPYBC_FMT1:  base = L"标记源码（原生能读）"; break;
        case IDPYBC_FMT2:  base = L"字节码二进制（原生读不了）"; break;
        }
        std::wstring t = items[i].sel ? (std::wstring(L"✔ ") + base) : (std::wstring(L"　") + base);
        SetWindowTextW(b, t.c_str());
        InvalidateRect(b, NULL, TRUE);
    }
    if (g_pybcFmtTip) {
        if (g_pybcChoiceFmt == 1)
            SetWindowTextW(g_pybcFmtTip, L"标记源码：开头加两行标记注释，内容是正常源码，系统 Python 双击直接能跑。");
        else
            SetWindowTextW(g_pybcFmtTip, L"字节码二进制：后缀仍叫 .py，内容已是编译好的二进制，原生 Python 读不了，本编辑器能开能跑。");
    }
}

static void PybcDrawBtn(DRAWITEMSTRUCT* dis, HWND hWnd) {
    HDC dc = dis->hDC;
    RECT rc = dis->rcItem;
    int id = (int)dis->CtlID;
    bool sel = false;
    if (id == IDPYBC_MODE1) sel = (g_pybcChoiceMode == 1);
    if (id == IDPYBC_MODE2) sel = (g_pybcChoiceMode == 2);
    if (id == IDPYBC_FMT1) sel = (g_pybcChoiceFmt == 1);
    if (id == IDPYBC_FMT2) sel = (g_pybcChoiceFmt == 2);
    bool isOk = (id == IDPYBC_OK);
    bool accent = sel || isOk;

    HBRUSH fill = CreateSolidBrush(accent ? C_ACCENT : C_PANEL);
    HPEN pen = CreatePen(PS_SOLID, 1, accent ? C_ACCENT : C_BORDER);
    HGDIOBJ ob = SelectObject(dc, fill);
    HGDIOBJ op = SelectObject(dc, pen);
    RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, S(8), S(8));
    SelectObject(dc, ob); DeleteObject(fill);
    SelectObject(dc, op); DeleteObject(pen);

    wchar_t txt[160] = L"";
    GetWindowTextW(GetDlgItem(hWnd, id), txt, 160);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, accent ? RGB(255, 255, 255) : C_TEXT);
    HFONT f = g_fontUI ? g_fontUI : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HGDIOBJ of = SelectObject(dc, f);
    DrawTextW(dc, txt, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, of);
}

static LRESULT CALLBACK PybcWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_CREATE: {
        g_brPybcBg = CreateSolidBrush(C_PANEL);
        HFONT f = g_fontUI ? g_fontUI : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        struct { const wchar_t* t; int x, y, w, h; bool lbl; int id; } defs[] = {
            { L"把当前这个 Python 文件转换成下面两种模式之一（文件名后缀仍然保持 .py）：", 18, 14, 500, 22, true, 0 },
            { L"① 保存方式：", 18, 46, 200, 20, true, 0 },
            { L"", 18, 70, 240, 36, false, IDPYBC_MODE1 },
            { L"", 270, 70, 240, 36, false, IDPYBC_MODE2 },
            { L"② 文件格式：", 18, 118, 200, 20, true, 0 },
            { L"", 18, 142, 240, 36, false, IDPYBC_FMT1 },
            { L"", 270, 142, 240, 36, false, IDPYBC_FMT2 }
        };
        for (int i = 0; i < 7; i++) {
            HWND c = CreateWindowExW(0, defs[i].lbl ? L"STATIC" : L"BUTTON", defs[i].t,
                defs[i].lbl ? (WS_CHILD | WS_VISIBLE | SS_LEFT) : (WS_CHILD | WS_VISIBLE | BS_OWNERDRAW),
                S(defs[i].x), S(defs[i].y), S(defs[i].w), S(defs[i].h), hWnd,
                (HMENU)(INT_PTR)defs[i].id, g_hInst, NULL);
            SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
        }
        g_pybcFmtTip = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
            S(18), S(190), S(500), S(40), hWnd, NULL, g_hInst, NULL);
        SendMessageW(g_pybcFmtTip, WM_SETFONT, (WPARAM)f, TRUE);
        PybcRefreshButtons(hWnd);

        HWND okB = CreateWindowExW(0, L"BUTTON", L"开始转换", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            S(308), S(236), S(100), S(34), hWnd, (HMENU)(INT_PTR)IDPYBC_OK, g_hInst, NULL);
        HWND cB = CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            S(418), S(236), S(90), S(34), hWnd, (HMENU)(INT_PTR)IDPYBC_CANCEL, g_hInst, NULL);
        SendMessageW(okB, WM_SETFONT, (WPARAM)f, TRUE);
        SendMessageW(cB, WM_SETFONT, (WPARAM)f, TRUE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc; GetClientRect(hWnd, &rc);
        if (!g_brPybcBg) g_brPybcBg = CreateSolidBrush(C_PANEL);
        FillRect(dc, &rc, g_brPybcBg);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, (HWND)lParam == g_pybcFmtTip ? C_DIM : C_TEXT);
        if (!g_brPybcBg) g_brPybcBg = CreateSolidBrush(C_PANEL);
        return (LRESULT)g_brPybcBg;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lParam;
        if (dis && dis->CtlType == ODT_BUTTON) { PybcDrawBtn(dis, hWnd); return TRUE; }
        return FALSE;
    }
    case WM_COMMAND: {
        switch (LOWORD(wParam)) {
        case IDPYBC_MODE1: g_pybcChoiceMode = 1; PybcRefreshButtons(hWnd); return 0;
        case IDPYBC_MODE2: g_pybcChoiceMode = 2; PybcRefreshButtons(hWnd); return 0;
        case IDPYBC_FMT1:  g_pybcChoiceFmt = 1;  PybcRefreshButtons(hWnd); return 0;
        case IDPYBC_FMT2:  g_pybcChoiceFmt = 2;  PybcRefreshButtons(hWnd); return 0;
        case IDPYBC_OK:    g_pybcAccepted = true; g_pybcDone = true; return 0;
        case IDPYBC_CANCEL: g_pybcAccepted = false; g_pybcDone = true; return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        g_pybcAccepted = false;
        g_pybcDone = true;
        return 0;
    case WM_DESTROY:
        if (g_brPybcBg) { DeleteObject(g_brPybcBg); g_brPybcBg = NULL; }
        g_pybcWndOpen = false;
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void ApplyPybcWorkshop(int mode, int fmt) {
    if (g_curDoc < 0 || g_curDoc >= (int)g_docs.size()) return;
    SyncCurrentTab();
    Doc dCopy = g_docs[g_curDoc];   // 先拷一份，后面 AddDoc 会改 g_curDoc 和 vector 地址
    std::wstring srcW = (g_curDoc >= 0) ? GetEditText() : dCopy.text;
    if (srcW.find_first_not_of(L" \t\r\n") == std::wstring::npos) {
        MessageBoxW(g_hMain, L"当前编辑器里没有代码，转换出来也是空的，已取消。", L"字节码工坊", MB_ICONINFORMATION);
        return;
    }

    int idx = -1;
    for (int i = 0; i < (int)g_docs.size(); i++) if (g_docs[i].path == dCopy.path && i == g_curDoc) idx = i;
    if (g_curDoc >= 0 && g_curDoc < (int)g_docs.size()) idx = g_curDoc;

    if (fmt == 2) {
        if (g_pythonPath.empty()) { std::wstring py = FindPython(); if (!py.empty()) g_pythonPath = py; }
        if (g_pythonPath.empty()) {
            DetectPython(false);
            if (g_pythonPath.empty()) {
                MessageBoxW(g_hMain, L"没找到本机 Python 解释器，无法编译字节码。\n可以改用「标记源码」格式，它不需要预编译。",
                            L"字节码工坊", MB_ICONWARNING);
                return;
            }
        }
    }

    bool toNewFile = (mode == 2) || dCopy.path.empty();
    std::wstring target = dCopy.path;
    if (toNewFile) {
        std::wstring base = dCopy.name.empty() ? L"脚本.py" : dCopy.name;
        size_t dot = base.find_last_of(L'.');
        if (dot != std::wstring::npos) base = base.substr(0, dot);
        base += (fmt == 2) ? L"_bytecode.py" : L"_tagged.py";
        std::wstring dir = dCopy.path.empty() ? DefaultSaveDir() : DirNameOf(dCopy.path);
        if (!ShowSavePrompt(base, dir, target, L"字节码工坊：新生成文件保存到哪", false)) return;
        if (target.size() < 3 || _wcsicmp(target.c_str() + target.size() - 3, L".py") != 0) target += L".py";
    }

    std::string outData;
    std::wstring memText = srcW;
    if (fmt == 1) {
        memText = TagNativeSource(srcW);
        outData = WideToUtf8(memText);
    } else {
        std::wstring err;
        if (!BuildPybcFromSource(WideToUtf8(srcW), outData, err)) {
            MessageBoxW(g_hMain, (L"编译字节码失败，文件没有改动：\n\n" + err).c_str(), L"字节码工坊", MB_ICONERROR);
            return;
        }
    }

    std::wstring bakPath;
    if (!toNewFile) {
        // 直接改动原文件前，先原样复制一份 .bak 备份在旁，随时能反悔
        bakPath = target + L".bak";
        if (!CopyFileW(target.c_str(), bakPath.c_str(), FALSE)) bakPath.clear();
    }
    if (!WriteWholeFile(target, outData)) {
        MessageBoxW(g_hMain, L"写入目标文件失败，请检查是否被占用或无写入权限。", L"字节码工坊", MB_ICONERROR);
        return;
    }

    if (toNewFile) {
        int ni = AddDoc(target, memText, false);
        if (ni >= 0 && ni < (int)g_docs.size()) {
            g_docs[ni].pybcFmt = fmt;
            g_docs[ni].modified = false;
            if (ni == g_curDoc) { g_modified = false; SendMessageW(g_hEdit, EM_SETMODIFY, FALSE, 0); }
        }
        UpdateStatus();
        TabInvalidate();
    } else if (idx >= 0 && idx < (int)g_docs.size()) {
        g_docs[idx].pybcFmt = fmt;
        g_docs[idx].text = memText;
        g_docs[idx].modified = false;
        g_docs[idx].path = target;
        g_docs[idx].name = PathFindFileNameW(target.c_str());
        if (idx == g_curDoc) {
            g_filePath = target;
            g_modified = false;
            g_loading = true;
            ResetHighlightCache();
            SendMessageW(g_hEdit, WM_SETTEXT, 0, (LPARAM)memText.c_str());
            SendMessageW(g_hEdit, EM_SETMODIFY, FALSE, 0);
            g_loading = false;
            Highlight();
            UpdateStatus();
        }
        TabInvalidate();
    }

    std::wstring msg = toNewFile ? (L"已生成新文件（原文件没动）：\n" + target)
                                : (L"已直接改写原文件：\n" + target + (bakPath.empty() ? L"" : (L"\n原内容已备份到：\n" + bakPath)));
    msg += L"\n\n";
    msg += (fmt == 1) ? L"这是「标记源码」：原生 Python 能直接读、能直接跑；本编辑器也已给它打上标记。"
                      : L"这是「字节码二进制」：后缀是 .py，但里面已是二进制，原生 Python 直接读会报错；"
                        L"本编辑器打开看到的是正常源码、Ctrl+S 仍存成字节码、F5 直接跑字节码。";
    MessageBoxW(g_hMain, msg.c_str(), L"字节码工坊", MB_OK | MB_ICONINFORMATION);
}

static void OpenPybcWorkshop() {
    if (!g_hMain || g_pybcWndOpen) return;
    SyncCurrentTab();
    if (g_curDoc < 0 || g_curDoc >= (int)g_docs.size()) return;
    if (g_docs[g_curDoc].encrypted) {
        MessageBoxW(g_hMain, L"当前文档设了加密密码。先用「文件 → 加密文档 / 解密文档」改回普通文件，再进字节码工坊。",
                    L"字节码工坊", MB_ICONINFORMATION);
        return;
    }

    static bool clsReg = false;
    if (!clsReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = PybcWndProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = NULL;
        wc.lpszClassName = L"PyPybcWorkshop";
        RegisterClassExW(&wc);
        clsReg = true;
    }
    if (g_hPybcWnd) { SetForegroundWindow(g_hPybcWnd); return; }

    g_pybcWndOpen = true;
    g_pybcDone = false;
    g_pybcAccepted = false;
    g_pybcFmtTip = NULL;

    RECT adj = {0, 0, S(530), S(284)};
    AdjustWindowRectEx(&adj, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
    int w = adj.right - adj.left, h = adj.bottom - adj.top;
    RECT pr = {0, 0, 0, 0};
    if (g_hMain) GetWindowRect(g_hMain, &pr);
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

    std::wstring title = L"字节码工坊 — " + g_docs[g_curDoc].name;
    g_hPybcWnd = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"PyPybcWorkshop", title.c_str(),
        WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, w, h, NULL, NULL, g_hInst, NULL);
    if (!g_hPybcWnd) { g_pybcWndOpen = false; return; }

    EnableWindow(g_hMain, FALSE);
    ShowWindow(g_hPybcWnd, SW_SHOW);
    SetForegroundWindow(g_hPybcWnd);

    MSG msg;
    while (!g_pybcDone) {
        if (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { PostQuitMessage((int)msg.wParam); break; }
            if (msg.hwnd == g_hPybcWnd && IsDialogMessageW(g_hPybcWnd, &msg)) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        } else {
            Sleep(12);
        }
    }
    if (g_hPybcWnd) DestroyWindow(g_hPybcWnd);
    g_hPybcWnd = NULL;
    g_pybcWndOpen = false;
    EnableWindow(g_hMain, TRUE);
    SetForegroundWindow(g_hMain);
    if (g_pybcAccepted) ApplyPybcWorkshop(g_pybcChoiceMode, g_pybcChoiceFmt);
}

static bool ConfirmDiscard() {
    SyncCurrentTab();
    for (int i = 0; i < (int)g_docs.size(); i++) {
        if (!g_docs[i].modified) continue;
        wchar_t msg[500];
        swprintf_s(msg, L"\u201c%s\u201d 还有没保存的修改，要保存吗？", g_docs[i].name.c_str());
        int r = MessageBoxW(g_hMain, msg, L"提示", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (r == IDCANCEL) return false;
        if (r == IDYES) {
            if (!SaveDoc(i, false)) return false;
        } else {
            g_docs[i].modified = false;
            if (i == g_curDoc) g_modified = false;
        }
    }
    return true;
}

static void NewFile() {
    // 当前就是一个空白的“未命名N.py”时，别再叠一个新的空标签
    SyncCurrentTab();
    if (g_curDoc >= 0 && g_curDoc < (int)g_docs.size()) {
        const Doc& d = g_docs[g_curDoc];
        if (d.path.empty() && !d.modified && d.text.empty()) { SetFocus(g_hEdit); return; }
    }
    AddDoc(std::wstring(), std::wstring(), false);
    SetFocus(g_hEdit);
}

static void OpenFileDlg() {
    wchar_t path[MAX_PATH] = L"";
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hMain;
    ofn.lpstrFilter = L"Python 脚本 (*.py)\0*.py\0文本文件 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) OpenSmart(path);
}

// ---------------- 偏好（默认打开方式等） ----------------
static std::wstring PrefsPath() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring dir = std::wstring(lad) + L"\\PyEditor";
    SHCreateDirectoryExW(NULL, dir.c_str(), NULL);
    return dir + L"\\prefs.ini";
}

static std::wstring TempDirPath();
static void DetectPython(bool verbose);
static std::wstring FindPython();
static bool BuildPybcFromSource(const std::string& srcUtf8, std::string& outRaw, std::wstring& errMsg);

// —— 字节码二进制 .py 私有格式：PYB2 + magic(4) + bcLen(4) + marshal字节码 + srcLen(4) + UTF8源码 ——
// 后缀仍是 .py，原生 Python 当源码读会直接报错；本编辑器能解出源码查看编辑，也能直接跑字节码。
static void LoadPrefs() {
    g_openModeRun = false;
    g_openModeKind = 0;
    g_cmpEnabled = true;
    std::string raw;
    bool have = ReadWholeFile(PrefsPath(), raw);
    if (!have) {
        // 首次运行就由程序自己按默认值落一份设置文件：安装程序不预写 prefs.ini，
        // 个人配置归程序运行时创建。以前装完压根没有这个文件，改设置也只是内存里生效一半，
        // 看着就像“设置永远不动”。
        raw.assign("openmode=run\r\nfontsize=11\r\ncomplete=on\r\n"
                   "theme=system\r\naccent=blue\r\ncorner=round\r\n");
        WriteWholeFile(PrefsPath(), raw);
        have = true;
    }
    if (have) {
        std::wstring w = raw.empty() ? std::wstring() : BytesToWideUtf8(raw.data(), (int)raw.size());
        // 按行解析、同名键以最后一行为准：以前是全文 find，文件里只要残留一行旧的
        // openmode=run，用户把设置改成“编辑”也会被它盖掉，双击还是直接运行
        size_t pos = 0;
        while (pos < w.size()) {
            size_t e = w.find(L'\n', pos);
            std::wstring line = (e == std::wstring::npos) ? w.substr(pos) : w.substr(pos, e - pos);
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            size_t b = line.find_first_not_of(L" \t");
            if (b != std::wstring::npos && b > 0) line = line.substr(b);
            if (line.rfind(L"openmode=", 0) == 0) {
                g_openModeKind = (line.substr(9) == L"pyrun") ? 2 : ((line.substr(9) == L"run") ? 1 : 0);
                g_openModeRun = (g_openModeKind == 1);
            } else if (line.rfind(L"pybcunlock=", 0) == 0) {
                g_pybcUnlock = (line.substr(10) == L"1");
            } else if (line.rfind(L"rundirect=", 0) == 0) {
                g_runDirectMode = (line.substr(10) == L"1");
            } else if (line.rfind(L"complete=", 0) == 0) {
                g_cmpEnabled = (line.substr(9) != L"off");
            } else if (line.rfind(L"fontsize=", 0) == 0) {
                int v = _wtoi(line.c_str() + 9);
                if (v < 6) v = 6;
                if (v > 72) v = 72;   // 跟设置里那个输入框一个范围，别一边能填 72 一边只认 32
                g_fontPt = v;
            }
            if (e == std::wstring::npos) break;
            pos = e + 1;
        }
    }
}

static void SavePrefs() {
    const wchar_t* omStr = (g_openModeKind == 2) ? L"pyrun" : ((g_openModeKind == 1) ? L"run" : L"edit");
    std::wstring s = std::wstring(L"openmode=") + omStr + L"\r\n";
    s += std::wstring(L"fontsize=") + std::to_wstring(g_fontPt) + L"\r\n";
    s += std::wstring(L"complete=") + (g_cmpEnabled ? L"on" : L"off") + L"\r\n";
    // 主题键必须原样保留，否则改字号/改打开方式会把主题设置冲掉
    int m = theme::LoadMode();
    switch (m) {
    case THEME_LIGHT:  s += L"theme=light\r\n"; break;
    case THEME_DARK:   s += L"theme=dark\r\n"; break;
    case THEME_CUSTOM: s += L"theme=custom\r\n"; break;
    default:           s += L"theme=system\r\n"; break;
    }
    if (m == THEME_CUSTOM) {
        COLORREF c = theme::LoadCustomColor();
        wchar_t buf[32];
        swprintf_s(buf, L"themecolor=%02X%02X%02X\r\n", GetRValue(c), GetGValue(c), GetBValue(c));
        s += buf;
    }
    theme::AppendExtraKeys(s);
    // 逐键写：只改自己认识的这几个，别的组件（设置页/库管理）写的键和用户手改的键都留着，
    // 免得谁保存一次就把字号、补全开关这类设置冲回默认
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
            std::wstring t = line;
            size_t nb = t.find_first_not_of(L" \t");
            if (nb != std::wstring::npos && nb > 0) t = t.substr(nb);
            const wchar_t* keys[] = { L"openmode=", L"fontsize=", L"complete=", L"theme=", L"themecolor=", L"accent=", L"corner=" };
            for (int k = 0; k < 7; k++) {
                if (t.rfind(keys[k], 0) == 0) { ours = true; break; }
            }
            if (!ours && !line.empty()) merged += line + L"\r\n";
            if (e == std::wstring::npos) break;
            pos = e + 1;
        }
        merged += s;
        WriteWholeFile(PrefsPath(), WideToUtf8(merged));
    }
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExW(PrefsPath().c_str(), GetFileExInfoStandard, &fad)) {
        g_prefsStamp = fad.ftLastWriteTime;
        g_prefsStampValid = true;
    }
}

// ---------------- Python 检测 ----------------
// pip / PyInstaller 输出常是 GBK（没设 PYTHONIOENCODING 时），纯脚本输出又是 UTF-8：先严格 UTF-8，失败回 ANSI
static std::wstring DecodeToolBytes(const char* p, size_t n) {
    if (n == 0 || !p) return std::wstring();
    int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, (int)n, NULL, 0);
    if (len > 0) {
        std::wstring w((size_t)len, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, (int)n, &w[0], len);
        return w;
    }
    return ACPToWide(std::string(p, n), CP_ACP);
}

static bool CaptureCmd(const std::wstring& cmd, std::wstring& outText, DWORD timeoutMs = 60000) {
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    HANDLE hR = NULL, hW = NULL;
    if (!CreatePipe(&hR, &hW, &sa, 0)) return false;
    SetHandleInformation(hR, HANDLE_FLAG_INHERIT, 0);
    HANDLE hNul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hW;
    si.hStdError = hW;
    si.hStdInput = (hNul != INVALID_HANDLE_VALUE) ? hNul : NULL;

    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));

    std::wstring mutableCmd = cmd;
    BOOL ok = CreateProcessW(NULL, &mutableCmd[0], NULL, NULL, TRUE,
                             CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED,
                             NULL, NULL, &si, &pi);
    CloseHandle(hW);
    if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
    if (!ok) { CloseHandle(hR); return false; }
    ResumeThread(pi.hThread);

    char buf[8192];
    std::string acc;
    bool timedOut = false;
    DWORD t0 = GetTickCount();
    auto readAvail = [&]() {
        for (;;) {
            DWORD avail = 0;
            if (!PeekNamedPipe(hR, NULL, 0, NULL, &avail, NULL) || !avail) break;
            DWORD want = avail > sizeof(buf) ? sizeof(buf) : avail;
            DWORD got = 0;
            if (!ReadFile(hR, buf, want, &got, NULL) || got == 0) break;
            // 保留最近 16MB 上限：子进程疯了狂吐日志也不能把编辑器内存吃爆
            if (acc.size() + got > 16u * 1024u * 1024u) {
                size_t drop = acc.size() + got - 16u * 1024u * 1024u;
                acc.erase(0, drop);
            }
            acc.append(buf, got);
        }
    };

    for (;;) {
        readAvail();
        if (WaitForSingleObject(pi.hProcess, 30) == WAIT_OBJECT_0) {
            // 孙进程可能还握着管道写端：非阻塞扫尾最多 300ms，绝不卡在 ReadFile 上等永远不来的 EOF
            DWORD drainUntil = GetTickCount() + 300;
            while (GetTickCount() < drainUntil) {
                DWORD before = (DWORD)acc.size();
                readAvail();
                if ((DWORD)acc.size() == before) break;
            }
            readAvail();
            break;
        }
        if ((GetTickCount() - t0) > timeoutMs) {
            timedOut = true;
            TerminateProcess(pi.hProcess, 1);
            break;
        }
    }
    if (timedOut) WaitForSingleObject(pi.hProcess, 2000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(hR);

    outText = DecodeToolBytes(acc.data(), acc.size());
    if (timedOut) outText += L"\r\n[命令超时未结束，已强制中止]\r\n";
    return !timedOut;
}

// 同步调本机 Python 把 UTF-8 源码编译成 marshal 字节码（带回解释器 magic），失败给出具体错误
static bool BuildPybcFromSource(const std::string& srcUtf8, std::string& outRaw, std::wstring& errMsg) {
    std::wstring py = g_pythonPath;
    if (py.empty()) py = FindPython();
    if (py.empty()) { errMsg = L"没找到本机 Python 解释器，无法编译字节码。"; return false; }

    std::wstring errFile = TempDirPath() + L"\\_pybc_err_" + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    DeleteFileW(errFile.c_str());

    SECURITY_ATTRIBUTES sa; sa.nLength = sizeof(sa); sa.lpSecurityDescriptor = NULL; sa.bInheritHandle = TRUE;
    HANDLE hInR = NULL, hInW = NULL, hOutR = NULL, hOutW = NULL;
    if (!CreatePipe(&hInR, &hInW, &sa, 0)) return false;
    SetHandleInformation(hInW, HANDLE_FLAG_INHERIT, 0);
    if (!CreatePipe(&hOutR, &hOutW, &sa, 0)) { CloseHandle(hInR); CloseHandle(hInW); return false; }
    SetHandleInformation(hOutR, HANDLE_FLAG_INHERIT, 0);

    HANDLE hErr = CreateFileW(errFile.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

    const char* boot =
        "import sys,marshal,importlib.util\n"
        "src=sys.stdin.buffer.read()\n"
        "code=compile(src,'<pyedit>','exec')\n"
        "m=marshal.dumps(code)\n"
        "sys.stdout.buffer.write(importlib.util.MAGIC_NUMBER+len(m).to_bytes(4,'little')+m)\n";
    std::wstring wb;
    for (const char* c = boot; *c; c++) wb.push_back((wchar_t)(unsigned char)*c);
    std::wstring cmd = L"\"" + py + L"\" -I -X utf8 -c \"" + wb + L"\"";

    STARTUPINFOW si; ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = hInR;
    si.hStdOutput = hOutW;
    si.hStdError = (hErr != INVALID_HANDLE_VALUE) ? hErr : GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION pi; ZeroMemory(&pi, sizeof(pi));

    BOOL ok = CreateProcessW(NULL, &cmd[0], NULL, NULL, TRUE,
                             CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT,
                             NULL, NULL, &si, &pi);
    CloseHandle(hInR); hInR = NULL;
    CloseHandle(hOutW); hOutW = NULL;
    if (hErr != INVALID_HANDLE_VALUE) CloseHandle(hErr);

    if (!ok) {
        CloseHandle(hInW); CloseHandle(hOutR);
        errMsg = L"无法启动 Python 解释器。";
        DeleteFileW(errFile.c_str());
        return false;
    }

    std::string outBuf;
    auto pumpOut = [&]() {
        for (;;) {
            DWORD avail = 0;
            if (!PeekNamedPipe(hOutR, NULL, 0, NULL, &avail, NULL) || !avail) break;
            char tmp[8192];
            DWORD want = avail > sizeof(tmp) ? sizeof(tmp) : avail, got = 0;
            if (!ReadFile(hOutR, tmp, want, &got, NULL) || !got) break;
            outBuf.append(tmp, got);
            if (outBuf.size() > 64u * 1024u * 1024u) break;
        }
    };

    size_t wpos = 0;
    DWORD t0 = GetTickCount();
    bool timeout = false;
    for (;;) {
        pumpOut();
        if (wpos < srcUtf8.size()) {
            DWORD written = 0;
            size_t chunk = srcUtf8.size() - wpos;
            if (chunk > 16384) chunk = 16384;
            if (!WriteFile(hInW, srcUtf8.data() + wpos, (DWORD)chunk, &written, NULL) || written == 0) {
                CloseHandle(hInW); hInW = NULL;
            } else {
                wpos += written;
            }
        } else if (hInW) {
            CloseHandle(hInW); hInW = NULL;
        }
        if (WaitForSingleObject(pi.hProcess, 10) == WAIT_OBJECT_0) {
            pumpOut();
            // 管道里可能还有刚到的数据，多排两次拿干净
            Sleep(20); pumpOut();
            break;
        }
        if (GetTickCount() - t0 > 20000) { timeout = true; break; }
    }
    if (hInW) { CloseHandle(hInW); hInW = NULL; }
    if (timeout) TerminateProcess(pi.hProcess, 1);
    WaitForSingleObject(pi.hProcess, 3000);
    pumpOut();
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(hOutR);

    std::string errRaw;
    ReadWholeFile(errFile, errRaw);
    DeleteFileW(errFile.c_str());

    if (timeout) { errMsg = L"编译超时（20 秒未完成）。"; return false; }
    if (exitCode != 0 || outBuf.size() < 8) {
        errMsg = DecodeToolBytes(errRaw.data(), errRaw.size());
        if (errMsg.empty()) errMsg = L"Python 返回错误（代码语法有错误，未能编译）。";
        return false;
    }
    const unsigned char* q = (const unsigned char*)outBuf.data();
    unsigned mLen = (unsigned)q[4] | ((unsigned)q[5] << 8) | ((unsigned)q[6] << 16) | ((unsigned)q[7] << 24);
    if (8ull + mLen != outBuf.size() || mLen == 0) { errMsg = L"编译输出长度异常。"; return false; }

    auto append32 = [&](unsigned v, std::string& dst) {
        char b[4] = { (char)(v & 0xFF), (char)((v >> 8) & 0xFF), (char)((v >> 16) & 0xFF), (char)((v >> 24) & 0xFF) };
        dst.append(b, 4);
    };
    outRaw.clear();
    outRaw.reserve(24 + mLen + srcUtf8.size());
    outRaw.append("PYB2", 4);
    outRaw.append(outBuf.data(), 4);
    append32(mLen, outRaw);
    outRaw.append(outBuf.data() + 8, mLen);
    append32((unsigned)srcUtf8.size(), outRaw);
    outRaw.append(srcUtf8);
    return true;
}

static std::wstring TrimStr(std::wstring s) {
    while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r' || s.back() == L' ' || s.back() == L'\t'))
        s.pop_back();
    while (!s.empty() && (s.front() == L' ' || s.front() == L'\t'))
        s.erase(s.begin());
    return s;
}

// 随编辑器一起装进来的 Python：<安装目录>\python\python.exe
static std::wstring BundledPythonPath() {
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    wchar_t* slash = wcsrchr(self, L'\\');
    if (slash) *slash = 0;
    return std::wstring(self) + L"\\python\\python.exe";
}
// 开关文件 <安装目录>\builtin_python.txt：不在 = 开（默认用内置）；在 = 按内容（1/on/true 开，0/off/false 关）
static bool BundledPythonEnabled() {
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    wchar_t* slash = wcsrchr(self, L'\\');
    if (slash) *slash = 0;
    std::wstring f = std::wstring(self) + L"\\builtin_python.txt";
    if (!PathFileExistsW(f.c_str())) return true;    // 默认用内置 Python

    HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return true;
    char buf[64];
    ZeroMemory(buf, sizeof(buf));
    DWORD rd = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &rd, NULL);
    CloseHandle(h);

    std::string s;
    for (DWORD i = 0; i < rd; i++) {
        char c = buf[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        s.push_back(c);
    }
    if (s.empty()) return true;
    if (s == "0" || s == "off" || s == "false" || s == "no" || s == "close" || s == "disable") return false;
    return true;
}

static std::wstring FindPython() {
    Log(L"[py] find start");
    std::wstring bundled = BundledPythonPath();
    bool hasBundled = PathFileExistsW(bundled.c_str());
    // 注意顺序：系统 Python 优先。内置运行时是精简版（没有 tkinter/pip 这些），
    // 用户机器上装了正规 Python 就用正规的，省得跑 tkinter 脚本报 ModuleNotFoundError。
    // 系统里一个都没有才退回内置（下面第 5 步）。
    if (hasBundled && BundledPythonEnabled()) Log(L"[py] bundled available (fallback)");
    // 1) 注册表：HKCU / HKLM，含 32 位视图
    const wchar_t* roots[] = {
        L"SOFTWARE\\Python\\PythonCore",
        L"SOFTWARE\\WOW6432Node\\Python\\PythonCore"
    };
    HKEY bases[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    for (int b = 0; b < 2; b++) {
        for (int r = 0; r < 2; r++) {
            HKEY hk = NULL;
            if (RegOpenKeyExW(bases[b], roots[r], 0, KEY_READ, &hk) != ERROR_SUCCESS) continue;
            std::wstring best;
            wchar_t name[256];
            DWORD idx = 0;
            for (;;) {
                DWORD len = 256;
                if (RegEnumKeyExW(hk, idx++, name, &len, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
                if (best.empty() || wcscmp(name, best.c_str()) > 0) best = name;
            }
            RegCloseKey(hk);
            if (best.empty()) continue;
            std::wstring key = std::wstring(roots[r]) + L"\\" + best + L"\\InstallPath";
            HKEY hk2 = NULL;
            if (RegOpenKeyExW(bases[b], key.c_str(), 0, KEY_READ, &hk2) != ERROR_SUCCESS) continue;
            wchar_t val[MAX_PATH] = L"";
            DWORD sz = sizeof(val), type = 0;
            LONG rr = RegQueryValueExW(hk2, NULL, NULL, &type, (LPBYTE)val, &sz);
            RegCloseKey(hk2);
            if (rr == ERROR_SUCCESS && val[0]) {
                std::wstring p = val;
                if (p.back() != L'\\') p += L'\\';
                p += L"python.exe";
                if (PathFileExistsW(p.c_str())) return p;
            }
        }
    }

    Log(L"[py] reg done");
    // 2) 常见安装目录（用环境变量，不走 COM，一定拿得到）
    wchar_t lad[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
    wchar_t pad[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"ProgramFiles", pad, MAX_PATH);
    for (int minor = 15; minor >= 6; minor--) {
        wchar_t p[MAX_PATH];
        for (int maj = 13; maj >= 3; maj--) {
            if (lad[0]) {
                swprintf_s(p, L"%s\\Programs\\Python\\Python%d%d\\python.exe", lad, maj, minor);
                if (PathFileExistsW(p)) return p;
            }
            if (pad[0]) {
                swprintf_s(p, L"%s\\Python%d%d\\python.exe", pad, maj, minor);
                if (PathFileExistsW(p)) return p;
            }
        }
        swprintf_s(p, L"C:\\Python3%d\\python.exe", minor);
        if (PathFileExistsW(p)) return p;
    }

    Log(L"[py] dirs done");
    // 3) PATH
    {
        wchar_t p[MAX_PATH];
        DWORD n = SearchPathW(NULL, L"python.exe", NULL, MAX_PATH, p, NULL);
        if (n > 0 && n < MAX_PATH && PathFileExistsW(p) && wcsstr(p, L"WindowsApps") == NULL)
            return p;
    }

    Log(L"[py] path done");
    // 4) 最后才用 py 启动器（可能慢，前面已经覆盖了绝大多数情况）
    {
        std::wstring out;
        wchar_t cmd[] = L"py -3 -c \"import sys;print(sys.executable)\"";
        if (CaptureCmd(cmd, out)) {
            out = TrimStr(out);
            if (!out.empty() && PathFileExistsW(out.c_str()) &&
                out.find(L"WindowsApps") == std::wstring::npos)
                return out;
        }
    }
    // 系统里一个都没有：退回内置运行时（装编辑器时一起装的）
    if (hasBundled) {
        Log(L"[py] fallback bundled");
        return bundled;
    }
    return std::wstring();
}


static void DetectPythonCore() {
    g_pythonPath = FindPython();
    g_pythonVer.clear();
    if (!g_pythonPath.empty()) {
        std::wstring cmd = L"\"" + g_pythonPath + L"\" -c \"import sys;print(sys.version.split()[0])\"";
        std::wstring out;
        if (CaptureCmd(cmd, out)) g_pythonVer = TrimStr(out);
        if (g_pythonVer.empty()) g_pythonVer = L"?";
    }
}

static void ShowPythonInfoBox(bool found) {
    if (!found) {
        MessageBoxW(g_hMain,
            L"没有检测到 Python。\n\n"
            L"这个编辑器本身不需要安装 Python 也能打开和编辑代码，\n"
            L"但要“运行”代码，必须先装上 Python 3。\n\n"
            L"可以点「帮助 → 安装 / 重装 Python」自动装，\n"
            L"或者去 python.org 下载，安装时勾选 Add Python to PATH。",
            L"未检测到 Python", MB_ICONWARNING);
    } else {
        wchar_t msg[600];
        swprintf_s(msg, L"已找到 Python：\n\n%s\n\n版本：%s",
                   g_pythonPath.c_str(), g_pythonVer.c_str());
        MessageBoxW(g_hMain, msg, L"Python 环境", MB_ICONINFORMATION);
    }
}

static void DetectPython(bool verbose) {
    DetectPythonCore();
    UpdateStatus();
    if (verbose) ShowPythonInfoBox(!g_pythonPath.empty());
}

// 后台检测，启动/菜单都不再阻塞主线程
static volatile LONG g_pyBusy = 0;
static volatile LONG g_pyAskBox = 0;

static DWORD WINAPI PythonDetectThread(LPVOID) {
    Log(L"[py] thread begin");
    DetectPythonCore();
    Log(L"[py] thread end path=%d", (int)g_pythonPath.size());
    PostMessageW(g_hMain, WM_APP_PYDONE, 0, 0);
    InterlockedExchange(&g_pyBusy, 0);
    return 0;
}

static void StartPythonDetect(bool verbose) {
    InterlockedExchange(&g_pyAskBox, verbose ? 1 : 0);
    if (InterlockedCompareExchange(&g_pyBusy, 1, 0) != 0) return;
    if (g_hStatus) { g_statusForce = true; SetWindowTextW(g_hStatus, L"正在检测 Python…"); }
    if (!RunDetached(PythonDetectThread, NULL)) InterlockedExchange(&g_pyBusy, 0);
}

// ---------------- 运行 ----------------
static DWORD WINAPI ReaderThread(LPVOID param) {
    HANDLE hRead = (HANDLE)param;
    if (!hRead) return 0;
    char buf[4096];
    DWORD got = 0;
    std::string acc;
    DWORD lastPost = GetTickCount();

    auto flush = [&]() {
        if (acc.empty()) return;
        OutPush(acc);
        acc.clear();
        lastPost = GetTickCount();
    };

    for (;;) {
        BOOL ok = ReadFile(hRead, buf, sizeof(buf), &got, NULL);
        if (!ok || got == 0) break;
        // 不再设输出上限：脚本刷多久就收多久，界面只保留最近的一段
        acc.append(buf, (size_t)got);
        // 小批（≤4KB）立刻送走：脚本每隔一会儿 print 一个字时，
        // 以前要攒够 40ms 才发，读线程一阻塞在 ReadFile 上就永远等不到那一拍，
        // 界面上看着就是「循环打印没反应」。大批再按 40ms / 32KB 合并，避免刷屏卡死。
        if (acc.size() <= 4096u || acc.size() >= 32u * 1024u ||
            (GetTickCount() - lastPost) >= 40)
            flush();
        // 反压：界面来不及画的时候读慢一点，让管道积压、Python 自己卡在 write 上，
        // 跟真终端一模一样；否则读线程一路猛读，内存全堆在待显示缓冲里
        for (;;) {
            OutLockInit();
            EnterCriticalSection(&g_outLock);
            size_t pend = g_outPending.size();
            LeaveCriticalSection(&g_outLock);
            if (pend < 256u * 1024u) break;
            Sleep(6);
        }
    }
    flush();
    CloseHandle(hRead);   // 读端归读线程自己关，主线程不再跨线程强关正在 ReadFile 的句柄
    return 0;
}

struct RunWaitArg { HANDLE hProc; DWORD seq; };
static DWORD WINAPI WaiterThread(LPVOID param) {
    RunWaitArg* wa = (RunWaitArg*)param;
    if (!wa || !wa->hProc) { delete wa; return 0; }
    HANDLE hProc = wa->hProc;
    DWORD seq = wa->seq;
    delete wa;
    WaitForSingleObject(hProc, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(hProc, &code);
    // 进程退出时管道里往往还剩最后一截（最后几行 print），给读线程一点时间读干净再报完成
    Sleep(180);
    PostMessageW(g_hMain, WM_APP_DONE, (WPARAM)code, (LPARAM)seq);
    CloseHandle(hProc);
    return 0;
}

// 运行视图：整个窗口变成无边框大框，只留工具栏和输出区，切回编辑再还原
static LONG_PTR g_runSavedStyle = 0;
static RECT g_runSavedRect;
static bool g_runFull = false;
static bool g_stopBack = false;   // 手动点“停止”后，等进程收尾完自动切回编辑页
static bool g_runWasZoomed = false;   // 进全屏前是不是最大化状态，退出时按原样还原

static void EnterRunFull() {
    if (!g_hMain) return;
    // 运行时不再把窗口切成无边框全屏：脚本自己弹 GUI、或者你要切到浏览器看资料，
    // 全屏会把整块屏幕占死。现在只切页面，窗口大小/标题栏一律不动。
    if (IsIconic(g_hMain)) ShowWindow(g_hMain, SW_RESTORE);
    g_runFull = false;
    LayoutAll();
    InvalidateRect(g_hMain, NULL, TRUE);
    UpdateWindow(g_hMain);
}

static void ExitRunFull() {
    if (!g_runFull || !g_hMain) return;
    g_runFull = false;
    SetWindowLongPtrW(g_hMain, GWL_STYLE, g_runSavedStyle);
    SetWindowPos(g_hMain, NULL, g_runSavedRect.left, g_runSavedRect.top,
                 g_runSavedRect.right - g_runSavedRect.left, g_runSavedRect.bottom - g_runSavedRect.top,
                 SWP_FRAMECHANGED | SWP_NOZORDER | SWP_SHOWWINDOW);
    if (g_runWasZoomed) ShowWindow(g_hMain, SW_MAXIMIZE);
    LayoutAll();
    InvalidateRect(g_hMain, NULL, TRUE);
    UpdateWindow(g_hMain);
}

static void SetRunningUI(bool running) {
    g_running = running;
    if (g_hBtns[2]) InvalidateRect(g_hBtns[2], NULL, TRUE);
    if (g_hInput) {
        EnableWindow(g_hInput, running);
        // 运行时焦点先给日志区：只读 RichEdit 有焦点才会跟着滚到底；
        // 用户想输入时点一下底部输入框就行
        if (running) { if (g_hOut) SetFocus(g_hOut); }
        else {
            SetWindowTextW(g_hInput, L"");
            // 跑完还要能把输入行重新激活，否则下次运行 input() 敲不进去
            EnableWindow(g_hInput, TRUE);
            // 运行视图里编辑区是隐藏的，焦点给隐藏窗口会丢掉键盘
            if (g_runView) SetFocus(g_hMain);
            else SetFocus(g_hEdit);
        }
    }
    // 跑完了但还停在全屏大框里、而且用户已经切回编辑视图：把窗口边框还原，
    // 否则会出现“点了切换回编辑，但窗口还是没标题栏”的情况
    if (!running && g_runFull && !g_runView) ExitRunFull();
}

// 万一 TerminateProcess 只打到外层包装进程（解释器是它的子进程），
// 再按 PID 连子进程树一起清一遍，保证脚本真的停了
static void KillProcessTree(DWORD pid) {
    if (!pid) return;
    wchar_t args[128];
    swprintf_s(args, L"/c taskkill /PID %lu /T /F", pid);
    std::wstring cl = std::wstring(L"cmd.exe ") + args;
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::vector<wchar_t> buf(cl.begin(), cl.end());
    buf.push_back(L'\0');
    if (CreateProcessW(NULL, buf.data(), NULL, NULL, FALSE,
                       CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 3000);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
}

static void StopRun(bool userStop) {
    if (!g_running) return;
    if (g_inWrite) { CloseHandle(g_inWrite); g_inWrite = NULL; }
    DWORD pid = g_pi.dwProcessId;
    TerminateProcess(g_pi.hProcess, 1);
    KillProcessTree(pid);
    Log(userStop ? L"[run] StopRun(userStop=1)" : L"[run] StopRun(userStop=0)");
    if (userStop) {
        AppendOutput(L"\n[已手动停止]\n");
        // 不再等 WM_APP_DONE：点下去当场回编辑页，别让人盯着还在刷的日志等
        g_stopBack = false;
        ExitRunFull();
        g_runView = false;
        SetRunningUI(false);
        ShowPage(0);
        LayoutAll();
    }
}

// ---------------- 运行中输入 ----------------
static void SendInputLine() {
    if (!g_inWrite) return;
    wchar_t buf[2048] = L"";
    GetWindowTextW(g_hInput, buf, 2048);
    std::wstring line(buf);
    line += L"\n";
    std::string u8 = WideToUtf8(line);
    DWORD wrote = 0;
    WriteFile(g_inWrite, u8.c_str(), (DWORD)u8.size(), &wrote, NULL);
    AppendOutput(L"> " + std::wstring(buf) + L"\n");
    SetWindowTextW(g_hInput, L"");
}

static LRESULT CALLBACK InputSubProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                     UINT_PTR idSub, DWORD_PTR ref) {
    (void)idSub; (void)ref;
    if (msg == WM_KEYDOWN) {
        if (wParam == VK_RETURN) {
            SendInputLine();
            return 0;
        }
        if (wParam == VK_ESCAPE) {
            SetFocus(g_hEdit);
            return 0;
        }
    }
    if (msg == WM_CHAR && wParam == L'\r') return 0;   // 避免 Edit 响铃
    return DefSubclassProc(hWnd, msg, wParam, lParam);
}

// ══ GUI 脚本也能看到日志 ══════════════════════════════════════
// 脚本一旦用到 tkinter / PyQt / pygame 这类界面库，直接跑的话 print 会跟着
// 主循环一起闷掉，输出区一片空白，看起来像“什么都没发生”。
// 命中就套一层 wrapper：stdout/stderr 同时 tee 到真正的管道，界面照常弹。
static bool CodeUsesGui(const std::wstring& code) {
    static const wchar_t* keys[] = {
        L"tkinter", L"Tkinter", L"Tk(", L"PyQt", L"PySide", L"import wx", L"wx.App",
        L"kivy", L"pygame", L"turtle", L"customtkinter", L"dearpygui", L"flet",
        L"PySimpleGUI", L"nicegui", L"streamlit"
    };
    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
        if (code.find(keys[k]) != std::wstring::npos) return true;
    }
    return false;
}

static const char* kGuiWrap =
    "import sys, runpy, traceback\n"
    "p = sys.argv[1]\n"
    "sys.argv = [p]\n"
    "_so, _se = sys.__stdout__, sys.__stderr__\n"
    "class _Tee:\n"
    "    def __init__(self, a, b):\n"
    "        self.a, self.b = a, b\n"
    "    def write(self, s):\n"
    "        w = False\n"
    "        try:\n"
    "            if self.a is not None and self.a is not self.b:\n"
    "                self.a.write(s); w = True\n"
    "        except Exception:\n"
    "            pass\n"
    "        try:\n"
    "            if not w: self.b.write(s)\n"
    "            self.b.flush()\n"
    "        except Exception:\n"
    "            pass\n"
    "        return len(s)\n"
    "    def flush(self):\n"
    "        try:\n"
    "            if self.a is not None: self.a.flush()\n"
    "        except Exception: pass\n"
    "        try: self.b.flush()\n"
    "        except Exception: pass\n"
    "    def isatty(self): return False\n"
    "sys.stdout = _Tee(sys.stdout, _so)\n"
    "sys.stderr = _Tee(sys.stderr, _se)\n"
    "try:\n"
    "    runpy.run_path(p, run_name='__main__')\n"
    "except SystemExit:\n"
    "    pass\n"
    "except BaseException:\n"
    "    traceback.print_exc()\n";

// 直连 Python 模式：不经 PyEditLaunch 启动器、不写包装脚本文件，直接拉起 python.exe，
// 通过一条专用匿名管道把源码（或字节码）喂给解释器执行。stdin 管道完整留给脚本 input() 使用。
struct CodeFeedArg { HANDLE hWrite; std::string data; };
static DWORD WINAPI CodeFeedThread(LPVOID param) {
    CodeFeedArg* a = (CodeFeedArg*)param;
    if (a) {
        size_t pos = 0;
        while (pos < a->data.size()) {
            size_t chunk = a->data.size() - pos;
            if (chunk > 16384) chunk = 16384;
            DWORD wr = 0;
            if (!WriteFile(a->hWrite, a->data.data() + pos, (DWORD)chunk, &wr, NULL) || wr == 0) break;
            pos += wr;
        }
        CloseHandle(a->hWrite);
        delete a;
    }
    return 0;
}

static void RunScriptDirectPipe(const std::wstring& codeAll, const std::wstring& origPath, bool tryBytecode) {
    std::string payload;
    bool isBc = false;
    if (tryBytecode && !origPath.empty()) {
        std::string disk;
        if (ReadWholeFile(origPath, disk) && IsPybcBytes(disk)) {
            std::wstring srcW;
            std::string bc;
            if (ExtractPybc(disk, srcW, bc)) {
                // 打包成 magic(4) + bcLen(4) + bc + 源码UTF8：解释器版本 magic 不匹配时自动退回源码执行
                const unsigned char* mp = (const unsigned char*)disk.data() + 4;
                unsigned bcLen = (unsigned)bc.size();
                auto w32 = [&](unsigned v) {
                    char b[4] = { (char)(v & 255), (char)((v >> 8) & 255), (char)((v >> 16) & 255), (char)((v >> 24) & 255) };
                    payload.append(b, 4);
                };
                payload.append((const char*)mp, 4);
                w32(bcLen);
                payload.append(bc);
                std::string src8 = WideToUtf8(srcW);
                payload.append(src8);
                isBc = true;
            }
        }
    }
    if (payload.empty()) payload = WideToUtf8(codeAll);
    if (payload.empty()) { AppendOutput(L"[没有代码，未执行]\n"); return; }

    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    HANDLE hR = NULL, hW = NULL;
    if (!CreatePipe(&hR, &hW, &sa, 0)) { AppendOutput(L"[创建输出管道失败]\n"); return; }
    SetHandleInformation(hR, HANDLE_FLAG_INHERIT, 0);

    HANDLE hInR = NULL, hInW = NULL;
    if (!CreatePipe(&hInR, &hInW, &sa, 0)) { hInR = NULL; hInW = NULL; }
    else SetHandleInformation(hInW, HANDLE_FLAG_INHERIT, 0);

    // 代码专用管道：只有读端 hCodeR 给子进程，写端 hCodeW 禁止子进程继承，否则子进程自己握着写端永远读不到 EOF
    HANDLE hCodeR = NULL, hCodeW = NULL;
    if (!CreatePipe(&hCodeR, &hCodeW, &sa, 0)) {
        CloseHandle(hR); CloseHandle(hW);
        if (hInR) CloseHandle(hInR);
        if (hInW) CloseHandle(hInW);
        AppendOutput(L"[创建代码管道失败]\n");
        return;
    }
    SetHandleInformation(hCodeW, HANDLE_FLAG_INHERIT, 0);

    const char* boot =
        "import sys,os,marshal,msvcrt,importlib.util\n"
        "h=int(sys.argv[1]);m=sys.argv[2];p=sys.argv[3]\n"
        "f=os.fdopen(msvcrt.open_osfhandle(h,os.O_RDONLY|getattr(os,'O_BINARY',0)),'rb')\n"
        "d=f.read();f.close()\n"
        "sys.argv=[p]\n"
        "g={'__name__':'__main__','__file__':p,'__package__':None}\n"
        "if m!='1' and len(d)>=8 and d[:4]==importlib.util.MAGIC_NUMBER:\n"
        " n=int.from_bytes(d[4:8],'little');exec(marshal.loads(d[8:8+n]),g)\n"
        "else:\n"
        " s=d[8+int.from_bytes(d[4:8],'little'):].decode('utf-8-sig') if m!='1' else d.decode('utf-8-sig')\n"
        " exec(compile(s,p,'exec'),g)\n";
    std::wstring wb;
    for (const char* c = boot; *c; c++) wb.push_back((wchar_t)(unsigned char)*c);

    std::wstring shownFile = origPath.empty() ? (L"<pyedit>/" + std::to_wstring(GetCurrentProcessId()) + L".py") : origPath;
    std::wstring cmd = L"\"" + g_pythonPath + L"\" -X utf8 -u -c \"" + wb + L"\" " +
                       std::to_wstring((unsigned)(UINT_PTR)hCodeR) + (isBc ? L" 2 \"" : L" 1 \"") + shownFile + L"\"";

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hW;
    si.hStdError = hW;
    si.hStdInput = hInR;

    SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");
    SetEnvironmentVariableW(L"PYTHONUNBUFFERED", L"1");

    std::wstring workDir = DirNameOf(origPath);

    if (g_inWrite) { CloseHandle(g_inWrite); g_inWrite = NULL; }
    if (g_pi.hProcess) { CloseHandle(g_pi.hProcess); g_pi.hProcess = NULL; }
    if (g_pi.hThread) { CloseHandle(g_pi.hThread); g_pi.hThread = NULL; }
    ZeroMemory(&g_pi, sizeof(g_pi));
    DWORD seq = ++g_runSeq;
    BOOL ok = CreateProcessW(NULL, &cmd[0], NULL, NULL, TRUE,
                             CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT,
                             NULL, workDir.c_str(), &si, &g_pi);
    DWORD createErr = GetLastError();
    CloseHandle(hW);
    if (hInR) CloseHandle(hInR);
    CloseHandle(hCodeR);
    if (!ok) {
        CloseHandle(hR);
        if (hInW) CloseHandle(hInW);
        CloseHandle(hCodeW);
        wchar_t err[300];
        swprintf_s(err, L"[直连模式启动 Python 失败，错误码 %lu]\n", createErr);
        AppendOutput(err);
        return;
    }
    g_inWrite = hInW;

    ClearErrMark();
    SetWindowTextW(g_hOut, L"");
    g_outAll.clear();
    g_outU8Tail.clear();
    g_lastRunHadError = false;
    g_outputLimitShown = false;
    AppendOutput(isBc ? L"[直连 Python：直接装载文件内字节码执行（未写包装脚本）]\n\n"
                      : L"[直连 Python：代码已由管道直接交给解释器（未写包装脚本）]\n\n");

    g_hReadPipe = hR;
    SetRunningUI(true);
    g_outFollowHold = 0;
    SetTimer(g_hMain, IDT_RUNFOLLOW, 800, NULL);
    if (!g_runView) { g_runView = true; ShowPage(0); LayoutAll(); }
    EnterRunFull();

    if (!RunDetached(ReaderThread, (LPVOID)hR))
        AppendOutput(L"[读输出线程启动失败，请停止后重试]\n");

    CodeFeedArg* cfa = new CodeFeedArg{hCodeW, std::move(payload)};
    if (!RunDetached(CodeFeedThread, cfa)) {
        CloseHandle(hCodeW);
        delete cfa;
        AppendOutput(L"[代码投喂线程启动失败]\n");
    }

    HANDLE hProcDup = NULL;
    RunWaitArg* wa = new RunWaitArg{NULL, seq};
    if (DuplicateHandle(GetCurrentProcess(), g_pi.hProcess, GetCurrentProcess(), &hProcDup,
                        0, FALSE, DUPLICATE_SAME_ACCESS))
        wa->hProc = hProcDup;
    else
        wa->hProc = NULL;
    if (wa->hProc) {
        if (!RunDetached(WaiterThread, wa)) {
            CloseHandle(wa->hProc);
            delete wa;
            AppendOutput(L"[进程监视线程启动失败，请手动点停止]\n");
        }
    } else {
        delete wa;
        AppendOutput(L"[无法监视 Python 进程]\n");
    }
}

static void RunScript() {
    if (g_running) {
        // 上次跑完/停掉之后状态没复位的情况：进程其实早没了，这里直接放行重新跑，
        // 否则用户会看到“再按运行一点反应没有、只把上一次的报错留在屏幕上”
        bool alive = false;
        if (g_pi.hProcess) {
            DWORD ec = 0;
            if (GetExitCodeProcess(g_pi.hProcess, &ec)) alive = (ec == STILL_ACTIVE);
        }
        if (!alive) {
            // 进程其实已退出、只是 WM_APP_DONE 还在路上：先把旧收尾跑完，别直接改 UI 状态留一手烂句柄
            for (int i = 0; i < 50 && g_running; i++) { PumpUI(); Sleep(30); }
            if (g_running) StopRun(false);
        } else {
            StopRun(false);          // 真在跑：先停，停完接着重跑这一份
        }
        for (int i = 0; i < 80 && g_running; i++) { PumpUI(); Sleep(40); }
        if (g_running) {
            AppendOutput(L"\n[正在运行中，请先停止]\n");
            return;
        }
    }
    // 复用一份全文副本：以前这里查一次空白、下面判 GUI 库再取一次、写临时文件又取一次
    const std::wstring codeAll = GetEditText();
    // 一个字都没有：不进解释器，但也切到运行视图，明明白白告诉用户“没代码可跑”
    {
        const std::wstring& code = codeAll;
        bool blank = true;
        for (size_t i = 0; i < code.size(); i++) {
            wchar_t c = code[i];
            if (c != L' ' && c != L'\t' && c != L'\r' && c != L'\n') { blank = false; break; }
        }
        if (blank) {
            if (!g_runView) { g_runView = true; ShowPage(0); LayoutAll(); }
            EnterRunFull();
            SetWindowTextW(g_hOut, L"");
            g_outAll.clear();
            AppendOutput(L"[没有代码，未执行]\n");
            return;
        }
    }
    if (g_pythonPath.empty()) {
        DetectPython(false);
        if (g_pythonPath.empty()) {
            int r = MessageBoxW(g_hMain,
                L"没有检测到 Python，无法运行代码。\n\n"
                L"要先安装 Python 3 才能运行。现在打开下载页面吗？",
                L"缺少 Python", MB_YESNO | MB_ICONWARNING);
            if (r == IDYES) ShellExecuteW(g_hMain, L"open", L"https://www.python.org/downloads/", NULL, NULL, SW_SHOWNORMAL);
            return;
        }
    }
    bool pybcDoc = (g_curDoc >= 0 && g_curDoc < (int)g_docs.size() && g_docs[g_curDoc].pybcFmt == 2 && !g_docs[g_curDoc].encrypted);
    if (g_runDirectMode || pybcDoc) {
        bool tryBc = pybcDoc && !g_modified && !g_filePath.empty();
        RunScriptDirectPipe(codeAll, g_filePath, tryBc);
        return;
    }
    std::wstring runPath = g_filePath;
    if (g_modified || runPath.empty()) {
        SyncCurrentTab();
        if (!g_filePath.empty()) {
            // 有磁盘路径：静默存盘再跑，不打扰
            if (!SaveDoc(g_curDoc, false)) {
                AppendOutput(L"\n[已取消：保存失败，无法运行]\n");
                return;
            }
            runPath = g_filePath;
        } else {
            // 未保存的新文件：不弹窗，直接静默写到临时目录再运行
            wchar_t lad[MAX_PATH * 2] = L"";
            GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
            std::wstring dir = std::wstring(lad) + L"\\PyEditor\\temp";
            SHCreateDirectoryExW(NULL, dir.c_str(), NULL);
            std::wstring nm = (g_curDoc >= 0 && g_curDoc < (int)g_docs.size())
                            ? g_docs[g_curDoc].name : std::wstring(L"未命名1.py");
            if (nm.size() < 4 || _wcsicmp(nm.c_str() + nm.size() - 3, L".py") != 0) nm += L".py";
            // 多个窗口都叫“未命名1.py”时会互相覆盖对方的临时脚本，
            // 带上进程号，各跑各的
            runPath = dir + L"\\" + std::to_wstring(GetCurrentProcessId()) + L"_" + nm;
            std::string utf8 = WideToUtf8(codeAll);
            if (!WriteWholeFile(runPath, utf8)) {
                AppendOutput(L"\n[临时文件写入失败，无法运行]\n");
                return;
            }
        }
    }
    if (runPath.empty()) return;

    // 每次运行前清空界面输出（日志文件继续追加）
    ClearErrMark();
    SetWindowTextW(g_hOut, L"");
    g_outAll.clear();
    g_outU8Tail.clear();          // 上一轮残留的半个字符别带进这一轮
    g_lastRunHadError = false;
    g_outputLimitShown = false;
    bool caughtGui = false;
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;

    HANDLE hR = NULL, hW = NULL;
    if (!CreatePipe(&hR, &hW, &sa, 0)) { AppendOutput(L"[创建管道失败]\n"); return; }
    SetHandleInformation(hR, HANDLE_FLAG_INHERIT, 0);

    // 给子进程一个真正的 stdin 管道，这样脚本里的 input() 能等到用户在"输入"行回车
    HANDLE hInR = NULL, hInW = NULL;
    if (!CreatePipe(&hInR, &hInW, &sa, 0)) { hInR = NULL; hInW = NULL; }
    else SetHandleInformation(hInW, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hW;
    si.hStdError = hW;
    si.hStdInput = hInR;

    SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");
    SetEnvironmentVariableW(L"PYTHONUNBUFFERED", L"1");

    // 代码里用了界面库：套 wrapper 跑，保证 print / 异常照样进日志
    std::wstring cmd;
    {
        if (CodeUsesGui(codeAll)) {
            std::wstring wrapPath = TempDirPath() + L"\\_runwrap_" +
                                    std::to_wstring(GetCurrentProcessId()) + L".py";
            if (WriteWholeFile(wrapPath, std::string(kGuiWrap))) {
                cmd = L"\"" + g_pythonPath + L"\" \"" + wrapPath + L"\" \"" + runPath + L"\"";
                caughtGui = true;
            } else {
                cmd = L"\"" + g_pythonPath + L"\" \"" + runPath + L"\"";
            }
        } else {
            cmd = L"\"" + g_pythonPath + L"\" \"" + runPath + L"\"";
        }
    }
    std::wstring workDir = runPath;
    int slash = (int)workDir.find_last_of(L'\\');
    if (slash > 0) workDir = workDir.substr(0, (size_t)slash);

    // 先把上一轮可能残留的全局句柄收干净（正常已由 WM_APP_DONE 清掉）
    if (g_inWrite) { CloseHandle(g_inWrite); g_inWrite = NULL; }
    if (g_pi.hProcess) { CloseHandle(g_pi.hProcess); g_pi.hProcess = NULL; }
    if (g_pi.hThread) { CloseHandle(g_pi.hThread); g_pi.hThread = NULL; }
    ZeroMemory(&g_pi, sizeof(g_pi));
    DWORD seq = ++g_runSeq;
    BOOL ok = CreateProcessW(NULL, &cmd[0], NULL, NULL, TRUE,
                             CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT,
                             NULL, workDir.c_str(), &si, &g_pi);
    DWORD createErr = GetLastError();   // 必须在 CloseHandle 之前取错误码，否则被覆盖成 0
    CloseHandle(hW);
    if (hInR) CloseHandle(hInR);
    if (!ok) {
        CloseHandle(hR);
        if (hInW) { CloseHandle(hInW); hInW = NULL; }
        wchar_t err[300];
        swprintf_s(err, L"[启动 Python 失败，错误码 %lu]\n", createErr);
        AppendOutput(err);
        return;
    }
    g_inWrite = hInW;
    if (caughtGui) AppendOutput(L"[检测到界面库：已开启日志转发，界面和日志会同时出现]\n\n");

    g_hReadPipe = hR;   // 所有权在 ReaderThread（读完它自己 CloseHandle）
    SetRunningUI(true);
    g_outFollowHold = 0;                      // 新一轮运行，恢复“跟着日志往下滚”
    SetTimer(g_hMain, IDT_RUNFOLLOW, 800, NULL);
    // 点“运行”后自动进入运行界面（日志大窗 + 输入行），并把窗口切成无边框大框
    if (!g_runView) {
        g_runView = true;
        ShowPage(0);
        LayoutAll();
    }
    EnterRunFull();

    if (!RunDetached(ReaderThread, (LPVOID)hR)) {
        AppendOutput(L"[读输出线程启动失败，请停止后重试]\n");
    }
    // 给监视线程一份自己复制的进程句柄：主线程将来关掉 g_pi.hProcess 也不会碰坏它的句柄
    HANDLE hProcDup = NULL;
    RunWaitArg* wa = new RunWaitArg{NULL, seq};
    if (DuplicateHandle(GetCurrentProcess(), g_pi.hProcess, GetCurrentProcess(), &hProcDup,
                        0, FALSE, DUPLICATE_SAME_ACCESS))
        wa->hProc = hProcDup;
    else
        wa->hProc = NULL;
    if (wa->hProc) {
        if (!RunDetached(WaiterThread, wa)) {
            CloseHandle(wa->hProc);
            delete wa;
            AppendOutput(L"[进程监视线程启动失败，请手动点停止]\n");
        }
    } else {
        delete wa;
        AppendOutput(L"[无法监视 Python 进程]\n");
    }
}

// ---------------- 打开文件（按默认方式决定“编辑”还是“直接运行”） ----------------
static void OpenSmart(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fad;
    bool emptyFile = true;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad))
        emptyFile = (fad.nFileSizeHigh == 0 && fad.nFileSizeLow == 0);

    if (!LoadFileFromPath(path)) return;

    // 0 字节文件没有代码可执行，永远进编辑模式
    if ((g_openModeRun || g_openModeKind == 2) && !emptyFile) {
        if (g_running) StopRun(false);
        g_runView = true;
        ShowPage(0);
        LayoutAll();
        if (g_openModeKind == 2) RunScriptDirectPipe(GetEditText(), path, false);
        else RunScript();
    } else {
        g_runView = false;
        ShowPage(0);
        LayoutAll();
    }
}

// ---------------- 界面绘制 ----------------
static void DrawToolbarButton(DRAWITEMSTRUCT* dis) {
    int id = (int)dis->CtlID;
    bool isRun = (id == ID_BTN_RUN);
    bool isStop = (id == ID_BTN_STOP);
    bool isNav = (id >= ID_NAV_FIRST && id <= ID_NAV_LAST);
    bool hover = (g_btnHover == id);

    COLORREF fill;
    COLORREF border;
    COLORREF textCol;
    COLORREF backColor = C_BG;

    if (isNav) {
        bool cur = (id == ID_NAV_EDIT && g_page == 0) || (id == ID_NAV_BLOCKS && g_page == 4);
        fill = cur ? C_ACCENT : (hover ? C_PANEL_HI : C_PANEL);
        textCol = cur ? RGB(255, 255, 255) : C_TEXT;
        border = cur ? C_ACCENT : C_BORDER;
    } else if (isRun) {
        if (g_running) { fill = hover ? RGB(228, 96, 80) : RGB(200, 72, 58); textCol = RGB(255, 255, 255); border = fill; }
        else { fill = hover ? C_ACCENT_HI : C_ACCENT; textCol = RGB(255, 255, 255); border = fill; }
    } else if (isStop) {
        if (!g_running) { fill = C_PANEL; textCol = RGB(88, 92, 104); border = C_BORDER; }
        else { fill = hover ? RGB(228, 96, 80) : RGB(200, 72, 58); textCol = RGB(255, 255, 255); border = fill; }
    } else {
        fill = hover ? C_PANEL_HI : C_PANEL;
        textCol = C_TEXT;
        border = C_BORDER;
    }

    HDC dc = dis->hDC;
    // 先整块擦成背景色：圆角裁掉的那四个角就不会留下系统按钮色（黑主题下的"四角异色"）
    FillRect(dc, &dis->rcItem, g_brBg);
    HBRUSH b = CreateSolidBrush(fill);
    int rr = theme::LoadRound() ? S(8) : 0;
    HRGN rgn = CreateRoundRectRgn(0, 0, dis->rcItem.right + 1, dis->rcItem.bottom + 1, rr, rr);
    SelectClipRgn(dc, rgn);
    FillRect(dc, &dis->rcItem, b);
    DeleteObject(b);
    SelectClipRgn(dc, NULL);
    DeleteObject(rgn);

    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, 0, 0, dis->rcItem.right, dis->rcItem.bottom, rr, rr);
    SelectObject(dc, oldBr);
    SelectObject(dc, oldPen);
    DeleteObject(pen);

    wchar_t label[64];
    GetWindowTextW(dis->hwndItem, label, 64);
    if (isRun) wcscpy_s(label, g_running ? L"停止" : L"运行");
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, textCol);
    HGDIOBJ oldFont = SelectObject(dc, g_fontUI);
    DrawTextW(dc, label, -1, &dis->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont);
    (void)backColor;
}

static void PaintToolbarBg(HDC dc, RECT rc) {
    HBRUSH b = CreateSolidBrush(C_PANEL);
    FillRect(dc, &rc, b);
    DeleteObject(b);
    HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, 0, rc.bottom - 1, NULL);
    LineTo(dc, rc.right, rc.bottom - 1);
    SelectObject(dc, op);
    DeleteObject(pen);
}

// ══ 自绘菜单条（深色主题下不再出现系统白条）══════════════════
static int MenuH() { return S(30); }

struct MEntry { const wchar_t* text; int cmd; bool sep; };

static const MEntry kFileItems[] = {
    { L"新建标签",       IDM_NEW,      false },
    { L"打开到新标签…", IDM_OPEN,     false },
    { L"关闭当前标签",   IDM_CLOSETAB, false },
    { L"",               0,            true  },
    { L"保存",           IDM_SAVE,     false },
    { L"另存为…",       IDM_SAVEAS,   false },
    { L"",               0,            true  },
    { L"退出",           IDM_EXIT,     false },
};
static const MEntry kEditItems[] = {
    { L"撤销",     IDM_UNDO,      false },
    { L"重做",     IDM_REDO,      false },
    { L"",         0,             true  },
    { L"剪切",     IDM_CUT,       false },
    { L"复制",     IDM_COPY,      false },
    { L"粘贴",     IDM_PASTE,     false },
    { L"全选",     IDM_SELECTALL, false },
    { L"",         0,             true  },
    { L"查找…\tCtrl+F",   IDM_FIND,    false },
    { L"替换…\tCtrl+H",   IDM_REPLACE, false },
    { L"转到行…\tCtrl+G", IDM_GOTO,    false },
    { L"",         0,             true  },
    { L"放大字号", IDM_FONT_BIG,  false },
    { L"缩小字号", IDM_FONT_SMALL,false },
};
static const MEntry kRunItems[] = {
    { L"运行代码",   IDM_RUN,      false },
    { L"停止运行",   IDM_STOP,     false },
    { L"清空输出",   IDM_CLEAROUT, false },
    { L"变量归类到开头", IDM_TIDYVARS, false },
    { L"",           0,            true  },
    { L"打包为 EXE…", IDM_PACK,   false },
};
static const MEntry kViewItems[] = {
    { L"编辑器", IDM_PAGE_EDIT, false },
    { L"库",     IDM_PAGE_LIB,  false },
    { L"设置",   IDM_PAGE_SET,  false },
};
static const MEntry kHelpItems[] = {
    { L"检测 Python 环境",       IDM_PYTHON,    false },
    { L"安装 / 重装 Python…",    IDM_INSTALLPY, false },
    { L"Python 版本管理…",       IDM_PYVER,    false },
    { L"",                       0,             true  },
    { L"关于",                   IDM_ABOUT,     false },
};
struct MTop { const wchar_t* label; const MEntry* items; int n; };
static const MTop kTops[] = {
    { L"文件", kFileItems, (int)(sizeof(kFileItems)/sizeof(kFileItems[0])) },
    { L"编辑", kEditItems, (int)(sizeof(kEditItems)/sizeof(kEditItems[0])) },
    { L"运行", kRunItems,  (int)(sizeof(kRunItems)/sizeof(kRunItems[0])) },
    { L"视图", kViewItems, (int)(sizeof(kViewItems)/sizeof(kViewItems[0])) },
    { L"帮助", kHelpItems, (int)(sizeof(kHelpItems)/sizeof(kHelpItems[0])) },
};
static RECT g_topRc[5];
static int  g_topHot = -1;


static void PaintMenuStrip(HDC dc, int W) {
    RECT all = { 0, 0, W, MenuH() };
    HBRUSH b = CreateSolidBrush(C_PANEL);
    FillRect(dc, &all, b);
    DeleteObject(b);
    HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, 0, MenuH() - 1, NULL);
    LineTo(dc, W, MenuH() - 1);
    SelectObject(dc, op);
    DeleteObject(pen);

    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, g_fontUI ? g_fontUI : GetStockObject(DEFAULT_GUI_FONT));
    int x = S(10);
    for (int i = 0; i < 5; i++) {
        SIZE sz = { 0, 0 };
        GetTextExtentPoint32W(dc, kTops[i].label, (int)wcslen(kTops[i].label), &sz);
        int w = sz.cx + S(22);
        RECT r = { x, S(2), x + w, MenuH() - S(2) };
        g_topRc[i] = RECT{ x, 0, x + w, MenuH() };
        if (i == g_topHot) {
            HBRUSH hb = CreateSolidBrush(C_PANEL_HI);
            FillRect(dc, &r, hb);
            DeleteObject(hb);
        }
        SetTextColor(dc, i == g_topHot ? C_ACCENT : C_TEXT);
        DrawTextW(dc, kTops[i].label, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        x += w + S(2);
    }
    SelectObject(dc, of);
}


// ================= Beta 先行功能：代码报错行红色标记 + 行下直接显示错误行数与错误码 =================
static int g_errLine = 0;                 // 1-based 出错行号，0 表示无标注
static std::wstring g_errMsg;             // 错误码与错误信息（如 NameError: name 'x' is not defined）
static HWND g_hErrTip = NULL;             // 行下红色提示框（独立浮窗，绝不写入代码文本/撤销栈）
static HWND g_hErrBar = NULL;             // 出错代码行底部红色下划线

static LRESULT CALLBACK ErrTipProc(HWND hWnd, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hWnd, &ps);
        RECT rc; GetClientRect(hWnd, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(255, 239, 239));
        FillRect(dc, &rc, bg); DeleteObject(bg);
        HPEN pen = CreatePen(PS_SOLID, 2, RGB(220, 32, 32));
        HGDIOBJ op = SelectObject(dc, pen);
        Rectangle(dc, 0, 0, rc.right, rc.bottom);
        SelectObject(dc, op); DeleteObject(pen);
        // 左侧画一个醒目的粗红左括号形，点明出错位置
        HPEN bp = CreatePen(PS_SOLID, 4, RGB(220, 32, 32));
        op = SelectObject(dc, bp);
        MoveToEx(dc, S(10), S(5), NULL); LineTo(dc, S(4), S(5));
        LineTo(dc, S(4), rc.bottom - S(5)); LineTo(dc, S(10), rc.bottom - S(5));
        SelectObject(dc, op); DeleteObject(bp);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(192, 20, 20));
        HFONT f = g_fontUI ? g_fontUI : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        HGDIOBJ of = SelectObject(dc, f);
        RECT tr = { S(16), 0, rc.right - S(8), rc.bottom };
        std::wstring s = L"错误行数：第 " + std::to_wstring(g_errLine) + L" 行　|　错误码：" + g_errMsg;
        DrawTextW(dc, s.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, of);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
        // 点一下提示框：跳到出错行并关闭提示，方便直接改错
        if (g_hEdit && g_errLine > 0) {
            int li = (int)SendMessageW(g_hEdit, EM_LINEINDEX, g_errLine - 1, 0);
            int liEnd = (int)SendMessageW(g_hEdit, EM_LINEINDEX, g_errLine, 0);
            if (li >= 0) {
                CHARRANGE cr = { li, liEnd > li ? liEnd : li };
                SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
            }
            SetFocus(g_hEdit);
        }
        ShowWindow(hWnd, SW_HIDE);
        return 0;
    }
    return DefWindowProcW(hWnd, m, w, l);
}

static LRESULT CALLBACK ErrBarProc(HWND hWnd, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hWnd, &ps);
        RECT rc; GetClientRect(hWnd, &rc);
        HBRUSH b = CreateSolidBrush(RGB(220, 32, 32));
        FillRect(dc, &rc, b); DeleteObject(b);
        EndPaint(hWnd, &ps);
        return 0;
    }
    return DefWindowProcW(hWnd, m, w, l);
}

static void EnsureErrWindows() {
    if (g_hErrTip && g_hErrBar) return;
    HINSTANCE inst = g_hInst ? g_hInst : GetModuleHandleW(NULL);
    WNDCLASSW wc; ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = ErrTipProc; wc.hInstance = inst; wc.lpszClassName = L"PyBetaErrTip";
    wc.hCursor = LoadCursorW(NULL, IDC_HAND);
    RegisterClassW(&wc);
    wc.lpfnWndProc = ErrBarProc; wc.lpszClassName = L"PyBetaErrBar"; wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    RegisterClassW(&wc);
    if (!g_hErrBar) g_hErrBar = CreateWindowExW(WS_EX_NOACTIVATE, L"PyBetaErrBar", L"",
        WS_CHILD, 0, 0, 10, 2, g_hEdit, NULL, inst, NULL);
    if (!g_hErrTip) g_hErrTip = CreateWindowExW(WS_EX_NOACTIVATE, L"PyBetaErrTip", L"",
        WS_CHILD, 0, 0, 100, 30, g_hEdit, NULL, inst, NULL);
}

static void ClearErrMark() {
    g_errLine = 0; g_errMsg.clear();
    if (g_hErrTip) ShowWindow(g_hErrTip, SW_HIDE);
    if (g_hErrBar) ShowWindow(g_hErrBar, SW_HIDE);
    if (g_hGutter) InvalidateRect(g_hGutter, NULL, FALSE);
}

static void LayoutErrTip() {
    if (g_errLine <= 0 || !g_hEdit) return;
    EnsureErrWindows();
    if (!g_hErrTip || !g_hErrBar) return;
    RECT rc; GetClientRect(g_hEdit, &rc);
    if (rc.right < 120 || rc.bottom < 80) return;
    int li = (int)SendMessageW(g_hEdit, EM_LINEINDEX, (WPARAM)(g_errLine - 1), 0);
    if (li < 0) { ShowWindow(g_hErrTip, SW_HIDE); ShowWindow(g_hErrBar, SW_HIDE); return; }
    POINTL p0; ZeroMemory(&p0, sizeof(p0));
    SendMessageW(g_hEdit, EM_POSFROMCHAR, (WPARAM)&p0, (LPARAM)li);
    int lineH = S(20);
    int liNext = (int)SendMessageW(g_hEdit, EM_LINEINDEX, (WPARAM)g_errLine, 0);
    if (liNext > li) {
        POINTL p1; ZeroMemory(&p1, sizeof(p1));
        SendMessageW(g_hEdit, EM_POSFROMCHAR, (WPARAM)&p1, (LPARAM)liNext);
        if (p1.y - p0.y >= S(12)) lineH = p1.y - p0.y;
    }
    // 出错行滚出编辑器可视区时暂时隐藏提示，滚回来自动出现
    if (p0.y + lineH < 0 || p0.y > rc.bottom) {
        ShowWindow(g_hErrTip, SW_HIDE); ShowWindow(g_hErrBar, SW_HIDE);
        return;
    }
    int x = p0.x + S(2);
    if (x < S(8)) x = S(8);
    int maxW = rc.right - x - S(14);
    if (maxW < 200) { x = S(8); maxW = rc.right - x - S(14); }
    if (maxW < 120) maxW = 120;
    int barY = p0.y + lineH - S(3);
    int tipH = lineH + S(12);
    if (tipH < S(28)) tipH = S(28);
    if (tipH > S(46)) tipH = S(46);
    int tipY = barY + S(4);
    if (tipY + tipH > rc.bottom) tipY = p0.y - tipH - S(3);
    if (tipY < S(2)) tipY = S(2);
    SetWindowPos(g_hErrBar, HWND_TOP, x, barY, maxW, 2, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetWindowPos(g_hErrTip, HWND_TOP, x, tipY, maxW, tipH, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_hErrTip, NULL, TRUE);
}

static void ParseRunErrorAndShow() {
    ClearErrMark();
    const std::wstring& txt = g_outAll;
    if (txt.empty()) return;
    // 1) 找用户代码的最后一帧 File "...", line N（跳过标准库目录 ...\lib\... 帧）
    int candLine = 0;
    size_t p = 0;
    while (p < txt.size()) {
        size_t e = txt.find(L'\n', p);
        std::wstring line = (e == std::wstring::npos) ? txt.substr(p) : txt.substr(p, e - p);
        size_t fl = line.find(L"line ");
        if (fl != std::wstring::npos) {
            size_t d = fl + 5;
            while (d < line.size() && line[d] == L' ') d++;
            int n = 0;
            while (d < line.size() && line[d] >= L'0' && line[d] <= L'9') { n = n * 10 + (line[d] - L'0'); d++; }
            if (n > 0) {
                size_t q1 = line.find(L'"');
                size_t q2 = (q1 != std::wstring::npos) ? line.find(L'"', q1 + 1) : std::wstring::npos;
                bool stdlib = false;
                if (q1 != std::wstring::npos && q2 != std::wstring::npos) {
                    std::wstring fp = line.substr(q1 + 1, q2 - q1 - 1);
                    for (auto& c : fp) if (c == L'\\' || (c >= L'A' && c <= L'Z')) { if (c != L'\\') c += 32; else c = L'\\'; }
                    if (fp.find(L"\\lib\\") != std::wstring::npos) stdlib = true;
                }
                if (!stdlib) candLine = n;   // 最后一个非标准库帧就是用户代码出错行
            }
        }
        if (e == std::wstring::npos) break;
        p = e + 1;
    }
    // 2) 最后一行非空文本即错误码与描述（如 NameError: ... / SyntaxError: ...）
    std::wstring errLine;
    size_t end = txt.size();
    while (end > 0) {
        size_t ls = txt.find_last_of(L'\n', end - 1);
        size_t startL = (ls == std::wstring::npos) ? 0 : ls + 1;
        std::wstring ln = txt.substr(startL, end - startL);
        while (!ln.empty() && (ln.back() == L'\r' || ln.back() == L' ' || ln.back() == L'\t')) ln.pop_back();
        size_t b = ln.find_first_not_of(L" \t");
        if (b != std::wstring::npos && ln.find(L"File \"") == std::wstring::npos && ln.find(L"^") != 0) {
            errLine = ln.substr(b);
            break;
        }
        if (ls == std::wstring::npos) break;
        end = ls;
    }
    if (errLine.size() > 160) errLine = errLine.substr(0, 160) + L"...";
    if (candLine <= 0 || errLine.empty()) return;
    g_errLine = candLine;
    g_errMsg = errLine;
    EnsureErrWindows();
    LayoutErrTip();
    if (g_hGutter) InvalidateRect(g_hGutter, NULL, FALSE);
}

static void PaintGutter(HDC dc, RECT rc) {
    HBRUSH b = CreateSolidBrush(C_GUTTER);
    FillRect(dc, &rc, b);
    DeleteObject(b);

    HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, rc.right - 1, 0, NULL);
    LineTo(dc, rc.right - 1, rc.bottom);
    SelectObject(dc, op);
    DeleteObject(pen);

    if (!g_hEdit) return;

    int firstVisible = (int)SendMessageW(g_hEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (firstVisible < 0) firstVisible = 0;
    int totalLines = (int)SendMessageW(g_hEdit, EM_GETLINECOUNT, 0, 0);
    if (firstVisible >= totalLines) firstVisible = 0;

    int li0 = (int)SendMessageW(g_hEdit, EM_LINEINDEX, (WPARAM)firstVisible, 0);
    int li1 = (int)SendMessageW(g_hEdit, EM_LINEINDEX, (WPARAM)(firstVisible + 1), 0);
    POINTL p0;
    POINTL p1;
    ZeroMemory(&p0, sizeof(p0));
    ZeroMemory(&p1, sizeof(p1));

    // 行号用和正文同样的字体，字号不同会导致数字越往下越偏
    HGDIOBJ oldFont = SelectObject(dc, g_fontEditor ? g_fontEditor : g_fontGutter);

    int lineH = 0;
    if (li0 >= 0) {
        SendMessageW(g_hEdit, EM_POSFROMCHAR, (WPARAM)&p0, (LPARAM)li0);
        if (li1 > 0) {
            SendMessageW(g_hEdit, EM_POSFROMCHAR, (WPARAM)&p1, (LPARAM)li1);
            lineH = p1.y - p0.y;
        }
    }
    if (lineH <= 0) {
        // 只有一行（空文档 / 单行文件）时没有第二行可比，原来这里退化成 18px，
        // 字号一大行号就被裁成一条竖杠。按当前字体度量算，才跟正文行高对得上。
        TEXTMETRICW tm;
        ZeroMemory(&tm, sizeof(tm));
        if (GetTextMetricsW(dc, &tm)) lineH = tm.tmHeight + tm.tmExternalLeading;
        if (lineH <= 0) lineH = S(18);
    }

    // 当前行：用 EM_EXGETSEL 取 32 位偏移。EM_GETSEL 的老式指针写法在长文档上
    // 会读错位置，行号高亮就跳到别的行去
    CHARRANGE crSel;
    crSel.cpMin = 0;
    crSel.cpMax = 0;
    SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&crSel);
    int curLine = (int)SendMessageW(g_hEdit, EM_EXLINEFROMCHAR, 0, (LPARAM)crSel.cpMin);

    SetBkMode(dc, TRANSPARENT);

    for (int i = firstVisible; i < totalLines; i++) {
        int li = (int)SendMessageW(g_hEdit, EM_LINEINDEX, (WPARAM)i, 0);
        if (li < 0) break;
        POINTL pt;
        ZeroMemory(&pt, sizeof(pt));
        if (SendMessageW(g_hEdit, EM_POSFROMCHAR, (WPARAM)&pt, (LPARAM)li) == -1) {
            pt.y = p0.y + (i - firstVisible) * lineH;
        }
        int y = pt.y;
        if (y > rc.bottom) break;
        if (y + lineH <= 0) continue;
        wchar_t num[16];
        swprintf_s(num, L"%d", i + 1);
        RECT r;
        r.left = 0;
        r.right = rc.right - S(8);
        // 上下各留 2px：RichEdit 的行高偶尔比字体度量小一点，余量不够数字就会被切掉
        r.top = y;
        r.bottom = y + lineH;
        if (g_errLine > 0 && (i + 1) == g_errLine) {
            RECT brc = { S(4), y, rc.right - S(4), y + lineH };
            HBRUSH rb = CreateSolidBrush(RGB(214, 32, 32));
            FillRect(dc, &brc, rb); DeleteObject(rb);
            SetTextColor(dc, RGB(255, 255, 255));
        } else {
            SetTextColor(dc, (i == curLine) ? C_ACCENT : C_DIM);
        }
        DrawTextW(dc, num, -1, &r, DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    }

    SelectObject(dc, oldFont);
}

static void LayoutPageChildren();

// 行号区宽度：58 打底，但字号调大或行数上千之后，固定 58px 会把行号裁掉
// （32pt 下一位数字就 22px 左右，"1000" 根本放不下）。按当前字体实测数字宽度撑开。
static int GutterWidth() {
    int w = S(58);
    if (!g_fontEditor || !g_hEdit || !g_hMain) return w;
    int lines = (int)SendMessageW(g_hEdit, EM_GETLINECOUNT, 0, 0);
    if (lines < 1) lines = 1;
    int digits = 1;
    for (int n = lines; n >= 10; n /= 10) digits++;
    if (digits < 2) digits = 2;
    wchar_t probe[12];
    for (int i = 0; i < digits && i < 11; i++) probe[i] = L'8';
    probe[digits] = 0;
    HDC dc = GetDC(g_hMain);
    if (dc) {
        HGDIOBJ of = SelectObject(dc, g_fontEditor);
        SIZE sz = { 0, 0 };
        GetTextExtentPoint32W(dc, probe, digits, &sz);
        SelectObject(dc, of);
        ReleaseDC(g_hMain, dc);
        int need = sz.cx + S(20);
        if (need > w) w = need;
    }
    return w;
}

// 按按钮当前文字与字体实测宽度，避免大字号下写死宽度导致文字溢出压到相邻按钮
static int MeasureBtnWidth(HWND hBtn, int minW, int padX) {
    if (!hBtn || !IsWindow(hBtn)) return minW;
    wchar_t txt[128] = L"";
    GetWindowTextW(hBtn, txt, 127);
    HDC hdc = GetDC(hBtn);
    if (!hdc) return minW;
    HFONT f = (HFONT)SendMessageW(hBtn, WM_GETFONT, 0, 0);
    if (!f) f = g_fontUI;
    HFONT old = f ? (HFONT)SelectObject(hdc, f) : NULL;
    SIZE sz = {0, 0};
    GetTextExtentPoint32W(hdc, txt, (int)lstrlenW(txt), &sz);
    if (old) SelectObject(hdc, old);
    ReleaseDC(hBtn, hdc);
    int w = sz.cx + padX;
    return w < minW ? minW : w;
}

static void LayoutAll() {
    if (!g_hMain) return;
    if (g_hBlocks && !IsWindow(g_hBlocks)) g_hBlocks = NULL;
    if (g_hBlocks && g_page != 4) ShowWindow(g_hBlocks, SW_HIDE);   // 积木画布只在代码块页显示，绝不漏到编辑页
    RECT rc;
    GetClientRect(g_hMain, &rc);
    int W = rc.right, H = rc.bottom;
    static bool loggedOnce = false;
    if (!loggedOnce) {
        loggedOnce = true;
        RECT wr;
        GetWindowRect(g_hMain, &wr);
        Log(L"[layout] dpi=%d client=%dx%d win=%dx%d", g_dpi, W, H,
            wr.right - wr.left, wr.bottom - wr.top);
    }

    // 运行视图是无边框大框：菜单条整条不要，工具栏直接顶到窗口最上面
    int menuH = g_runView ? 0 : MenuH();
    int toolbarH = menuH + S(52);
    int tabsH = S(38);
    int statusH = S(28);
    int inputH = S(30);
    int outH = S(g_outHeight);
    int splitH = S(7);
    int gutterW = GutterWidth();

    // 标签条右边留出一小条给页面导航（编辑器 / 库 / 设置），跟资源管理器的标签栏一个思路
    int navW = S(58), navH = S(30), navGap = S(6);
    int navWs[4] = {0, 0, 0, 0};
    int navCount = 0;
    int navTotal = S(12);
    for (int i = 0; i < 4; i++) {
        if (!g_hNav[i]) continue;
        navWs[i] = MeasureBtnWidth(g_hNav[i], S(58), S(22));
        if (navCount > 0) navTotal += navGap;
        navTotal += navWs[i];
        navCount++;
    }
    if (navCount <= 0) { navCount = 3; navTotal = navW * navCount + navGap * (navCount - 1) + S(12); }
    if (g_runView) navTotal = 0;
    if (g_hTabs) MoveWindow(g_hTabs, 0, toolbarH, W - navTotal, tabsH, TRUE);
    int editTop = toolbarH + tabsH;
    int editBottom = H - statusH - inputH - outH - splitH;
    if (editBottom < editTop + S(120)) editBottom = editTop + S(120);
    int editH = editBottom - editTop;

    // 工具栏按钮
    int bh = S(32);
    int by = menuH + (S(52) - bh) / 2;
    int bx = S(12);
    for (int i = 0; i < 10; i++) {
        if (!g_hBtns[i]) continue;
        bool cand = true;
        if (g_runView && i != 2 && i != 5 && i != 7 && i != 8) cand = false;
        if (!g_runView && (i == 5 || i == 7 || i == 8)) cand = false;
        if (i == 9 && (!g_pybcUnlock || g_runView)) cand = false;
        if (g_page == 4 && i == 6) cand = false;
        if (!cand) { ShowWindow(g_hBtns[i], SW_HIDE); continue; }
        int bw = MeasureBtnWidth(g_hBtns[i], S(62), S(26));
        if (bx + bw > W - S(8)) { ShowWindow(g_hBtns[i], SW_HIDE); continue; }   // 窗口太窄放不下就隐藏，绝不叠字
        ShowWindow(g_hBtns[i], SW_SHOW);
        InvalidateRect(g_hBtns[i], NULL, TRUE);
        MoveWindow(g_hBtns[i], bx, by, bw, bh, TRUE);
        bx += bw + S(8);
    }

    // 页面导航（编辑器 / 库 / 设置）挪到标签条右端；运行视图里整块让位给“运行/停止 + 切换回编辑”
    {
        int navY = toolbarH + (tabsH - navH) / 2;
        int navRight = W - S(6);
        for (int i = 3; i >= 0; i--) {
            if (!g_hNav[i]) continue;
            if (g_runView) { ShowWindow(g_hNav[i], SW_HIDE); continue; }
            int bw = navWs[i] > 0 ? navWs[i] : navW;
            int x = navRight - bw;
            ShowWindow(g_hNav[i], SW_SHOW);
            MoveWindow(g_hNav[i], x, navY, bw, navH, TRUE);
            navRight = x - navGap;
        }
    }

    // 运行视图：上半日志，下半输入行（代码在后台跑，不显示编辑区）
    if (g_runView) {
        if (g_hCmp) ShowWindow(g_hCmp, SW_HIDE);
        if (g_hTabs) ShowWindow(g_hTabs, SW_HIDE);
        if (g_hGutter) ShowWindow(g_hGutter, SW_HIDE);
        if (g_hEdit) ShowWindow(g_hEdit, SW_HIDE);
        if (g_hSplit) ShowWindow(g_hSplit, SW_HIDE);
        int inH = S(36);
        int top = toolbarH + S(6);
        int outBottom = H - statusH - inH - S(6);
        if (outBottom < top + S(80)) outBottom = top + S(80);
        if (g_hOut) {
            ShowWindow(g_hOut, SW_SHOW);
            MoveWindow(g_hOut, 0, top, W, outBottom - top, TRUE);
        }
        if (g_hInput) {
            ShowWindow(g_hInput, SW_SHOW);
            MoveWindow(g_hInput, 0, outBottom + S(6), W, inH, TRUE);
        }
        if (g_hStatus) MoveWindow(g_hStatus, 0, H - statusH, W, statusH, TRUE);
        InvalidateRect(g_hMain, NULL, FALSE);
        return;
    }
    if (g_page == 4 && g_hBlocks) {
        // 代码块不是「另一个页面」，就是把编辑页中间那块代码区换掉：
        // 标签条、工具栏、分隔条、输出区、状态栏原样留着，切文件也还是在这一页切。
        if (g_hTabs) ShowWindow(g_hTabs, SW_SHOW);
        if (g_hGutter) ShowWindow(g_hGutter, SW_HIDE);
        if (g_hEdit) ShowWindow(g_hEdit, SW_HIDE);
        if (g_hSplit) ShowWindow(g_hSplit, SW_SHOW);
        if (g_hOut) ShowWindow(g_hOut, SW_SHOW);
        if (g_hInput) ShowWindow(g_hInput, SW_HIDE);
        if (g_hCmp) ShowWindow(g_hCmp, SW_HIDE);
        ShowWindow(g_hBlocks, SW_SHOW);
        MoveWindow(g_hBlocks, 0, editTop, W, editH, TRUE);
        MoveWindow(g_hSplit, 0, editBottom, W, splitH, TRUE);
        MoveWindow(g_hOut, 0, editBottom + splitH, W, outH, TRUE);
        MoveWindow(g_hStatus, 0, H - statusH, W, statusH, TRUE);
        InvalidateRect(g_hBlocks, NULL, TRUE);
        InvalidateRect(g_hMain, NULL, FALSE);
        return;
    }

    if (g_page != 0) {
        // 库 / 设置是真整页：标签条、行号、编辑区、输出区全体让位。
        // 以前这四行是无条件 Show 的，于是积木底下会透出半截原代码，标签条也被挡掉一半。
        if (g_hTabs) ShowWindow(g_hTabs, SW_HIDE);
        if (g_hGutter) ShowWindow(g_hGutter, SW_HIDE);
        if (g_hEdit) ShowWindow(g_hEdit, SW_HIDE);
        if (g_hSplit) ShowWindow(g_hSplit, SW_HIDE);
        if (g_hOut) ShowWindow(g_hOut, SW_HIDE);
        if (g_hInput) ShowWindow(g_hInput, SW_HIDE);
        if (g_hCmp) ShowWindow(g_hCmp, SW_HIDE);
        int top = toolbarH;
        int bot = H - statusH - S(6);
        if (bot < top + S(120)) bot = top + S(120);
        HWND pages[4] = {g_hPgHome, g_hPgLib, g_hPgSet, g_hBlocks};
        for (int i = 0; i < 4; i++)
            if (pages[i]) MoveWindow(pages[i], 0, top, W, bot - top, TRUE);
        LayoutPageChildren();
        InvalidateRect(g_hMain, NULL, FALSE);
        return;
    }
    if (g_hTabs) ShowWindow(g_hTabs, SW_SHOW);
    if (g_hGutter) ShowWindow(g_hGutter, SW_SHOW);
    if (g_hEdit) ShowWindow(g_hEdit, SW_SHOW);
    if (g_hSplit) ShowWindow(g_hSplit, SW_SHOW);
    if (g_hOut) ShowWindow(g_hOut, SW_SHOW);

    if (g_hCmp) {
        // 补全面板现在是浮在光标下面的小窗，不再挤占右侧一整条
        if (g_cmpOpen) {
            ShowWindow(g_hCmp, SW_SHOW);
            CmpReposition();
            SetWindowPos(g_hCmp, HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            InvalidateRect(g_hCmp, NULL, TRUE);
        } else {
            ShowWindow(g_hCmp, SW_HIDE);
        }
    }
    MoveWindow(g_hGutter, 0, editTop, gutterW, editH, TRUE);
    MoveWindow(g_hEdit, gutterW, editTop, W - gutterW, editH, TRUE);
    MoveWindow(g_hSplit, 0, editBottom, W, splitH, TRUE);
    MoveWindow(g_hOut, 0, editBottom + splitH, W, outH, TRUE);
    MoveWindow(g_hInput, 0, editBottom + splitH + outH, W, inputH, TRUE);
    MoveWindow(g_hStatus, 0, H - statusH, W, statusH, TRUE);

    InvalidateRect(g_hMain, NULL, FALSE);
}

// ================= 页面：首页 / 库 / 设置 =================
static void LayoutPageChildren();
static void HandlePageCommand(int id);
static std::wstring GetWindowTextStr(HWND h);
static void ApplyEditTheme(HWND hEdit, bool output);
static LRESULT CALLBACK BtnSubProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                   UINT_PTR idSubclass, DWORD_PTR refData);

static HFONT PageBigFont() {
    static HFONT f = NULL;
    if (!f) f = MakeFont(20, FW_SEMIBOLD, L"Microsoft YaHei UI");
    return f;
}
static HFONT PageTitleFont() {
    static HFONT f = NULL;
    if (!f) f = MakeFont(14, FW_SEMIBOLD, L"Microsoft YaHei UI");
    return f;
}
static HFONT PageMonoFont() {
    static HFONT f = NULL;
    if (!f) f = MakeFont(10, FW_NORMAL, L"Consolas");
    return f;
}

static std::wstring AppDirPath() {
    wchar_t exe[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, exe, MAX_PATH * 2);
    std::wstring p = exe;
    size_t pos = p.find_last_of(L'\\');
    if (pos != std::wstring::npos) p = p.substr(0, pos);
    return p;
}

static std::wstring LogFolderPath() {
    if (!g_logPath.empty()) {
        std::wstring p = g_logPath;
        size_t pos = p.find_last_of(L'\\');
        if (pos != std::wstring::npos) return p.substr(0, pos);
    }
    return ResolveLogDir();
}

static void LaunchTool(const wchar_t* exeName) {
    std::wstring dir = AppDirPath();
    std::wstring path = dir + L"\\" + exeName;
    if (!PathFileExistsW(path.c_str())) {
        std::wstring msg = std::wstring(L"没找到组件：") + exeName +
                           L"\n\n它应该和 PyEditor.exe 装在一起（重新跑一遍安装包即可）。";
        MessageBoxW(g_hMain, msg.c_str(), L"组件缺失", MB_ICONWARNING);
        return;
    }
    // 把本程序版本号甩给设置程序：它自己会跟自己的资源版本核对，
    // 不一致就当场提示“组件版本对不上，重装一遍”，省得用户看到老版设置还以为没更新
    std::wstring arg = std::wstring(L"/ver ") + APP_VERSION;
    ShellExecuteW(NULL, L"open", path.c_str(), arg.c_str(), dir.c_str(), SW_SHOWNORMAL);
}

static void OpenFolderPath(const std::wstring& dir) {
    if (dir.empty()) return;
    ShellExecuteW(NULL, L"open", dir.c_str(), NULL, NULL, SW_SHOWNORMAL);
}

static LRESULT CALLBACK PyPageProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brBg);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        SetBkColor(dc, C_BG);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, C_TEXT);
        return (LRESULT)g_brBg;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT_BG);
        if (!g_brEditPage) g_brEditPage = CreateSolidBrush(C_EDIT_BG);
        return (LRESULT)g_brEditPage;
    }
    case WM_ACTIVATE:
    case WM_NCACTIVATE: {
        // 前台/后台来回切的时候，鼠标其实早就不在按钮上了，但悬停状态还留着，
        // 重画就会按悬停色（浅色主题下接近白）刷一遍，看着像按钮突然变白。
        if (g_btnHover) { g_btnHover = 0; }
        g_tabHover = -1;
        for (int i = 0; i < 9; i++) if (g_hBtns[i]) InvalidateRect(g_hBtns[i], NULL, TRUE);
        if (g_hTabs) InvalidateRect(g_hTabs, NULL, TRUE);
        InvalidateRect(hWnd, NULL, FALSE);
        return 0;
    }

    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lParam;
        if (dis->CtlID >= ID_PAGE_FIRST && dis->CtlID <= ID_PAGE_LAST) {
            DrawToolbarButton(dis);
            return TRUE;
        }
        return FALSE;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if (code == BN_CLICKED || code == 0) HandlePageCommand(id);
        return 0;
    }
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static HWND MakePageButton(HWND parent, const wchar_t* text, int id) {
    HWND b = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                             0, 0, 10, 10, parent, (HMENU)(INT_PTR)id, g_hInst, NULL);
    SendMessageW(b, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
    SetWindowSubclass(b, BtnSubProc, (UINT_PTR)id, 0);
    return b;
}

static HWND MakePageText(HWND parent, const wchar_t* text, bool title, bool mono) {
    HWND s = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT,
                             0, 0, 10, 10, parent, NULL, g_hInst, NULL);
    HFONT f = title ? PageTitleFont() : (mono ? PageMonoFont() : g_fontUI);
    SendMessageW(s, WM_SETFONT, (WPARAM)f, TRUE);
    return s;
}

static void CreatePages(HWND hWnd) {
    // 首页 / 库 / 设置 都拆成独立 exe 了，主程序不再创建这些页面
    (void)hWnd;
    return;

    g_hPgHome = CreateWindowExW(0, L"PyPage", L"", WS_CHILD | WS_CLIPCHILDREN,
                                0, 0, 10, 10, hWnd, (HMENU)ID_PAGE_HOME, g_hInst, NULL);
    g_hPgLib = CreateWindowExW(0, L"PyPage", L"", WS_CHILD | WS_CLIPCHILDREN,
                               0, 0, 10, 10, hWnd, (HMENU)ID_PAGE_LIB, g_hInst, NULL);
    g_hPgSet = CreateWindowExW(0, L"PyPage", L"", WS_CHILD | WS_CLIPCHILDREN,
                               0, 0, 10, 10, hWnd, (HMENU)ID_PAGE_SET, g_hInst, NULL);

    // 首页
    if (g_hPgHome) {
        g_hHomeTitle = MakePageText(g_hPgHome, L"Python 编辑器", true, false);
        SendMessageW(g_hHomeTitle, WM_SETFONT, (WPARAM)PageBigFont(), TRUE);
        g_hHomeSub = MakePageText(g_hPgHome, L"", false, false);
        g_hHomeDesc = MakePageText(g_hPgHome,
            L"纯 C++ 写的原生 Win32 编辑器：多标签、实时语法高亮、行号、一键运行、PyInstaller 打包。\r\n"
            L"不需要浏览器，也不依赖任何运行时，只用系统自带的 RichEdit 组件。", false, false);
        g_hHomeEnv = MakePageText(g_hPgHome, L"", false, true);
        g_hHomeBtns[0] = MakePageButton(g_hPgHome, L"新建文件", ID_HOME_NEW);
        g_hHomeBtns[1] = MakePageButton(g_hPgHome, L"打开文件", ID_HOME_OPEN);
        g_hHomeBtns[2] = MakePageButton(g_hPgHome, L"打包成 EXE", ID_HOME_PACK);
        g_hHomeBtns[3] = MakePageButton(g_hPgHome, L"检测 Python", ID_HOME_PY);
    }

    // 库
    if (g_hPgLib) {
        g_hLibHint = MakePageText(g_hPgLib, L"已安装的库（来自当前 Python 的 pip list）", true, false);
        g_hLibList = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
            0, 0, 10, 10, g_hPgLib, (HMENU)ID_LIB_LIST, g_hInst, NULL);
        ApplyEditTheme(g_hLibList, true);
        g_hLibName = CreateWindowExW(0, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
            0, 0, 10, 10, g_hPgLib, (HMENU)ID_LIB_NAME, g_hInst, NULL);
        SendMessageW(g_hLibName, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        SendMessageW(g_hLibName, EM_SETCUEBANNER, TRUE, (LPARAM)L"输入要安装的库名，例如 requests");
        g_hLibBtns[0] = MakePageButton(g_hPgLib, L"安装", ID_LIB_INSTALL);
        g_hLibBtns[1] = MakePageButton(g_hPgLib, L"刷新", ID_LIB_REFRESH);
    }

    // 设置
    if (g_hPgSet) {
        g_hSetInfo = MakePageText(g_hPgSet, L"", true, false);
        g_hSetBtns[0] = MakePageButton(g_hPgSet, L"重新检测 Python", ID_SET_DETECT);
        g_hSetBtns[1] = MakePageButton(g_hPgSet, L"安装 / 重装 Python", ID_SET_PY);
        g_hSetBtns[2] = MakePageButton(g_hPgSet, L"打开程序目录", ID_SET_OPENAPP);
        g_hSetBtns[3] = MakePageButton(g_hPgSet, L"打开日志目录", ID_SET_OPENLOG);
        g_hSetBtns[4] = MakePageButton(g_hPgSet, L"字号 +", ID_SET_BIG);
        g_hSetBtns[5] = MakePageButton(g_hPgSet, L"字号 -", ID_SET_SMALL);
        g_hSetBtns[6] = MakePageButton(g_hPgSet, L"默认打开方式：编辑", ID_SET_MODE);
    }
}

static void LayoutPageChildren() {
    RECT prc;
    int W = 0, H = 0;
    if (g_page == 4) return;   // 代码块是整块自绘，没有子控件要摆
    HWND cur = (g_page == 1) ? g_hPgHome : (g_page == 2) ? g_hPgLib : g_hPgSet;
    if (cur) {
        GetClientRect(cur, &prc);
        W = prc.right;
        H = prc.bottom;
    }
    int pad = S(36);
    int bh = S(34);

    if (g_page == 1 && g_hPgHome) {
        int wide = W - pad * 2;
        MoveWindow(g_hHomeTitle, pad, S(22), wide, S(38), TRUE);
        MoveWindow(g_hHomeSub, pad, S(64), wide, S(22), TRUE);
        MoveWindow(g_hHomeDesc, pad, S(104), wide, S(56), TRUE);
        MoveWindow(g_hHomeEnv, pad, S(172), wide, S(52), TRUE);
        int y = S(238);
        int bw = S(128), gap = S(10);
        int total = bw * 4 + gap * 3;
        if (total > wide) { bw = (wide - gap * 3) / 4; total = bw * 4 + gap * 3; }
        int x = pad;
        for (int i = 0; i < 4; i++) {
            if (g_hHomeBtns[i]) MoveWindow(g_hHomeBtns[i], x, y, bw, bh, TRUE);
            x += bw + gap;
        }
        return;
    }

    if (g_page == 2 && g_hPgLib) {
        int wide = W - pad * 2;
        MoveWindow(g_hLibHint, pad, S(16), wide, S(26), TRUE);
        int bottomRow = H - S(14) - bh;
        int listTop = S(48);
        int listH = bottomRow - S(10) - listTop;
        if (listH < S(80)) listH = S(80);
        if (g_hLibList) MoveWindow(g_hLibList, pad, listTop, wide, listH, TRUE);
        int inputW = wide - S(100) * 2 - S(20) - S(8);
        if (inputW < S(120)) inputW = wide - S(220);
        if (g_hLibName) MoveWindow(g_hLibName, pad, bottomRow, inputW, bh, TRUE);
        int bx = pad + inputW + S(8);
        if (g_hLibBtns[0]) MoveWindow(g_hLibBtns[0], bx, bottomRow, S(96), bh, TRUE);
        if (g_hLibBtns[1]) MoveWindow(g_hLibBtns[1], bx + S(104), bottomRow, S(96), bh, TRUE);
        return;
    }

    if (g_page == 3 && g_hPgSet) {
        int wide = W - pad * 2;
        MoveWindow(g_hSetInfo, pad, S(16), wide, S(150), TRUE);
        int y = S(180);
        int bw = S(150), gap = S(10);
        for (int i = 0; i < 4; i++) {
            if (g_hSetBtns[i]) MoveWindow(g_hSetBtns[i], pad + (i % 2) * (bw + gap), y + (i / 2) * (bh + S(10)), bw, bh, TRUE);
        }
        int y2 = y + (bh + S(10)) * 2 + S(6);
        for (int i = 4; i < 6; i++) {
            if (g_hSetBtns[i]) MoveWindow(g_hSetBtns[i], pad + (i - 4) * (S(96) + gap), y2, S(96), bh, TRUE);
        }
        int y3 = y2 + bh + S(10);
        if (g_hSetBtns[6]) MoveWindow(g_hSetBtns[6], pad, y3, S(202), bh, TRUE);
        (void)wide;
        return;
    }
}

static void RefreshHomeInfo() {
    if (g_hHomeSub) {
        std::wstring s = std::wstring(APP_VERSION_LABEL) + L"　·　单 EXE，零依赖运行时";
        SetWindowTextW(g_hHomeSub, s.c_str());
    }
    if (g_hHomeEnv) {
        std::wstring s;
        if (g_pythonPath.empty()) {
            s = L"Python：未检测到\r\n（点“检测 Python”或在「设置」里安装 Python）";
        } else {
            s = L"Python：" + g_pythonVer + L"\r\n" + g_pythonPath;
        }
        SetWindowTextW(g_hHomeEnv, s.c_str());
    }
}

static void RefreshSetInfo() {
    if (!g_hSetInfo) return;
    std::wstring s;
    s += L"版本：" + std::wstring(APP_VERSION_LABEL) + L"\r\n";
    if (g_pythonPath.empty()) s += L"Python：未检测到\r\n";
    else s += L"Python：" + g_pythonVer + L"\r\n解释器：" + g_pythonPath + L"\r\n";
    s += L"安装目录：" + AppDirPath() + L"\r\n";
    s += L"日志目录：" + LogFolderPath() + L"\r\n";
    s += L"当前字号：" + std::to_wstring(g_fontPt) + L" pt\r\n";
    s += L"默认打开方式：" + std::wstring(g_openModeKind == 2 ? L"Python 直跑（不经启动器包装）" : (g_openModeKind == 1 ? L"直接运行（上半日志 / 下半输入）" : L"编辑代码"));
    SetWindowTextW(g_hSetInfo, s.c_str());
    if (g_hSetBtns[6]) SetWindowTextW(g_hSetBtns[6], g_openModeKind == 2 ? L"默认打开方式：Python 直跑" : (g_openModeRun ? L"默认打开方式：运行" : L"默认打开方式：编辑"));
}

// ---- 库列表 / 安装（后台线程跑 pip） ----
static void LibPostText(const std::wstring& s) {
    HWND m = g_hMain;
    if (!m || !IsWindow(m)) return;
    std::wstring* heap = new std::wstring(s);
    if (!PostMessageW(m, WM_APP_LIBTEXT, 0, (LPARAM)heap)) delete heap;
}

static DWORD WINAPI LibThreadProc(LPVOID) {
    std::wstring out;
    if (g_pythonPath.empty()) {
        LibPostText(L"未检测到 Python，无法读取库列表。\r\n请先在「设置」里安装或检测 Python。\r\n");
    } else {
        std::wstring cmd;
        if (g_libMore == 2) {
            cmd = L"\"" + g_pythonPath + L"\" -m pip install " + g_libPending + L" --disable-pip-version-check";
        } else {
            cmd = L"\"" + g_pythonPath + L"\" -m pip list --disable-pip-version-check";
        }
        std::wstring res;
        // pip install 以前用的是 3 秒超时的探测命令函数，跑 3 秒就被强杀，大库永远装不上！
        DWORD limitMs = (g_libMore == 2) ? (15u * 60u * 1000u) : (3u * 60u * 1000u);
        if (!CaptureCmd(cmd, res, limitMs))
            res += L"\r\n（命令未正常跑完，可能超时或被中止。请检查 Python 与 pip）\r\n";
        LibPostText(res);
    }
    PostMessageW(g_hMain, WM_APP_LIBDONE, (WPARAM)((g_libMore == 2) ? 1 : 0), 0);
    return 0;
}

static void RefreshLibList() {
    if (!g_hLibList) return;
    if (InterlockedExchange(&g_libBusy, 1) != 0) return;
    g_libMore = 1;
    g_libPending.clear();
    SetWindowTextW(g_hLibList, L"正在读取已安装的库…\r\n");
    if (!RunDetached(LibThreadProc, NULL)) InterlockedExchange(&g_libBusy, 0);
}

static void LibInstallNow() {
    if (InterlockedCompareExchange(&g_libBusy, 0, 0) != 0) return;
    if (g_pythonPath.empty()) {
        MessageBoxW(g_hMain, L"未检测到 Python，无法安装库。\n请先在「设置」里安装或重新检测 Python。",
                    L"无法安装", MB_ICONWARNING);
        return;
    }
    wchar_t name[128] = L"";
    GetWindowTextW(g_hLibName, name, 128);
    std::wstring s = name;
    while (!s.empty() && (s.front() == L' ' || s.front() == L'\t')) s.erase(s.begin());
    while (!s.empty() && (s.back() == L' ' || s.back() == L'\t')) s.pop_back();
    if (s.empty()) {
        MessageBoxW(g_hMain, L"请先在输入框里填要安装的库名，例如 requests。", L"提示", MB_ICONINFORMATION);
        return;
    }
    for (size_t i = 0; i < s.size(); i++) {
        wchar_t c = s[i];
        bool ok = (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
                  c == L'-' || c == L'_' || c == L'.' || c == L'=';
        if (!ok) {
            MessageBoxW(g_hMain, L"库名只能包含字母、数字和 - _ . = 这些符号。", L"库名不合法", MB_ICONWARNING);
            return;
        }
    }
    if (InterlockedExchange(&g_libBusy, 1) != 0) return;
    g_libMore = 2;
    g_libPending = s;
    std::wstring note = L"\r\n> pip install " + s + L"\r\n";
    std::wstring all = GetWindowTextStr(g_hLibList) + note;
    SetWindowTextW(g_hLibList, all.c_str());
    if (!RunDetached(LibThreadProc, NULL)) InterlockedExchange(&g_libBusy, 0);
}

// 取控件文本的小工具
static std::wstring GetWindowTextStr(HWND h) {
    if (!h) return std::wstring();
    int n = (int)SendMessageW(h, WM_GETTEXTLENGTH, 0, 0);
    std::wstring s;
    s.resize(n + 1);
    GetWindowTextW(h, (wchar_t*)s.data(), n + 1);
    s.resize(n);
    return s;
}

// ================= 「代码块」组件（独立模块 blocks.dll） =================
// 积木视图整个搬进了 DLL：主程序只做三件事——把 DLL 载进来、把当前文件内容喂进去、
// 改完把内容收回来。组件没装 / DLL 载不起来，这里就什么也不做，按钮也不会出现。
// 清单里带签名口令，被改过就拒绝加载（跟设置页 CompInstall 校验的是同一串）。

static const wchar_t* kBlkSig = L"BLCK-1lbh1-official-9f2a";

static std::wstring BlkExeDir() {
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    std::wstring d = exe;
    size_t p = d.find_last_of(L'\\');
    return (p == std::wstring::npos) ? d : d.substr(0, p);
}

static bool BlocksCompEnabled() {
    std::wstring p = BlkExeDir() + L"\\components\\blocks\\manifest.json";
    if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    char buf[2048] = {0};
    int got = 0;
    FILE* f = _wfopen(p.c_str(), L"rb");
    if (!f) return false;
    got = (int)fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    if (got <= 0) return false;
    char sigA[64] = {0};
    WideCharToMultiByte(CP_UTF8, 0, kBlkSig, -1, sigA, 63, NULL, NULL);
    if (!strstr(buf, sigA) || !strstr(buf, "\"id\":\"blocks\"")) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            MessageBoxW(NULL, L"「代码块」组件的签名校验没通过，无法加载。\n\n"
                              L"（清单被改过，或者不是官方那份。重新在设置里装一次就行。）",
                        L"无法加载「代码块」组件", MB_OK | MB_ICONWARNING);
        }
        return false;
    }
    return true;
}

// ---- DLL 接口（跟 blocks_mod.cpp 里的导出一一对应）----
typedef void (WINAPI *BLK_CB)(int what, const wchar_t* text, int len, void* ctx);
typedef struct {
    int      dpi;
    unsigned bg, panel, panelHi, accent, border, text, dim;
    int      round;
    void*    fontUI;
} BlkHostDll;
typedef void (WINAPI *PFN_BLK_INIT)(const BlkHostDll*);
typedef HWND (WINAPI *PFN_BLK_CREATE)(HWND, const wchar_t*, int, BLK_CB, void*);
typedef void (WINAPI *PFN_BLK_LOAD)(HWND, const wchar_t*, int);
typedef void (WINAPI *PFN_BLK_DESTROY)();

static HMODULE          g_blkDll = NULL;
static PFN_BLK_INIT     pBlkInit = NULL;
static PFN_BLK_CREATE   pBlkCreate = NULL;
static PFN_BLK_LOAD     pBlkLoad = NULL;
static PFN_BLK_DESTROY  pBlkDestroy = NULL;
static bool             g_blkDllTried = false;

// 宿主给 DLL 的一坨常量：颜色/DPI/圆角/字体，DLL 那边不认主程序的全局
static void FillBlkHost(BlkHostDll& h) {
    h.dpi = g_dpi;
    h.bg = (unsigned)C_BG;
    h.panel = (unsigned)C_PANEL;
    h.panelHi = (unsigned)C_PANEL_HI;
    h.accent = (unsigned)C_ACCENT;
    h.border = (unsigned)C_BORDER;
    h.text = (unsigned)C_TEXT;
    h.dim = (unsigned)C_DIM;
    h.round = theme::LoadRound() ? 1 : 0;
    h.fontUI = (void*)g_fontUI;
}

static bool LoadBlocksDll() {
    if (pBlkCreate) return true;
    std::wstring p = BlkExeDir() + L"\\components\\blocks\\blocks.dll";
    if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) return false;   // 文件还没来：下次监视定时器继续试，别永久判死刑
    static ULONGLONG s_failTick = 0;
    if (g_blkDllTried) {
        // 之前失败过：等 5 秒允许重试（热装组件/刚杀软解锁后能自己恢复，不用重启编辑器）
        if (GetTickCount64() - s_failTick < 5000) return false;
        g_blkDllTried = false;
    }
    g_blkDllTried = true;
    g_blkDll = LoadLibraryW(p.c_str());
    if (!g_blkDll) {
        s_failTick = GetTickCount64();
        Log(L"[blocks] LoadLibrary failed err=%lu", GetLastError());
        return false;
    }
    pBlkInit = (PFN_BLK_INIT)GetProcAddress(g_blkDll, "BlkInit");
    pBlkCreate = (PFN_BLK_CREATE)GetProcAddress(g_blkDll, "BlkCreate");
    pBlkLoad = (PFN_BLK_LOAD)GetProcAddress(g_blkDll, "BlkLoad");
    pBlkDestroy = (PFN_BLK_DESTROY)GetProcAddress(g_blkDll, "BlkDestroy");
    if (!pBlkInit || !pBlkCreate || !pBlkLoad || !pBlkDestroy) {
        Log(L"[blocks] export missing");
        FreeLibrary(g_blkDll);
        g_blkDll = NULL;
        pBlkInit = NULL; pBlkCreate = NULL; pBlkLoad = NULL; pBlkDestroy = NULL;
        s_failTick = GetTickCount64();
        return false;
    }
    BlkHostDll h;
    FillBlkHost(h);
    pBlkInit(&h);
    return true;
}

// DLL 里改完内容 → 回写编辑区（跟以前 BlocksCommit 干的事一样）
static void WINAPI BlkCommitCb(int what, const wchar_t* text, int len, void* ctx) {
    static bool s_busy = false;
    if (s_busy) return;   // 回写过程中禁止重入提交
    struct BusyGuard { bool& r; explicit BusyGuard(bool& b) : r(b) { r = true; } ~BusyGuard() { r = false; } } bg(s_busy);
    (void)ctx;
    if (what == 1) {                 // 「一键转成代码」：回到编辑器页面
        PostMessageW(g_hMain, WM_COMMAND, (WPARAM)ID_NAV_EDIT, 0);
        return;
    }
    if (!text || !g_hEdit) return;
    std::wstring t(text, (size_t)len);
    // 积木回写的行尾统一成 CRLF，跟编辑器内部一致
    std::wstring out;
    out.reserve(t.size() + 16);
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i] == L'\r') continue;
        if (t[i] == L'\n') out += L"\r\n";
        else out += t[i];
    }
    // 用选区替换代替 WM_SETTEXT：保留撤销栈（积木改错了能 Ctrl+Z 退回来），也不再弹回文件第一行
    POINTL sp;
    ZeroMemory(&sp, sizeof(sp));
    SendMessageW(g_hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&sp);
    CHARRANGE cr0;
    ZeroMemory(&cr0, sizeof(cr0));
    SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&cr0);
    g_loading = true;
    SendMessageW(g_hEdit, WM_SETREDRAW, FALSE, 0);
    SendMessageW(g_hEdit, EM_SETSEL, 0, (LPARAM)-1);
    SendMessageW(g_hEdit, EM_REPLACESEL, FALSE, (LPARAM)out.c_str());
    LONG newLen = (LONG)SendMessageW(g_hEdit, WM_GETTEXTLENGTH, 0, 0);
    LONG pos = cr0.cpMin;
    if (pos > newLen) pos = newLen;
    if (pos < 0) pos = 0;
    SendMessageW(g_hEdit, EM_SETSEL, pos, pos);
    SendMessageW(g_hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&sp);
    SendMessageW(g_hEdit, WM_SETREDRAW, TRUE, 0);
    SendMessageW(g_hEdit, EM_SETMODIFY, TRUE, 0);
    g_loading = false;
    g_modified = true;
    if (g_curDoc >= 0 && g_curDoc < (int)g_docs.size()) {
        g_docs[g_curDoc].text = out;
        g_docs[g_curDoc].modified = true;
        TabInvalidate();
    }
    UpdateStatus();
    RedrawWindow(g_hEdit, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    Highlight();
}

static std::wstring EditorTextForBlocks() {
    if (!g_hEdit || !IsWindow(g_hEdit)) return std::wstring();
    for (int attempt = 0; attempt < 3; attempt++) {
        int n = GetWindowTextLengthW(g_hEdit);
        if (n < 0) n = 0;
        std::vector<wchar_t> buf((size_t)n + 2, L'\0');
        int got = GetWindowTextW(g_hEdit, buf.data(), n + 2);
        if (got <= n) return std::wstring(buf.data(), (size_t)(got < 0 ? 0 : got));
    }
    return GetEditText();
}

static void BlocksEnsureWnd(HWND parent) {
    if (g_hBlocks && !IsWindow(g_hBlocks)) g_hBlocks = NULL;   // 窗口已被销毁但指针没清：允许重建
    if (g_hBlocks) return;
    if (!LoadBlocksDll()) {
        // 清单在、DLL 不在：组件是半截的，得说清楚，别让人点按钮没反应
        static bool said = false;
        if (!said) {
            said = true;
            std::wstring p = BlkExeDir() + L"\\components\\blocks\\blocks.dll";
            if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES)
                MessageBoxW(parent, L"「代码块」组件缺 blocks.dll，加载不了。\n\n"
                                    L"重装一次安装包就会把它补上（个人文件不会丢）。",
                            L"代码块组件", MB_OK | MB_ICONWARNING);
        }
        return;
    }
    std::wstring code = EditorTextForBlocks();
    g_hBlocks = pBlkCreate(parent, code.c_str(), (int)code.size(), BlkCommitCb, NULL);
    if (g_hBlocks) Log(L"[blocks] view created, %d chars", (int)code.size());
}

// 切文件 / 进代码块页：把当前文件重新喂一遍
static void BlocksActivate() {
    if (!g_hBlocks) return;
    if (pBlkInit) { BlkHostDll h; FillBlkHost(h); pBlkInit(&h); }   // 主题/圆角变了同步给 DLL（内部会删旧画刷/字体再建）
    if (!pBlkLoad) return;
    std::wstring code = EditorTextForBlocks();
    pBlkLoad(g_hBlocks, code.c_str(), (int)code.size());
}

// 组件装没装，导航条上那颗「代码块」跟着长出来 / 收回去，不用重启主程序
static void SyncBlocksNav() {
    if (!g_hMain) return;
    bool want = BlocksCompEnabled();
    bool have = (g_hNav[3] && IsWindow(g_hNav[3]) && g_hBlocks && IsWindow(g_hBlocks));
    if (want == have) return;
    if (want) {
        BlocksEnsureWnd(g_hMain);
        if (!g_hBlocks) return;
        g_hNav[3] = CreateWindowExW(0, L"BUTTON", L"代码块",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 0, 10, 10, g_hMain, (HMENU)(INT_PTR)ID_NAV_BLOCKS, g_hInst, NULL);
        if (g_hNav[3]) {
            SendMessageW(g_hNav[3], WM_SETFONT, (WPARAM)(g_fontNav ? g_fontNav : g_fontUI), TRUE);
            SetWindowSubclass(g_hNav[3], BtnSubProc, (UINT_PTR)103, 0);
        }
    } else {
        if (g_page == 4) ShowPage(0);
        if (pBlkDestroy) pBlkDestroy();
        else if (g_hBlocks) { DestroyWindow(g_hBlocks); }
        g_hBlocks = NULL;
        if (g_hNav[3]) { DestroyWindow(g_hNav[3]); g_hNav[3] = NULL; }
    }
    LayoutAll();
    InvalidateRect(g_hMain, NULL, FALSE);
}

static void ShowPage(int p) {
    if (p == 1) p = 0;
    if (p == 2) { LaunchTool(L"PyLibMgr.exe"); return; }
    if (p == 3) { LaunchTool(L"PySettings.exe"); return; }
    if (p == 4 && !BlocksCompEnabled()) p = 0;    // 组件没装就别放进来
    if (p < 0 || p > 4) p = 0;
    g_page = p;
    Log(L"[page] switch -> %d", p);
    bool edit = (p == 0) && !g_runView;
    if (p == 4) {
        // 代码块：骨架留全，只把「行号 + 代码区」这块换成画布
        if (g_hTabs) ShowWindow(g_hTabs, SW_SHOW);
        if (g_hGutter) ShowWindow(g_hGutter, SW_HIDE);
        if (g_hEdit) ShowWindow(g_hEdit, SW_HIDE);
        if (g_hSplit) ShowWindow(g_hSplit, SW_SHOW);
        if (g_hOut) ShowWindow(g_hOut, SW_SHOW);
        if (g_hInput) ShowWindow(g_hInput, SW_HIDE);
        if (g_hCmp) ShowWindow(g_hCmp, SW_HIDE);
    } else {
        HWND eds[] = {g_hTabs, g_hGutter, g_hEdit, g_hSplit, g_hOut};
        for (int i = 0; i < 5; i++)
            if (eds[i]) ShowWindow(eds[i], edit ? SW_SHOW : SW_HIDE);
    }
    if (g_hInput) ShowWindow(g_hInput, (edit && g_running) ? SW_SHOW : SW_HIDE);
    if (g_hPgHome) ShowWindow(g_hPgHome, (p == 1) ? SW_SHOW : SW_HIDE);
    if (g_hPgLib) ShowWindow(g_hPgLib, (p == 2) ? SW_SHOW : SW_HIDE);
    if (g_hPgSet) ShowWindow(g_hPgSet, (p == 3) ? SW_SHOW : SW_HIDE);
    if (g_hBlocks) ShowWindow(g_hBlocks, (p == 4) ? SW_SHOW : SW_HIDE);
    if (p == 4) BlocksActivate();

    for (int i = 0; i < 4; i++)
        if (g_hNav[i]) InvalidateRect(g_hNav[i], NULL, TRUE);

    LayoutAll();
    if (p == 1) RefreshHomeInfo();
    if (p == 3) RefreshSetInfo();
    if (p == 2) {
        if (!g_libLoaded) RefreshLibList();
    }
    if (edit) SetFocus(g_hEdit);
}

// ---------------- 编辑框子类化：让行号栏跟着滚 ----------------
static void GutterFollowScroll(HWND hEdit, bool force) {
    if (g_errLine > 0) LayoutErrTip();
    static int lastFirst = -1;
    int first = (int)SendMessageW(hEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
    if (!force && first == lastFirst) return;
    lastFirst = first;
    if (g_hGutter) InvalidateRect(g_hGutter, NULL, FALSE);
}

static void RefreshEditorFont();
static void FndOpen(bool replace);
static bool FndStep(bool forward);
static void GotoOpen();

static LRESULT CALLBACK EditSubProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    // 代码补全：Ctrl+空格 展开/收起，ESC 收起（键盘触发也必须手动挑一行才会插入）
    if (msg == WM_CHAR && g_cmpSkipSpace) {
        g_cmpSkipSpace = false;
        if (wParam == L' ') return 0;   // TranslateMessage 已经排好一个空格，这里拦掉
    }
    // Ctrl+滚轮：编辑区直接缩放字号（跟设置里那句「字号」是同一个值）
    if (msg == WM_MOUSEWHEEL && (GetKeyState(VK_CONTROL) & 0x8000)) {
        int d = (short)HIWORD(wParam);
        int old = g_fontPt;
        if (d > 0 && g_fontPt < 32) g_fontPt += 1;
        else if (d < 0 && g_fontPt > 6) g_fontPt -= 1;
        if (g_fontPt != old) {
            RefreshEditorFont();
            Highlight();
            UpdateStatus();
            // 连着滚的时候别每格都写盘
            static DWORD lastSave = 0;
            DWORD now = GetTickCount();
            if (now - lastSave > 400) { lastSave = now; SavePrefs(); }
        }
        return 0;
    }
    if (msg == WM_KEYDOWN) {
        // 补全面板开着时按 F5：先收起面板，再让 F5 正常去跑程序
        if (wParam == VK_F5 && g_cmpOpen) {
            CmpSetOpen(false);
        }
        if (wParam == VK_SPACE && (GetKeyState(VK_CONTROL) & 0x8000) && g_cmpEnabled) {
            g_cmpSkipSpace = true;
            CmpSetOpen(!g_cmpOpen);
            return 0;
        }
        if (wParam == VK_ESCAPE && g_cmpOpen) {
            CmpSetOpen(false);
            SetFocus(g_hEdit);
            return 0;
        }
        // 查找 / 替换 / 转到行 / 上下一个
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            if (wParam == 'F') { FndOpen(false); return 0; }
            if (wParam == 'H') { FndOpen(true);  return 0; }
            if (wParam == 'G') { GotoOpen();     return 0; }
        }
        if (wParam == VK_F3) { FndStep(!(GetKeyState(VK_SHIFT) & 0x8000)); return 0; }
        if (g_cmpOpen) {
            // Tab 在面板开着时用来往下挑，不再当缩进用（要缩进先 Esc 收面板）
            if (wParam == VK_TAB && g_cmpCount > 0) {
                CmpMoveSel((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
                return 0;
            }
            if (wParam == VK_RETURN || wParam == VK_TAB) {
                // 面板自动弹出时用户没动过上下键：回车就按普通换行，不能硬插候选
                if (g_cmpUserNav && g_cmpCount > 0) { CmpInsertSelected(); CmpSetOpen(false); return 0; }
                CmpSetOpen(false);
                // 不拦回车/Tab，交给 RichEdit 正常换行
            } else if (wParam == VK_UP)   { CmpMoveSel(-1); return 0; }
            else if (wParam == VK_DOWN) { CmpMoveSel(1);  return 0; }
        }
    }
    // 编辑区右键菜单：只放编辑动作，不要混进"保存/另存为"这类文件菜单
    if (msg == WM_CONTEXTMENU && (HWND)wParam == hWnd) {
        HMENU m = CreatePopupMenu();
        AppendMenuW(m, MF_STRING, 1, L"剪切\tCtrl+X");
        AppendMenuW(m, MF_STRING, 2, L"复制\tCtrl+C");
        AppendMenuW(m, MF_STRING, 3, L"粘贴\tCtrl+V");
        AppendMenuW(m, MF_STRING, 4, L"删除\tDel");
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING, 5, L"全选\tCtrl+A");
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING, 6, L"查找…\tCtrl+F");
        POINT pt; GetCursorPos(&pt);
        SetForegroundWindow(g_hMain);
        int cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_hMain, NULL);
        DestroyMenu(m);
        if (cmd == 1) SendMessageW(hWnd, WM_CUT, 0, 0);
        else if (cmd == 2) SendMessageW(hWnd, WM_COPY, 0, 0);
        else if (cmd == 3) SendMessageW(hWnd, WM_PASTE, 0, 0);
        else if (cmd == 4) SendMessageW(hWnd, WM_CLEAR, 0, 0);
        else if (cmd == 5) SendMessageW(hWnd, EM_SETSEL, 0, -1);
        if (cmd == 6) FndOpen(false);
        PostMessageW(g_hMain, WM_NULL, 0, 0);
        return 0;
    }
    if (msg == WM_LBUTTONDOWN && g_cmpOpen) CmpSetOpen(false);   // 点编辑区就收面板
    LRESULT r = CallWindowProcW(g_oldEditProc, hWnd, msg, wParam, lParam);
    switch (msg) {
    case WM_VSCROLL:
    case WM_MOUSEWHEEL:
        // 日志区滚动会留下上一帧的残影：滚完强制整块重画一次（只输出区这么做，编辑区打字不能这么刷）
        if (hWnd == g_hOut) {
            InvalidateRect(hWnd, NULL, TRUE);
            UpdateWindow(hWnd);
        }
        GutterFollowScroll(hWnd, true);
        break;
    case WM_PAINT:
        // 滚动时每帧都会走这里；只有可视首行变了才刷行号栏，否则长文件一滑就卡
        GutterFollowScroll(hWnd, false);
        break;
    case WM_LBUTTONDOWN:
    case WM_KEYDOWN:
    case WM_CHAR:
    case WM_LBUTTONUP:
        GutterFollowScroll(hWnd, true);
        break;
    default:
        break;
    }
    if (msg == WM_KEYUP || msg == WM_LBUTTONUP || msg == WM_CHAR)
        UpdateStatus();
    if (msg == WM_HSCROLL || msg == WM_SIZE || msg == WM_KEYUP) {
        if (g_errLine > 0) LayoutErrTip();
    }
    if (g_errLine > 0) {
        if (msg == WM_CHAR) ClearErrMark();
        else if (msg == WM_KEYDOWN && (wParam == VK_BACK || wParam == VK_DELETE || wParam == VK_RETURN)) ClearErrMark();
    }
    // 打字自动弹补全：面板没开、刚敲了一个字母/数字/下划线，就按当前词弹出候选（只弹不插）
    if (msg == WM_KILLFOCUS && g_cmpOpen) {
        // 焦点跑出编辑框（点工具栏、点输出区、切窗口）就把面板收起来；
        // 但点在面板自己身上不算，否则点候选会先被关掉
        HWND to = (HWND)wParam;
        POINT cur;
        GetCursorPos(&cur);
        RECT pr = {0, 0, 0, 0};
        if (g_hCmp) GetWindowRect(g_hCmp, &pr);
        bool onPanel = g_hCmp && PtInRect(&pr, cur);
        if (to != g_hCmp && !onPanel) CmpSetOpen(false);
    }
    if (msg == WM_CHAR && !g_cmpOpen && g_cmpEnabled &&
        (iswalnum((wint_t)wParam) || wParam == L'_'))
        CmpSetOpen(true);
    // 面板开着的时候，边打字边筛；删字也重新筛
    if (g_cmpOpen && (msg == WM_CHAR || msg == WM_KEYDOWN) &&
        (msg == WM_CHAR || wParam == VK_BACK || wParam == VK_DELETE))
        CmpRefresh();
    return r;
}

static void ApplyEditTheme(HWND hEdit, bool output) {
    if (!hEdit) return;
    SendMessageW(hEdit, WM_SETREDRAW, FALSE, 0);
    CHARRANGE selSave; POINTL scrollSave;
    ZeroMemory(&selSave, sizeof(selSave));
    ZeroMemory(&scrollSave, sizeof(scrollSave));
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&selSave);
    SendMessageW(hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&scrollSave);
    theme::ApplyDarkTitle(hEdit, !theme::EffectiveLight(theme::LoadMode()));
    SendMessageW(hEdit, EM_SETBKGNDCOLOR, 0, output ? C_OUT_BG : C_EDIT_BG);
    SendMessageW(hEdit, EM_SETTARGETDEVICE, 0, 0);  // 关闭自动换行

    CHARFORMAT2W cf;
    ZeroMemory(&cf, sizeof(cf));
    cf.cbSize = sizeof(cf);
    cf.dwMask = CFM_FACE | CFM_SIZE | CFM_COLOR;
    wcsncpy_s(cf.szFaceName, L"Consolas", _TRUNCATE);
    cf.yHeight = output ? (LONG)(g_fontPt * 20) : (LONG)(g_fontPt * 20);
    cf.crTextColor = output ? C_OUT_TEXT : C_TEXT;
    SendMessageW(hEdit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&cf);
    // 输出区也必须压默认格式：否则后续 EM_REPLACESEL 追加的日志会回到黑字
    if (output) {
        // 日志区只读，每次追加/裁剪都进撤销栈会白攒几百 MB 文本副本
        SendMessageW(hEdit, EM_SETUNDOLIMIT, 0, 0);
        SendMessageW(hEdit, EM_EMPTYUNDOBUFFER, 0, 0);
        CHARRANGE zero;
        zero.cpMin = 0;
        zero.cpMax = 0;
        SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&zero);
        SendMessageW(hEdit, EM_SETCHARFORMAT, SCF_SELECTION | SCF_DEFAULT, (LPARAM)&cf);
        // 输出区若已有内容，SCF_ALL 之后光标回到末尾
        long len = (long)SendMessageW(hEdit, WM_GETTEXTLENGTH, 0, 0);
        CHARRANGE end;
        end.cpMin = len;
        end.cpMax = len;
        SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&end);
    }

    if (!output) {
        // 让后续输入的字符也使用这套字体/颜色
        CHARRANGE zero;
        zero.cpMin = 0;
        zero.cpMax = 0;
        SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&zero);
        SendMessageW(hEdit, EM_SETCHARFORMAT, SCF_SELECTION | SCF_DEFAULT, (LPARAM)&cf);
        ApplyBaseFormat();
    }
    // 主题/字号重设后把原来的光标位置和滚动位置还回去
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&selSave);
    SendMessageW(hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&scrollSave);
    SendMessageW(hEdit, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hEdit, NULL, TRUE);
}

// 主程序字号也管界面：工具栏、状态栏、各个页面的控件全都跟着走。
// 以前它只管编辑区，拖了跟没拖一样，纯摆设。
static BOOL CALLBACK UiFontProc(HWND h, LPARAM lp) {
    if (h == g_hEdit || h == g_hOut || h == g_hGutter) return TRUE;   // 这几个是等宽字体，单独管
    if (h == g_hNav[0] || h == g_hNav[1] || h == g_hNav[2] || h == g_hNav[3]) return TRUE;  // 导航栏（含代码块按钮）统一用小字号
    SendMessageW(h, WM_SETFONT, (WPARAM)lp, TRUE);
    return TRUE;
}

static void RebuildUIFont() {
    int pt = g_fontPt;
    if (pt < 8) pt = 8;
    if (pt > 22) pt = 22;   // 界面控件封顶：再大就把按钮挤爆了，正文/日志不受这个限制
    HFONT nf = MakeFont(pt, FW_NORMAL, L"Microsoft YaHei UI");
    if (!nf) return;
    HFONT of = g_fontUI;
    g_fontUI = nf;
    if (g_hMain) EnumChildWindows(g_hMain, UiFontProc, (LPARAM)nf);
    // 导航栏单独小两号：字号拉到 20 的时候，「编辑器 / 库 / 设置」再跟正文一样大就成一排大字报了
    int navPt = pt - 2;
    if (navPt < 9) navPt = 9;
    if (navPt > 12) navPt = 12;   // 标签栏和导航条封顶 12pt：它们只管认路，不负责显示正文
    HFONT onv = g_fontNav;
    g_fontNav = MakeFont(navPt, FW_NORMAL, L"Microsoft YaHei UI");
    if (g_fontNav && g_hNav[0]) {
        for (int i = 0; i < 4; i++)
            if (g_hNav[i]) SendMessageW(g_hNav[i], WM_SETFONT, (WPARAM)g_fontNav, TRUE);
    }
    if (onv) DeleteObject(onv);
    if (of) DeleteObject(of);
}

// 字号变了：重建编辑器等宽字体，并回写到编辑区/日志区
static void RefreshEditorFont() {
    if (g_fontEditor) { DeleteObject(g_fontEditor); g_fontEditor = NULL; }
    g_fontEditor = MakeFont(g_fontPt, FW_NORMAL, L"Consolas");
    if (g_hEdit) {
        SendMessageW(g_hEdit, WM_SETFONT, (WPARAM)g_fontEditor, TRUE);
        ApplyEditTheme(g_hEdit, false);
        // Tab 停靠位按 4 个字符宽算：RichEdit 默认是 8 格，写 Python 时按一下 Tab
        // 直接飞出老远，缩进根本对不齐
        // 16 dialog units = 4 个字符宽；这个单位本身跟字体走，别再乘 DPI 倍率
        DWORD tabStops[1] = { 16 };
        SendMessageW(g_hEdit, EM_SETTABSTOPS, 1, (LPARAM)tabStops);
    }
    if (g_hGutter) InvalidateRect(g_hGutter, NULL, FALSE);
    // 日志区也吃主程序字号：以前它用的是系统默认字体，设多大都不动
    if (g_fontOut) { DeleteObject(g_fontOut); g_fontOut = NULL; }
    g_fontOut = MakeFont(g_fontPt, FW_NORMAL, L"Consolas");
    if (g_hOut && g_fontOut) SendMessageW(g_hOut, WM_SETFONT, (WPARAM)g_fontOut, TRUE);
    RebuildUIFont();
    if (g_hMain) InvalidateRect(g_hMain, NULL, TRUE);
}

// ---------------- prefs 热重载：设置里改主题/字号，编辑器不用重启 ----------------

static bool ReadPrefsStamp(FILETIME& out) {
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (!GetFileAttributesExW(PrefsPath().c_str(), GetFileExInfoStandard, &fad)) return false;
    out = fad.ftLastWriteTime;
    return true;
}

static bool SameStamp(const FILETIME& a, const FILETIME& b) {
    return a.dwLowDateTime == b.dwLowDateTime && a.dwHighDateTime == b.dwHighDateTime;
}

// 按新的 prefs 重算配色并重画整个窗口（画刷、画笔、RichEdit 背景都要重建）
static void ApplyMenuTheme(HMENU root);

static void RebuildMainMenu();
static void ReloadPrefsAndTheme() {
    int oldFontPt = g_fontPt;
    bool oldUnlock = g_pybcUnlock;
    // 记住重载前的外观签名，只有字号/主题颜色/深色标题真变了才重刷代码框格式，
    // 避免设置里改无关开关或标签记录时把代码编辑框全选闪一下又跳回第一行
    COLORREF prevBg = C_BG, prevEditBg = C_EDIT_BG, prevText = C_TEXT, prevKey = H_KEYWORD, prevStr = H_STRING;
    LoadPrefs();
    bool lookChanged = (oldFontPt != g_fontPt || prevBg != C_BG || prevEditBg != C_EDIT_BG ||
                        prevText != C_TEXT || prevKey != H_KEYWORD || prevStr != H_STRING);
    if (oldUnlock != g_pybcUnlock) {
        RebuildMainMenu();
        if (g_pybcUnlock && g_hBtns[9] && !g_runView) {
            ShowWindow(g_hBtns[9], SW_SHOW);
            LayoutAll();
        } else if (!g_pybcUnlock && g_hBtns[9]) {
            ShowWindow(g_hBtns[9], SW_HIDE);
        }
    }
    ApplyThemeColors();

    HBRUSH nb = CreateSolidBrush(C_BG);
    HBRUSH ob = g_brBg;
    g_brBg = nb;
    if (g_hMain) SetClassLongPtrW(g_hMain, GCLP_HBRBACKGROUND, (LONG_PTR)nb);
    if (ob) DeleteObject(ob);

    if (g_penBorder) { DeleteObject(g_penBorder); g_penBorder = CreatePen(PS_SOLID, 1, C_BORDER); }
    if (g_brEditMain) { DeleteObject(g_brEditMain); g_brEditMain = NULL; }
    if (g_brEditPage) { DeleteObject(g_brEditPage); g_brEditPage = NULL; }
    if (g_brPromptBg) { DeleteObject(g_brPromptBg); g_brPromptBg = NULL; }
    if (g_brPromptEdit) { DeleteObject(g_brPromptEdit); g_brPromptEdit = NULL; }

    if (lookChanged && oldFontPt != g_fontPt) RefreshEditorFont();
    if (lookChanged) {
        if (g_hEdit) ApplyEditTheme(g_hEdit, false);
        if (g_hOut)  ApplyEditTheme(g_hOut, true);
        if (g_hLibList) ApplyEditTheme(g_hLibList, true);
        Highlight();
    }
    theme::ApplyDarkTitle(g_hMain, !theme::EffectiveLight(theme::LoadMode()));
    if (g_hMenu) ApplyMenuTheme(g_hMenu);
    UpdateStatus();
    if (!lookChanged) return;   // 非外观偏好变化：绝不整窗 RDW_UPDATENOW 重画，绝不碰编辑框滚动位置
    InvalidateRect(g_hMain, NULL, TRUE);
    for (int i = 0; i < 9; i++) if (g_hBtns[i]) InvalidateRect(g_hBtns[i], NULL, TRUE);
    for (int i = 0; i < 3; i++) if (g_hNav[i]) InvalidateRect(g_hNav[i], NULL, TRUE);
    if (g_hTabs) InvalidateRect(g_hTabs, NULL, TRUE);
    if (g_hGutter) InvalidateRect(g_hGutter, NULL, TRUE);
    if (g_hStatus) InvalidateRect(g_hStatus, NULL, TRUE);
    if (g_hPgLib) InvalidateRect(g_hPgLib, NULL, TRUE);
    if (g_hPgSet) InvalidateRect(g_hPgSet, NULL, TRUE);
    RedrawWindow(g_hMain, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

// ---------------- 菜单 / 快捷键 ----------------
// ══ 自绘菜单项（深色下不再出现白菜单）═══════════════════════
static std::vector<std::wstring*> g_menuPool;
static HBRUSH g_menuBr = NULL;
static int g_menuItemW = 0;

static std::wstring* MenuStr(const wchar_t* t) {
    std::wstring* p = new std::wstring(t ? t : L"");
    g_menuPool.push_back(p);
    return p;
}
static void AddMenuStr(HMENU m, UINT id, const wchar_t* text) {
    AppendMenuW(m, MF_OWNERDRAW, id, (LPCWSTR)MenuStr(text));
}
static void AddMenuSep(HMENU m) {
    AppendMenuW(m, MF_OWNERDRAW, 0, (LPCWSTR)MenuStr(L""));
}
static void ApplyMenuTheme(HMENU root) {
    if (!root) return;
    // 先建新的、设上去，再删旧的：反过来的话菜单会有一瞬间拿着已经销毁的画刷
    HBRUSH nb = CreateSolidBrush(C_PANEL);
    MENUINFO mi = { 0 };
    mi.cbSize = sizeof(mi);
    mi.fMask = MIM_BACKGROUND | MIM_APPLYTOSUBMENUS;
    mi.hbrBack = nb;
    SetMenuInfo(root, &mi);
    if (g_menuBr) DeleteObject(g_menuBr);
    g_menuBr = nb;
}
static void DrawMenuItem(DRAWITEMSTRUCT* di) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    const wchar_t* t = di->itemData ? ((const std::wstring*)di->itemData)->c_str() : NULL;
    bool sep = (!t || !*t);
    bool sel = (di->itemState & ODS_SELECTED) != 0;
    HBRUSH bg = CreateSolidBrush(sep ? C_PANEL : (sel ? C_PANEL_HI : C_PANEL));
    FillRect(dc, &r, bg);
    DeleteObject(bg);
    if (sep) {
        HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
        HGDIOBJ op = SelectObject(dc, pen);
        int y = (r.top + r.bottom) / 2;
        MoveToEx(dc, r.left + S(10), y, NULL);
        LineTo(dc, r.right - S(10), y);
        SelectObject(dc, op);
        DeleteObject(pen);
        return;
    }
    std::wstring full = t;
    std::wstring label = full, acc;
    size_t tab = full.find(L'\t');
    if (tab != std::wstring::npos) { label = full.substr(0, tab); acc = full.substr(tab + 1); }

    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, g_fontUI ? g_fontUI : GetStockObject(DEFAULT_GUI_FONT));
    SetTextColor(dc, sel ? C_ACCENT : C_TEXT);
    RECT lr = r; lr.left += S(14);
    if (!acc.empty()) lr.right -= S(80);
    DrawTextW(dc, label.c_str(), -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (!acc.empty()) {
        SetTextColor(dc, C_DIM);
        RECT ar = r; ar.right -= S(12);
        DrawTextW(dc, acc.c_str(), -1, &ar, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    SelectObject(dc, of);
}

static HMENU BuildMenu() {
    HMENU hMain = CreateMenu();

    HMENU hFile = CreatePopupMenu();
    AddMenuStr(hFile, IDM_NEW, L"新建标签\tCtrl+N");
    AddMenuStr(hFile, IDM_OPEN, L"打开到新标签...\tCtrl+O");
    AddMenuStr(hFile, IDM_CLOSETAB, L"关闭当前标签\tCtrl+W");
    AddMenuSep(hFile);
    AddMenuStr(hFile, IDM_SAVE, L"保存\tCtrl+S");
    AddMenuStr(hFile, IDM_SAVEAS, L"另存为...\tCtrl+Shift+S");
    AddMenuSep(hFile);
    AddMenuStr(hFile, IDM_ENCTOGGLE, L"加密文档 / 解密文档...");
    AddMenuSep(hFile);
    AddMenuStr(hFile, IDM_EXIT, L"退出\tAlt+F4");
    AppendMenuW(hMain, MF_POPUP, (UINT_PTR)hFile, L"文件");

    HMENU hEdit = CreatePopupMenu();
    AddMenuStr(hEdit, IDM_UNDO, L"撤销\tCtrl+Z");
    AddMenuStr(hEdit, IDM_REDO, L"重做\tCtrl+Y");
    AddMenuSep(hEdit);
    AddMenuStr(hEdit, IDM_CUT, L"剪切\tCtrl+X");
    AddMenuStr(hEdit, IDM_COPY, L"复制\tCtrl+C");
    AddMenuStr(hEdit, IDM_PASTE, L"粘贴\tCtrl+V");
    AddMenuStr(hEdit, IDM_SELECTALL, L"全选\tCtrl+A");
    AddMenuSep(hEdit);
    AddMenuStr(hEdit, IDM_FONT_BIG, L"放大字号\tCtrl++");
    AddMenuStr(hEdit, IDM_FONT_SMALL, L"缩小字号\tCtrl+-");
    AddMenuSep(hEdit);
    AddMenuStr(hEdit, IDM_CMP, L"代码补全（手动选择）\tCtrl+空格");
    AppendMenuW(hMain, MF_POPUP, (UINT_PTR)hEdit, L"编辑");

    HMENU hRun = CreatePopupMenu();
    AddMenuStr(hRun, IDM_RUN, L"运行代码\tF5");
    if (g_runDirectMode) AddMenuStr(hRun, IDM_RUN_DIRECT, L"✓ 直连 Python 运行（已开）");
    else AddMenuStr(hRun, IDM_RUN_DIRECT, L"直连 Python 运行（不经包装脚本）");
    AddMenuStr(hRun, IDM_STOP, L"停止运行\tShift+F5");
    AddMenuStr(hRun, IDM_CLEAROUT, L"清空输出");
    AddMenuSep(hRun);
    AddMenuStr(hRun, IDM_PACK, L"打包为 EXE...");
    if (g_pybcUnlock) AddMenuStr(hRun, IDM_PYBC, L"字节码工坊…（生成原生可读 / 字节码 .py）");
    AppendMenuW(hMain, MF_POPUP, (UINT_PTR)hRun, L"运行");

    HMENU hView = CreatePopupMenu();
    AddMenuStr(hView, IDM_PAGE_EDIT, L"编辑器");
    AddMenuStr(hView, IDM_PAGE_LIB, L"库");
    AddMenuStr(hView, IDM_PAGE_SET, L"设置\tCtrl+,");
    AppendMenuW(hMain, MF_POPUP, (UINT_PTR)hView, L"视图");

    HMENU hHelp = CreatePopupMenu();
    AddMenuStr(hHelp, IDM_PYTHON, L"检测 Python 环境");
    AddMenuStr(hHelp, IDM_INSTALLPY, L"安装 / 重装 Python（含 PyInstaller）");
    AddMenuStr(hHelp, IDM_PYVER, L"Python 版本管理（只留两个）");
    AddMenuStr(hHelp, IDM_CHECKUPDATE, L"检查更新");
    AddMenuStr(hHelp, IDM_ABOUT, L"关于");
    AppendMenuW(hMain, MF_POPUP, (UINT_PTR)hHelp, L"帮助");

    ApplyMenuTheme(hMain);
    return hMain;
}

static void RebuildMainMenu();
// 解锁隐藏按钮 / 切换直连运行后重建菜单：旧菜单销毁后再释放旧字符串池，不漏也不悬空
static void RebuildMainMenu() {
    if (!g_hMain) return;
    HMENU oldMenu = g_hMenu;
    size_t oldCount = g_menuPool.size();
    g_hMenu = BuildMenu();
    if (oldMenu) DestroyMenu(oldMenu);
    size_t nOld = oldCount < g_menuPool.size() ? oldCount : g_menuPool.size();
    for (size_t i = 0; i < nOld; i++) delete g_menuPool[i];
    if (nOld > 0) g_menuPool.erase(g_menuPool.begin(), g_menuPool.begin() + nOld);
    InvalidateRect(g_hMain, NULL, TRUE);
}

static HACCEL BuildAccel() {
    ACCEL acc[16];
    int n = 0;
    acc[n].fVirt = FVIRTKEY | FCONTROL; acc[n].key = 'N'; acc[n].cmd = IDM_NEW; n++;
    acc[n].fVirt = FVIRTKEY | FCONTROL; acc[n].key = 'O'; acc[n].cmd = IDM_OPEN; n++;
    acc[n].fVirt = FVIRTKEY | FCONTROL; acc[n].key = 'S'; acc[n].cmd = IDM_SAVE; n++;
    acc[n].fVirt = FVIRTKEY | FCONTROL | FSHIFT; acc[n].key = 'S'; acc[n].cmd = IDM_SAVEAS; n++;
    acc[n].fVirt = FVIRTKEY | FCONTROL; acc[n].key = 'W'; acc[n].cmd = IDM_CLOSETAB; n++;
    acc[n].fVirt = FVIRTKEY | FCONTROL; acc[n].key = VK_TAB; acc[n].cmd = IDM_NEXTAB; n++;

    acc[n].fVirt = FVIRTKEY | FSHIFT; acc[n].key = VK_F5; acc[n].cmd = IDM_STOP; n++;
    acc[n].fVirt = FVIRTKEY | FCONTROL; acc[n].key = VK_OEM_COMMA; acc[n].cmd = IDM_PAGE_SET; n++;
    return CreateAcceleratorTableW(acc, n);
}

// ---------------- 自截图（仅用于自检，不影响正常使用） ----------------
static std::wstring g_shotPath;
static HWND g_hAnnounce = NULL;
static int g_annCountdown = 0;
static int g_annScroll = 0;       // 公告内容滚动偏移（内容多时可以上下翻）
static int g_annMaxScroll = 0;
// ── 公告正文：以后只改 Gitee 上的那个 Markdown 文件，程序启动时联网读 ──
// 填 Gitee 上 Markdown 文件的 raw 地址，例如
//   https://gitee.com/你的用户名/仓库名/raw/master/公告.md
static const wchar_t* kAnnounceUrl = L"";
// 给人看的网页地址（公告里显示“已转移至……”用）
static const wchar_t* kAnnouncePageUrl = L"";
static std::wstring g_annText;    // 当前要画的公告正文（Markdown 原文）
static std::wstring g_annUrl;     // 实际去拉的地址（prefs 里 announceurl= 可以覆盖）
static void LoadAnnounceText();
static void PaintAnnouncement(HDC dc, const RECT& rc, int W);
static void CloseAnnouncement();
static void AnnCloseRect(RECT& r, int W);
static bool g_annHotClose = false;   // 鼠标压在 ✕ 上就变红，移开恢复

static bool SaveWindowBmp(HWND hwnd, const std::wstring& path) {
    RECT rc;
    GetWindowRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return false;

    HDC hScreen = GetDC(NULL);
    HDC hMem = CreateCompatibleDC(hScreen);
    HBITMAP hBmp = CreateCompatibleBitmap(hScreen, w, h);
    HGDIOBJ oldBmp = SelectObject(hMem, hBmp);

    SendMessageW(hwnd, WM_PRINT, (WPARAM)hMem,
                PRF_CHECKVISIBLE | PRF_NONCLIENT | PRF_CLIENT | PRF_ERASEBKGND | PRF_CHILDREN | PRF_OWNED);

    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    std::vector<unsigned char> bits((size_t)w * h * 4);
    GetDIBits(hMem, hBmp, 0, (UINT)h, bits.data(), &bi, DIB_RGB_COLORS);

    SelectObject(hMem, oldBmp);
    DeleteObject(hBmp);
    DeleteDC(hMem);
    ReleaseDC(NULL, hScreen);

    // 写 32 位 BMP
    BITMAPFILEHEADER fh;
    ZeroMemory(&fh, sizeof(fh));
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    fh.bfSize = fh.bfOffBits + (DWORD)bits.size();

    FILE* f = NULL;
    if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || !f) return false;
    fwrite(&fh, sizeof(fh), 1, f);
    fwrite(&bi.bmiHeader, sizeof(BITMAPINFOHEADER), 1, f);
    fwrite(bits.data(), bits.size(), 1, f);
    fclose(f);
    return true;
}

// ── 变量归类：把顶层的「name = 纯数字 / 纯字符串」挪到文件开头并按类型分组 ──
static bool TV_IsIdentStart(wchar_t c) {
    return (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') || c == L'_' || c >= 0x80;
}
static bool TV_IsIdentChar(wchar_t c) {
    return TV_IsIdentStart(c) || (c >= L'0' && c <= L'9');
}
static std::wstring TV_Trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r')) a++;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r')) b--;
    return s.substr(a, b - a);
}
static bool TV_IsNumber(const std::wstring& v) {
    if (v.empty()) return false;
    size_t i = 0;
    if (v[i] == L'+' || v[i] == L'-') i++;
    bool digit = false, dot = false;
    for (; i < v.size(); i++) {
        wchar_t c = v[i];
        if (c >= L'0' && c <= L'9') { digit = true; continue; }
        if (c == L'_') continue;
        if (c == L'.' && !dot) { dot = true; continue; }
        if ((c == L'e' || c == L'E') && digit) {
            i++;
            if (i < v.size() && (v[i] == L'+' || v[i] == L'-')) i++;
            size_t e0 = i;
            while (i < v.size() && v[i] >= L'0' && v[i] <= L'9') i++;
            return i == v.size() && i > e0;
        }
        return false;
    }
    return digit;
}
static bool TV_IsString(const std::wstring& v) {
    if (v.size() < 2) return false;
    wchar_t q = v[0];
    if (q != L'"' && q != L'\'') return false;
    if (v.size() >= 3 && v[1] == q && v[2] == q) return false;   // 三引号不处理
    for (size_t i = 1; i < v.size(); i++) {
        if (v[i] == L'\\') { i++; continue; }
        if (v[i] == q) {
            for (size_t j = i + 1; j < v.size(); j++)
                if (v[j] != L' ' && v[j] != L'\t') return false;
            return true;
        }
    }
    return false;
}
static std::wstring TV_StripComment(const std::wstring& v) {
    bool inq = false; wchar_t q = 0;
    for (size_t k = 0; k < v.size(); k++) {
        wchar_t c = v[k];
        if (inq) {
            if (c == L'\\') k++;
            else if (c == q) inq = false;
        } else if (c == L'"' || c == L'\'') {
            inq = true; q = c;
        } else if (c == L'#') {
            return TV_Trim(v.substr(0, k));
        }
    }
    return v;
}
static bool TV_ParseAssign(const std::wstring& raw, std::wstring& name, int& type) {
    if (!raw.empty() && (raw[0] == L' ' || raw[0] == L'\t')) return false;   // 只认顶格
    std::wstring t = TV_Trim(raw);
    if (t.empty() || t[0] == L'#') return false;
    size_t eq = t.find(L'=');
    if (eq == std::wstring::npos || eq == 0 || eq + 1 >= t.size()) return false;
    if (t[eq + 1] == L'=') return false;
    wchar_t p = t[eq - 1];
    if (p == L'=' || p == L'!' || p == L'<' || p == L'>' ||
        p == L'+' || p == L'-' || p == L'*' || p == L'/' ||
        p == L'%' || p == L'&' || p == L'|' || p == L'^' || p == L':') return false;
    std::wstring nm = TV_Trim(t.substr(0, eq));
    if (nm.empty() || !TV_IsIdentStart(nm[0])) return false;
    for (size_t k = 0; k < nm.size(); k++)
        if (!TV_IsIdentChar(nm[k])) return false;
    std::wstring val = TV_Trim(t.substr(eq + 1));
    if (val.empty()) return false;
    if (TV_IsString(val)) { name = nm; type = 2; return true; }
    std::wstring val2 = TV_StripComment(val);
    if (TV_IsString(val2)) { name = nm; type = 2; return true; }
    if (TV_IsNumber(val2)) { name = nm; type = 1; return true; }
    return false;
}
static const wchar_t* kTvHead = L"# ===== 变量归类（自动整理）=====";
static const wchar_t* kTvTail = L"# ===== 变量归类结束 =====";

static void TidyVarsToFront() {
    if (g_curDoc < 0 || g_curDoc >= (int)g_docs.size()) return;
    if (g_docs[g_curDoc].encrypted) {
        MessageBoxW(g_hMain, L"加密文件不能自动整理，先解密再整理。", L"变量归类", MB_ICONINFORMATION);
        return;
    }
    std::wstring text = GetEditText();
    std::vector<std::wstring> lines;
    {
        // RichEdit 内部用 \r 分段，外部文本可能是 \r\n，两种都要认
        std::wstring cur;
        for (size_t i = 0; i < text.size(); i++) {
            wchar_t c = text[i];
            if (c == L'\r' || c == L'\n') {
                lines.push_back(cur);
                cur.clear();
                if (c == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n') i++;
            } else {
                cur.push_back(c);
            }
        }
        lines.push_back(cur);
    }
    int n = (int)lines.size();

    // 上一次整理留下的块，先记下来整块重建，避免反复点越堆越多
    int oldStart = -1, oldEnd = -1;
    for (int i = 0; i < n; i++) {
        std::wstring t = TV_Trim(lines[i]);
        if (oldStart < 0 && t == kTvHead) oldStart = i;
        else if (oldStart >= 0 && t == kTvTail) { oldEnd = i; break; }
    }
    std::vector<bool> drop(n, false);
    if (oldStart >= 0 && oldEnd > oldStart)
        for (int i = oldStart; i <= oldEnd; i++) {
            std::wstring t = TV_Trim(lines[i]);
            if (t.empty() || t[0] == L'#') drop[i] = true;
        }

    // 三引号块内的行不动
    std::vector<bool> inStr(n, false);
    {
        bool open = false; wchar_t q = 0;
        for (int i = 0; i < n; i++) {
            const std::wstring& L0 = lines[i];
            inStr[i] = open;
            for (size_t k = 0; k + 2 < L0.size(); k++) {
                wchar_t c = L0[k];
                if (!open) {
                    if ((c == L'"' || c == L'\'') && L0[k + 1] == c && L0[k + 2] == c) { open = true; q = c; k += 2; }
                } else if (c == q && L0[k + 1] == q && L0[k + 2] == q) { open = false; k += 2; }
            }
        }
    }

    struct Cand { int idx; int type; std::wstring name; };
    std::vector<Cand> cands;
    for (int i = 0; i < n; i++) {
        if (drop[i] || inStr[i]) continue;
        std::wstring nm; int ty = 0;
        if (TV_ParseAssign(lines[i], nm, ty)) { Cand c; c.idx = i; c.type = ty; c.name = nm; cands.push_back(c); }
    }
    // 同一个变量在文件里被赋值多次就跳过（可能是有状态、被改写的）
    std::vector<Cand> keep;
    for (size_t c = 0; c < cands.size(); c++) {
        int cnt = 0;
        for (int i = 0; i < n; i++) {
            if (i == cands[c].idx || inStr[i]) continue;
            std::wstring t = TV_Trim(lines[i]);
            size_t eq = t.find(L'=');
            if (eq == std::wstring::npos) continue;
            if (TV_Trim(t.substr(0, eq)) == cands[c].name) cnt++;
        }
        if (cnt == 0) keep.push_back(cands[c]);
    }
    if (keep.empty()) {
        MessageBoxW(g_hMain,
            L"没找到能整理的变量。\n\n只处理顶格的 name = 数字 或 name = \"文字\"，\n同一个变量在文件里被赋值多次的会跳过。",
            L"变量归类", MB_ICONINFORMATION);
        return;
    }

    wchar_t qbuf[256];
    swprintf_s(qbuf, L"找到 %d 个顶层变量，会把它们挪到文件开头并按「数字 / 文字」分组。\n\n会改写当前文档，之后可以用 Ctrl+Z 撤销。继续吗？",
               (int)keep.size());
    if (MessageBoxW(g_hMain, qbuf, L"变量归类", MB_YESNO | MB_ICONQUESTION) != IDYES) return;

    std::vector<std::wstring> nums, strs;
    for (size_t c = 0; c < keep.size(); c++) {
        std::wstring line = lines[keep[c].idx];
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        size_t a = 0;
        while (a < line.size() && (line[a] == L' ' || line[a] == L'\t')) a++;
        line = line.substr(a);
        drop[keep[c].idx] = true;
        if (keep[c].type == 1) nums.push_back(line); else strs.push_back(line);
    }

    // 插入点放到 shebang / 编码声明之后
    int ins = 0;
    while (ins < n) {
        std::wstring t = TV_Trim(lines[ins]);
        if (t.size() >= 2 && t[0] == L'#' && t[1] == L'!') { ins++; continue; }
        if (!t.empty() && t[0] == L'#' && t.find(L"coding") != std::wstring::npos) { ins++; continue; }
        break;
    }

    std::vector<std::wstring> out;
    for (int i = 0; i < ins; i++) out.push_back(lines[i]);
    out.push_back(kTvHead);
    if (!nums.empty()) {
        out.push_back(L"# -- 数字变量 --");
        for (size_t k = 0; k < nums.size(); k++) out.push_back(nums[k]);
        out.push_back(L"");
    }
    if (!strs.empty()) {
        out.push_back(L"# -- 文字变量 --");
        for (size_t k = 0; k < strs.size(); k++) out.push_back(strs[k]);
        out.push_back(L"");
    }
    out.push_back(kTvTail);
    out.push_back(L"");
    for (int i = ins; i < n; i++)
        if (!drop[i]) out.push_back(lines[i]);

    std::wstring nt;
    for (size_t k = 0; k < out.size(); k++) {
        if (k) nt += L"\r";
        nt += out[k];
    }
    SendMessageW(g_hEdit, EM_SETSEL, 0, -1);
    SendMessageW(g_hEdit, EM_REPLACESEL, TRUE, (LPARAM)nt.c_str());
    Highlight();
    UpdateStatus();
}

// ---------------- 主窗口过程 ----------------
static void StartPackTask();
static void OfferInstallPython(HWND owner);

static void HandleCommand(int id) {
    switch (id) {
    case IDM_NEW: NewFile(); break;
    case IDM_CLOSETAB: CloseDoc(g_curDoc); break;
    case IDM_NEXTAB:
        if (g_docs.size() > 1) SwitchToDoc((g_curDoc + 1) % (int)g_docs.size());
        break;
    case IDM_OPEN: OpenFileDlg(); break;
    case IDM_SAVE: SaveFile(false); break;
    case IDM_SAVEAS: SaveFile(true); break;
    case IDM_EXIT:
        if (ConfirmDiscard()) DestroyWindow(g_hMain);
        break;
    case IDM_RUN:
        if (g_cmpOpen) CmpSetOpen(false);   // F5 走加速键，不经过 WM_KEYDOWN，这里也要收面板
        RunScript();
        break;
    case IDM_RUN_DIRECT:
        g_runDirectMode = !g_runDirectMode;
        theme::SetPrefKey("rundirect", g_runDirectMode ? "1" : "0");
        RebuildMainMenu();
        AppendOutput(g_runDirectMode ? L"[已开启「直连 Python 运行」：按 F5 直接管道喂给解释器跑。]\n"
                                     : L"[已切回默认运行方式。]\n");
        break;
    case IDM_PYBC:
        OpenPybcWorkshop();
        break;
    case IDM_STOP: StopRun(true); break;
    case IDM_CLEAROUT: SetWindowTextW(g_hOut, L""); g_outAll.clear(); break;
    case IDM_PYTHON: StartPythonDetect(true); break;
    case IDM_PACK: StartPackTask(); break;
    case IDM_INSTALLPY: OfferInstallPython(g_hMain); break;
    case IDM_PYVER: PyTrimOld(g_hMain, true); break;
    case IDM_CMP: CmpSetOpen(!g_cmpOpen); break;
    case IDM_TIDYVARS: TidyVarsToFront(); break;
    case IDM_ENCTOGGLE: ToggleEncryptDoc(); break;
    case IDM_PAGE_EDIT: g_runView = false; ShowPage(0); LayoutAll(); break;
    case IDM_PAGE_LIB: ShowPage(2); break;
    case IDM_PAGE_SET: ShowPage(3); break;
    case IDM_CHECKUPDATE: StartUpdateCheck(true); break;
    case IDM_ABOUT:
        MessageBoxW(g_hMain,
            L"Python 编辑器  " APP_VERSION_FULL APP_VERSION_TAG L"\n\n"
            L"一个纯 C++ 写的轻量 Python 代码编辑器：\n"
            L"· 语法高亮 / 行号 / 拖入文件\n"
            L"· 一键运行当前脚本，输出显示在下方\n"
            L"· 需要系统已安装 Python 3 才能“运行”\n\n"
            L"不修改 .py 文件的图标和关联，安装前后保持一致。",
            L"关于", MB_ICONINFORMATION);
        break;
    case IDM_UNDO: SendMessageW(g_hEdit, EM_UNDO, 0, 0); SetFocus(g_hEdit); break;
    case IDM_REDO: SendMessageW(g_hEdit, EM_REDO, 0, 0); SetFocus(g_hEdit); break;
    case IDM_CUT: SendMessageW(g_hEdit, WM_CUT, 0, 0); SetFocus(g_hEdit); break;
    case IDM_COPY: SendMessageW(g_hEdit, WM_COPY, 0, 0); SetFocus(g_hEdit); break;
    case IDM_PASTE: SendMessageW(g_hEdit, WM_PASTE, 0, 0); SetFocus(g_hEdit); break;
    case IDM_SELECTALL: SendMessageW(g_hEdit, EM_SETSEL, 0, -1); SetFocus(g_hEdit); break;
    case IDM_FIND:    FndOpen(false); break;
    case IDM_REPLACE: FndOpen(true);  break;
    case IDM_GOTO:    GotoOpen();     break;
    case IDM_FONT_BIG:
        if (g_fontPt < 32) { g_fontPt += 1; RefreshEditorFont(); Highlight(); UpdateStatus(); SavePrefs(); }
        break;
    case IDM_FONT_SMALL:
        if (g_fontPt > 6) { g_fontPt -= 1; RefreshEditorFont(); Highlight(); UpdateStatus(); SavePrefs(); }
        break;
    default:
        if (id >= ID_BTN_FIRST && id <= ID_BTN_LAST) {
            switch (id) {
            case ID_BTN_NEW: NewFile(); break;
            case ID_BTN_OPEN: OpenFileDlg(); break;
            case ID_BTN_SAVE: SaveFile(false); break;
            case ID_BTN_RUN: if (g_running) StopRun(true); else RunScript(); break;
            case ID_BTN_STOP: StopRun(true); break;
            case ID_BTN_CLEAR: SetWindowTextW(g_hOut, L""); g_outAll.clear(); break;
            case ID_BTN_COPYLOG: CopyOutputText(false); break;
            case ID_BTN_COPYERR:
                if (!CopyOutputText(true))
                    MessageBoxW(g_hMain, L"这次运行没有报错输出。", L"复制错误日志",
                                MB_OK | MB_ICONINFORMATION);
                break;
            case ID_BTN_PACK: StartPackTask(); break;
            case ID_BTN_CMP: CmpSetOpen(!g_cmpOpen); break;
            case ID_BTN_ENC: ToggleEncryptDoc(); break;
            case ID_BTN_PYBC: OpenPybcWorkshop(); break;
            case ID_BTN_TOEDIT: {
                // 先停掉脚本再回去：否则人已经回编辑页了，后台还在狂刷输出
                if (g_running) StopRun(false);
                g_stopBack = false;
                ExitRunFull();
                g_runView = false;
                ShowPage(0);
                LayoutAll();
                if (g_hEdit) SetFocus(g_hEdit);
                break;
            }
            }
        }
        break;
    }
}

// ---------------- 页面按钮命令 ----------------
static void HandlePageCommand(int id) {
    switch (id) {
    case ID_NAV_EDIT: ShowPage(0); return;
    case ID_NAV_LIB: LaunchTool(L"PyLibMgr.exe"); return;
    case ID_NAV_SET: LaunchTool(L"PySettings.exe"); return;
    case ID_NAV_BLOCKS: ShowPage(4); return;

    case ID_HOME_NEW: ShowPage(0); NewFile(); return;
    case ID_HOME_OPEN: ShowPage(0); OpenFileDlg(); return;
    case ID_HOME_PACK: StartPackTask(); return;
    case ID_HOME_PY: StartPythonDetect(true); return;

    case ID_LIB_REFRESH: RefreshLibList(); return;
    case ID_LIB_INSTALL: LibInstallNow(); return;

    case ID_SET_DETECT: StartPythonDetect(true); return;
    case ID_SET_PY: OfferInstallPython(g_hMain); return;
    case ID_SET_OPENAPP: OpenFolderPath(AppDirPath()); return;
    case ID_SET_OPENLOG: OpenFolderPath(LogFolderPath()); return;
    case ID_SET_BIG:
        if (g_fontPt < 32) { g_fontPt += 1; RefreshEditorFont(); Highlight(); UpdateStatus(); SavePrefs(); RefreshSetInfo(); }
        return;
    case ID_SET_MODE:
        g_openModeKind = (g_openModeKind + 1) % 3;
        g_openModeRun = (g_openModeKind == 1);
        SavePrefs();
        RefreshSetInfo();
        return;
    case ID_SET_SMALL:
        if (g_fontPt > 6) { g_fontPt -= 1; RefreshEditorFont(); Highlight(); UpdateStatus(); SavePrefs(); RefreshSetInfo(); }
        return;
    default:
        return;
    }
}

// ---------------- 查找 / 替换 / 转到行 ----------------
// Ctrl+F 查找、Ctrl+H 替换、F3 下一个、Shift+F3 上一个、Ctrl+G 跳到指定行。
// 浮层跟着主题走，按钮自绘，深色主题下不会突然白一块。
#define FIND_EDIT  1301
#define FIND_REP   1302
#define FIND_CASE  1303
#define FIND_NEXT  1304
#define FIND_PREV  1305
#define FIND_ONE   1306
#define FIND_ALL   1307
#define GOTO_EDIT  1308
#define GOTO_OK    1309
#define GOTO_CANC  1310

static HWND g_hFnd = NULL, g_hFndEdit = NULL, g_hFndRep = NULL, g_hFndCase = NULL;
static HWND g_hGoto = NULL, g_hGotoEdit = NULL;
static bool g_fndRepMode = false, g_fndClassDone = false, g_gotoClassDone = false;

static void FndDrawButton(const DRAWITEMSTRUCT* dis) {
    RECT r = dis->rcItem;
    bool down = (dis->itemState & ODS_SELECTED) != 0;
    HBRUSH b = CreateSolidBrush(down ? C_ACCENT : C_PANEL_HI);
    FillRect(dis->hDC, &r, b);
    DeleteObject(b);
    HPEN pen = CreatePen(PS_SOLID, 1, down ? C_ACCENT : C_BORDER);
    HGDIOBJ op = SelectObject(dis->hDC, pen);
    HGDIOBJ ob = SelectObject(dis->hDC, GetStockObject(NULL_BRUSH));
    Rectangle(dis->hDC, r.left, r.top, r.right, r.bottom);
    SelectObject(dis->hDC, op);
    SelectObject(dis->hDC, ob);
    DeleteObject(pen);
    wchar_t t[64] = L"";
    GetWindowTextW(dis->hwndItem, t, 64);
    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC, down ? RGB(255, 255, 255) : C_TEXT);
    HGDIOBJ of = SelectObject(dis->hDC, g_fontUI ? g_fontUI : GetStockObject(DEFAULT_GUI_FONT));
    DrawTextW(dis->hDC, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dis->hDC, of);
}

static bool FndQuery(wchar_t* q, int cap, bool* cs) {
    if (!g_hFndEdit) return false;
    GetWindowTextW(g_hFndEdit, q, cap);
    if (!q[0]) return false;
    *cs = g_hFndCase && SendMessageW(g_hFndCase, BM_GETCHECK, 0, 0) == BST_CHECKED;
    return true;
}

// forward=true 往下找，false 往上找；到顶/到底绕回另一头再找一次
static bool FndStep(bool forward) {
    if (!g_hEdit) return false;
    wchar_t q[512] = L"";
    bool cs = false;
    if (!FndQuery(q, 512, &cs)) return false;

    CHARRANGE sel = { 0, 0 };
    SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&sel);
    FINDTEXTEXW ft;
    DWORD fl = (cs ? FR_MATCHCASE : 0) | (forward ? FR_DOWN : 0);

    for (int pass = 0; pass < 2; pass++) {
        ZeroMemory(&ft, sizeof(ft));
        ft.lpstrText = q;
        if (forward) {
            ft.chrg.cpMin = (pass == 0) ? sel.cpMax : 0;
            ft.chrg.cpMax = (pass == 0) ? -1 : sel.cpMax;
        } else {
            ft.chrg.cpMin = (pass == 0) ? 0 : sel.cpMin;
            ft.chrg.cpMax = (pass == 0) ? sel.cpMin : -1;
        }
        if (SendMessageW(g_hEdit, EM_FINDTEXTEXW, (WPARAM)fl, (LPARAM)&ft) >= 0) {
            SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&ft.chrgText);
            SendMessageW(g_hEdit, EM_SCROLLCARET, 0, 0);
            SetFocus(g_hEdit);
            return true;
        }
    }
    MessageBeep(MB_ICONASTERISK);
    return false;
}

static bool FndReplaceOne() {
    if (!g_hEdit || !g_hFndEdit) return false;
    wchar_t q[512] = L"", rp[512] = L"";
    bool cs = false;
    if (!FndQuery(q, 512, &cs)) return false;
    GetWindowTextW(g_hFndRep, rp, 512);

    // 当前选区正好就是查找词，直接换掉；否则先跳到下一个
    CHARRANGE sel = { 0, 0 };
    SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&sel);
    bool hit = false;
    if (sel.cpMax > sel.cpMin) {
        wchar_t cur[1024] = L"";
        SendMessageW(g_hEdit, EM_GETSELTEXT, 0, (LPARAM)cur);
        hit = (cs ? wcscmp(cur, q) == 0 : _wcsicmp(cur, q) == 0);
    }
    if (!hit) return FndStep(true);
    SendMessageW(g_hEdit, EM_REPLACESEL, TRUE, (LPARAM)rp);
    FndStep(true);
    return true;
}

static int FndReplaceAll() {
    if (!g_hEdit || !g_hFndEdit) return 0;
    wchar_t q[512] = L"", rp[512] = L"";
    bool cs = false;
    if (!FndQuery(q, 512, &cs)) return 0;
    GetWindowTextW(g_hFndRep, rp, 512);

    CHARRANGE st = { 0, 0 };
    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&st);
    int cnt = 0;
    while (cnt < 20000) {                 // 防「替换词里又包含查找词」转不出来
        if (!FndStep(true)) break;
        SendMessageW(g_hEdit, EM_REPLACESEL, TRUE, (LPARAM)rp);
        cnt++;
        if (!rp[0] && !q[0]) break;
    }
    return cnt;
}

static void FndLayout(HWND h) {
    RECT rc;
    GetClientRect(h, &rc);
    int pad = S(12), eh = S(28), bh = S(30);
    int W = rc.right, H = rc.bottom;
    MoveWindow(g_hFndEdit, pad, pad, W - pad * 2, eh, TRUE);
    int y = pad + eh + S(10);
    if (g_fndRepMode && g_hFndRep) {
        MoveWindow(g_hFndRep, pad, y, W - pad * 2, eh, TRUE);
        y += eh + S(10);
    }
    if (g_hFndCase) MoveWindow(g_hFndCase, pad, y, S(150), S(22), TRUE);

    int by = H - pad - bh, x = W - pad;
    HWND hAll = GetDlgItem(h, FIND_ALL), hOne = GetDlgItem(h, FIND_ONE);
    HWND hNext = GetDlgItem(h, FIND_NEXT), hPrev = GetDlgItem(h, FIND_PREV);
    if (g_fndRepMode) {
        if (hAll)  { x -= S(104); MoveWindow(hAll, x, by, S(104), bh, TRUE); ShowWindow(hAll, SW_SHOW); }
        if (hOne)  { x -= S(88);  MoveWindow(hOne, x, by, S(88), bh, TRUE);  ShowWindow(hOne, SW_SHOW); }
        if (hNext) ShowWindow(hNext, SW_HIDE);
        if (hPrev) ShowWindow(hPrev, SW_HIDE);
    } else {
        if (hNext) { x -= S(88); MoveWindow(hNext, x, by, S(88), bh, TRUE); ShowWindow(hNext, SW_SHOW); }
        if (hPrev) { x -= S(88); MoveWindow(hPrev, x, by, S(88), bh, TRUE); ShowWindow(hPrev, SW_SHOW); }
        if (hOne)  ShowWindow(hOne, SW_HIDE);
        if (hAll)  ShowWindow(hAll, SW_HIDE);
    }
}

static LRESULT CALLBACK FndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CREATE: {
        g_hFndEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                     WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                     0, 0, 10, 10, h, (HMENU)FIND_EDIT, NULL, NULL);
        g_hFndRep = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                    WS_CHILD | (g_fndRepMode ? WS_VISIBLE : 0) | ES_AUTOHSCROLL,
                                    0, 0, 10, 10, h, (HMENU)FIND_REP, NULL, NULL);
        g_hFndCase = CreateWindowExW(0, L"BUTTON", L"区分大小写",
                                     WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                     0, 0, 10, 10, h, (HMENU)FIND_CASE, NULL, NULL);
        CreateWindowExW(0, L"BUTTON", L"下一个", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                        0, 0, 10, 10, h, (HMENU)FIND_NEXT, NULL, NULL);
        CreateWindowExW(0, L"BUTTON", L"上一个", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                        0, 0, 10, 10, h, (HMENU)FIND_PREV, NULL, NULL);
        CreateWindowExW(0, L"BUTTON", L"替换", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                        0, 0, 10, 10, h, (HMENU)FIND_ONE, NULL, NULL);
        CreateWindowExW(0, L"BUTTON", L"全部替换", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                        0, 0, 10, 10, h, (HMENU)FIND_ALL, NULL, NULL);
        if (g_fontUI) {
            SendMessageW(g_hFndEdit, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
            SendMessageW(g_hFndRep, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
            SendMessageW(g_hFndCase, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        }
        FndLayout(h);
        SetFocus(g_hFndEdit);
        return 0;
    }
    case WM_SIZE:
        FndLayout(h);
        return 0;
    case WM_DRAWITEM:
        FndDrawButton((const DRAWITEMSTRUCT*)lp);
        return TRUE;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT_BG);
        static HBRUSH be = NULL;
        if (!be) be = CreateSolidBrush(C_EDIT_BG);
        return (LRESULT)be;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_PANEL);
        static HBRUSH bp = NULL;
        if (!bp) bp = CreateSolidBrush(C_PANEL);
        return (LRESULT)bp;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        HBRUSH b = CreateSolidBrush(C_PANEL);
        FillRect(dc, &rc, b);
        DeleteObject(b);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == FIND_NEXT) { FndStep(true); return 0; }
        if (id == FIND_PREV) { FndStep(false); return 0; }
        if (id == FIND_ONE) { FndReplaceOne(); return 0; }
        if (id == FIND_ALL) {
            int n = FndReplaceAll();
            wchar_t msg[128];
            swprintf_s(msg, L"一共替换了 %d 处。", n);
            MessageBoxW(h, msg, L"全部替换", MB_ICONINFORMATION);
            return 0;
        }
        if (id == FIND_EDIT && HIWORD(wp) == EN_CHANGE) return 0;
        break;
    }
    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);
        if (g_hEdit) SetFocus(g_hEdit);
        return 0;
    case WM_DESTROY:
        g_hFnd = NULL;
        g_hFndEdit = NULL;
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void FndOpen(bool replace) {
    g_fndRepMode = replace;
    if (g_hFnd && IsWindow(g_hFnd)) {
        if (g_fndRepMode && g_hFndRep) ShowWindow(g_hFndRep, SW_SHOW);
        LayoutAll();
        ShowWindow(g_hFnd, SW_SHOW);
        FndLayout(g_hFnd);
        SetForegroundWindow(g_hFnd);
        SetFocus(g_hFndEdit);
        if (g_hEdit) {
            CHARRANGE sel = { 0, 0 };
            SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&sel);
            if (sel.cpMax > sel.cpMin) {
                wchar_t cur[256] = L"";
                SendMessageW(g_hEdit, EM_GETSELTEXT, 0, (LPARAM)cur);
                if (cur[0] && wcslen(cur) < 200) SetWindowTextW(g_hFndEdit, cur);
            }
        }
        return;
    }
    if (!g_fndClassDone) {
        WNDCLASSW c;
        ZeroMemory(&c, sizeof(c));
        c.lpfnWndProc = FndProc;
        c.hInstance = GetModuleHandleW(NULL);
        c.hCursor = LoadCursor(NULL, IDC_ARROW);
        c.lpszClassName = L"PyFndWnd";
        RegisterClassW(&c);
        g_fndClassDone = true;
    }
    int hgt = replace ? S(178) : S(132);
    g_hFnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"PyFndWnd", replace ? L"替换" : L"查找",
                             WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, 0, S(470), hgt,
                             g_hMain, NULL, GetModuleHandleW(NULL), NULL);
    if (!g_hFnd) return;
    // 摆在主窗口右上角，别挡住代码开头
    RECT mr;
    GetWindowRect(g_hMain, &mr);
    SetWindowPos(g_hFnd, HWND_TOP, mr.right - S(500), mr.top + S(90), 0, 0,
                 SWP_NOSIZE | SWP_SHOWWINDOW);
    theme::ApplyDarkTitle(g_hFnd, !theme::EffectiveLight(theme::LoadMode()));
    if (g_hEdit) {
        CHARRANGE sel = { 0, 0 };
        SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&sel);
        if (sel.cpMax > sel.cpMin) {
            wchar_t cur[256] = L"";
            SendMessageW(g_hEdit, EM_GETSELTEXT, 0, (LPARAM)cur);
            if (cur[0] && wcslen(cur) < 200) SetWindowTextW(g_hFndEdit, cur);
        }
    }
    SetFocus(g_hFndEdit);
}

static void GotoDo() {
    if (!g_hGotoEdit || !g_hEdit) return;
    wchar_t t[32] = L"";
    GetWindowTextW(g_hGotoEdit, t, 32);
    int line = _wtoi(t);
    int total = (int)SendMessageW(g_hEdit, EM_GETLINECOUNT, 0, 0);
    if (line < 1) line = 1;
    if (line > total) line = total;
    int pos = (int)SendMessageW(g_hEdit, EM_LINEINDEX, line - 1, 0);
    if (pos < 0) pos = 0;
    CHARRANGE cr = { pos, pos };
    SendMessageW(g_hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(g_hEdit, EM_SCROLLCARET, 0, 0);
    if (g_hGoto) ShowWindow(g_hGoto, SW_HIDE);
    SetFocus(g_hEdit);
}

static LRESULT CALLBACK GotoProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CREATE:
        g_hGotoEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_NUMBER,
                                      0, 0, 10, 10, h, (HMENU)GOTO_EDIT, NULL, NULL);
        CreateWindowExW(0, L"BUTTON", L"跳到", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                        0, 0, 10, 10, h, (HMENU)GOTO_OK, NULL, NULL);
        CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                        0, 0, 10, 10, h, (HMENU)GOTO_CANC, NULL, NULL);
        if (g_fontUI) SendMessageW(g_hGotoEdit, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        SetFocus(g_hGotoEdit);
        return 0;
    case WM_SIZE: {
        int W = LOWORD(lp), H = HIWORD(lp), pad = S(12), bh = S(30);
        MoveWindow(g_hGotoEdit, pad, pad, W - pad * 2, S(28), TRUE);
        MoveWindow(GetDlgItem(h, GOTO_OK), pad, H - pad - bh, (W - pad * 3) / 2, bh, TRUE);
        MoveWindow(GetDlgItem(h, GOTO_CANC), pad * 2 + (W - pad * 3) / 2, H - pad - bh,
                   (W - pad * 3) / 2, bh, TRUE);
        return 0;
    }
    case WM_DRAWITEM:
        FndDrawButton((const DRAWITEMSTRUCT*)lp);
        return TRUE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        HBRUSH b = CreateSolidBrush(C_PANEL);
        FillRect(dc, &rc, b);
        DeleteObject(b);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT_BG);
        static HBRUSH be = NULL;
        if (!be) be = CreateSolidBrush(C_EDIT_BG);
        return (LRESULT)be;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == GOTO_OK) { GotoDo(); return 0; }
        if (LOWORD(wp) == GOTO_CANC || LOWORD(wp) == IDCANCEL) { ShowWindow(h, SW_HIDE); SetFocus(g_hEdit); return 0; }
        break;
    case WM_CLOSE:
        ShowWindow(h, SW_HIDE);
        if (g_hEdit) SetFocus(g_hEdit);
        return 0;
    case WM_DESTROY:
        g_hGoto = NULL;
        g_hGotoEdit = NULL;
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

static void GotoOpen() {
    if (g_hGoto && IsWindow(g_hGoto)) { ShowWindow(g_hGoto, SW_SHOW); SetForegroundWindow(g_hGoto); SetFocus(g_hGotoEdit); return; }
    if (!g_gotoClassDone) {
        WNDCLASSW c;
        ZeroMemory(&c, sizeof(c));
        c.lpfnWndProc = GotoProc;
        c.hInstance = GetModuleHandleW(NULL);
        c.hCursor = LoadCursor(NULL, IDC_ARROW);
        c.lpszClassName = L"PyGotoWnd";
        RegisterClassW(&c);
        g_gotoClassDone = true;
    }
    g_hGoto = CreateWindowExW(WS_EX_TOOLWINDOW, L"PyGotoWnd", L"转到行",
                              WS_POPUP | WS_CAPTION | WS_SYSMENU, 0, 0, S(300), S(130),
                              g_hMain, NULL, GetModuleHandleW(NULL), NULL);
    if (!g_hGoto) return;
    RECT mr;
    GetWindowRect(g_hMain, &mr);
    SetWindowPos(g_hGoto, HWND_TOP, mr.right - S(330), mr.top + S(90), 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
    theme::ApplyDarkTitle(g_hGoto, !theme::EffectiveLight(theme::LoadMode()));
    if (g_hEdit) {
        int line = (int)SendMessageW(g_hEdit, EM_LINEFROMCHAR, -1, 0) + 1;
        wchar_t t[16];
        swprintf_s(t, L"%d", line);
        SetWindowTextW(g_hGotoEdit, t);
        SendMessageW(g_hGotoEdit, EM_SETSEL, 0, -1);
    }
    SetFocus(g_hGotoEdit);
}
static LRESULT CALLBACK MainWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;

    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lParam;
        if (dis->CtlID == ID_ANNOUNCE) {
            PaintAnnouncement(dis->hDC, dis->rcItem, dis->rcItem.right);
            return TRUE;
        }
        if (dis->CtlType == ODT_MENU) { DrawMenuItem(dis); return TRUE; }
        if ((dis->CtlID >= ID_BTN_FIRST && dis->CtlID <= ID_BTN_LAST) ||
            (dis->CtlID >= ID_NAV_FIRST && dis->CtlID <= ID_NAV_LAST)) {
            DrawToolbarButton(dis);
            return TRUE;
        }
        return FALSE;
    }

    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT* mis = (MEASUREITEMSTRUCT*)lParam;
        if (mis->CtlType == ODT_MENU) {
            const wchar_t* t = mis->itemData ? ((const std::wstring*)mis->itemData)->c_str() : NULL;
            bool sep = (!t || !*t);
            mis->itemHeight = sep ? S(9) : S(30);
            if (sep) { mis->itemWidth = S(160); return TRUE; }
            // 按这条文字的真实宽度算菜单宽，中文/长项不会再被切掉
            std::wstring full = t;
            size_t tab = full.find(L'\t');
            std::wstring label = (tab == std::wstring::npos) ? full : full.substr(0, tab);
            HDC dc = GetDC(NULL);
            HGDIOBJ of = SelectObject(dc, g_fontUI ? g_fontUI : GetStockObject(DEFAULT_GUI_FONT));
            SIZE sz = { 0, 0 };
            GetTextExtentPoint32W(dc, label.c_str(), (int)label.size(), &sz);
            SelectObject(dc, of);
            ReleaseDC(NULL, dc);
            mis->itemWidth = sz.cx + S(tab == std::wstring::npos ? 40 : 110);
            return TRUE;
        }
        break;
    }

    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        HWND h = (HWND)lParam;
        SetTextColor(dc, C_DIM);
        SetBkColor(dc, C_BG);
        if (h == g_hStatus) {
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, C_DIM);
        }
        return (LRESULT)g_brBg;
    }

    case WM_PRINTCLIENT: {
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brBg);
        if (!g_runView) {
            PaintMenuStrip(dc, rc.right);
            RECT tb = {0, MenuH(), rc.right, MenuH() + S(52)};
            PaintToolbarBg(dc, tb);
        } else {
            PaintToolbarBg(dc, RECT{0, 0, rc.right, S(52)});
        }
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ ob = SelectObject(mem, bmp);
        FillRect(mem, &rc, g_brBg);
        if (!g_runView) {
            PaintMenuStrip(mem, rc.right);
            PaintToolbarBg(mem, RECT{0, MenuH(), rc.right, MenuH() + S(52)});
        } else {
            PaintToolbarBg(mem, RECT{0, 0, rc.right, S(52)});
        }
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_LBUTTONDOWN: {
        int mx = (int)(short)LOWORD(lParam);
        int my = (int)(short)HIWORD(lParam);
        if (!g_runView && my >= 0 && my < MenuH()) {
            for (int i = 0; i < 5; i++) {
                if (mx >= g_topRc[i].left && mx < g_topRc[i].right) {
                    HMENU sub = g_hMenu ? GetSubMenu(g_hMenu, i) : NULL;
                    if (sub) {
                        POINT pt = { g_topRc[i].left, MenuH() };
                        ClientToScreen(hWnd, &pt);
                        SetForegroundWindow(hWnd);
                        TrackPopupMenu(sub, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_LEFTBUTTON,
                                       pt.x, pt.y, 0, hWnd, NULL);
                        PostMessageW(hWnd, WM_NULL, 0, 0);
                    }
                    break;
                }
            }
            return 0;
        }
        break;
    }

    case WM_MOUSEMOVE: {
        int mx = (int)(short)LOWORD(lParam);
        int my = (int)(short)HIWORD(lParam);
        int hot = -1;
        if (!g_runView && my >= 0 && my < MenuH()) {
            for (int i = 0; i < 5; i++)
                if (mx >= g_topRc[i].left && mx < g_topRc[i].right) { hot = i; break; }
        }
        if (hot != g_topHot) { g_topHot = hot; InvalidateRect(hWnd, NULL, FALSE); }
        return 0;
    }

    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_EDIT_BG);
        if (!g_brEditMain) g_brEditMain = CreateSolidBrush(C_EDIT_BG);
        return (LRESULT)g_brEditMain;
    }

    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if ((code == EN_CHANGE || code == EN_UPDATE) && (HWND)lParam == g_hEdit) {
            OnEditorChanged();
            return 0;
        }
        if (id == ID_ANNOUNCE) {
            if (g_hAnnounce) {
                RECT cr;
                GetClientRect(g_hAnnounce, &cr);
                POINT pt;
                GetCursorPos(&pt);
                ScreenToClient(g_hAnnounce, &pt);
                RECT xr; AnnCloseRect(xr, cr.right);
                if (PtInRect(&xr, pt)) CloseAnnouncement();
            }
            return 0;
        }
        if (code == BN_CLICKED || code == 0) {
            if (id >= ID_NAV_FIRST && id <= ID_NAV_LAST) HandlePageCommand(id);
            else HandleCommand(id);
        }
        return 0;
    }

    case WM_NOTIFY: {
        LPNMHDR nh = (LPNMHDR)lParam;
        if (nh->hwndFrom == g_hEdit) {
            if (nh->code == EN_CHANGE && !g_loading) {
                OnEditorChanged();
            } else if (nh->code == EN_VSCROLL || nh->code == EN_HSCROLL) {
                if (g_hGutter) InvalidateRect(g_hGutter, NULL, FALSE);
                if (g_errLine > 0) LayoutErrTip();
            }
        }
        return 0;
    }

    case WM_TIMER:
        if (wParam == IDT_SURVEY) { SurveyMaybePrompt(hWnd); return 0; }
        if (wParam == IDT_HIGHLIGHT) {
            KillTimer(hWnd, IDT_HIGHLIGHT);
            Highlight();
            UpdateStatus();
        } else if (wParam == IDT_PREFS) {
            FILETIME st;
            if (ReadPrefsStamp(st) && (!g_prefsStampValid || !SameStamp(st, g_prefsStamp))) {
                g_prefsStamp = st;
                g_prefsStampValid = true;
                ReloadPrefsAndTheme();
            }
        } else if (wParam == IDT_OUTFLUSH) {
            DrainOutput();
        } else if (wParam == IDT_RUNFOLLOW) {
            // 兜底：有的 RichEdit 追加完根本不跟着滚，干脆定时把它钉在底部
            OutFollowTick();
        } else if (wParam == IDT_UPDATE) {
            KillTimer(hWnd, IDT_UPDATE);
            AutoUpdateTick();
        } else if (wParam == IDT_UPDSTATE) {
            PollUpdState();
        } else if (wParam == IDT_SELFTEST && g_selftest) {
            KillTimer(hWnd, IDT_SELFTEST);
            DestroyWindow(hWnd);      // 只有真正 /selftest 启动的实例才允许定时自毁
            return 0;
        } else if (wParam == IDT_SELFTEST) {
            KillTimer(hWnd, IDT_SELFTEST);   // 非自检实例误收此消息只关定时器，绝不动窗口
            return 0;
        } else if (wParam == IDT_COMPWATCH) {
            SyncBlocksNav();
        } else if (wParam == IDT_UPDWATCH) {
            // 网络卡住（URLDownloadToFile 没有超时）时，线程永远不回来，
            // g_updBusy 一直是 true，之后点「检查更新」全被挡掉 —— 这就是
            // 「更新完再也不提示」的一个重要原因。这里兜底解开。
            if (g_updBusy && !g_updDownloading && GetTickCount() - g_updBusyTick > 30000) {
                g_updBusy = false;
                DeleteFileW(UpdStampPath().c_str());   // 今天没查成，下次启动再试
                if (g_updInteractive)
                    MessageBoxW(hWnd, L"检查更新超时了（网络太慢或被挡住），过会儿再试一次。",
                                L"检查更新", MB_ICONINFORMATION);
                g_updInteractive = false;
                KillTimer(hWnd, IDT_UPDWATCH);
            }
        } else if (wParam == IDT_SHOWFIX) {
            // 兜底：有的启动方式（快捷方式、计划任务、ShellExecute/RunAs）会把窗口
            // 以“最小化”投出来，第一次 ShowWindow 还会被 STARTUPINFO 覆盖。这里再确认一遍。
            KillTimer(hWnd, IDT_SHOWFIX);
            if (IsIconic(hWnd)) {
                WINDOWPLACEMENT wp;
                memset(&wp, 0, sizeof(wp));
                wp.length = sizeof(wp);
                if (GetWindowPlacement(hWnd, &wp)) {
                    wp.showCmd = SW_SHOWNORMAL;
                    SetWindowPlacement(hWnd, &wp);
                }
                ShowWindow(hWnd, SW_RESTORE);
                LogText(L"[启动] 窗口被系统按最小化投出来，已自动还原\n");
            } else {
                LogText(L"[启动] 窗口显示正常\n");
            }
            SetForegroundWindow(hWnd);
        } else if (wParam == IDT_SESS) {
            // 每 20 秒瞄一眼：内容有变才写盘。安装器强杀/更新重装都不丢进度
            SaveSession(false);
        } else if (wParam == 4 && g_hAnnounce) {
            // 公告不再倒计时自动关：没看完就被关掉太坑，只认 ✕ 和 Esc
        } else if (wParam == 3 && !g_shotPath.empty()) {
            KillTimer(hWnd, 3);
            SaveWindowBmp(hWnd, g_shotPath);
            DestroyWindow(hWnd);
        }
        return 0;

    case WM_UPD_FOUND: {
        // 后台把 update.json 拿回来了：判断、弹框、起下载线程都在这儿做
        std::string* p = (std::string*)lParam;
        bool inter = g_updInteractive;
        g_updBusy = false;
        KillTimer(hWnd, IDT_UPDWATCH);
        if (p) {
            std::string js = *p;
            delete p;
            HandleUpdateJson(js, inter);   // 里面要下载的话会把 busy 重新置上
        }
        return 0;
    }

    case WM_UPD_FAIL:
        g_updBusy = false;
        KillTimer(hWnd, IDT_UPDWATCH);
        if (g_updInteractive)
            MessageBoxW(hWnd, L"连不上更新服务器（可能没网或被墙），过会再试。",
                        L"检查更新", MB_ICONINFORMATION);
        return 0;

    case WM_UPD_READY: {
        // 安装包下来了：存会话 → 交给安装程序静默装 → 自己退出
        std::wstring* p = (std::wstring*)lParam;
        std::wstring file = p ? *p : std::wstring();
        delete p;
        ApplyDownloadedSetup(file, wParam == 1);
        return 0;
    }

    case WM_APP_PYDONE: {
        UpdateStatus();
        if (InterlockedExchange(&g_pyAskBox, 0)) ShowPythonInfoBox(!g_pythonPath.empty());
        return 0;
    }

    case WM_APP_PYBCOPEN:
        OpenPybcWorkshop();
        return 0;
    case WM_APP_CLEANMOD: {
        int cidx = (int)wParam;
        if (cidx >= 0 && cidx < (int)g_docs.size() && cidx == g_curDoc) {
            std::wstring cur = GetEditText();
            if (true) {
                g_docs[cidx].modified = false;
                g_modified = false;
                SendMessageW(g_hEdit, EM_SETMODIFY, FALSE, 0);
                UpdateStatus();
                TabInvalidate();
            }
        }
        return 0;
    }

    case WM_APP_HILITE: {
        g_hlPending = false;
        // 去抖：连续输入时等手停下来再重上色，避免逐字符全文 setCharFormat 造成卡顿
        SetTimer(hWnd, IDT_HIGHLIGHT, 120, NULL);
        return 0;
    }

    case WM_APP_LIBTEXT: {
        std::wstring* s = (std::wstring*)lParam;
        if (s) {
            if (g_hLibList) {
                std::wstring old = GetWindowTextStr(g_hLibList);
                if (old.size() > 200000) old.clear();
                SetWindowTextW(g_hLibList, (old + *s).c_str());
                SendMessageW(g_hLibList, EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
            }
            delete s;
        }
        return 0;
    }

    case WM_APP_LIBDONE: {
        InterlockedExchange(&g_libBusy, 0);
        if ((int)wParam == 1) {
            g_libLoaded = false;
            if (g_hLibList) {
                std::wstring old = GetWindowTextStr(g_hLibList);
                SetWindowTextW(g_hLibList, (old + L"\r\n[完成] 已执行安装命令，点「刷新列表」查看最新库列表。\r\n").c_str());
            }
        } else {
            g_libLoaded = true;
        }
        return 0;
    }

    case WM_APP_TAB: {
        if (wParam == 1) SwitchToDoc((int)lParam);
        else if (wParam == 2) CloseDoc((int)lParam);
        else if (wParam == 3) RenameDoc((int)lParam);   // 另存为
        else if (wParam == 4) RenameTab((int)lParam);   // 只改标签名/文件名
        return 0;
    }

    case WM_APP_OUTPUT: {
        // 这里以前每次都 InvalidateRect 复制按钮，脚本一刷屏整窗跟着闪
        DrainOutput();
        return 0;
    }

    case WM_APP_DONE: {
        if ((DWORD)lParam != g_runSeq) return 0;   // 上一轮迟到的完成消息，绝不能关掉这一轮的资源
        DrainOutput();
        if (!g_outU8Tail.empty()) {
            // 脚本最后半截多字节字符后面不会再来字节了，按 ANSI 尽量解出来，别直接吞掉
            TermWrite(ACPToWide(g_outU8Tail, CP_ACP));
            g_outU8Tail.clear();
        }
        KillTimer(hWnd, IDT_RUNFOLLOW);
        SetRunningUI(false);
        if (g_inWrite) { CloseHandle(g_inWrite); g_inWrite = NULL; }
        if (g_pi.hProcess) { CloseHandle(g_pi.hProcess); g_pi.hProcess = NULL; }
        if (g_pi.hThread) { CloseHandle(g_pi.hThread); g_pi.hThread = NULL; }
        ZeroMemory(&g_pi, sizeof(g_pi));
        g_hReadPipe = NULL;
        // 正常退出不打印“进程结束/返回码”，只有 Traceback 才显示错误段
        g_lastRunHadError = MarkRuntimeErrors();
        if (g_lastRunHadError) ParseRunErrorAndShow(); else ClearErrMark();
        if (g_hBtns[8]) {
            InvalidateRect(g_hBtns[8], NULL, TRUE);
            LayoutAll();
        }
        Log(g_stopBack ? L"[run] stopBack=1 -> back to edit" : L"[run] stopBack=0 stay in run view");
        if (g_stopBack) {
            g_stopBack = false;
            ExitRunFull();
            g_runView = false;
            ShowPage(0);
            LayoutAll();
            if (g_hEdit) SetFocus(g_hEdit);
        }
        return 0;
    }

    case WM_SIZE:
        LayoutAll();
        return 0;

    case WM_GETMINMAXINFO: {
        MINMAXINFO* mmi = (MINMAXINFO*)lParam;
        mmi->ptMinTrackSize.x = S(780);
        mmi->ptMinTrackSize.y = S(500);
        return 0;
    }

    case WM_SETFOCUS:
        if (g_runView && g_page == 0) {
            if (g_hInput && g_running) SetFocus(g_hInput);
        } else {
            SetFocus(g_hEdit);
        }
        return 0;

    case WM_CLOSE:
        // 顺序很关键：先存现场，再停脚本。
        // 以前是先 StopRun（要 taskkill 整棵进程树，慢的时候好几秒），
        // 安装器等不及强杀，正好把没保存的内容和会话一起带走。
        if (g_selftest) {     // 自检实例：不落盘、不碰会话，免得污染用户现场
            DestroyWindow(hWnd);
            return 0;
        }
        SavePrefs();          // 退出前把当前字号/补全开关落盘，别只留在内存里
        if (g_hEdit) SyncCurrentTab();
        SaveSession(true);    // 存进本实例的槽位，下次打开同一个槽还能接上
        if (g_running) StopRun(false);
        DestroyWindow(hWnd);
        return 0;

    case WM_COPYDATA: {
        COPYDATASTRUCT* cds = (COPYDATASTRUCT*)lParam;
        if (cds && cds->dwData == PYE_SINGLE_MSG && cds->lpData &&
            cds->cbData >= sizeof(wchar_t)) {
            std::wstring path((const wchar_t*)cds->lpData);
            if (PathFileExistsW(path.c_str()) && !PathIsDirectoryW(path.c_str())) {
                // 已有窗口收到新文件：先备份没保存的改动，再新开标签页
                BackupModifiedToTemp();
                if (g_running) {
                    // 比如正在跑脚本，别打断：只开标签页看代码
                    g_runView = false;
                    LoadFileFromPath(path);
                    ShowPage(0);
                    LayoutAll();
                } else {
                    OpenSmart(path);
                }
                if (IsIconic(g_hMain)) ShowWindow(g_hMain, SW_RESTORE);
                SetForegroundWindow(g_hMain);
            }
            return TRUE;
        }
        return FALSE;
    }

    case WM_DROPFILES: {
        HDROP drop = (HDROP)wParam;
        wchar_t path[MAX_PATH] = L"";
        if (DragQueryFileW(drop, 0, path, MAX_PATH)) {
            OpenSmart(path);
        }
        DragFinish(drop);
        return 0;
    }

    case WM_DESTROY:
        ++g_runSeq;
        if (g_tom) { g_tom->Release(); g_tom = NULL; }
        if (!g_selftest) {
            if (g_logFile != INVALID_HANDLE_VALUE) {
                LogText(L"========== 退出 ==========");
                FlushLogPending(true);
                CloseHandle(g_logFile);
                g_logFile = INVALID_HANDLE_VALUE;
            }
            // 退出即把本次日志压成 .gz（不等后台管家），并写正常退出标记给崩溃检测器
            logjanitor::ArchiveOneLog(g_logPath);
            // 顺手把之前没压上的空闲旧日志（例如曾被残留进程锁住、现已释放的）也一并压成 .gz
            {
                size_t slash = g_logPath.find_last_of(L"\\/");
                std::wstring ldir = (slash != std::wstring::npos) ? g_logPath.substr(0, slash + 1) : (ResolveLogDir() + L"\\");
                WIN32_FIND_DATAW fd;
                HANDLE hf = FindFirstFileW((ldir + L"PyEdit-*.log").c_str(), &fd);
                if (hf != INVALID_HANDLE_VALUE) {
                    do {
                        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                        logjanitor::ArchiveOneLog(ldir + fd.cFileName);
                    } while (FindNextFileW(hf, &fd));
                    FindClose(hf);
                }
            }
            MarkCleanExit();
        } else if (g_logFile != INVALID_HANDLE_VALUE) {
            CloseHandle(g_logFile);
            g_logFile = INVALID_HANDLE_VALUE;
        }
        KillTimer(hWnd, IDT_HIGHLIGHT);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// ---------------- 子窗口：分隔条 ----------------
static LRESULT CALLBACK SplitProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static bool dragging = false;
    static int startY = 0;
    static int startH = 0;

    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        // 先铺底色：否则启动/重绘时这条 7px 的分隔带会露出系统白底
        FillRect(dc, &rc, g_brBg);
        int cy = rc.bottom / 2;
        HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
        HGDIOBJ op = SelectObject(dc, pen);
        MoveToEx(dc, S(20), cy, NULL);
        LineTo(dc, rc.right - S(20), cy);
        SelectObject(dc, op);
        DeleteObject(pen);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_PRINTCLIENT: {
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brBg);
        int cy = rc.bottom / 2;
        HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
        HGDIOBJ op = SelectObject(dc, pen);
        MoveToEx(dc, S(20), cy, NULL);
        LineTo(dc, rc.right - S(20), cy);
        SelectObject(dc, op);
        DeleteObject(pen);
        return 0;
    }
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(NULL, IDC_SIZENS));
        return TRUE;
    case WM_LBUTTONDOWN: {
        dragging = true;
        startH = g_outHeight;
        POINT pt;
        GetCursorPos(&pt);
        startY = pt.y;
        SetCapture(hWnd);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (!dragging) break;
        POINT pt;
        GetCursorPos(&pt);
        int dy = pt.y - startY;
        int newH = startH - MulDiv(dy, 96, g_dpi);
        if (newH < 80) newH = 80;
        // 上限跟着窗口实际高度走，不能固定 600：窗口小/拖过头会让上下两块重叠，画出来就是花的
        RECT prc;
        HWND parent = GetParent(hWnd);
        GetClientRect(parent ? parent : hWnd, &prc);
        int maxH = prc.bottom - S(220);
        if (maxH < 80) maxH = 80;
        if (newH > maxH) newH = maxH;
        g_outHeight = newH;
        LayoutAll();
        // 拖动分隔线时整窗连同子窗口一起重画，否则改过尺寸的 RichEdit 留旧像素，表现为拖影
        // 只失效重画，不要 RDW_ERASE：擦背景会在拖动时多擦出一条底色带，看起来像多出一格
        RedrawWindow(parent, NULL, NULL,
                     RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        return 0;
    }
    case WM_LBUTTONUP:
        if (dragging) {
            dragging = false;
            ReleaseCapture();
        }
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// ---------------- 子窗口：行号栏 ----------------
static LRESULT CALLBACK GutterProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        // 双缓冲，避免“先擦背景再画字”中间出现空白闪一下
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right > 0 ? rc.right : 1, rc.bottom > 0 ? rc.bottom : 1);
        if (mem && bmp) {
            HGDIOBJ old = SelectObject(mem, bmp);
            PaintGutter(mem, rc);
            BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(bmp);
            DeleteDC(mem);
        } else {
            PaintGutter(dc, rc);
        }
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_PRINTCLIENT: {
        RECT rc;
        GetClientRect(hWnd, &rc);
        PaintGutter((HDC)wParam, rc);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// ---------------- 创建控件 ----------------
static LRESULT CALLBACK BtnSubProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                   UINT_PTR idSubclass, DWORD_PTR refData) {
    (void)idSubclass;
    (void)refData;
    int id = GetDlgCtrlID(hWnd);
    switch (msg) {
    case WM_MOUSEMOVE: {
        if (g_btnHover != id) {
            g_btnHover = id;
            // 直接同步重画：只 InvalidateRect 的话要等下一次 WM_PAINT，
            // 鼠标一轮快速划过时按钮会闪成背景色（像“一碰就消失”）
            RedrawWindow(hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
            TRACKMOUSEEVENT tme;
            ZeroMemory(&tme, sizeof(tme));
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hWnd;
            TrackMouseEvent(&tme);
        }
        break;
    }
    case WM_MOUSELEAVE:
        if (g_btnHover == id) {
            g_btnHover = 0;
            RedrawWindow(hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
        }
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(hWnd, BtnSubProc, idSubclass);
        break;
    }
    return DefSubclassProc(hWnd, msg, wParam, lParam);
}


// ================ 通用任务窗口（打包 / 安装 Python） ================
#include <urlmon.h>

#define IDBW_HEAD   5001
#define IDBW_LOG    5002
#define IDBW_BAR    5003
#define IDBW_STOP   5004
#define IDBW_CLOSE  5005
#define WM_TASK_LOG (WM_APP + 20)
#define WM_TASK_DONE (WM_APP + 21)

static HWND g_hTask = NULL;
static HWND g_hTaskLog = NULL;
static HWND g_hTaskBar = NULL;
static HWND g_hTaskHead = NULL;
static HWND g_hTaskStopBtn = NULL;
static HWND g_hTaskCloseBtn = NULL;
static int  g_taskAutoSec = -1;
#define TASK_TIMER_ID 77
static volatile LONG g_taskStop = 0;
static volatile LONG g_taskRunning = 0;
static DWORD g_taskSeq = 0;
static std::wstring g_taskLogPath;
static std::wstring g_taskCmds[4];
static std::wstring g_taskCwd;
static int g_taskCmdCount = 0;
static bool g_taskReloadPython = false;
static HBRUSH g_brTaskBg = NULL;
static volatile LONG g_taskPct = 0;
static bool g_taskMarquee = true;

static void TaskSetPct(int pct) {
    if (!g_hTaskBar) return;
    if (pct > 100) pct = 100;
    if (pct < 0) pct = 0;
    if ((int)g_taskPct >= pct) return;
    InterlockedExchange(&g_taskPct, pct);
    if (g_taskMarquee) {
        g_taskMarquee = false;
        SendMessageW(g_hTaskBar, PBM_SETMARQUEE, FALSE, 0);
        SendMessageW(g_hTaskBar, PBM_SETRANGE32, 0, 100);
    }
    SendMessageW(g_hTaskBar, PBM_SETPOS, (WPARAM)pct, 0);
}

static void TaskMatchProgress(const std::wstring& s) {
    struct { const wchar_t* key; int pct; } k[] = {
        {L"Collecting ", 10}, {L"Installing collected packages", 16},
        {L"Successfully installed", 24}, {L"Analyzing ", 30},
        {L"Processing standard module", 34}, {L"Looking for dynamic libraries", 46},
        {L"Building PYZ", 52}, {L"Building PKG", 64}, {L"Building EXE", 76},
        {L"Building COLLECT", 86}, {L"Completed successfully", 100}
    };
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (s.find(k[i].key) != std::wstring::npos) { TaskSetPct(k[i].pct); return; }
}

static void TaskPostLog(const std::wstring& s) {
    HWND t = g_hTask;
    if (!t || !IsWindow(t)) return;
    std::wstring* p = new std::wstring(s);
    if (!PostMessageW(t, WM_TASK_LOG, 0, (LPARAM)p)) delete p;
}

static void TaskAppendLog(const std::wstring& s) {
    if (!g_hTaskLog) return;
    long len = (long)SendMessageW(g_hTaskLog, WM_GETTEXTLENGTH, 0, 0);
    CHARRANGE cr;
    cr.cpMin = len;
    cr.cpMax = len;
    SendMessageW(g_hTaskLog, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(g_hTaskLog, EM_REPLACESEL, FALSE, (LPARAM)s.c_str());
    SendMessageW(g_hTaskLog, EM_SCROLLCARET, 0, 0);
    // 只读 RichEdit 在没焦点的时候 EM_SCROLLCARET 经常不认账：
    // 新行已经追加进去了，但视图停在原地，看起来就像“不打字/不点一下就不显示”。
    // 这里直接按滚动条把它压到底，再强制刷这一帧（60ms 节流，刷屏时也不卡）。
    SendMessageW(g_hTaskLog, WM_VSCROLL, SB_BOTTOM, 0);
    {
        static DWORD lastFlush = 0;
        DWORD now = GetTickCount();
        InvalidateRect(g_hTaskLog, NULL, FALSE);
        if (now - lastFlush > 60) {
            lastFlush = now;
            UpdateWindow(g_hTaskLog);
        }
    }
    if (!g_taskLogPath.empty()) {
        FILE* f = NULL;
        if (_wfopen_s(&f, g_taskLogPath.c_str(), L"a, ccs=UTF-8") == 0 && f) {
            fwprintf(f, L"%s", s.c_str());
            fclose(f);
        }
    }
}

static int RunOneCmd(const std::wstring& cmd, const std::wstring& cwd) {
    SECURITY_ATTRIBUTES sa;
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle = TRUE;
    HANDLE hR = NULL, hW = NULL;
    if (!CreatePipe(&hR, &hW, &sa, 0)) return -1;
    SetHandleInformation(hR, HANDLE_FLAG_INHERIT, 0);
    HANDLE hNul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hW;
    si.hStdError = hW;
    si.hStdInput = (hNul != INVALID_HANDLE_VALUE) ? hNul : NULL;

    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::wstring c = cmd;
    // 先挂起创建再塞进 Job Object：停止任务时连它拉起来的孙进程一起杀，不留后台孤儿进程
    BOOL ok = CreateProcessW(NULL, &c[0], NULL, NULL, TRUE,
                             CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED,
                             NULL, cwd.empty() ? NULL : cwd.c_str(), &si, &pi);
    CloseHandle(hW);
    if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);
    if (!ok) {
        CloseHandle(hR);
        TaskPostLog(L"[启动失败] " + cmd + L"\n");
        return -1;
    }

    HANDLE hJob = CreateJobObjectW(NULL, NULL);
    if (hJob) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jli;
        ZeroMemory(&jli, sizeof(jli));
        jli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &jli, sizeof(jli));
        AssignProcessToJobObject(hJob, pi.hProcess);
    }
    ResumeThread(pi.hThread);

    char buf[8192];
    std::string acc;
    bool stopped = false;
    auto drainLine = [&](bool flushTail) {
        size_t pos = 0, nl;
        while ((nl = acc.find('\n', pos)) != std::string::npos) {
            std::wstring chunk = DecodeToolBytes(acc.data() + pos, nl - pos);
            if (!chunk.empty() && chunk.back() == L'\r') chunk.pop_back();
            TaskPostLog(chunk + L"\n");
            pos = nl + 1;
        }
        if (pos > 0) acc.erase(0, pos);
        if (flushTail && !acc.empty()) {
            TaskPostLog(DecodeToolBytes(acc.data(), acc.size()) + L"\n");
            acc.clear();
        }
    };
    auto pumpPipe = [&]() {
        for (;;) {
            DWORD avail = 0;
            if (!PeekNamedPipe(hR, NULL, 0, NULL, &avail, NULL) || !avail) break;
            DWORD want = avail > sizeof(buf) ? sizeof(buf) : avail;
            DWORD got = 0;
            if (!ReadFile(hR, buf, want, &got, NULL) || got == 0) break;
            acc.append(buf, got);
            // 单行超过 64KB 也切出来显示，防一行超长进度条把内存撑大
            if (acc.size() > 65536 && acc.find('\n') == std::string::npos) {
                TaskPostLog(DecodeToolBytes(acc.data(), acc.size()));
                acc.clear();
            } else {
                drainLine(false);
            }
        }
    };

    for (;;) {
        pumpPipe();
        if (g_taskStop) {
            stopped = true;
            TerminateProcess(pi.hProcess, 1);
            if (hJob) CloseHandle(hJob);   // KILL_ON_JOB_CLOSE 把整棵子进程树带走
            hJob = NULL;
            break;
        }
        if (WaitForSingleObject(pi.hProcess, 30) == WAIT_OBJECT_0) {
            DWORD until = GetTickCount() + 300;
            while (GetTickCount() < until) {
                size_t before = acc.size();
                pumpPipe();
                if (acc.size() == before) break;
            }
            pumpPipe();
            drainLine(true);
            break;
        }
    }
    if (stopped) {
        WaitForSingleObject(pi.hProcess, 2000);
        drainLine(true);
        TaskPostLog(L"\n[任务已手动停止]\n");
    } else {
        WaitForSingleObject(pi.hProcess, 1000);
    }
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    if (hJob) CloseHandle(hJob);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(hR);
    return stopped ? (int)-2 : (int)code;
}

static DWORD WINAPI TaskThread(LPVOID param) {
    DWORD seq = (DWORD)(UINT_PTR)param;
    for (int i = 0; i < g_taskCmdCount; i++) {
        if (g_taskStop) break;
        TaskPostLog(L"\n>> " + g_taskCmds[i] + L"\n");
        int rc = RunOneCmd(g_taskCmds[i], g_taskCwd);
        wchar_t t[64];
        swprintf_s(t, L"[返回码 %d]\n", rc);
        TaskPostLog(t);
        if (g_taskStop) break;
    }
    if (g_taskReloadPython && !g_taskStop) {
        Sleep(500);
        DetectPython(false);
    }
    // 状态在投递前自己收掉：就算用户把任务窗关了，下一次任务也不会永久打不开
    if (seq == g_taskSeq) InterlockedExchange(&g_taskRunning, 0);
    HWND t = g_hTask;
    if (t) PostMessageW(t, WM_TASK_DONE, 0, (LPARAM)seq);
    return 0;
}

static void TaskStart() {
    if (!g_hTask || InterlockedCompareExchange(&g_taskRunning, 1, 0) != 0) return;
    DWORD seq = ++g_taskSeq;
    g_taskStop = 0;
    g_taskAutoSec = -1;
    KillTimer(g_hTask, TASK_TIMER_ID);
    ShowWindow(g_hTaskStopBtn, SW_SHOW);
    SetWindowTextW(g_hTaskCloseBtn, L"确定");
    EnableWindow(g_hTaskStopBtn, TRUE);
    EnableWindow(g_hTaskCloseBtn, FALSE);
    g_taskMarquee = true;
    InterlockedExchange(&g_taskPct, 0);
    SendMessageW(g_hTaskBar, PBM_SETMARQUEE, FALSE, 0);
    SendMessageW(g_hTaskBar, PBM_SETRANGE32, 0, 100);
    SendMessageW(g_hTaskBar, PBM_SETPOS, 0, 0);
    if (!RunDetached(TaskThread, (LPVOID)(UINT_PTR)seq)) {
        InterlockedExchange(&g_taskRunning, 0);
        EnableWindow(g_hTaskCloseBtn, TRUE);
        TaskAppendLog(L"\n[任务线程启动失败，请重试]\n");
    }
}

static void DrawTaskButton(DRAWITEMSTRUCT* di) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    bool enabled = IsWindowEnabled(di->hwndItem) != 0;
    bool primary = (di->CtlID == IDBW_CLOSE);
    bool sel  = (di->itemState & ODS_SELECTED) != 0 || (di->itemState & ODS_FOCUS) != 0;
    COLORREF bg = !enabled ? C_PANEL
                 : (primary ? (sel ? C_ACCENT_HI : C_ACCENT) : (sel ? C_BORDER : C_PANEL_HI));
    HBRUSH b = CreateSolidBrush(bg);
    FillRect(dc, &r, b);
    DeleteObject(b);
    HPEN pen = CreatePen(PS_SOLID, 1, primary ? C_ACCENT : C_BORDER);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, r.left, r.top, r.right, r.bottom);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
    wchar_t txt[64] = { 0 };
    GetWindowTextW(di->hwndItem, txt, 64);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, !enabled ? C_DIM : (primary ? RGB(255, 255, 255) : C_TEXT));
    HGDIOBJ of = SelectObject(dc, g_fontUI ? g_fontUI : GetStockObject(DEFAULT_GUI_FONT));
    RECT tr = r;
    DrawTextW(dc, txt, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, of);
}

static void TaskApplyTheme() {
    if (g_hTaskBar) {
        SendMessageW(g_hTaskBar, PBM_SETBKCOLOR, 0, (LPARAM)C_EDIT_BG);
        SendMessageW(g_hTaskBar, PBM_SETBARCOLOR, 0, (LPARAM)C_ACCENT);
    }
    if (g_hTaskLog) ApplyEditTheme(g_hTaskLog, true);
    if (g_hTask) {
        if (g_brTaskBg) DeleteObject(g_brTaskBg);
        g_brTaskBg = CreateSolidBrush(C_BG);
        InvalidateRect(g_hTask, NULL, TRUE);
    }
}

static void TaskLayout(HWND hWnd) {
    RECT rc;
    GetClientRect(hWnd, &rc);
    int pad = S(14);
    int headH = S(30);
    int btnH = S(34);
    int barH = S(14);
    MoveWindow(g_hTaskHead, pad, pad, rc.right - pad * 2, headH, TRUE);
    MoveWindow(g_hTaskBar, pad, pad + headH + S(4), rc.right - pad * 2, barH, TRUE);
    int logTop = pad + headH + S(4) + barH + S(8);
    int logH = rc.bottom - logTop - pad - btnH - S(10);
    if (logH < S(80)) logH = S(80);
    MoveWindow(g_hTaskLog, pad, logTop, rc.right - pad * 2, logH, TRUE);
    int by = rc.bottom - pad - btnH;
    MoveWindow(g_hTaskCloseBtn, rc.right - pad - S(96), by, S(96), btnH, TRUE);
    MoveWindow(g_hTaskStopBtn, rc.right - pad - S(96) - S(104), by, S(96), btnH, TRUE);
}

static LRESULT CALLBACK TaskWinProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND: {
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brTaskBg);
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(dc, &rc, g_brTaskBg);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_CREATE: {
        HFONT f = g_fontUI ? g_fontUI : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        g_hTaskHead = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT,
            0, 0, 10, 10, hWnd, (HMENU)IDBW_HEAD, g_hInst, NULL);
        SendMessageW(g_hTaskHead, WM_SETFONT, (WPARAM)f, TRUE);
        g_hTaskBar = CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD | WS_VISIBLE,
            0, 0, 10, 10, hWnd, (HMENU)IDBW_BAR, g_hInst, NULL);
        SendMessageW(g_hTaskBar, PBM_SETMARQUEE, TRUE, 40);
        g_hTaskLog = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
            0, 0, 10, 10, hWnd, (HMENU)IDBW_LOG, g_hInst, NULL);
        SendMessageW(g_hTaskLog, WM_SETFONT, (WPARAM)g_fontEditor, TRUE);
        ApplyEditTheme(g_hTaskLog, true);
        g_hTaskStopBtn = CreateWindowExW(0, L"BUTTON", L"停止",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, hWnd,
            (HMENU)IDBW_STOP, g_hInst, NULL);
        g_hTaskCloseBtn = CreateWindowExW(0, L"BUTTON", L"确定",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, hWnd,
            (HMENU)IDBW_CLOSE, g_hInst, NULL);
        SendMessageW(g_hTaskStopBtn, WM_SETFONT, (WPARAM)f, TRUE);
        SendMessageW(g_hTaskCloseBtn, WM_SETFONT, (WPARAM)f, TRUE);
        EnableWindow(g_hTaskCloseBtn, FALSE);
        TaskLayout(hWnd);
        TaskApplyTheme();
        return 0;
    }
    case WM_SIZE:
        TaskLayout(hWnd);
        return 0;
    case WM_TASK_LOG: {
        std::wstring* p = (std::wstring*)lParam;
        if (p) { TaskMatchProgress(*p); TaskAppendLog(*p); delete p; }
        return 0;
    }
    case WM_TASK_DONE: {
        if ((DWORD)lParam != g_taskSeq) return 0;
        InterlockedExchange(&g_taskRunning, 0);
        EnableWindow(g_hTaskStopBtn, FALSE);
        ShowWindow(g_hTaskStopBtn, SW_HIDE);
        EnableWindow(g_hTaskCloseBtn, TRUE);
        ShowWindow(g_hTaskCloseBtn, SW_SHOW);
        SetWindowTextW(g_hTaskCloseBtn, L"确定");
        if (g_taskStop) {
            TaskSetPct(0);
            TaskAppendLog(L"\n=== 已停止，点“确定”关闭 ===\n");
            if (g_hTaskHead) SetWindowTextW(g_hTaskHead, L"任务已停止");
            return 0;
        }
        TaskSetPct(100);
        TaskAppendLog(L"\n=== 已完成，点“确定”关闭 ===\n");
        if (g_hTaskHead) SetWindowTextW(g_hTaskHead, L"任务已完成");
        g_taskAutoSec = 60;
        SetTimer(hWnd, TASK_TIMER_ID, 1000, NULL);
        InvalidateRect(g_hTaskCloseBtn, NULL, TRUE);
        TaskAppendLog(L"60 秒内未点确定将自动关闭。\n");
        if (g_taskReloadPython) {
            g_taskReloadPython = false;
            TaskAppendLog(g_pythonPath.empty() ? L"仍未检测到 Python，请手动安装。\n"
                                               : (L"已检测到 Python：" + g_pythonPath + L"\n"));
            UpdateStatus();
            PyTrimOld(hWnd, true);   // 装完顺手清理，最多留两个版本
        }
        return 0;
    }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT* di = (DRAWITEMSTRUCT*)lParam;
        if (di->CtlID == IDBW_STOP || di->CtlID == IDBW_CLOSE) {
            DrawTaskButton(di);
            return TRUE;
        }
        return FALSE;
    }
    case WM_TIMER: {
        if (wParam == TASK_TIMER_ID && g_taskAutoSec > 0) {
            g_taskAutoSec--;
            wchar_t buf[128];
            swprintf_s(buf, L"任务已完成 · %d 秒后自动关闭", g_taskAutoSec);
            if (g_hTaskHead) SetWindowTextW(g_hTaskHead, buf);
            if (g_taskAutoSec <= 0) {
                KillTimer(hWnd, TASK_TIMER_ID);
                DestroyWindow(hWnd);
            }
            return 0;
        }
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        SetTextColor(dc, C_TEXT);
        SetBkColor(dc, C_BG);
        return (LRESULT)g_brTaskBg;
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDBW_STOP) {
            g_taskStop = 1;
            TaskAppendLog(L"\n[已请求停止…]\n");
            return 0;
        }
        if (id == IDBW_CLOSE) {
            KillTimer(hWnd, TASK_TIMER_ID);
            DestroyWindow(hWnd);
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        if (g_taskRunning) {
            if (MessageBoxW(hWnd, L"任务还在跑，确定要关掉吗？", L"打包", MB_YESNO | MB_ICONQUESTION) != IDYES)
                return 0;
            g_taskStop = 1;
        }
        DestroyWindow(hWnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hWnd, TASK_TIMER_ID);
        g_taskAutoSec = -1;
        g_hTask = NULL;
        g_hTaskLog = NULL;
        g_hTaskBar = NULL;
        g_hTaskHead = NULL;
        g_hTaskStopBtn = NULL;
        g_hTaskCloseBtn = NULL;
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static bool TaskWindowCreate(const std::wstring& title, const std::wstring& head) {
    static bool clsReg = false;
    if (!clsReg) {
        WNDCLASSEXW wc;
        ZeroMemory(&wc, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = TaskWinProc;
        wc.hInstance = g_hInst;
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hIcon = LoadIconW(g_hInst, MAKEINTRESOURCEW(1));
        wc.hbrBackground = NULL;
        wc.lpszClassName = L"PyTaskWin";
        RegisterClassExW(&wc);
        clsReg = true;
        if (!g_brTaskBg) g_brTaskBg = CreateSolidBrush(C_BG);
    }
    if (g_hTask) { SetForegroundWindow(g_hTask); return true; }

    // 日志文件
    std::wstring dir = ResolveLogDir();
    if (!dir.empty()) {
        CreateDirectoryW(dir.c_str(), NULL);
        SYSTEMTIME st;
        GetLocalTime(&st);
        wchar_t nm[128];
        swprintf_s(nm, L"task-%04d%02d%02d-%02d%02d%02d.log", st.wYear, st.wMonth, st.wDay,
                   st.wHour, st.wMinute, st.wSecond);
        g_taskLogPath = dir + L"\\" + nm;
        FILE* f = NULL;
        if (_wfopen_s(&f, g_taskLogPath.c_str(), L"w, ccs=UTF-8") == 0 && f) fclose(f);
    } else {
        g_taskLogPath.clear();
    }

    int w = S(820), h = S(560);
    RECT rc = {0, 0, w, h};
    AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    g_hTask = CreateWindowExW(0, L"PyTaskWin", title.c_str(),
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top,
        g_hMain, NULL, g_hInst, NULL);
    if (!g_hTask) return false;
    SetWindowTextW(g_hTaskHead, head.c_str());
    ShowWindow(g_hTask, SW_SHOW);
    UpdateWindow(g_hTask);
    TaskAppendLog(L"日志写入：" + (g_taskLogPath.empty() ? std::wstring(L"(无)") : g_taskLogPath) + L"\n");
    return true;
}

static void TaskLaunch(HWND owner, const std::wstring& title, const std::wstring& head) {
    if (TaskWindowCreate(title, head)) TaskStart();
    (void)owner;
}

// ---------------- Python 自动安装 ----------------
static std::wstring HttpGetText(const std::wstring& url) {
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring f = std::wstring(tmp) + L"pyedit_http.tmp";
    DeleteFileW(f.c_str());
    if (FAILED(URLDownloadToFileW(NULL, url.c_str(), f.c_str(), 0, NULL))) return std::wstring();
    std::string data;
    FILE* fp = NULL;
    if (_wfopen_s(&fp, f.c_str(), L"rb") == 0 && fp) {
        char buf[8192];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) data.append(buf, n);
        fclose(fp);
    }
    DeleteFileW(f.c_str());
    return BytesToWideUtf8(data.c_str(), (int)data.size());
}

static bool VersionGreater(const std::wstring& a, const std::wstring& b) {
    int a1 = 0, a2 = 0, a3 = 0, b1 = 0, b2 = 0, b3 = 0;
    swscanf_s(a.c_str(), L"%d.%d.%d", &a1, &a2, &a3);
    swscanf_s(b.c_str(), L"%d.%d.%d", &b1, &b2, &b3);
    if (a1 != b1) return a1 > b1;
    if (a2 != b2) return a2 > b2;
    return a3 > b3;
}

static std::wstring LatestPythonVersion() {
    std::wstring html = HttpGetText(L"https://www.python.org/downloads/windows/");
    if (html.empty()) return std::wstring();
    std::wstring best;
    size_t pos = 0;
    while ((pos = html.find(L"python-3.", pos)) != std::wstring::npos) {
        size_t e = pos + 8;
        std::wstring v = L"3.";
        int dots = 0;
        while (e < html.size() && (iswdigit(html[e]) || html[e] == L'.')) {
            if (html[e] == L'.') dots++;
            if (dots > 2) break;
            v += html[e];
            e++;
        }
        // 只要完整 x.y.z
        int d = 0;
        for (wchar_t ch : v) if (ch == L'.') d++;
        if (d == 2 && v.size() > 4) {
            if (VersionGreater(v, best)) best = v;
        }
        pos = e;
    }
    return best;
}

static bool ScriptNeedsGui(const std::wstring& text) {
    static const wchar_t* keys[] = {
        L"tkinter", L"import tk", L"PyQt", L"PySide", L"import wx", L"wx.App",
        L"kivy", L"pygame", L"turtle", L"streamlit", L"gradio", L"customtkinter",
        L"dearpygui", L"pyglet", L"arcade", L"import flet", L"PySimpleGUI", L"easygui"
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        if (text.find(keys[i]) != std::wstring::npos) return true;
    return false;
}

static bool HasPyInstaller() {
    if (g_pythonPath.empty()) return false;
    std::wstring out;
    std::wstring cmd = L"\"" + g_pythonPath + L"\" -c \"import PyInstaller,sys;print(PyInstaller.__version__)\"";
    if (!CaptureCmd(cmd, out)) return false;
    out = TrimStr(out);
    return !out.empty() && iswdigit(out[0]);
}

static void OfferInstallPython(HWND owner) {
    int r = MessageBoxW(owner,
        L"没有检测到 Python，脚本跑不起来。\n\n是否现在自动下载并安装官网最新版 Python？\n（安装时会顺便装好 PyInstaller 打包库）",
        L"未检测到 Python", MB_YESNO | MB_ICONQUESTION);
    if (r != IDYES) return;

    std::wstring ver = LatestPythonVersion();
    if (ver.empty()) {
        MessageBoxW(owner, L"拉取 Python 版本号失败，可能没有网络。\n请手动到 python.org 下载安装，装完再点“帮助 → 检测 Python”。",
                    L"自动安装失败", MB_ICONERROR);
        return;
    }
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring setup = std::wstring(tmp) + L"python-" + ver + L"-amd64.exe";
    std::wstring url = L"https://www.python.org/ftp/python/" + ver + L"/python-" + ver + L"-amd64.exe";

    g_taskCmdCount = 0;
    g_taskCmds[g_taskCmdCount++] = L"curl.exe -L --fail -o \"" + setup + L"\" \"" + url + L"\"";
    g_taskCmds[g_taskCmdCount++] = L"\"" + setup + L"\" /quiet InstallAllUsers=0 PrependPath=1 Include_pip=1 Include_test=0 Shortcuts=0";
    g_taskCwd.clear();
    g_taskReloadPython = true;
    TaskLaunch(owner, L"安装 Python " + ver,
               L"正在下载并安装 Python " + ver + L"，装好后会顺便装 PyInstaller。");
}


// ---------------- Python 多版本管理（最多保留两个） ----------------
struct PyVerInst {
    std::wstring ver;      // 3.12.4
    std::wstring dir;      // C:\\...\\Python312
    std::wstring uninstCmd; // 静默卸载命令行
};

static std::wstring PathAddSlash(std::wstring d) {
    if (!d.empty() && d.back() != L'\\' && d.back() != L'/') d += L'\\';
    return d;
}

static std::wstring FileVerTriple(const std::wstring& exe) {
    DWORD sz = GetFileVersionInfoSizeW(exe.c_str(), NULL);
    if (!sz) return std::wstring();
    std::vector<BYTE> buf(sz);
    if (!GetFileVersionInfoW(exe.c_str(), 0, sz, buf.data())) return std::wstring();
    VS_FIXEDFILEINFO* fi = NULL;
    UINT len = 0;
    if (!VerQueryValueW(buf.data(), L"\\", (void**)&fi, &len) || !fi) return std::wstring();
    wchar_t v[64];
    swprintf_s(v, L"%u.%u.%u",
               (unsigned)(fi->dwFileVersionMS >> 16), (unsigned)(fi->dwFileVersionMS & 0xFFFF),
               (unsigned)(fi->dwFileVersionLS >> 16));
    return v;
}

static void PyCollect(HKEY root, const std::wstring& base, std::vector<PyVerInst>& out, DWORD wow) {
    HKEY k = NULL;
    if (RegOpenKeyExW(root, base.c_str(), 0, KEY_READ | wow, &k) != ERROR_SUCCESS) return;
    for (DWORD i = 0; ; i++) {
        wchar_t sub[128] = L""; DWORD cl = 128;
        if (RegEnumKeyExW(k, i, sub, &cl, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
        std::wstring ip = base + L"\\" + sub + L"\\InstallPath";
        HKEY ik = NULL;
        if (RegOpenKeyExW(root, ip.c_str(), 0, KEY_READ | wow, &ik) != ERROR_SUCCESS) continue;
        wchar_t val[512] = L""; DWORD vl = sizeof(val) - sizeof(wchar_t); DWORD vt = 0;
        LONG rr = RegQueryValueExW(ik, NULL, NULL, &vt, (LPBYTE)val, &vl);
        RegCloseKey(ik);
        if (rr != ERROR_SUCCESS || vt != REG_SZ) continue;
        std::wstring dir = TrimStr(val);
        while (!dir.empty() && dir.front() == L'"') dir.erase(dir.begin());
        while (!dir.empty() && dir.back() == L'"') dir.pop_back();
        if (dir.empty()) continue;
        std::wstring exe = PathAddSlash(dir) + L"python.exe";
        if (!PathFileExistsW(exe.c_str())) continue;
        std::wstring ver = FileVerTriple(exe);
        if (ver.empty()) continue;
        bool dup = false;
        for (size_t j = 0; j < out.size(); j++)
            if (out[j].ver == ver && _wcsicmp(out[j].dir.c_str(), PathAddSlash(dir).c_str()) == 0) dup = true;
        if (dup) continue;
        PyVerInst e;
        e.ver = ver;
        e.dir = PathAddSlash(dir);
        out.push_back(e);
    }
    RegCloseKey(k);
}

static void PyFindUninstall(HKEY root, const std::wstring& base, std::vector<PyVerInst>& list, DWORD wow) {
    HKEY k = NULL;
    if (RegOpenKeyExW(root, base.c_str(), 0, KEY_READ | wow, &k) != ERROR_SUCCESS) return;
    for (DWORD i = 0; ; i++) {
        wchar_t sub[256] = L""; DWORD cl = 256;
        if (RegEnumKeyExW(k, i, sub, &cl, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
        std::wstring sp = base + L"\\" + sub;
        HKEY ik = NULL;
        if (RegOpenKeyExW(root, sp.c_str(), 0, KEY_READ | wow, &ik) != ERROR_SUCCESS) continue;
        auto getv = [&](const wchar_t* n, std::wstring& o) {
            wchar_t buf[1024]; buf[0] = 0;
            DWORD sz = sizeof(buf) - sizeof(wchar_t); DWORD t = 0;
            if (RegQueryValueExW(ik, n, NULL, &t, (LPBYTE)buf, &sz) == ERROR_SUCCESS && t == REG_SZ) o = buf;
            else o.clear();
        };
        std::wstring name, loc, quiet, plain;
        getv(L"DisplayName", name);
        getv(L"InstallLocation", loc);
        getv(L"QuietUninstallString", quiet);
        getv(L"UninstallString", plain);
        RegCloseKey(ik);
        if (name.find(L"Python") == std::wstring::npos) continue;
        std::wstring l = TrimStr(loc);
        while (!l.empty() && (l.back() == L'\\' || l.back() == L'/')) l.pop_back();
        if (l.empty()) continue;
        for (size_t j = 0; j < list.size(); j++) {
            std::wstring d = list[j].dir;
            while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
            if (_wcsicmp(d.c_str(), l.c_str()) == 0 && list[j].uninstCmd.empty()) {
                list[j].uninstCmd = quiet.empty() ? plain : quiet;
            }
        }
    }
    RegCloseKey(k);
}

static void PyScanInstalls(std::vector<PyVerInst>& list) {
    list.clear();
    PyCollect(HKEY_CURRENT_USER, L"Software\\Python\\PythonCore", list, 0);
    PyCollect(HKEY_LOCAL_MACHINE, L"Software\\Python\\PythonCore", list, KEY_WOW64_64KEY);
    PyCollect(HKEY_LOCAL_MACHINE, L"Software\\WOW6432Node\\Python\\PythonCore", list, KEY_WOW64_64KEY);
    std::sort(list.begin(), list.end(), [](const PyVerInst& a, const PyVerInst& b) {
        return VersionGreater(a.ver, b.ver);
    });
    PyFindUninstall(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall", list, 0);
    PyFindUninstall(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall", list, KEY_WOW64_64KEY);
    PyFindUninstall(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall", list, KEY_WOW64_32KEY);
    PyFindUninstall(HKEY_LOCAL_MACHINE, L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall", list, KEY_WOW64_64KEY);
}

// 把“除了最新两个之外”的 Python 卸载掉。ask=true 时先让用户确认。
static void PyTrimOld(HWND owner, bool ask) {
    std::vector<PyVerInst> list;
    PyScanInstalls(list);
    if (list.size() <= 2) {
        if (ask)
        {
            std::wstring m = L"当前只检测到 " + std::to_wstring(list.size()) +
                             L" 个 Python，已经不超过两个，不需要清理。";
            MessageBoxW(owner, m.c_str(), L"Python 版本", MB_ICONINFORMATION);
        }
        return;
    }

    std::wstring msg = L"检测到 " + std::to_wstring(list.size()) + L" 个 Python：\n";
    int del = 0;
    for (size_t i = 0; i < list.size() && i < 12; i++) {
        msg += L"  " + std::to_wstring(i + 1) + L". " + list[i].ver + L"   " + list[i].dir + L"\n";
        if (i >= 2) del++;
    }
    if (list.size() > 12) msg += L"  ...\n";
    msg += L"\n规则：只保留最新的两个，旧的自动清掉。\n";
    msg += del > 4 ? L"\n（一次最多卸载 4 个，剩下的下次再清）\n" : L"\n";
    msg += L"现在卸载较旧的 " + std::to_wstring(del > 4 ? 4 : del) + L" 个吗？\n（只删 Python 本体，不动你的 .py 文件和装过的库目录上的其它文件）";

    if (ask) {
        int r = MessageBoxW(owner, msg.c_str(), L"Python 版本管理", MB_YESNO | MB_ICONQUESTION);
        if (r != IDYES) return;
    }

    g_taskCmdCount = 0;
    for (size_t i = 2; i < list.size() && g_taskCmdCount < 4; i++) {
        if (list[i].uninstCmd.empty()) continue;
        g_taskCmds[g_taskCmdCount++] = list[i].uninstCmd;
    }
    if (g_taskCmdCount == 0) {
        MessageBoxW(owner, L"这几个旧版本没找到卸载入口，可能被手动删过目录。\n可以直接删掉对应文件夹，或到“设置 → 应用”里卸载。",
                    L"无法自动卸载", MB_ICONWARNING);
        return;
    }
    g_taskCwd.clear();
    g_taskReloadPython = true;
    TaskLaunch(owner, L"清理旧版 Python", L"正在卸载超出两个的旧版 Python，完成后会重新检测。");
}

static void StartPackTask() {
    if (g_curDoc < 0 || g_curDoc >= (int)g_docs.size()) return;
    if (g_docs[g_curDoc].path.empty()) {
        if (!SaveDoc(g_curDoc, true)) return;
    }
    if (g_pythonPath.empty()) DetectPython(false);
    if (g_pythonPath.empty()) { OfferInstallPython(g_hMain); return; }

    std::wstring script = g_docs[g_curDoc].path;
    std::wstring dir = DirNameOf(script);
    std::wstring name = g_docs[g_curDoc].name;
    size_t dot = name.find_last_of(L'.');
    std::wstring base = (dot == std::wstring::npos) ? name : name.substr(0, dot);
    std::wstring distDir = dir + L"\\" + base + L"_打包";
    std::wstring workDir = dir + L"\\" + base + L"_打包\\_build";

    bool hasPi = HasPyInstaller();
    if (!hasPi) {
        int r = MessageBoxW(g_hMain,
            L"打包需要 PyInstaller 库，当前没检测到。\n\n现在自动安装（pip install pyinstaller）吗？\n\n点“否”＝不装，打包功能暂时不可用。",
            L"缺少 PyInstaller", MB_YESNO | MB_ICONQUESTION);
        if (r != IDYES) {
            std::wstring msg = L"打包功能不可用：缺少 PyInstaller 库。\n\n手动安装命令（复制到命令行执行）：\n\""
                               + g_pythonPath + L"\" -m pip install pyinstaller";
            MessageBoxW(g_hMain, msg.c_str(), L"无法打包", MB_ICONWARNING);
            AppendOutput(L"[打包] 缺少 PyInstaller，打包不可用。手动安装：\"" + g_pythonPath + L"\" -m pip install pyinstaller\n");
            return;
        }
    }

    std::wstring src;
    if (g_curDoc >= 0 && g_curDoc < (int)g_docs.size()) src = g_docs[g_curDoc].text;
    bool gui = ScriptNeedsGui(src);

    g_taskCmdCount = 0;
    if (!hasPi)
        g_taskCmds[g_taskCmdCount++] = L"\"" + g_pythonPath + L"\" -m pip install --upgrade pyinstaller";
    // 单文件 EXE（内部自带 python 运行库/DLL）；脚本里有 tkinter/pygame 之类界面库才隐藏控制台
    g_taskCmds[g_taskCmdCount++] =
        L"\"" + g_pythonPath + L"\" -m PyInstaller --noconfirm --onefile " + (gui ? L"--windowed " : L"") +
        L"--distpath \"" + distDir + L"\" --workpath \"" + workDir + L"\" --specpath \"" + workDir +
        L"\" \"" + script + L"\"";
    AppendOutput(gui ? L"[打包] 检测到界面库 → 生成不带控制台的单文件 EXE\n"
                     : L"[打包] 纯脚本 → 保留控制台的单文件 EXE\n");
    g_taskCwd = dir;
    g_taskReloadPython = false;
    TaskLaunch(g_hMain, L"打包为 EXE", L"正在打包 “" + name + L"” → 输出目录：" + distDir);
}

// ================= 代码补全（手动选择） =================
// 规则：只有用户自己点某一行 / 回车选定，才会插进编辑区；
//       片段是完整可运行的 Python，名字只在光标左边有标识符时才替换那个词。
struct CmpItem { const wchar_t* label; const wchar_t* text; };

static const CmpItem kCmpSnips[] = {
    { L"print 输出",        L"print(\"你好\")" },
    { L"input 输入",        L"name = input(\"请输入：\")" },
    { L"for 循环",          L"for i in range(10):\n    print(i)" },
    { L"while 循环",        L"while True:\n    print(\"循环一次\")\n    break" },
    { L"if 判断",           L"if x > 0:\n    print(\"正数\")\nelse:\n    print(\"不是正数\")" },
    { L"定义函数",          L"def greet(name):\n    return \"你好，\" + name" },
    { L"try 异常处理",      L"try:\n    pass\nexcept Exception as e:\n    print(\"出错：\", e)" },
    { L"列表 list",         L"nums = [1, 2, 3]\nprint(nums)" },
    { L"字典 dict",         L"info = {\"名字\": \"小明\", \"年龄\": 12}\nprint(info[\"名字\"])" },
    { L"类 class",          L"class Dog:\n    def __init__(self, name):\n        self.name = name\n\n    def bark(self):\n        print(self.name + \"：汪汪\")" },
    { L"读文件",            L"with open(\"test.txt\", \"r\", encoding=\"utf-8\") as f:\n    print(f.read())" },
    { L"写文件",            L"with open(\"test.txt\", \"w\", encoding=\"utf-8\") as f:\n    f.write(\"你好\")" },
    { L"随机数 random",     L"import random\nprint(random.randint(1, 10))" },
    { L"当前时间",          L"from datetime import datetime\nprint(datetime.now())" },
    { L"tkinter 窗口",      L"import tkinter as tk\nroot = tk.Tk()\nroot.title(\"小窗口\")\nroot.geometry(\"400x300\")\nroot.mainloop()" },
};
static const wchar_t* kCmpNames[] = {
    L"print", L"input", L"len", L"range", L"str", L"int", L"float", L"bool",
    L"list", L"dict", L"set", L"tuple", L"sum", L"min", L"max", L"abs",
    L"sorted", L"enumerate", L"zip", L"open", L"isinstance", L"type",
    L"random", L"math", L"time", L"os", L"sys", L"json", L"datetime", L"tkinter",
};
static bool IsWordChar(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
           (c >= L'0' && c <= L'9') || c == L'_';
}

// 过滤状态：面板打开后，打什么字就筛什么，回车/点击才插入
static std::wstring g_cmpFilter;
static int g_cmpList[64];
static int g_cmpSel = 0;
// g_cmpUserNav 定义在文件前部：只有用户按过 ↑/↓ 才让回车/Tab 插入

static int CmpRawCount() {
    return g_cmpTab == 0 ? (int)(sizeof(kCmpSnips) / sizeof(kCmpSnips[0]))
                         : (int)(sizeof(kCmpNames) / sizeof(kCmpNames[0]));
}
static const wchar_t* CmpRawLabel(int i) {
    return g_cmpTab == 0 ? kCmpSnips[i].label : kCmpNames[i];
}
static const wchar_t* CmpRawText(int i) {
    return g_cmpTab == 0 ? kCmpSnips[i].text : kCmpNames[i];
}

// 取光标左边正在打的词（英文标识符 / 汉字串，遇空白和标点就停）
static std::wstring CmpWordBeforeCaret() {
    if (!g_hEdit) return std::wstring();
    std::wstring all = GetEditText();
    CHARRANGE cr;
    SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    int caret = (int)cr.cpMin;
    if (caret > (int)all.size()) caret = (int)all.size();
    int from = caret;
    while (from > 0 && caret - from < 24) {
        wchar_t c = all[from - 1];
        if (c == L' ' || c == L'\t' || c == L'\r' || c == L'\n') break;
        if (c < 0x4E00 && !IsWordChar(c)) break;      // 标点/符号直接停
        from--;
    }
    std::wstring w = all.substr((size_t)from, (size_t)(caret - from));
    return w;
}

static void CmpBuildList() {
    std::wstring f = g_cmpFilter;
    for (size_t i = 0; i < f.size(); i++) f[i] = towlower(f[i]);
    g_cmpCount = 0;
    for (int i = 0; i < CmpRawCount() && g_cmpCount < 64; i++) {
        std::wstring hay = CmpRawLabel(i);
        hay += L" ";
        hay += CmpRawText(i);
        for (size_t k = 0; k < hay.size(); k++) hay[k] = towlower(hay[k]);
        if (f.empty() || hay.find(f) != std::wstring::npos)
            g_cmpList[g_cmpCount++] = i;
    }
    if (g_cmpCount == 0) {                 // 没匹配就当没过滤，别留个空面板
        for (int i = 0; i < CmpRawCount() && g_cmpCount < 64; i++) g_cmpList[g_cmpCount++] = i;
    }
    if (g_cmpSel >= g_cmpCount) g_cmpSel = g_cmpCount - 1;
    if (g_cmpSel < 0) g_cmpSel = 0;
    if (g_cmpScroll < 0) g_cmpScroll = 0;
}

static int CmpRowH();
static int CmpListTop();
static int CmpVisRowsAll(HWND h) {
    RECT rc; GetClientRect(h, &rc);
    int vis = (rc.bottom - CmpListTop() - S(8)) / CmpRowH();
    return vis < 1 ? 1 : vis;
}

// 输入框里打了字 / 删了字，面板跟着重新筛一遍
static void CmpRefresh() {
    if (!g_cmpOpen) return;
    g_cmpFilter = CmpWordBeforeCaret();
    CmpBuildList();
    int vis = g_hCmp ? CmpVisRowsAll(g_hCmp) : 6;
    if (g_cmpSel < g_cmpScroll) g_cmpScroll = g_cmpSel;
    if (g_cmpSel >= g_cmpScroll + vis) g_cmpScroll = g_cmpSel - vis + 1;
    if (g_hCmp) {
        CmpReposition();
        InvalidateRect(g_hCmp, NULL, FALSE);
    }
}

// 把一段文本插到光标处；replaceWord=true 时替换光标左边那个标识符
static void CmpInsertText(const wchar_t* raw, bool replaceWord) {
    if (!g_hEdit || !raw) return;
    SetFocus(g_hEdit);
    std::wstring all = GetEditText();
    CHARRANGE cr;
    SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    int caret = (int)cr.cpMin;
    if (caret < 0) caret = 0;
    if (caret > (int)all.size()) caret = (int)all.size();

    int lineStart = caret;
    while (lineStart > 0 && all[lineStart - 1] != L'\n') lineStart--;
    std::wstring indent;
    for (int i = lineStart; i < caret; i++) {
        if (all[i] == L' ' || all[i] == L'\t') indent += all[i];
        else break;
    }

    int from = caret, to = (int)cr.cpMax;
    bool hasSel = (to > caret);
    if (replaceWord && !hasSel) {
        from = caret;
        while (from > lineStart && IsWordChar(all[from - 1])) from--;
    }
    if (hasSel && replaceWord) from = caret;

    std::wstring out;
    size_t pos = 0, len = wcslen(raw);
    bool firstLine = true;
    while (pos <= len) {
        size_t nl = std::wstring(raw).find(L'\n', pos);
        std::wstring line = (nl == std::wstring::npos)
                                ? std::wstring(raw).substr(pos)
                                : std::wstring(raw).substr(pos, nl - pos);
        if (!firstLine) out += L"\r\n" + indent;
        out += line;
        if (nl == std::wstring::npos) break;
        pos = nl + 1;
        firstLine = false;
    }

    if (!replaceWord && !hasSel && from > 0) {
        wchar_t prev = all[from - 1];
        if (IsWordChar(prev) || prev == L'.' || prev == L'"' || prev == L'\'') {
            out = L"\r\n" + indent + out;
        }
    }

    SendMessageW(g_hEdit, EM_SETSEL, (WPARAM)from, (LPARAM)(hasSel ? to : caret));
    SendMessageW(g_hEdit, EM_REPLACESEL, TRUE, (LPARAM)out.c_str());

    Highlight();
    UpdateStatus();
    SetFocus(g_hEdit);
    InvalidateRect(g_hEdit, NULL, TRUE);
}

static void CmpInsertSelected() {
    if (g_cmpCount <= 0 || g_cmpSel < 0 || g_cmpSel >= g_cmpCount) return;
    int idx = g_cmpList[g_cmpSel];
    CmpInsertText(CmpRawText(idx), g_cmpTab == 1);
}

static void CmpMoveSel(int delta) {
    g_cmpUserNav = true;
    if (!g_cmpOpen || g_cmpCount <= 0) return;
    g_cmpSel += delta;
    if (g_cmpSel < 0) g_cmpSel = 0;
    if (g_cmpSel > g_cmpCount - 1) g_cmpSel = g_cmpCount - 1;
    int vis = g_hCmp ? CmpVisRowsAll(g_hCmp) : 6;
    if (g_cmpSel < g_cmpScroll) g_cmpScroll = g_cmpSel;
    if (g_cmpSel >= g_cmpScroll + vis) g_cmpScroll = g_cmpSel - vis + 1;
    if (g_hCmp) InvalidateRect(g_hCmp, NULL, FALSE);
}

static void CmpSetOpen(bool open) {
    g_cmpOpen = open;
    if (open) {
        g_cmpTab = 0; g_cmpScroll = 0; g_cmpHot = -1; g_cmpSel = 0;
        g_cmpUserNav = false;
        g_cmpFilter = CmpWordBeforeCaret();
        CmpBuildList();
    }
    LayoutAll();
    if (g_hCmp && open) {
        CmpReposition();
        SetWindowPos(g_hCmp, HWND_TOP, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        InvalidateRect(g_hCmp, NULL, TRUE);
    }
}

static RECT CmpTabRc(int W) {
    RECT r = { S(10), S(34), W - S(10), S(34) + S(26) };
    return r;
}
static int CmpRowH() { return S(26); }
static int CmpListTop() { return S(34) + S(26) + S(6); }

// 面板贴在光标下面弹出来（下面放不下就翻到上面），像个正常的补全浮层
static void CmpReposition() {
    if (!g_cmpOpen || !g_hCmp || !g_hEdit || !g_hMain) return;
    CHARRANGE cr;
    cr.cpMin = 0;
    cr.cpMax = 0;
    SendMessageW(g_hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    POINTL ptl;
    ZeroMemory(&ptl, sizeof(ptl));
    LRESULT r = SendMessageW(g_hEdit, EM_POSFROMCHAR, (WPARAM)&ptl, (LPARAM)cr.cpMin);
    if ((LONG)r == -1) { ptl.x = S(60); ptl.y = S(20); }
    POINT pt;
    pt.x = ptl.x;
    pt.y = ptl.y;
    ClientToScreen(g_hEdit, &pt);
    ScreenToClient(g_hMain, &pt);

    int rows = g_cmpCount > 0 ? g_cmpCount : 1;
    if (rows > 8) rows = 8;
    int w = S(262);
    int h = CmpListTop() + rows * CmpRowH() + S(30);

    RECT mr;
    GetClientRect(g_hMain, &mr);
    int x = pt.x;
    if (x + w > mr.right - S(8)) x = mr.right - S(8) - w;
    if (x < S(8)) x = S(8);
    int y = pt.y + CmpRowH();                 // 光标所在行的下一行
    if (y + h > mr.bottom - S(8)) {
        y = pt.y - h;                          // 下面放不下就往上弹
        if (y < S(8)) y = S(8);
    }
    MoveWindow(g_hCmp, x, y, w, h, TRUE);
}

static void CmpPaint(HWND h, HDC dc) {
    RECT rc;
    GetClientRect(h, &rc);
    int W = rc.right, H = rc.bottom;

    HBRUSH b = CreateSolidBrush(C_PANEL);
    FillRect(dc, &rc, b);
    DeleteObject(b);
    HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, 0, 0, NULL); LineTo(dc, 0, H);
    SelectObject(dc, op);
    DeleteObject(pen);

    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, g_fontUI ? g_fontUI : GetStockObject(DEFAULT_GUI_FONT));

    SetTextColor(dc, C_TEXT);
    RECT tr = { S(10), S(7), W - S(10), S(7) + S(24) };
    std::wstring title = L"代码补全 · 手动选择";
    if (!g_cmpFilter.empty() && g_cmpFilter.size() <= 12) title += L"：" + g_cmpFilter;
    DrawTextW(dc, title.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    int half = (W - S(20)) / 2;
    const wchar_t* tabs[2] = { L"代码片段", L"名字" };
    for (int i = 0; i < 2; i++) {
        RECT r = { S(10) + i * half, S(34), S(10) + (i + 1) * half, S(34) + S(26) };
        bool cur = (g_cmpTab == i);
        HBRUSH bb = CreateSolidBrush(cur ? C_ACCENT : C_PANEL_HI);
        FillRect(dc, &r, bb);
        DeleteObject(bb);
        SetTextColor(dc, cur ? RGB(255, 255, 255) : C_TEXT);
        DrawTextW(dc, tabs[i], -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    int rowH = CmpRowH();
    int top = CmpListTop();
    int vis = CmpVisRowsAll(h);
    if (g_cmpScroll > g_cmpCount - vis) g_cmpScroll = g_cmpCount - vis;
    if (g_cmpScroll < 0) g_cmpScroll = 0;

    SelectObject(dc, g_fontUI ? g_fontUI : GetStockObject(DEFAULT_GUI_FONT));
    for (int i = 0; i < vis; i++) {
        int vi = g_cmpScroll + i;
        if (vi >= g_cmpCount) break;
        RECT r = { 0, top + i * rowH, W, top + (i + 1) * rowH };
        bool isSel = (vi == g_cmpSel);
        if (isSel || vi == g_cmpHot) {
            HBRUSH hb = CreateSolidBrush(isSel ? C_ACCENT : C_PANEL_HI);
            FillRect(dc, &r, hb);
            DeleteObject(hb);
        }
        SetTextColor(dc, isSel ? RGB(255, 255, 255)
                               : (g_cmpTab == 0 ? C_TEXT : RGB(86, 182, 194)));
        std::wstring t = CmpRawLabel(g_cmpList[vi]);
        RECT rr = r; rr.left += S(10); rr.right -= S(8);
        DrawTextW(dc, t.c_str(), -1, &rr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    if (g_cmpCount == 0) {
        SetTextColor(dc, C_DIM);
        RECT rr = { S(10), top, W - S(8), top + rowH };
        DrawTextW(dc, L"没有匹配", -1, &rr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    SetTextColor(dc, C_DIM);
    SelectObject(dc, g_fontUI ? g_fontUI : GetStockObject(DEFAULT_GUI_FONT));
    RECT br = { S(10), H - S(26), W - S(6), H - S(4) };
    DrawTextW(dc, L"Tab 下一个 · ↑↓/滚轮 选 · 回车插入 · Esc 关", -1, &br,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    SelectObject(dc, of);
}

static int CmpHitRow(int x, int y) {
    RECT rc;
    GetClientRect(g_hCmp, &rc);
    int W = rc.right;
    int half = (W - S(20)) / 2;
    RECT tr = CmpTabRc(W);
    if (y >= tr.top && y < tr.bottom && x >= S(10) && x < S(10) + half * 2) {
        return x < S(10) + half ? -1 : -2;
    }
    int top = CmpListTop(), rowH = CmpRowH();
    if (y < top) return -99;
    int vi = g_cmpScroll + (y - top) / rowH;
    if (vi < 0 || vi >= g_cmpCount) return -99;
    return vi;
}

static LRESULT CALLBACK CmpProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        CmpPaint(hWnd, dc);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int vi = CmpHitRow(((int)(short)LOWORD(lParam)), ((int)(short)HIWORD(lParam)));
        int nh = (vi >= 0 ? vi : -1);
        if (nh != g_cmpHot) {
            g_cmpHot = nh;
            // 鼠标划到哪一行就选中哪一行，跟键盘的 ↑↓ 是同一套选中状态
            if (nh >= 0) { g_cmpSel = nh; g_cmpUserNav = true; }
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int vi = CmpHitRow(((int)(short)LOWORD(lParam)), ((int)(short)HIWORD(lParam)));
        if (vi == -1 && g_cmpTab != 0) { g_cmpTab = 0; g_cmpScroll = 0; g_cmpSel = 0; CmpBuildList(); InvalidateRect(hWnd, NULL, TRUE); }
        else if (vi == -2 && g_cmpTab != 1) { g_cmpTab = 1; g_cmpScroll = 0; g_cmpSel = 0; CmpBuildList(); InvalidateRect(hWnd, NULL, TRUE); }
        else if (vi >= 0) {
            g_cmpSel = vi;
            CmpInsertSelected();
            CmpSetOpen(false);
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int delta = ((short)HIWORD(wParam));
        if (g_cmpCount > 0) {
            // 滚轮一格走一行，选中项跟着滚（像下拉框那样滚动即选）
            g_cmpSel += (delta > 0 ? -1 : 1);
            if (g_cmpSel < 0) g_cmpSel = 0;
            if (g_cmpSel > g_cmpCount - 1) g_cmpSel = g_cmpCount - 1;
            g_cmpUserNav = true;
            int vis = CmpVisRowsAll(hWnd);
            if (g_cmpSel < g_cmpScroll) g_cmpScroll = g_cmpSel;
            if (g_cmpSel >= g_cmpScroll + vis) g_cmpScroll = g_cmpSel - vis + 1;
            if (g_cmpScroll < 0) g_cmpScroll = 0;
            g_cmpHot = -1;
        }
        InvalidateRect(hWnd, NULL, FALSE);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void CreateControls(HWND hWnd) {
    static const wchar_t* btnText[9] = {L"打开", L"保存", L"运行", L"清空输出", L"打包", L"切换回编辑", L"补全", L"复制日志", L"复制错误日志"};
    static const int btnId[9] = {ID_BTN_OPEN, ID_BTN_SAVE, ID_BTN_RUN, ID_BTN_CLEAR, ID_BTN_PACK, ID_BTN_TOEDIT, ID_BTN_CMP, ID_BTN_COPYLOG, ID_BTN_COPYERR};

    for (int i = 0; i < 9; i++) {
        g_hBtns[i] = CreateWindowExW(0, L"BUTTON", btnText[i],
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 0, 10, 10, hWnd, (HMENU)(INT_PTR)btnId[i], g_hInst, NULL);
        SendMessageW(g_hBtns[i], WM_SETFONT, (WPARAM)g_fontUI, TRUE);
        SetWindowSubclass(g_hBtns[i], BtnSubProc, (UINT_PTR)i, 0);
    }
    g_hBtns[9] = CreateWindowExW(0, L"BUTTON", L"字节码工坊",
        WS_CHILD | BS_OWNERDRAW, 0, 0, 10, 10, hWnd, (HMENU)(INT_PTR)ID_BTN_PYBC, g_hInst, NULL);
    SendMessageW(g_hBtns[9], WM_SETFONT, (WPARAM)g_fontUI, TRUE);
    SetWindowSubclass(g_hBtns[9], BtnSubProc, 9, 0);

    g_hTabs = CreateWindowExW(0, L"PyTabs", L"", WS_CHILD | WS_VISIBLE,
                              0, 0, 10, 10, hWnd, (HMENU)ID_TABS, g_hInst, NULL);

    g_hGutter = CreateWindowExW(0, L"PyGutter", L"", WS_CHILD | WS_VISIBLE,
                                0, 0, 10, 10, hWnd, (HMENU)ID_GUTTER, g_hInst, NULL);

    g_hEdit = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_NOHIDESEL | ES_AUTOVSCROLL,
        0, 0, 10, 10, hWnd, (HMENU)ID_EDIT, g_hInst, NULL);
    SendMessageW(g_hEdit, WM_SETFONT, (WPARAM)g_fontEditor, TRUE);
    // 关掉 RichEdit 的自动换行：行号按逻辑行绘制，换行会让行号和代码错位，也会让纵向滚动到不了真正的第一行
    SendMessageW(g_hEdit, EM_SETTARGETDEVICE, 0, 0);
    ApplyEditTheme(g_hEdit, false);
    SendMessageW(g_hEdit, EM_SETUNDOLIMIT, 200, 0);
    g_oldEditProc = (WNDPROC)SetWindowLongPtrW(g_hEdit, GWLP_WNDPROC, (LONG_PTR)EditSubProc);

    // 代码补全面板（默认隐藏，点“补全”或 Ctrl+空格 才出来）
    g_hCmp = CreateWindowExW(0, L"PyCmp", L"", WS_CHILD | WS_CLIPSIBLINGS,
                             0, 0, 10, 10, hWnd, (HMENU)ID_CMPPANEL, g_hInst, NULL);
    if (g_hCmp) ShowWindow(g_hCmp, SW_HIDE);

    g_hSplit = CreateWindowExW(0, L"PySplit", L"", WS_CHILD | WS_VISIBLE,
                               0, 0, 10, 10, hWnd, (HMENU)ID_SPLIT, g_hInst, NULL);

    g_hOut = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY,
        0, 0, 10, 10, hWnd, (HMENU)ID_OUT, g_hInst, NULL);
    if (!g_fontOut) g_fontOut = MakeFont(g_fontPt, FW_NORMAL, L"Consolas");
    SendMessageW(g_hOut, WM_SETFONT, (WPARAM)(g_fontOut ? g_fontOut : g_fontUI), TRUE);
    ApplyEditTheme(g_hOut, true);
    g_oldOutProc = (WNDPROC)SetWindowLongPtrW(g_hOut, GWLP_WNDPROC, (LONG_PTR)OutSubProc);

    g_hInput = CreateWindowExW(0, L"EDIT", L"",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_BORDER,
        0, 0, 10, 10, hWnd, (HMENU)ID_INPUT, g_hInst, NULL);
    SendMessageW(g_hInput, WM_SETFONT, (WPARAM)g_fontUI, TRUE);
    SendMessageW(g_hInput, EM_SETCUEBANNER, TRUE,
                 (LPARAM)L"程序运行时，在这里输入内容后按回车发送给脚本");
    SetWindowSubclass(g_hInput, InputSubProc, (UINT_PTR)3, 0);
    EnableWindow(g_hInput, FALSE);

    g_hStatus = CreateWindowExW(0, L"STATIC", L"正在检测 Python...",
        WS_CHILD | WS_VISIBLE | SS_LEFT | SS_CENTERIMAGE,
        0, 0, 10, 10, hWnd, (HMENU)ID_STATUS, g_hInst, NULL);
    SendMessageW(g_hStatus, WM_SETFONT, (WPARAM)g_fontUI, TRUE);

    // 右上角页面导航
    {
        static const wchar_t* navText[4] = {L"编辑器", L"库", L"设置", L"代码块"};
        static const int navId[4] = {ID_NAV_EDIT, ID_NAV_LIB, ID_NAV_SET, ID_NAV_BLOCKS};
        bool withBlocks = BlocksCompEnabled();
        BlocksEnsureWnd(hWnd);
        for (int i = 0; i < (withBlocks ? 4 : 3); i++) {
            g_hNav[i] = CreateWindowExW(0, L"BUTTON", navText[i],
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                0, 0, 10, 10, hWnd, (HMENU)(INT_PTR)navId[i], g_hInst, NULL);
            SendMessageW(g_hNav[i], WM_SETFONT,
                         (WPARAM)(g_fontNav ? g_fontNav : g_fontUI), TRUE);
            SetWindowSubclass(g_hNav[i], BtnSubProc, (UINT_PTR)(100 + i), 0);
        }
    }

    CreatePages(hWnd);
    SetTimer(hWnd, IDT_COMPWATCH, 2500, NULL);

    DragAcceptFiles(hWnd, TRUE);
}

// ---------------- 入口 ----------------
// ---------------- 启动时的“正在加载”提示窗 ----------------
static HWND g_hSplash = NULL;
static int g_splashStep = 0;
static HFONT g_fontSpTitle = NULL;
static HFONT g_fontSpSub = NULL;

static void PumpUI() {
    MSG m;
    while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
}

static LRESULT CALLBACK SplashProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        SetTimer(hWnd, 11, 80, NULL);
        return 0;
    case WM_TIMER:
        if (wParam == 11) {
            g_splashStep = (g_splashStep + 1) % 8;
            InvalidateRect(hWnd, NULL, FALSE);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        HBRUSH bg = CreateSolidBrush(C_BG);
        FillRect(dc, &rc, bg);
        DeleteObject(bg);
        HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
        HGDIOBJ op = SelectObject(dc, pen);
        HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, rc.left, rc.top, rc.right - 1, rc.bottom - 1, S(12), S(12));
        SelectObject(dc, op);
        SelectObject(dc, ob);
        DeleteObject(pen);

        if (g_hIconBig) DrawIconEx(dc, S(24), S(34), g_hIconBig, S(56), S(56), 0, NULL, DI_NORMAL);

        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, C_TEXT);
        HGDIOBJ of = SelectObject(dc, g_fontSpTitle);
        RECT tr = { S(96), S(30), rc.right - S(20), S(70) };
        DrawTextW(dc, L"Python 编辑器", -1, &tr, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        SelectObject(dc, g_fontSpSub);
        SetTextColor(dc, C_DIM);
        RECT sr = { S(96), S(68), rc.right - S(20), S(98) };
        std::wstring subText = APP_VERSION_LABEL;
        subText += L"   正在加载…";
        DrawTextW(dc, subText.c_str(), -1, &sr, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        SetTextColor(dc, C_TEXT);
        RECT hr = { S(24), S(104), rc.right - S(20), S(130) };
        DrawTextW(dc, L"正在初始化界面，请稍候", -1, &hr, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

        // 右下角转圈：8 个点，亮度由亮到暗
        int cx = rc.right - S(40), cy = rc.bottom - S(34), r = S(16), d = S(6);
        for (int i = 0; i < 8; i++) {
            int idx = (i + g_splashStep) % 8;
            int shade = 235 - idx * 22;
            if (shade < 70) shade = 70;
            COLORREF ab = C_ACCENT;
            COLORREF c = RGB(GetRValue(ab) * shade / 255,
                             GetGValue(ab) * shade / 255,
                             GetBValue(ab) * shade / 255);
            HBRUSH b = CreateSolidBrush(c);
            HGDIOBJ ob2 = SelectObject(dc, b);
            double ang = i * 3.14159265 / 4.0;
            int px = cx + (int)(r * std::cos(ang)) - d / 2;
            int py = cy + (int)(r * std::sin(ang)) - d / 2;
            Ellipse(dc, px, py, px + d, py + d);
            SelectObject(dc, ob2);
            DeleteObject(b);
        }
        SelectObject(dc, of);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

// 从命令行里取第一个文件参数（跳过 --shot 及其参数）
static std::wstring FirstPathArgFromCmdLine(bool& hasShot) {
    hasShot = false;
    std::wstring res;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return res;
    for (int i = 1; i < argc; i++) {
        if (_wcsicmp(argv[i], L"--shot") == 0) { hasShot = true; i++; continue; }
        if (argv[i][0] == L'-') continue;
        if (res.empty()) res = argv[i];
    }
    LocalFree(argv);
    return res;
}

// ---------------- 更新公告（每装一次只弹一次） ----------------
static std::wstring AnnounceFlagPath() {
    PWSTR lad = NULL;
    SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, NULL, &lad);
    std::wstring dir = std::wstring(lad ? lad : L"") + L"\\PyEditor";
    if (lad) CoTaskMemFree(lad);
    SHCreateDirectoryExW(NULL, dir.c_str(), NULL);
    return dir + L"\\announce.flag";
}

// ───────────────────────── 公告正文（Markdown） ─────────────────────────
// 正文不再是写死的几行：程序去 Gitee 上拉一个 Markdown 文件回来显示，
// 以后要加内容只改那个文件，不用重新编译。拉不到就显示本地缓存 / 内置兜底。

struct AnnLine { std::wstring text; int kind; };   // 0正文 1大标题 2小标题 3列表 4空行

static std::wstring AnnCachePath() {
    std::wstring f = AnnounceFlagPath();
    size_t p = f.find_last_of(L"\\");
    return (p == std::wstring::npos ? f : f.substr(0, p)) + L"\\announce.md";
}

// 去掉 Markdown 的行内标记，只留能直接画的字
static void AnnStripInline(std::wstring& s) {
    std::wstring o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        wchar_t c = s[i];
        if (c == L'*' || c == L'`' || c == L'~') continue;   // **粗体** / `代码` / ~~删除~~
        if (c == L'_' && i + 1 < s.size() && s[i + 1] == L'_') { i++; continue; }
        if (c == L'[') {                                     // [文字](链接) → 文字
            size_t rb = s.find(L']', i);
            size_t lp = (rb == std::wstring::npos) ? rb : s.find(L'(', rb);
            if (rb != std::wstring::npos && lp != std::wstring::npos) {
                o.append(s, i + 1, rb - i - 1);
                size_t rp = s.find(L')', lp);
                i = (rp == std::wstring::npos) ? rb : rp;
                continue;
            }
        }
        o.push_back(c);
    }
    s.swap(o);
}

static std::vector<AnnLine> ParseAnnMarkdown(const std::wstring& md) {
    std::vector<AnnLine> out;
    std::wstring cur;
    bool inCode = false;
    for (size_t i = 0; i <= md.size(); i++) {
        if (i == md.size() || md[i] == L'\n') {
            if (!cur.empty() && cur.back() == L'\r') cur.pop_back();
            std::wstring line = cur;
            cur.clear();

            // 去掉行首缩进
            size_t b = 0;
            while (b < line.size() && (line[b] == L' ' || line[b] == L'\t')) b++;
            line = line.substr(b);

            if (line.size() >= 3 && line.compare(0, 3, L"```") == 0) { inCode = !inCode; continue; }
            if (line.empty()) { out.push_back({L"", 4}); continue; }
            if (line == L"---" || line == L"***") { out.push_back({L"", 4}); continue; }
            if (inCode) { AnnStripInline(line); out.push_back({line, 0}); continue; }

            AnnLine ln{L"", 0};
            if (line.size() > 2 && line[0] == L'#' && line[1] == L'#') {
                size_t k = 2;
                while (k < line.size() && line[k] == L'#') k++;
                std::wstring t = line.substr(k);
                while (!t.empty() && t[0] == L' ') t = t.substr(1);
                AnnStripInline(t);
                ln.text = t;
                ln.kind = 2;                       // ## 版本小节
            } else if (line[0] == L'#') {
                std::wstring t = line.substr(1);
                while (!t.empty() && t[0] == L' ') t = t.substr(1);
                AnnStripInline(t);
                ln.text = t;
                ln.kind = 1;
            } else if (line.size() > 1 && (line[0] == L'-' || line[0] == L'*' || line[0] == L'+') &&
                       (line[1] == L' ' || line[1] == L'\t')) {
                std::wstring t = line.substr(2);
                AnnStripInline(t);
                ln.text = std::wstring(L"\u2022 ") + t;
                ln.kind = 3;
            } else if (line[0] == L'>') {
                std::wstring t = line.substr(1);
                while (!t.empty() && t[0] == L' ') t = t.substr(1);
                AnnStripInline(t);
                ln.text = t;
                ln.kind = 0;
            } else {
                AnnStripInline(line);
                ln.text = line;
                ln.kind = 0;
            }
            if (!ln.text.empty() || ln.kind != 0) out.push_back(ln);
            continue;
        }
        cur.push_back(md[i]);
    }
    // 头尾多余空行去掉
    while (!out.empty() && out.back().kind == 4) out.pop_back();
    while (!out.empty() && out.front().kind == 4) out.erase(out.begin());
    return out;
}

static std::wstring DefaultAnnounceText() {
    std::wstring t = L"## v" APP_VERSION L"\n";
    t += L"- 已修复部分已知问题；新增报错代码行红色标记、行下直接显示错误行数与错误码。\n";
    return t;
}

// ────────────────── 版本文件 / 自检 / 在线更新 ──────────────────
// version.json：一串看不懂的 Base64，里面只有版本号。安装程序写，主程序读；
// 文件被删了而主程序已经更新过，主程序会自己补一份（版本号=当前程序版本）。

static std::wstring ExeFolder() {
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    std::wstring d = exe;
    size_t p = d.find_last_of(L"\\");
    return (p == std::wstring::npos) ? d : d.substr(0, p);
}

static std::wstring VersionFilePath() { return ExeFolder() + L"\\version.json"; }

static std::string NarrowAscii(const std::wstring& w) {
    std::string s;
    s.reserve(w.size());
    for (size_t i = 0; i < w.size(); i++) s.push_back((char)(w[i] & 0x7F));
    return s;
}

static void WriteVersionFileNow() {
    WriteWholeFile(VersionFilePath(), VerMakeBlob(NarrowAscii(APP_VERSION)));
}

static void EnsureVersionFile() {
    std::string raw;
    if (ReadWholeFile(VersionFilePath(), raw)) {
        std::string ver = VerParseBlob(raw);
        if (ver.empty()) {
            // 内容坏了（被手改 / 被杀毒软件截断）：直接重写一份
            WriteVersionFileNow();
            return;
        }
        std::string cur = NarrowAscii(APP_VERSION);
        if (ver != cur) WriteVersionFileNow();   // 升级之后顺手把版本号改成新的
        return;
    }
    WriteVersionFileNow();                        // 文件不见了：主程序自己补一份
}

static void SelfCheckInstall() {
    // 启动先扫一遍自己有没有缺东西，缺了就明明白白报出来，别等用户点运行时才莫名其妙失败
    const wchar_t* need[] = {
        L"PyEditor.exe", L"PySettings.exe", L"PyLibMgr.exe", L"PyEditLaunch.exe",
        L"python\\python.exe"
    };
    std::wstring dir = ExeFolder();
    std::wstring miss;
    for (int i = 0; i < 5; i++) {
        if (!PathFileExistsW((dir + L"\\" + need[i]).c_str())) miss += std::wstring(L"\u2022 ") + need[i] + L"\n";
    }
    if (miss.empty()) return;
    std::wstring msg = L"安装目录里有文件不见了：\n\n" + miss +
                       L"\n功能可能不完整。重装一次安装包就能补齐（个人文件不会丢）。";
    MessageBoxW(NULL, msg.c_str(), L"文件校验没通过", MB_ICONWARNING);
}

static int VerCmpNum(const std::string& a, const std::string& b) {
    auto splitVer = [](const std::string& s, int num[4], std::string& suf) {
        int k = 0, cur = 0; bool inDig = false;
        size_t i = 0;
        for (; i < s.size(); i++) {
            char c = s[i];
            if (c >= '0' && c <= '9') { cur = cur * 10 + (c - '0'); inDig = true; }
            else if (c == '.' && inDig && k < 3) { num[k++] = cur; cur = 0; inDig = false; }
            else break;
        }
        if (inDig) { if (k < 4) num[k++] = cur; }
        while (k < 4) num[k++] = 0;
        size_t p = i;
        while (p < s.size() && (s[p] == '-' || s[p] == '.' || s[p] == '+' || s[p] == ' ')) p++;
        suf = (p < s.size()) ? s.substr(p) : std::string();
    };
    int an[4], bn[4]; std::string as, bs;
    splitVer(a, an, as); splitVer(b, bn, bs);
    for (int i = 0; i < 4; i++) if (an[i] != bn[i]) return an[i] < bn[i] ? -1 : 1;
    if (as.empty() && bs.empty()) return 0;
    if (as.empty()) return 1;
    if (bs.empty()) return -1;
    auto sufNums = [](const std::string& s) {
        std::vector<int> v; int cur = 0; bool d = false;
        for (size_t i = 0; i <= s.size(); i++) {
            char c = (i < s.size()) ? s[i] : ' ';
            if (c >= '0' && c <= '9') { cur = cur * 10 + (c - '0'); d = true; }
            else if (d) { v.push_back(cur); cur = 0; d = false; }
        }
        return v;
    };
    std::vector<int> x = sufNums(as), y = sufNums(bs);
    size_t n = x.size() < y.size() ? x.size() : y.size();
    for (size_t i = 0; i < n; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    if (x.size() != y.size()) return x.size() < y.size() ? -1 : 1;
    if (as != bs) return as < bs ? -1 : 1;
    return 0;
}

// 仓库里放一个 update.json：{"ver":"1.4.8","setup":"<安装包直链>","page":"https://..."}
// 有新版本就自己下载安装包、静默装回去；没新版本就只提示一句
// 国内直连 raw.githubusercontent 基本超时，这里按顺序试：raw → jsDelivr → gh-proxy
// 顺序按实测排的：国内 raw.githubusercontent 直接 20 秒超时，放第一个等于每次启动都白等；
// jsDelivr 三秒左右就能回，gh-proxy 备用，raw 只留给海外网络兜底。
// 五份更新信息：update.json 明文，update2/update3 是「两段 base64、拼接顺序相反」的加密版，
// 各自配 jsDelivr 与 gh-proxy 两个入口，任一份能解出来就够

// CDN（jsDelivr / raw）会按完整 URL 缓存，purge 经常清不掉老对象，
// 请求时带一个时间戳就能每次都落到新对象上，避免“更新过一次就再也查不到更新”。
static std::wstring BustCache(const std::wstring& u) {
    if (u.find(L"?") != std::wstring::npos) return u;
    return u + L"?t=" + std::to_wstring((long long)time(NULL));
}

static const wchar_t* kUpdateJsonList[] = {
    L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/update2.json",
    L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update3.json",
    L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/update.json",
    L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
    L"https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
};
// 版本小文件：一行版本号（或 off = 暂时不发版）。检查更新先问它，
// 版本没变就不用去拉三份清单，点下去几乎立刻有结果。
static const wchar_t* kLatestList[] = {
    L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/latest.txt",
    L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/latest.txt",
    L"https://raw.githubusercontent.com/1lbh1/python-editor/main/latest.txt",
};
static const wchar_t* kUpdatePage = L"https://github.com/1lbh1/python-editor";

static std::wstring InstDirPath() {
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    std::wstring d = exe;
    size_t p = d.find_last_of(L'\\');
    return (p == std::wstring::npos) ? std::wstring(L".") : d.substr(0, p);
}

// 取值时容忍空格和换行：update.json 在 GitHub 网页上编辑一下就会被自动排成
// `"ver": "1.5.0"`，老写法只认紧凑格式，一格式化就报“更新信息格式不对”。
static std::string JsonField(const std::string& js, const char* key) {
    const std::string k = std::string("\"") + key + "\"";
    size_t p = js.find(k);
    if (p == std::string::npos) return std::string();
    p += k.size();
    auto skipWs = [&](size_t& q) {
        while (q < js.size() && (js[q] == ' ' || js[q] == '\t' || js[q] == '\r' || js[q] == '\n')) q++;
    };
    skipWs(p);
    if (p >= js.size() || js[p] != ':') return std::string();
    p++;
    skipWs(p);
    if (p >= js.size() || js[p] != '"') return std::string();
    p++;
    // 按真转义逐字符取，不能直接 find('"')：note 里一个 \n 或 \" 就会把整段截断
    std::string o;
    while (p < js.size() && js[p] != '"') {
        if (js[p] == '\\' && p + 1 < js.size()) {
            char e = js[p + 1];
            if (e == 'n') o += '\n';
            else if (e == 'r') o += '\r';
            else if (e == 't') o += '\t';
            else if (e == 'u' && p + 5 < js.size()) {
                char hx[5] = { js[p + 2], js[p + 3], js[p + 4], js[p + 5], 0 };
                int cp = (int)strtol(hx, NULL, 16);
                // 基本多文种平面内的转成 UTF-8，超出范围的按 '?' 处理（公告里用不到）
                if (cp < 0x80) o += (char)cp;
                else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
                else { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
                p += 6;
                continue;
            } else o += e;
            p += 2;
        } else o += js[p++];
    }
    return o;
}

// ---- 自动更新：网络丢后台线程，界面的事全回主线程做 ----
// 以前从"取 json"到"弹框 → 下载 → SaveSession → DestroyWindow → ExitProcess"整条链都在工作线程里跑，
// 启动 4 秒后一旦真检测到新版本，就等于在非 UI 线程弹模态框、拆主窗口、杀自己：轻则窗口假死，重则直接崩。
// 现在工作线程只负责 HTTP，拿到文本 PostMessage 回来，判断、弹框、下载、退出都由主线程完成。
static std::wstring UpdStampPath() {
    wchar_t lad[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
    return std::wstring(lad) + L"\\PyEditor\\lastupd.txt";
}

// 后台：只下安装包，下完把路径 PostMessage 回去
// 安装包完整性：清单给了 sha256 就必须对上，和 Updater.exe 里那套逻辑一致
static std::string Sha256HexFile(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return std::string();
    HCRYPTPROV prov = 0;
    HCRYPTHASH hash = 0;
    std::string hex;
    if (CryptAcquireContextW(&prov, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) {
        if (CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hash)) {
            std::vector<BYTE> buf(64 * 1024);
            DWORD rd = 0;
            bool ok = true;
            while (ReadFile(f, buf.data(), (DWORD)buf.size(), &rd, NULL) && rd > 0) {
                if (!CryptHashData(hash, buf.data(), rd, 0)) { ok = false; break; }
            }
            if (ok) {
                BYTE dig[32];
                DWORD dl = sizeof(dig);
                if (CryptGetHashParam(hash, HP_HASHVAL, dig, &dl, 0)) {
                    static const char* hx = "0123456789abcdef";
                    hex.resize(64);
                    for (int i = 0; i < 32; i++) {
                        hex[i * 2] = hx[dig[i] >> 4];
                        hex[i * 2 + 1] = hx[dig[i] & 15];
                    }
                }
            }
            CryptDestroyHash(hash);
        }
        CryptReleaseContext(prov, 0);
    }
    CloseHandle(f);
    return hex;
}

static DWORD WINAPI UpdDownloadProc(LPVOID) {
    std::wstring url(g_updUrl.begin(), g_updUrl.end());
    std::wstring ver(g_updVer.begin(), g_updVer.end());
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dirT = std::wstring(tmp) + L"PyEditUpdate";
    CreateDirectoryW(dirT.c_str(), NULL);
    std::wstring file = dirT + L"\\Setup_" + ver + L".exe";
    DeleteFileW(file.c_str());
    bool ok = SUCCEEDED(URLDownloadToFileW(NULL, url.c_str(), file.c_str(), 0, NULL));
    if (ok) {
        WIN32_FILE_ATTRIBUTE_DATA fa;
        ZeroMemory(&fa, sizeof(fa));
        unsigned long long sz = 0;
        if (GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &fa))
            sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
        if (sz < 3ull * 1024 * 1024) { DeleteFileW(file.c_str()); ok = false; }   // 下到的是错误页
        else if (!g_updSha.empty()) {
            std::string got = Sha256HexFile(file);
            std::string want = g_updSha;
            for (auto& c : want) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
            if (got != want) { DeleteFileW(file.c_str()); ok = false; }          // 包不对，删掉重来
        }
    }
    std::wstring* p = new std::wstring(ok ? file : std::wstring());
    if (!PostMessageW(g_hMain, WM_UPD_READY, ok ? 1 : 0, (LPARAM)p)) delete p;
    return 0;
}

// 用户点过「忽略此版本」的版本号（存在 prefs 的 ignorever 键里）
static std::string LoadIgnoredVer() {
    std::string raw;
    if (!ReadWholeFile(PrefsPath(), raw)) return std::string();
    size_t p = raw.find("ignorever=");
    if (p == std::string::npos) return std::string();
    size_t e = raw.find_first_of("\r\n", p);
    std::string v = raw.substr(p + 10, e == std::string::npos ? std::string::npos : e - p - 10);
    while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.pop_back();
    return v;
}

// 发现新版本的小窗：三颗按钮「立即更新 / 忽略此版本 / 稍后」。
// 用 TaskDialog：按钮文字能自己写，跟着系统主题走；取不到就退回普通弹窗。
static int AskUpdateDialog(const std::wstring& ver, const std::wstring& note) {
    typedef HRESULT(WINAPI* PFN_TDI)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
    static PFN_TDI pTD = NULL;
    static bool tried = false;
    if (!tried) {
        tried = true;
        HMODULE hc = GetModuleHandleW(L"comctl32.dll");
        if (hc) pTD = (PFN_TDI)GetProcAddress(hc, "TaskDialogIndirect");
    }
    if (pTD) {
        TASKDIALOGCONFIG tc;
        ZeroMemory(&tc, sizeof(tc));
        tc.cbSize = sizeof(tc);
        tc.hwndParent = g_hMain;
        tc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
        tc.pszWindowTitle = L"发现新版本";
        static const TASKDIALOG_BUTTON kBtn[3] = {
            { 1001, L"立即更新" },
            { 1002, L"忽略此版本" },
            { 1003, L"稍后" },
        };
        tc.pButtons = kBtn;
        tc.cButtons = 3;
        tc.nDefaultButton = 1001;
        tc.pszMainIcon = TD_INFORMATION_ICON;
        std::wstring main = L"发现新版本 " + ver;
        std::wstring body = (note.empty() ? std::wstring(L"有新版本可以更新。") : note) +
                            L"\n\n当前版本 " + std::wstring(APP_VERSION) +
                            L"。更新会先保存当前会话，装完自动重新打开。";
        tc.pszMainInstruction = main.c_str();
        tc.pszContent = body.c_str();
        int pressed = 1003;
        if (SUCCEEDED(pTD(&tc, &pressed, NULL, NULL))) return pressed;
    }
    std::wstring msg = L"发现新版本 " + ver + L"（当前 " + APP_VERSION + L"）。\n\n"
                       L"「是」立即更新　「否」忽略此版本不再提示　「取消」稍后再说";
    int r = MessageBoxW(g_hMain, msg.c_str(), L"发现新版本", MB_YESNOCANCEL | MB_ICONINFORMATION);
    if (r == IDYES) return 1001;
    if (r == IDNO) return 1002;
    return 1003;
}

// 主线程：手里有 update.json 的正文，来决定要不要更新
static void HandleUpdateJson(const std::string& plain, bool interactive) {
    std::string newest = JsonField(plain, "ver");
    if (newest.empty()) {
        if (interactive) MessageBoxW(g_hMain, L"更新信息格式不对。", L"检查更新", MB_ICONWARNING);
        return;
    }
    std::wstring wnew = BytesToWideUtf8(newest.data(), (int)newest.size());
    if (VerCmpNum(newest, NarrowAscii(APP_VERSION)) <= 0) {
        if (interactive)
            MessageBoxW(g_hMain, (L"已经是最新版本 " + std::wstring(APP_VERSION) + L"。").c_str(),
                        L"检查更新", MB_ICONINFORMATION);
        return;
    }

    std::string setupUrl = JsonField(plain, "setup");
    std::string note8 = JsonField(plain, "note");
    g_updSha = JsonField(plain, "sha256");     // 老清单没这个字段就留空，只做大小校验
    // 清单是 UTF-8：以前把每个字节单独当 wchar 塞进去，一个汉字变三个怪字，
    // 所以只要 note 里有中文就 100% 乱码。这里按 UTF-8 正经解码。
    std::wstring note = note8.empty() ? std::wstring() : BytesToWideUtf8(note8.data(), (int)note8.size());
    // 已经点过「忽略此版本」：自动检查就别再烦他（手动点「检查更新」还是会提示）
    if (!interactive && newest == LoadIgnoredVer()) return;

    int pick = AskUpdateDialog(wnew, note);
    if (pick == 1002) {                       // 忽略此版本
        theme::SetPrefKey("ignorever", newest);
        return;
    }
    if (pick != 1001) return;                  // 稍后 / 直接关掉

    if (setupUrl.empty()) {   // 老格式的 update.json 没有直链，只能去下载页
        ShellExecuteW(g_hMain, L"open", kUpdatePage, NULL, NULL, SW_SHOWNORMAL);
        return;
    }

    g_updUrl = setupUrl;
    g_updVer = newest;
    g_updBusy = true;
    g_updDownloading = true;      // 下载阶段不参与看门狗超时
    g_updBusyTick = GetTickCount();
    {
        wchar_t t[MAX_PATH * 2] = L"";
        GetWindowTextW(g_hMain, t, MAX_PATH * 2);
        g_updOldTitle = t;
        SetWindowTextW(g_hMain, (L"Python 编辑器 — 正在下载更新 " + wnew + L"…").c_str());
    }
    HANDLE th = CreateThread(NULL, 0, UpdDownloadProc, NULL, 0, NULL);
    if (th) CloseHandle(th);
    else {
        g_updBusy = false;
        if (!g_updOldTitle.empty()) SetWindowTextW(g_hMain, g_updOldTitle.c_str());
    }
}

// 后台：按 raw → jsDelivr → gh-proxy 顺序取 update.json，取到就把正文丢回主线程
static DWORD WINAPI UpdateCheckProc(LPVOID) {
    // 三个源各问一遍，取版本号最高的那份：jsDelivr 有缓存，时常还挂着上一个版本，
    // 只信第一个源的话会“怎么点都说不更新”。只要某个源比本机新，就不再往下问。
    std::string best, bestVer;
    const std::string cur = NarrowAscii(APP_VERSION);

    // 第一步：只取一行版本号的小文件。跟本机一样（或写着 off）就直接收工，
    // 三份清单一个都不用拉——这就是"检查更新变快"的地方。
    {
        std::string quick;
        for (int i = 0; i < 3; i++) {
            std::wstring txt = HttpGetTextTo(BustCache(kLatestList[i]), L"pyedit_latest.txt");
            if (txt.empty()) continue;
            std::string q = NarrowAscii(txt);
            while (!q.empty() && (q.back() == '\r' || q.back() == '\n' || q.back() == ' ')) q.pop_back();
            size_t b = q.find_first_not_of(" \t\r\n");
            if (b == std::string::npos) continue;
            q = q.substr(b);
            if (q.size() > 16) q = q.substr(0, 16);
            quick = q;
            break;
        }
        if (!quick.empty()) {
            std::string fake = "{\"ver\":\"" + quick + "\"}";
            if (quick == "off" || VerCmpNum(quick, cur) <= 0) {
                std::string* q = new std::string(fake);
                if (!PostMessageW(g_hMain, WM_UPD_FOUND, 0, (LPARAM)q)) delete q;
                return 0;
            }
        }
    }

    for (int i = 0; i < 5; i++) {
        std::wstring txt = HttpGetTextTo(BustCache(kUpdateJsonList[i]), L"pyedit_upd.json");
        if (txt.empty()) continue;
        std::string plain = updjson::Normalize(NarrowAscii(txt));
        if (plain.empty()) continue;
        std::string v = JsonField(plain, "ver");
        if (v.empty()) continue;
        if (best.empty() || VerCmpNum(v, bestVer) > 0) { best = plain; bestVer = v; }
        if (VerCmpNum(v, cur) > 0) break;
    }
    if (best.empty()) {
        // 没查成功就把时间戳撤掉，下次启动再试一次，别让一次网络抖动把今天锁死
        DeleteFileW(UpdStampPath().c_str());
        if (g_updInteractive) PostMessageW(g_hMain, WM_UPD_FAIL, 0, 0);
        return 0;
    }
    std::string* plain = new std::string(best);
    if (!PostMessageW(g_hMain, WM_UPD_FOUND, 0, (LPARAM)plain)) delete plain;
    return 0;
}

// 离线模式：prefs 里有 offline=on 就完全不联网查更新
static bool OfflineModeOn() {
    std::string raw;
    if (!ReadWholeFile(PrefsPath(), raw)) return false;
    return raw.find("offline=on") != std::string::npos;
}

// Beta 专属：连续使用满 20 分钟且当前没在跑代码时，偶尔邀请填一次调查问卷（至少隔 3 天才再问）
static void SurveyMaybePrompt(HWND hWnd) {
    if (theme::GetPrefKey("survey_done") == "1") return;   // 已作答提交过问卷：以后永远不再弹
    static ULONGLONG s_startTick = 0;
    if (s_startTick == 0) s_startTick = GetTickCount();
    ULONGLONG nowTick = GetTickCount();
    ULONGLONG elapsed = (nowTick >= s_startTick) ? (nowTick - s_startTick) : 0;
    if (elapsed < 20ULL * 60ULL * 1000ULL) return;
    if (g_running || OfflineModeOn()) return;
    if (!IsWindowVisible(hWnd) || IsIconic(hWnd)) return;
    long long lastTs = 0;
    std::string sLast = theme::GetPrefKey("last_survey_ts");
    if (!sLast.empty()) lastTs = _strtoi64(sLast.c_str(), NULL, 10);
    long long nowSec = (long long)time(NULL);
    if (lastTs > 0 && nowSec - lastTs < 3 * 24 * 3600) return;
    theme::SetPrefKey("last_survey_ts", std::to_string(nowSec));
    int r = MessageBoxW(hWnd, L"你已经用了一段时间啦，是否填写一份简短的调查问卷？（只有 1 道题，点「是」打开）",
                        L"调查问卷", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST);
    if (r == IDYES) {
        std::wstring exe = AppDirPath() + L"\\PySettings.exe";
        ShellExecuteW(NULL, L"open", exe.c_str(), L"/survey", AppDirPath().c_str(), SW_SHOWNORMAL);
    }
}

// 更新后保持当前状态（缺省开）
static bool KeepStateOn() {
    std::string raw;
    if (!ReadWholeFile(PrefsPath(), raw)) return true;
    return raw.find("keepstate=off") == std::string::npos;
}

// 主线程：安装包已经躺在磁盘上了，存会话、交安装程序、退出
static void ApplyDownloadedSetup(const std::wstring& file, bool ok) {
    g_updBusy = false;
    g_updDownloading = false;
    KillTimer(g_hMain, IDT_UPDWATCH);
    if (!g_updOldTitle.empty()) { SetWindowTextW(g_hMain, g_updOldTitle.c_str()); g_updOldTitle.clear(); }

    if (!ok || file.empty()) {
        MessageBoxW(g_hMain, L"安装包没下下来,或者下下来校验没过(已删除)。\n\n"
                             L"再点一次「检查更新」重试;一直失败就打开下载页自己装。",
                    L"自动更新失败", MB_OK | MB_ICONWARNING);
        ShellExecuteW(g_hMain, L"open", kUpdatePage, NULL, NULL, SW_SHOWNORMAL);
        return;
    }

    // 「更新后保持状态」开着才存会话；关掉就是装完干净的空白窗口
    if (KeepStateOn()) SaveSession(true);
    std::wstring params = L"/silent-install \"" + InstDirPath() + L"\"";
    SHELLEXECUTEINFOW sei;
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";              // 安装包要管理员，这一步会弹一次 UAC
    sei.lpFile = file.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei)) {
        wchar_t m[700];
        swprintf_s(m, L"启动安装程序失败（错误码 %lu）。\n\n安装包已经下好了，在这里：\n%ls",
                   GetLastError(), file.c_str());
        MessageBoxW(g_hMain, m, L"自动更新失败", MB_ICONERROR);
        return;
    }
    if (sei.hProcess) CloseHandle(sei.hProcess);
    // 安装程序已经在跑：本进程马上退出，免得它删不掉被占用的文件
    DestroyWindow(g_hMain);
    ExitProcess(0);
}

static void StartUpdateCheck(bool interactive) {
    if (OfflineModeOn()) {
        if (interactive)
            MessageBoxW(g_hMain, L"现在是离线模式，不会联网检查更新。\n\n要更新的话，"
                                 L"到设置里把「离线模式」关掉再来一次。",
                        L"检查更新", MB_ICONINFORMATION);
        return;
    }
    if (g_updBusy) {
        if (interactive)
            MessageBoxW(g_hMain, L"正在检查或下载，稍等一下。", L"检查更新", MB_ICONINFORMATION);
        return;
    }
    // 手点「检查更新」就走独立的 Updater.exe（自带窗口和进度），
    // 主程序不再自己开线程去撞网络 —— 更新程序本来就该是个单独的程序
    if (interactive) {
        std::wstring upd = InstDirPath() + L"\\Updater.exe";
        if (PathFileExistsW(upd.c_str())) {
            HINSTANCE rr = ShellExecuteW(g_hMain, L"open", upd.c_str(), NULL, NULL, SW_SHOWNORMAL);
            if ((INT_PTR)rr > 32) return;
        }
    }

    g_updBusy = true;
    g_updDownloading = false;
    g_updBusyTick = GetTickCount();
    g_updInteractive = interactive;
    SetTimer(g_hMain, IDT_UPDWATCH, 2000, NULL);
    HANDLE th = CreateThread(NULL, 0, UpdateCheckProc, NULL, 0, NULL);
    if (th) CloseHandle(th);
    else { g_updBusy = false; KillTimer(g_hMain, IDT_UPDWATCH); }
}

// Updater.exe /silent 把检查结果写在这里（格式：json 原文 + cur= + checked=1）
static std::wstring UpdStatePath() {
    wchar_t lad[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH);
    return std::wstring(lad) + L"\\PyEditor\\update.state";
}

// 启动后的自动检查：24 小时只查一次。
// 这里不再让主程序自己开线程去撞网络 —— 启动阶段任何阻塞都会显得像「卡死」。
// 改成把 Updater.exe 带上 /silent 拉起来（隐藏窗口、不等它），它写 update.state，
// 主线程过一会儿去读文件，界面上再弹「发现新版本」。
static void AutoUpdateTick() {
    {
        // 设置页里可以关掉「自动检查更新」；关了就连时间戳都不碰
        std::string raw;
        if (ReadWholeFile(PrefsPath(), raw) && raw.find("autoupd=off") != std::string::npos) return;
    }
    std::wstring stamp = UpdStampPath();
    __int64 last = 0;
    {
        std::string raw;
        if (ReadWholeFile(stamp, raw) && !raw.empty())
            last = _strtoi64(raw.c_str(), NULL, 10);
    }
    __int64 now = (__int64)time(NULL);
    if (last > 0 && now - last < 24 * 3600) return;   // 今天查过了
    {
        char buf[32];
        sprintf_s(buf, "%lld", (long long)now);
        WriteWholeFile(stamp, std::string(buf));
    }

    std::wstring upd = InstDirPath() + L"\\Updater.exe";
    if (!PathFileExistsW(upd.c_str())) {          // 老安装里没这个组件：退回内置检查
        StartUpdateCheck(false);
        return;
    }
    DeleteFileW(UpdStatePath().c_str());          // 先清掉上次的结果，免得读到旧的

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::wstring cmd = L"\"" + upd + L"\" /silent";
    if (CreateProcessW(NULL, &cmd[0], NULL, NULL, FALSE, CREATE_NO_WINDOW,
                       NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        g_updChildTick = GetTickCount();
        SetTimer(g_hMain, IDT_UPDSTATE, 900, NULL);
    } else {
        StartUpdateCheck(false);                  // 拉不起来（被杀软拦了？）就自己查
    }
}

// 主线程：轮询 Updater 写出来的结果文件
static void PollUpdState() {
    HWND hWnd = g_hMain;
    std::string raw;
    bool has = ReadWholeFile(UpdStatePath(), raw) && !raw.empty();
    if (!has) {
        if (GetTickCount() - g_updChildTick > 40000) {
            // 更新器没写出结果（网络慢/被杀软拦）：撤掉时间戳，下次启动重试，
            // 别因为一次没查成就把今天锁过去。
            KillTimer(hWnd, IDT_UPDSTATE);
            DeleteFileW(UpdStampPath().c_str());
        }
        return;
    }
    KillTimer(hWnd, IDT_UPDSTATE);
    DeleteFileW(UpdStatePath().c_str());

    std::string ver = JsonField(raw, "ver");
    if (ver.empty()) return;                      // 已是最新 / 检查失败，安静收工

    // 还是走原来的那套：解析、比版本、弹三选项框、用户同意后自己下载安装
    HandleUpdateJson(raw, false);
}

// 单独一个临时文件名，免得跟“下载 Python”抢同一个中转文件
static std::wstring HttpGetTextTo(const std::wstring& url, const wchar_t* tmpName) {
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring f = std::wstring(tmp) + tmpName;
    DeleteFileW(f.c_str());
    if (FAILED(URLDownloadToFileW(NULL, url.c_str(), f.c_str(), 0, NULL))) return std::wstring();
    std::string data;
    FILE* fp = NULL;
    if (_wfopen_s(&fp, f.c_str(), L"rb") == 0 && fp) {
        char buf[8192];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) data.append(buf, n);
        fclose(fp);
    }
    DeleteFileW(f.c_str());
    return BytesToWideUtf8(data.c_str(), (int)data.size());
}

#define WM_ANN_TEXT (WM_APP + 71)

static DWORD WINAPI AnnFetchProc(LPVOID p) {
    HWND h = (HWND)p;
    std::wstring url = g_annUrl;
    if (url.empty()) return 0;
    std::wstring txt = HttpGetTextTo(url, L"pyedit_ann.md");
    if (!txt.empty()) {
        // 存一份缓存，下次没网也能显示上次的内容
        WriteWholeFile(AnnCachePath(), WideToUtf8(txt));
        std::wstring* heap = new std::wstring(txt);
        if (!PostMessageW(h, WM_ANN_TEXT, 0, (LPARAM)heap)) delete heap;
    }
    return 0;
}

static void LoadAnnounceText() {
    // 公告地址：写死的常量，prefs.ini 里加一行 announceurl=... 可以临时覆盖（改完不用重新编译）
    g_annUrl = kAnnounceUrl;
    {
        std::string pr;
        if (ReadWholeFile(PrefsPath(), pr)) {
            std::wstring t = BytesToWideUtf8(pr.c_str(), (int)pr.size());
            size_t pos = 0;
            while (pos < t.size()) {
                size_t e = t.find(L'\n', pos);
                std::wstring line = (e == std::wstring::npos) ? t.substr(pos) : t.substr(pos, e - pos);
                if (!line.empty() && line.back() == L'\r') line.pop_back();
                const std::wstring key = L"announceurl=";
                if (line.rfind(key, 0) == 0) {
                    std::wstring v = line.substr(key.size());
                    if (!v.empty()) g_annUrl = v;
                }
                if (e == std::wstring::npos) break;
                pos = e + 1;
            }
        }
    }

    // 优先级：Gitee 缓存 > 安装目录里的 公告.md > 内置兜底
    std::string raw;
    if (ReadWholeFile(AnnCachePath(), raw) && raw.size() > 4) {
        g_annText = BytesToWideUtf8(raw.c_str(), (int)raw.size());
        if (!g_annText.empty()) return;
    }
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    std::wstring dir = exe;
    size_t p = dir.find_last_of(L"\\");
    if (p != std::wstring::npos) dir = dir.substr(0, p);
    if (ReadWholeFile(dir + L"\\公告.md", raw) && raw.size() > 4) {
        g_annText = BytesToWideUtf8(raw.c_str(), (int)raw.size());
        if (!g_annText.empty()) return;
    }
    g_annText = DefaultAnnounceText();
}

static void AnnCloseRect(RECT& r, int W) {
    r.left = W - S(44); r.top = S(10);
    r.right = W - S(10); r.bottom = S(44);
}

static void CloseAnnouncement() {
    g_annHotClose = false;
    if (g_hMain) KillTimer(g_hMain, 4);
    if (g_hAnnounce) {
        DestroyWindow(g_hAnnounce);
        g_hAnnounce = NULL;
    }
    // 公告是独立浮窗，关掉之后主窗口那块区域要重画一遍，否则可能留下残影
    if (g_hMain) InvalidateRect(g_hMain, NULL, TRUE);
}

static void PaintAnnouncement(HDC dc, const RECT& rc, int W) {
    int H = rc.bottom;
    HBRUSH bg = CreateSolidBrush(C_BG);   // 跟当前主题背景一模一样
    FillRect(dc, &rc, bg);
    DeleteObject(bg);
    HPEN pen = CreatePen(PS_SOLID, S(1), C_ACCENT);
    HGDIOBJ op = SelectObject(dc, pen);
    // 关键：不选 NULL_BRUSH 的话 Rectangle 会用 DC 默认的白色画刷把整块公告刷白，
    // 深色主题下就成了一块刺眼的白板、字也被盖掉
    HGDIOBJ obr = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, 0, 0, W, H);
    SelectObject(dc, obr);
    SelectObject(dc, op);
    DeleteObject(pen);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, C_TEXT);
    HGDIOBJ old = SelectObject(dc, PageBigFont());
    RECT tr = {S(24), S(16), W - S(60), S(56)};
    DrawTextW(dc, L"更新公告", -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, old);

    old = SelectObject(dc, g_fontUI);


    // 正文按 Markdown 一段段排（标题、列表、空行都认），超出一屏就滚
    std::vector<AnnLine> md = ParseAnnMarkdown(g_annText);
    int top = S(72), bottom = H - S(52);
    int y = top - g_annScroll;
    int save = SaveDC(dc);
    IntersectClipRect(dc, 0, top, W, bottom);
    for (size_t i = 0; i < md.size(); i++) {
        const AnnLine& ln = md[i];
        if (ln.kind == 4) { y += S(9); continue; }
        HFONT f = g_fontUI;
        COLORREF col = C_TEXT;
        int left = S(26), gap = S(5);
        if (ln.kind == 1) { f = PageBigFont(); gap = S(10); }
        else if (ln.kind == 2) { col = C_ACCENT; gap = S(7); }
        else if (ln.kind == 3) { left = S(34); }
        HGDIOBJ oldf = SelectObject(dc, f);
        SetTextColor(dc, col);
        RECT mr;
        mr.left = left; mr.top = y; mr.right = W - S(26); mr.bottom = y + S(600);
        int hh = DrawTextW(dc, ln.text.c_str(), -1, &mr,
                           DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
        if (hh < 1) hh = S(18);
        mr.bottom = y + hh;
        DrawTextW(dc, ln.text.c_str(), -1, &mr, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, oldf);
        y += hh + gap;
    }
    RestoreDC(dc, save);
    int contentH = (y + g_annScroll) - top;
    g_annMaxScroll = contentH - (bottom - top);
    if (g_annMaxScroll < 0) g_annMaxScroll = 0;

    SetTextColor(dc, C_DIM);
    RECT note = {S(24), H - S(52), W - S(24), H - S(18)};
    DrawTextW(dc, g_annMaxScroll > 0
        ? L"滚轮上下翻看 · 不会自动关闭，点右上角 × 或按 Esc"
        : L"不会自动关闭，看完点右上角 × 或按 Esc。",
        -1, &note, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    RECT xr; AnnCloseRect(xr, W);
    if (g_annHotClose) {
        // 悬停：底色变红，✕ 变纯白，跟关闭按钮该有的样子对上
        HBRUSH hb = CreateSolidBrush(RGB(232, 64, 64));
        HGDIOBJ ob2 = SelectObject(dc, hb);
        HGDIOBJ op2 = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, xr.left + S(2), xr.top + S(2), xr.right - S(2), xr.bottom - S(2));
        SelectObject(dc, op2);
        SelectObject(dc, ob2);
        DeleteObject(hb);
    }
    HPEN xp = CreatePen(PS_SOLID, S(2), g_annHotClose ? RGB(255, 255, 255) : C_DIM);
    HGDIOBJ ox = SelectObject(dc, xp);
    MoveToEx(dc, xr.left + S(8), xr.top + S(8), NULL);
    LineTo(dc, xr.right - S(8), xr.bottom - S(8));
    MoveToEx(dc, xr.right - S(8), xr.top + S(8), NULL);
    LineTo(dc, xr.left + S(8), xr.bottom - S(8));
    SelectObject(dc, ox);
    DeleteObject(xp);
    SelectObject(dc, old);
}

static LRESULT CALLBACK AnnounceWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_ANN_TEXT: {
        // 后台线程把 Gitee 上的最新公告拉回来了
        std::wstring* p = (std::wstring*)lParam;
        if (p) {
            if (!p->empty()) {
                g_annText = *p;
                g_annScroll = 0;
            }
            delete p;
        }
        InvalidateRect(hWnd, NULL, FALSE);
        return 0;
    }
    case WM_ERASEBKGND: {
        // 背景跟当前主题一致，避免未绘制区域露出系统的白/灰
        HDC dc = (HDC)wParam;
        RECT rc;
        GetClientRect(hWnd, &rc);
        HBRUSH b = CreateSolidBrush(C_BG);
        FillRect(dc, &rc, b);
        DeleteObject(b);
        return 1;
    }
    case WM_CLOSE:
        CloseAnnouncement();
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        // 以前是画到内存位图再 BitBlt 双缓冲。滚轮触发重绘时，一旦
        // CreateCompatibleBitmap 拿不到（窗口大 / 显存紧 / 远程桌面），
        // SelectObject 进去的是 1x1 的空位图，BitBlt 出去的是一片纯背景，
        // 看起来就是“一滚内容全没了、只剩黑底”。公告本来就是静态小窗，
        // 直接画在屏幕 DC 上，背景在 WM_ERASEBKGND 里已经刷过，不会闪。
        bool ok = false;
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = mem ? CreateCompatibleBitmap(dc, rc.right, rc.bottom) : NULL;
        if (mem && bmp) {
            HGDIOBJ ob = SelectObject(mem, bmp);
            if (ob && ob != HGDI_ERROR) {
                PaintAnnouncement(mem, rc, rc.right);
                BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
                ok = true;
            }
            SelectObject(mem, ob);
        }
        if (!ok) PaintAnnouncement(dc, rc, rc.right);   // 双缓冲失败就直接画
        if (bmp) DeleteObject(bmp);
        if (mem) DeleteDC(mem);
        EndPaint(hWnd, &ps);
        return 0;
    }
    case WM_MOUSEACTIVATE:
        return MA_ACTIVATE;      // 第一次点就激活，不要让第一下被吞掉
    case WM_MOUSEMOVE: {
        POINT pt = {(int)(short)LOWORD(lParam), (int)(short)HIWORD(lParam)};
        RECT cr; GetClientRect(hWnd, &cr); RECT xr; AnnCloseRect(xr, cr.right);
        bool hot = (PtInRect(&xr, pt) != FALSE);
        if (hot != g_annHotClose) {
            g_annHotClose = hot;
            InvalidateRect(hWnd, &xr, FALSE);
        }
        TRACKMOUSEEVENT tme;
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hWnd;
        TrackMouseEvent(&tme);
        // 悬停时给个小手，让人知道这能点
        SetCursor(LoadCursorW(NULL, hot ? IDC_HAND : IDC_ARROW));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_annHotClose) { g_annHotClose = false; InvalidateRect(hWnd, NULL, FALSE); }
        return 0;
    case WM_LBUTTONDOWN: {
        RECT cr; GetClientRect(hWnd, &cr); RECT xr; AnnCloseRect(xr, cr.right);
        POINT pt = {(int)(short)LOWORD(lParam), (int)(short)HIWORD(lParam)};
        if (PtInRect(&xr, pt)) { CloseAnnouncement(); return 0; }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        // 内容本来就一屏放得下：直接吃掉，别为了一个不动的数字把整窗重画一遍
        if (g_annMaxScroll <= 0) return 0;
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        int step = (delta / WHEEL_DELTA) * S(31);
        int ns = g_annScroll - step;
        if (ns < 0) ns = 0;
        if (ns > g_annMaxScroll) ns = g_annMaxScroll;
        if (ns == g_annScroll) return 0;
        g_annScroll = ns;
        InvalidateRect(hWnd, NULL, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) CloseAnnouncement();
        return 0;
    case WM_DESTROY:
        g_hAnnounce = NULL;
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static void ShowUpdateAnnouncement() {
    if (g_hAnnounce) return;
    std::wstring flag = AnnounceFlagPath();
    if (!PathFileExistsW(flag.c_str())) return;

    RECT pr = {0, 0, 0, 0};
    if (g_hMain) GetWindowRect(g_hMain, &pr);
    RECT adj = {0, 0, S(760), S(320)};
    AdjustWindowRectEx(&adj, WS_POPUP, FALSE, 0);
    int w = adj.right - adj.left, h = adj.bottom - adj.top;
    int x = pr.left + ((pr.right - pr.left) - w) / 2;
    int y = pr.top + ((pr.bottom - pr.top) - h) / 2;
    // TOOLWINDOW：公告不占任务栏，就是一个临时浮窗
    g_annScroll = 0;
    LoadAnnounceText();
    // 纯 POPUP：系统标题栏那条会和自绘的 ✕ 打架，变成两个叉
    // TOPMOST + owner=主窗口：以前都没设，公告没有从属窗口，主窗口一刷新就把公告压到下面，
    // 有时候直接掉到底层（只比桌面高一层），看起来像公告“消失”了
    g_hAnnounce = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"PyAnnounce2", L"更新公告",
                                  WS_POPUP, x, y, w, h, g_hMain, NULL, g_hInst, NULL);
    if (!g_hAnnounce) return;
    // 标题栏也跟着主题走：深色下顶一条白/浅灰的系统标题栏太扎眼
    theme::ApplyDarkTitle(g_hAnnounce, !theme::EffectiveLight(theme::LoadMode()));
    DeleteFileW(flag.c_str());
    g_annCountdown = 0;
    ShowWindow(g_hAnnounce, SW_SHOW);
    // 再钉一次置顶：有些主题/系统设置会把首次创建的 topmost 吃掉
    SetWindowPos(g_hAnnounce, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetForegroundWindow(g_hAnnounce);
    SetFocus(g_hAnnounce);
    KillTimer(g_hMain, 4);
    // 联网去 Gitee 拿最新公告，拿到就换掉现在显示的这份
    if (!g_annUrl.empty()) {
        HANDLE th = CreateThread(NULL, 0, AnnFetchProc, (LPVOID)g_hAnnounce, 0, NULL);
        if (th) CloseHandle(th);
    }
    InvalidateRect(g_hAnnounce, NULL, TRUE);
}


// ---------------- 启动门槛：读那一个比特 ----------------
// 校验本身交给 PyEditCheck.exe，主程序只认共享内存里的一个字节：
//   1 → 放行，直接往下加载（最快）
//   0/没有 → 问一句要不要重新检查；检查不过就给「自动修复」这一条活路
// 启动校验：全静默。不弹「要不要检查」，直接自己跑一遍，跑通了就进。
// 只有真的不通过（文件确实对不上 / 检查程序根本起不来）才弹窗。
static bool RunCheckSilent(const std::wstring& dir, const std::wstring& chk, int waitMs) {
    HANDLE map = integrity::CreateBit();
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::wstring cmd = L"\"" + chk + L"\"";
    bool ok = false;
    if (CreateProcessW(NULL, &cmd[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, dir.c_str(), &si, &pi)) {
        CloseHandle(pi.hThread);
        ok = integrity::WaitBit(waitMs);
        WaitForSingleObject(pi.hProcess, 2000);
        CloseHandle(pi.hProcess);
    }
    if (map) CloseHandle(map);
    return ok;
}

static bool StartupIntegrityGate() {
    if (integrity::ReadBit() == 1) return true;     // 这次会话已经校验过，秒过

    std::wstring dir;
    {
        wchar_t p[MAX_PATH * 2] = L"";
        GetModuleFileNameW(NULL, p, MAX_PATH * 2);
        std::wstring t = p;
        size_t k = t.find_last_of(L'\\');
        dir = (k == std::wstring::npos) ? std::wstring(L".") : t.substr(0, k);
    }
    std::wstring chk = dir + L"\\PyEditCheck.exe";
    std::wstring rescue = dir + L"\\PyEditRescue.exe";
    bool hasChk = (GetFileAttributesW(chk.c_str()) != INVALID_FILE_ATTRIBUTES);
    bool hasRescue = (GetFileAttributesW(rescue.c_str()) != INVALID_FILE_ATTRIBUTES);

    if (hasChk) {
        // 静默跑，最长等 12 秒；被杀软拖慢就再给一次机会，全程不打扰用户
        if (RunCheckSilent(dir, chk, 12000)) return true;
        if (RunCheckSilent(dir, chk, 20000)) return true;
    }

    // 到这儿就是不通过：有应急程序就多给一条「自动修复」
    std::wstring msg = L"文件完整性未通过：程序文件缺了或者跟安装时对不上。\n\n";
    UINT flags;
    if (hasRescue) {
        msg += L"点「是」打开自动修复 —— 会去下载 " + std::wstring(APP_VER_TEXT) +
               L" 的安装包，把这一版原样补回来（个人文件不动）。\n点「否」直接退出。";
        flags = MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND;
    } else {
        msg += L"安装目录里也没找到自动修复程序，只能重新运行安装包修一下。\n点确定退出。";
        flags = MB_OK | MB_ICONERROR | MB_SETFOREGROUND;
    }
    int r2 = MessageBoxW(NULL, msg.c_str(), L"文件完整性未通过", flags);
    if (hasRescue && r2 == IDYES) {
        ShellExecuteW(NULL, L"open", rescue.c_str(), L"--repair", dir.c_str(), SW_SHOWNORMAL);
    }
    return false;
}


// 收集所有拥有可见顶层窗口的 PID（有这些窗口的进程一律视为正常，绝不清）
static void CollectVisiblePids(std::vector<DWORD>& pids) {
    struct Ctx { std::vector<DWORD>* pids; } ctx{&pids};
    EnumWindows([](HWND hw, LPARAM lp) -> BOOL {
        if (!IsWindowVisible(hw)) return TRUE;
        auto* v = reinterpret_cast<std::vector<DWORD>*>(lp);
        DWORD pid = 0;
        GetWindowThreadProcessId(hw, &pid);
        if (pid) {
            for (size_t i = 0; i < v->size(); ++i) if ((*v)[i] == pid) return TRUE;
            v->push_back(pid);
        }
        return TRUE;
    }, (LPARAM)&pids);
}

// 清理同一安装目录下、无可见窗口且已存活超 15 秒的残留 PyEditor.exe 空壳进程，
// 释放它们占着的旧 .log 文件句柄（只清路径完全一致的实例，不碰其他目录的程序）。
static int CleanupZombiePyEditors() {
    std::vector<DWORD> visPids;
    CollectVisiblePids(visPids);
    wchar_t selfPath[MAX_PATH] = L"";
    GetModuleFileNameW(NULL, selfPath, MAX_PATH);
    std::wstring selfW(selfPath);
    for (size_t i = 0; i < selfW.size(); ++i) selfW[i] = (wchar_t)towlower(selfW[i]);

    int killed = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe;
    ZeroMemory(&pe, sizeof(pe));
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"PyEditor.exe") != 0) continue;
            DWORD pid = pe.th32ProcessID;
            if (pid == GetCurrentProcessId() || pid == 0) continue;
            bool visible = false;
            for (size_t i = 0; i < visPids.size(); ++i) if (visPids[i] == pid) { visible = true; break; }
            if (visible) continue;

            HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!hp) continue;
            wchar_t img[MAX_PATH] = L"";
            DWORD sz = MAX_PATH;
            std::wstring imgW;
            if (QueryFullProcessImageNameW(hp, 0, img, &sz)) imgW.assign(img, sz);
            for (size_t i = 0; i < imgW.size(); ++i) imgW[i] = (wchar_t)towlower(imgW[i]);

            FILETIME ftCreate, ftExit, ftKernel, ftUser;
            bool tooYoung = false;
            if (GetProcessTimes(hp, &ftCreate, &ftExit, &ftKernel, &ftUser)) {
                ULARGE_INTEGER c, now;
                c.LowPart = ftCreate.dwLowDateTime; c.HighPart = ftCreate.dwHighDateTime;
                now.LowPart = 0; now.HighPart = 0;
                FILETIME nowFt; GetSystemTimeAsFileTime(&nowFt);
                now.LowPart = nowFt.dwLowDateTime; now.HighPart = nowFt.dwHighDateTime;
                // 存活不足 15 秒的不动，防止误杀刚启动还没弹窗的新实例
                if (now.QuadPart >= c.QuadPart && (now.QuadPart - c.QuadPart) < 150000000ULL) tooYoung = true;
            }
            CloseHandle(hp);
            if (tooYoung || imgW != selfW) continue;

            HANDLE hk = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
            if (hk) {
                if (TerminateProcess(hk, 0)) {
                    WaitForSingleObject(hk, 1500);
                    killed++;
                }
                CloseHandle(hk);
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return killed;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPWSTR cmdLine, int nShow) {
    (void)hPrev;
    (void)cmdLine;
    g_hInst = hInstance;
    {
        std::wstring cl = GetCommandLineW();
        if (cl.find(L"/selftest") != std::wstring::npos) g_selftest = true;
    }

    // 第一件事：文件校验。组件缺了 / DLL 少一个 / 版本对不上 → 弹窗退出，
    // 这时候还没初始化日志，所以残掉的副本连日志都不会留。
    if (!StartupIntegrityGate()) {                              // 先看那一个比特
        AppendPlainLogLine(L"guard_exit.log", L"启动完整性门禁未通过，主程序退出（退出码 9，未进界面）");
        return 9;
    }
    if (!startupcheck::Verify(APP_VER_ASCII)) {                  // 老规矩再兜一层
        AppendPlainLogLine(L"guard_exit.log", L"核心库校验未通过，主程序退出（退出码 9，未进界面）");
        return 9;
    }
    SetUnhandledExceptionFilter(CrashLogFilter);

    // 关闭“已停止工作”的弹窗，失败也继续
    SetErrorMode(SEM_NOGPFAULTERRORBOX);

    // 声明 Per-Monitor V2 DPI 感知，保证字体清晰、坐标一致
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

    // 多实例：不再把文件转发给已有窗口（那样第二次双击会顶掉第一个窗口的现场）。
    // 每个实例自己认领一个会话槽位，互不干扰。

    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    // 先读偏好并算好配色，再建字体/画刷：
    // 否则窗口背景刷、字体都会用默认值（浅色主题下会露出深色底、字号设置也不生效）
    LoadPrefs();
    ApplyThemeColors();

    int w = S(1180), h = S(800);
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);

    // 先把“正在加载”提示挂出来，界面初始化完再换成主窗口
    WNDCLASSEXW wcs;
    ZeroMemory(&wcs, sizeof(wcs));
    wcs.cbSize = sizeof(wcs);
    wcs.style = CS_HREDRAW | CS_VREDRAW;
    wcs.lpfnWndProc = SplashProc;
    wcs.hInstance = hInstance;
    wcs.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wcs.hbrBackground = NULL;
    wcs.lpszClassName = L"PySplash";
    RegisterClassExW(&wcs);

    DWORD tStart = GetTickCount();
    int spW = S(430), spH = S(172);
    int spX = wa.left + ((wa.right - wa.left) - spW) / 2;
    int spY = wa.top + ((wa.bottom - wa.top) - spH) / 2 - S(40);
    g_hSplash = CreateWindowExW(WS_EX_TOOLWINDOW, L"PySplash", L"Python 编辑器",
                                WS_POPUP, spX, spY, spW, spH,
                                NULL, NULL, hInstance, NULL);
    if (g_hSplash) {
        // 自己画圆角，系统那条白边框在深色主题下太扎眼
        HRGN srg = CreateRoundRectRgn(0, 0, spW + 1, spH + 1, S(12), S(12));
        SetWindowRgn(g_hSplash, srg, TRUE);   // 成功后区域归系统管，不用自己删
        ShowWindow(g_hSplash, SW_SHOW);
        UpdateWindow(g_hSplash);
        PumpUI();
    }

    CleanOldTemp();
    // hosts 加速：后台 ping 候选 IP 挑延迟最低的写进系统 hosts（要管理员权限），
    // 之后每 30~50 分钟自己再复查一次，IP 变了才更新
    RunDetached(HostsLoopProc, NULL);
    EnsureVersionFile();      // version.json 不在就补一份，版本号跟主程序对齐
    MigrateLegacySession();
    g_sessSlot = ClaimSessionSlot();

    HMODULE hRich = LoadLibraryW(L"Msftedit.dll");
    if (!hRich) hRich = LoadLibraryW(L"Riched20.dll");
    if (!hRich) {
        MessageBoxW(NULL, L"无法加载 RichEdit 组件，程序无法启动。", L"启动失败", MB_ICONERROR);
        return 1;
    }

    g_fontUI = MakeFont(10, FW_NORMAL, L"Microsoft YaHei UI");
    {
        // 启动就按存下来的字号建界面字体，别等用户再拖一次
        int pt = g_fontPt < 8 ? 8 : (g_fontPt > 22 ? 22 : g_fontPt);
        HFONT nf = MakeFont(pt, FW_NORMAL, L"Microsoft YaHei UI");
        if (nf) { if (g_fontUI) DeleteObject(g_fontUI); g_fontUI = nf; }
    }
    g_fontSpTitle = MakeFont(15, FW_SEMIBOLD, L"Microsoft YaHei UI");
    g_fontSpSub = MakeFont(10, FW_NORMAL, L"Microsoft YaHei UI");
    g_fontEditor = MakeFont(g_fontPt, FW_NORMAL, L"Consolas");
    g_fontGutter = MakeFont(9, FW_NORMAL, L"Consolas");
    g_fontPlus = MakeFont(13, FW_NORMAL, L"Segoe UI");
    g_brBg = CreateSolidBrush(C_BG);
    g_penBorder = CreatePen(PS_SOLID, 1, C_BORDER);

    g_hIconBig = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
    g_hIconSmall = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                     GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    // 标签页用专属的小图标（7），跟程序主图标区分开
    g_hTabIcon = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(7), IMAGE_ICON,
                                   S(15), S(15), LR_DEFAULTCOLOR);
    if (!g_hTabIcon)
        g_hTabIcon = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                       S(15), S(15), LR_DEFAULTCOLOR);

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = g_brBg;
    wc.lpszClassName = L"PyEditorMain";
    wc.hIcon = g_hIconBig;
    wc.hIconSm = g_hIconSmall;
    RegisterClassExW(&wc);

    WNDCLASSEXW wcAnn;
    ZeroMemory(&wcAnn, sizeof(wcAnn));
    wcAnn.cbSize = sizeof(wcAnn);
    wcAnn.style = CS_HREDRAW | CS_VREDRAW;
    wcAnn.lpfnWndProc = AnnounceWndProc;
    wcAnn.hInstance = hInstance;
    wcAnn.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wcAnn.hbrBackground = NULL;
    wcAnn.lpszClassName = L"PyAnnounce2";
    RegisterClassExW(&wcAnn);

    WNDCLASSEXW wc2;
    ZeroMemory(&wc2, sizeof(wc2));
    wc2.cbSize = sizeof(wc2);
    wc2.style = CS_HREDRAW | CS_VREDRAW;
    wc2.lpfnWndProc = GutterProc;
    wc2.hInstance = hInstance;
    wc2.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc2.hbrBackground = NULL;
    wc2.lpszClassName = L"PyGutter";
    RegisterClassExW(&wc2);

    WNDCLASSEXW wc3;
    ZeroMemory(&wc3, sizeof(wc3));
    wc3.cbSize = sizeof(wc3);
    wc3.style = CS_HREDRAW | CS_VREDRAW;
    wc3.lpfnWndProc = SplitProc;
    wc3.hInstance = hInstance;
    wc3.hCursor = LoadCursorW(NULL, IDC_SIZENS);
    wc3.hbrBackground = g_brBg;
    wc3.lpszClassName = L"PySplit";
    RegisterClassExW(&wc3);

    WNDCLASSEXW wc4;
    ZeroMemory(&wc4, sizeof(wc4));
    wc4.cbSize = sizeof(wc4);
    wc4.style = CS_DBLCLKS | CS_HREDRAW;
    wc4.lpfnWndProc = TabsProc;
    wc4.hInstance = hInstance;
    wc4.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc4.hbrBackground = NULL;
    wc4.lpszClassName = L"PyTabs";
    RegisterClassExW(&wc4);

    WNDCLASSEXW wc6;
    ZeroMemory(&wc6, sizeof(wc6));
    wc6.cbSize = sizeof(wc6);
    wc6.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc6.lpfnWndProc = CmpProc;
    wc6.hInstance = hInstance;
    wc6.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc6.hbrBackground = NULL;
    wc6.lpszClassName = L"PyCmp";
    RegisterClassExW(&wc6);

    WNDCLASSEXW wc5;
    ZeroMemory(&wc5, sizeof(wc5));
    wc5.cbSize = sizeof(wc5);
    wc5.style = CS_HREDRAW | CS_VREDRAW;
    wc5.lpfnWndProc = PyPageProc;
    wc5.hInstance = hInstance;
    wc5.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc5.hbrBackground = NULL;
    wc5.lpszClassName = L"PyPage";
    RegisterClassExW(&wc5);

    int availW = wa.right - wa.left - S(40);
    int availH = wa.bottom - wa.top - S(40);
    if (availW > 0 && w > availW) w = availW;
    if (availH > 0 && h > availH) h = availH;

    RECT rc = {0, 0, w, h};
    AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, TRUE, 0);
    int winW = rc.right - rc.left;
    int winH = rc.bottom - rc.top;
    int posX = wa.left + ((wa.right - wa.left) - winW) / 2;
    int posY = wa.top + ((wa.bottom - wa.top) - winH) / 2;
    if (posY < wa.top) posY = wa.top;

    g_hMain = CreateWindowExW(0, L"PyEditorMain", L"Python 编辑器",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        posX, posY, winW, winH,
        NULL, NULL, hInstance, NULL);

    if (!g_hMain) {
        MessageBoxW(NULL, L"窗口创建失败。", L"启动失败", MB_ICONERROR);
        return 1;
    }

    g_hMenu = BuildMenu();
    // 不挂系统菜单：顶部改为自绘菜单条，深色主题下不会出现一条白菜单栏
    g_hAccel = BuildAccel();

    CreateControls(g_hMain);

    // 控件建完就把窗口亮出来：恢复会话、写日志、探测 Python 都往后放。
    // 以前窗口要等这一长串全干完才 Show，期间主线程不转消息，
    // 任务管理器里就挂着「未响应」，用户以为卡死了。
    {
        int show = (nShow == SW_SHOWMAXIMIZED) ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
        // 顺序很重要：那个浮窗是 WS_EX_TOOLWINDOW，还占着前台。
        // 不先把它关掉就 Show 主窗口，任务栏按钮不会登记，得关了重开才出现。
        if (g_hSplash) {
            DestroyWindow(g_hSplash);
            g_hSplash = NULL;
        }
        ShowWindow(g_hMain, show);
        SetForegroundWindow(g_hMain);
        UpdateWindow(g_hMain);
        PumpUI();
    }

    // 命令行解析必须放在这里：argv[0] 是 exe 自己的路径，以前没跳过，
    // 结果双击 .py 打开的是 PyEditor.exe 本体，设置里的“编辑/运行”自然也不生效
    std::wstring openPath;
    {
        std::wstring cl = cmdLine ? cmdLine : L"";
        std::vector<std::wstring> args;
        // 注意：wWinMain 的 lpCmdLine 已经去掉了 exe 自己，第一个参数就是用户给的文件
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
        for (size_t k = 0; k < args.size(); k++) {
            if (args[k] == L"--shot" && k + 1 < args.size()) g_shotPath = args[k + 1];
            else if (args[k] == L"--run") { g_openModeRun = true; if (g_openModeKind != 2) g_openModeKind = 1; }
            else if (args[k] == L"--edit") { g_openModeRun = false; g_openModeKind = 0; }
            else if (args[k] == L"--pybc") { g_openPybcOnStart = true; }
            else if (openPath.empty() && PathFileExistsW(args[k].c_str()) &&
                     !PathIsDirectoryW(args[k].c_str())) openPath = args[k];
        }
    }

    if (openPath.empty()) {
        // 手动开程序：走本实例认领到的槽位。槽里有东西就接上，没有就是一张空白
        // 「未命名1.py」。第二个窗口拿到的是空槽，所以不会顶掉第一个窗口的现场。
        if (!RestoreSession()) {
            AddDoc(std::wstring(), std::wstring(), false);
        }
        // 恢复完成后把这份内容记成“已落盘”，避免定时器一上来就白写一次
        g_sessLast.clear();
    } else {
        AddDoc(std::wstring(), std::wstring(), false);   // 占位，保证有编辑框可写
        if (g_shotPath.empty() && g_openModeRun) OpenSmart(openPath);
        else LoadFileFromPath(openPath);
        if (g_docs.size() > 1 && g_docs[0].path.empty() && !g_docs[0].modified) CloseDoc(0);
    }
    LayoutAll();
    PumpUI();

    InitLog();
    {
        int killedZ = CleanupZombiePyEditors();
        if (killedZ > 0) {
            std::wstring msg = L"[启动] 已清理无窗口的残留编辑器进程 " + std::to_wstring(killedZ) + L" 个\n";
            LogText(msg.c_str());
        }
    }
    // logs 目录管家：删空日志、把没占用的日志压成 .gz，攒到 0.5GB 打个 zip
    logjanitor::Start(ResolveLogDir());
    LogText(L"========== 启动 Python 编辑器 ==========");
    StartPythonDetect(false);
    if (g_openPybcOnStart) {
        g_openPybcOnStart = false;
        theme::SetPrefKey("pybcunlock", "1");
        if (!g_pybcUnlock) { g_pybcUnlock = true; RebuildMainMenu(); LayoutAll(); }
        PumpUI();
        OpenPybcWorkshop();
    }
    AppendOutput(L"  Python 编辑器已就绪。F5 运行当前脚本，代码会先保存。\n");
    if (!g_logPath.empty()) {
        AppendOutput(L"  本次日志写入：" + g_logPath + L"\n");
        AppendOutput(L"  （「清空输出」只清这块显示区，日志文件不受影响）\n\n");
    }

    if (!g_shotPath.empty()) {
        SetTimer(g_hMain, 3, 1400, NULL);
    }

    PumpUI();
    theme::ApplyDarkTitle(g_hMain, !theme::EffectiveLight(theme::LoadMode()));
        // 启动显示方式：从快捷方式 / 别的程序（ShellExecute、RunAs）拉起来时，nShow 常常是
    // SW_SHOWMINNOACTIVE / SW_SHOWDEFAULT / 0；更坑的是程序第一次 ShowWindow 会被
    // STARTUPINFO 里的 wShowWindow 覆盖，窗口就缩在屏幕外，看着跟“双击没反应、闪一下就没了”一样。
    // 所以：先按正常显示，再用 SetWindowPlacement 钉一次，最后挂个 600ms 的定时器兜底。
    {
        wchar_t dbg[128];
        wsprintfW(dbg, L"[启动] nShow=%d 耗时=%lums\n", nShow,
                  (unsigned long)(GetTickCount() - tStart));
        LogText(dbg);
        int show = (nShow == SW_SHOWMAXIMIZED) ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
        ShowWindow(g_hMain, show);
        if (IsIconic(g_hMain)) {
            WINDOWPLACEMENT wp;
            memset(&wp, 0, sizeof(wp));
            wp.length = sizeof(wp);
            if (GetWindowPlacement(g_hMain, &wp)) {
                wp.showCmd = SW_SHOWNORMAL;
                SetWindowPlacement(g_hMain, &wp);
            }
            ShowWindow(g_hMain, SW_RESTORE);
        }
        SetForegroundWindow(g_hMain);
        SetTimer(g_hMain, IDT_SHOWFIX, 600, NULL);
    }
    UpdateWindow(g_hMain);

    // 盯着 prefs.ini：设置组件改了主题/字号后，这里自动跟上，不用重启编辑器
    {
        FILETIME st;
        if (ReadPrefsStamp(st)) { g_prefsStamp = st; g_prefsStampValid = true; }
        SetTimer(g_hMain, IDT_PREFS, 1200, NULL);
    if (!g_selftest) LaunchCrashGuard();   // 拉起常驻后台的崩溃检测器（已在跑会自动退出）
    }
    SetTimer(g_hMain, IDT_SESS, 20000, NULL);   // 会话自动落盘
    if (!g_selftest) SetTimer(g_hMain, IDT_UPDATE, 4000, NULL);   // 主程序正常起来了才去查更新
    if (!g_selftest) SetTimer(g_hMain, IDT_SURVEY, 60000, NULL);   // Beta 专属：长时间使用后邀请填调查问卷

    // 缺组件自检放到窗口出来之后：真缺东西时弹提醒，也不耽误先把界面给用户
    SelfCheckInstall();
    PumpUI();

    SetFocus(g_hEdit);
    if (g_selftest) {
        SetTimer(g_hMain, IDT_SELFTEST, 2500, NULL);
    } else if (g_shotPath.empty()) {
        ShowUpdateAnnouncement();
    }

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        // F5 在消息循环统一处理：焦点在补全面板/输出区时加速键可能吃不到，这里兜住
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_F5 &&
            !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_SHIFT) & 0x8000)) {
            PostMessageW(g_hMain, WM_COMMAND, (WPARAM)IDM_RUN, 0);
            continue;
        }
        if (!TranslateAcceleratorW(g_hMain, g_hAccel, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (g_hAccel) { DestroyAcceleratorTable(g_hAccel); g_hAccel = NULL; }
    CoUninitialize();
    // 主窗口销毁后立刻结束进程：后台管道/下载线程可能卡在 I/O 或 LoaderLock，
    // 走 CRT return 0 慢慢析构会把进程拖成「窗口没了但任务管理器还有」的 0.1MB 僵尸进程。
    ExitProcess(0);
    return 0;
}
