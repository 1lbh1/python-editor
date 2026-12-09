// Updater.exe —— 只管“有没有新版本”这件事的小程序，没有自己的版本号
// 流程：读 update.json（raw → jsDelivr → gh-proxy）→ 跟同目录 PyEditor.exe 的文件版本比
//   · 远端更高：问一句，然后下载安装包，交给安装程序 /silent-install 装（真正替换文件的是安装程序）
//   · 一样高：提示已经是最新
// 它自己永远不替换自己；安装包里有新 Updater.exe 且本地缺失/损坏时才会被补上。
//
// 线程约定：窗口和弹框只有主线程能碰。网络和下载都丢后台线程，干完 PostMessage 回来。
// （之前是在工作线程里直接 MessageBoxW，那个模态框会让主窗口一直没响应。）
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <urlmon.h>
#include <stdio.h>
#include <string>
#include <vector>

// 国内能通的排前面（raw 基本超时），海外网络最后兜底
static const wchar_t* kJ[] = {
    L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/update.json",
    L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
    L"https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
};
static const wchar_t* kPage = L"https://github.com/1lbh1/python-editor";

// 后台 → 主线程
#define WM_UPD_INFO (WM_APP + 1)   // wParam: 1 拿到 json / 0 失败；lParam = new std::string(json)
#define WM_UPD_FILE (WM_APP + 2)   // wParam: 1 下载成功 / 0 失败；lParam = new std::wstring(路径)

static HWND g_hw = NULL, g_txt = NULL;
static std::string  g_url;      // 待下载地址
static std::string  g_newest;   // 远端版本号
static std::wstring g_wnew, g_wcur;

static std::wstring SelfDir() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    std::wstring s = p;
    size_t k = s.find_last_of(L'\\');
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

// 读 PyEditor.exe 的文件版本，比如 "1.5.0"
static std::string InstalledVer(const std::wstring& dir) {
    std::wstring exe = dir + L"\\PyEditor.exe";
    DWORD dummy = 0, sz = GetFileVersionInfoSizeW(exe.c_str(), &dummy);
    if (!sz) return std::string();
    std::vector<BYTE> buf(sz);
    if (!GetFileVersionInfoW(exe.c_str(), 0, sz, buf.data())) return std::string();
    VS_FIXEDFILEINFO* fi = NULL; UINT len = 0;
    if (VerQueryValueW(buf.data(), L"\\", (LPVOID*)&fi, &len) && fi) {
        char out[64];
        sprintf_s(out, "%u.%u.%u",
                  HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS));
        return std::string(out);
    }
    return std::string();
}

static int CmpVer(const std::string& a, const std::string& b) {
    int ai[4] = {0,0,0,0}, bi[4] = {0,0,0,0};
    int k = 0, cur = 0;
    for (size_t i = 0; i <= a.size() && k < 4; i++) {
        if (i == a.size() || a[i] == '.') { ai[k++] = cur; cur = 0; }
        else if (a[i] >= '0' && a[i] <= '9') cur = cur * 10 + (a[i] - '0');
    }
    k = 0; cur = 0;
    for (size_t i = 0; i <= b.size() && k < 4; i++) {
        if (i == b.size() || b[i] == '.') { bi[k++] = cur; cur = 0; }
        else if (b[i] >= '0' && b[i] <= '9') cur = cur * 10 + (b[i] - '0');
    }
    for (int i = 0; i < 4; i++) if (ai[i] != bi[i]) return ai[i] < bi[i] ? -1 : 1;
    return 0;
}

// 容忍 `"ver": "1.5.0"` 这种被格式化过的写法
static std::string Field(const std::string& js, const char* key) {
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
    size_t e = js.find('"', p);
    return (e == std::string::npos) ? std::string() : js.substr(p, e - p);
}

static std::string ReadText(const std::wstring& f) {
    std::string d;
    FILE* fp = NULL;
    if (_wfopen_s(&fp, f.c_str(), L"rb") == 0 && fp) {
        char b[8192]; size_t n;
        while ((n = fread(b, 1, sizeof(b), fp)) > 0) d.append(b, n);
        fclose(fp);
    }
    return d;
}

static void Say(const std::wstring& s) { if (g_txt) SetWindowTextW(g_txt, s.c_str()); }

static void PostStr(UINT msg, WPARAM w, std::string* p) {
    if (!PostMessageW(g_hw, msg, w, (LPARAM)p)) delete p;
}

// 后台：只把 update.json 取回来
static DWORD WINAPI CheckWork(LPVOID) {
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring jf = std::wstring(tmp) + L"pyedit_upd_check.json";
    // 三个源都问一遍，取版本号最高的：jsDelivr 缓存滞后时会一直回旧版本号，
    // 只看第一个源就会误判“已经是最新”
    std::string best, bestVer;
    std::string cur = InstalledVer(SelfDir());
    for (int i = 0; i < 3; i++) {
        DeleteFileW(jf.c_str());
        if (FAILED(URLDownloadToFileW(NULL, kJ[i], jf.c_str(), 0, NULL))) continue;
        std::string js = ReadText(jf);
        if (js.empty()) continue;
        std::string v = Field(js, "ver");
        if (v.empty()) continue;
        if (best.empty() || CmpVer(v, bestVer) > 0) { best = js; bestVer = v; }
        if (!cur.empty() && CmpVer(v, cur) > 0) break;
    }
    DeleteFileW(jf.c_str());
    PostStr(WM_UPD_INFO, best.empty() ? 0 : 1, new std::string(best));
    return 0;
}

// 后台：只下安装包
static DWORD WINAPI DownloadWork(LPVOID) {
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring sf = std::wstring(tmp) + L"PyEditSetup_" + g_wnew + L".exe";
    DeleteFileW(sf.c_str());
    std::wstring wurl(g_url.begin(), g_url.end());
    bool ok = SUCCEEDED(URLDownloadToFileW(NULL, wurl.c_str(), sf.c_str(), 0, NULL));
    if (ok) {
        WIN32_FILE_ATTRIBUTE_DATA fa;
        ZeroMemory(&fa, sizeof(fa));
        unsigned long long sz = 0;
        if (GetFileAttributesExW(sf.c_str(), GetFileExInfoStandard, &fa))
            sz = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
        if (sz < 3ull * 1024 * 1024) { DeleteFileW(sf.c_str()); ok = false; }
    }
    if (!ok) sf.clear();
    std::wstring* p = new std::wstring(sf);
    if (!PostMessageW(g_hw, WM_UPD_FILE, ok ? 1 : 0, (LPARAM)p)) delete p;
    return 0;
}

static void CloseSoon() { PostMessageW(g_hw, WM_CLOSE, 0, 0); }

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_hw = h;
        g_txt = CreateWindowExW(0, L"STATIC", L"正在检查更新…", WS_CHILD | WS_VISIBLE | SS_CENTER,
                                0, 0, 10, 10, h, NULL, NULL, NULL);
        HDC dc = GetDC(h);
        if (dc) {
            LOGFONTW lf; ZeroMemory(&lf, sizeof(lf));
            lf.lfHeight = -MulDiv(10, GetDeviceCaps(dc, LOGPIXELSY), 72);
            lf.lfWeight = FW_NORMAL;
            lstrcpynW(lf.lfFaceName, L"Microsoft YaHei UI", 32);
            ReleaseDC(h, dc);
            HFONT f = CreateFontIndirectW(&lf);
            SendMessageW(g_txt, WM_SETFONT, (WPARAM)f, TRUE);
        }
        HANDLE th = CreateThread(NULL, 0, CheckWork, NULL, 0, NULL);
        if (th) CloseHandle(th);
        SetTimer(h, 1, 120, NULL);
        return 0;
    }

    case WM_UPD_INFO: {
        // 主线程：拿到（或没拿到）update.json
        std::string* p = (std::string*)l;
        std::string js = p ? *p : std::string();
        delete p;
        if (w != 1 || js.empty()) {
            Say(L"连不上更新服务器");
            MessageBoxW(h, L"连不上更新服务器（没网或被墙）。\n\n可以过一会再试，或者直接去发布页看。",
                        L"检查更新", MB_OK | MB_ICONINFORMATION);
            CloseSoon();
            return 0;
        }
        std::string newest = Field(js, "ver");
        std::string cur = InstalledVer(SelfDir());
        if (newest.empty() || cur.empty()) {
            Say(L"版本信息读不出来");
            MessageBoxW(h, cur.empty()
                        ? L"读不到 PyEditor.exe 的版本号，可能文件被删了或损坏，建议重装一次。"
                        : L"更新信息格式不对，没法判断要不要更新。",
                        L"检查更新", MB_OK | MB_ICONWARNING);
            CloseSoon();
            return 0;
        }
        g_newest = newest;
        g_wnew.assign(newest.begin(), newest.end());
        g_wcur.assign(cur.begin(), cur.end());

        if (CmpVer(newest, cur) <= 0) {
            Say(L"已经是最新版本");
            std::wstring msg = L"已经是最新版本了（" + g_wcur + L"）。";
            MessageBoxW(h, msg.c_str(), L"检查更新", MB_OK | MB_ICONINFORMATION);
            CloseSoon();
            return 0;
        }

        std::wstring ask = L"有新版本 " + g_wnew + L"（现在是 " + g_wcur + L"）。\n\n现在安装吗？";
        if (MessageBoxW(h, ask.c_str(), L"发现新版本", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            CloseSoon();
            return 0;
        }

        g_url = Field(js, "setup");
        if (g_url.empty()) {
            Say(L"没有直链，打开下载页");
            ShellExecuteW(h, L"open", kPage, NULL, NULL, SW_SHOWNORMAL);
            CloseSoon();
            return 0;
        }
        Say(L"正在下载 " + g_wnew + L" …");
        {
            HANDLE th = CreateThread(NULL, 0, DownloadWork, NULL, 0, NULL);
            if (th) CloseHandle(th);
            else CloseSoon();
        }
        return 0;
    }

    case WM_UPD_FILE: {
        // 主线程：安装包下来了，交给安装程序
        std::wstring* p = (std::wstring*)l;
        std::wstring sf = p ? *p : std::wstring();
        delete p;
        if (w != 1 || sf.empty()) {
            Say(L"下载失败");
            MessageBoxW(h, L"安装包没下下来（网络问题）。要不要打开下载页自己装？",
                        L"更新失败", MB_OK | MB_ICONWARNING);
            ShellExecuteW(h, L"open", kPage, NULL, NULL, SW_SHOWNORMAL);
            CloseSoon();
            return 0;
        }
        Say(L"正在安装 " + g_wnew + L" …");
        // 真正替换文件的是安装程序：/silent-install <目录>，它自己会切到更新模式
        std::wstring params = L"/silent-install \"" + SelfDir() + L"\"";
        SHELLEXECUTEINFOW sei;
        ZeroMemory(&sei, sizeof(sei));
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
        sei.lpVerb = L"runas";
        sei.lpFile = sf.c_str();
        sei.lpParameters = params.c_str();
        sei.nShow = SW_HIDE;
        if (!ShellExecuteExW(&sei)) {
            wchar_t mm[700];
            swprintf_s(mm, L"启动安装程序失败（错误码 %lu）。\n\n安装包已经下好了：\n%ls",
                       GetLastError(), sf.c_str());
            MessageBoxW(h, mm, L"更新失败", MB_OK | MB_ICONERROR);
            CloseSoon();
            return 0;
        }
        if (sei.hProcess) CloseHandle(sei.hProcess);
        CloseSoon();
        return 0;
    }

    case WM_TIMER: {
        RECT rc; GetClientRect(g_hw, &rc);
        MoveWindow(g_txt, 16, rc.bottom / 2 - 14, rc.right - 32, 28, TRUE);
        return 0;
    }
    case WM_CLOSE:
        KillTimer(h, 1);
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmd, int nShow) {
    (void)prev; (void)cmd; (void)nShow;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    WNDCLASSW wc; ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = Proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"PyEditUpdaterWnd";
    RegisterClassW(&wc);

    int W = 420, H = 120;
    int x = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;
    HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"PyEditUpdaterWnd", L"检查更新",
                             WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, W, H, NULL, NULL, inst, NULL);
    if (!h) return 0;
    ShowWindow(h, SW_SHOWNORMAL);
    UpdateWindow(h);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}