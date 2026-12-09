// Updater.exe —— 只管“有没有新版本”这件事的小程序，没有自己的版本号
// 流程：读 update.json（raw → jsDelivr → gh-proxy）→ 跟同目录 PyEditor.exe 的文件版本比
//   · 远端更高：问一句，然后下载安装包，交给安装程序 /silent-install 装（真正替换文件的是安装程序）
//   · 一样高：提示已经是最新
// 它自己永远不替换自己；只有安装包里有更新版 Updater.exe 时（且本地不存在）才会被放进来。
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <urlmon.h>
#include <stdio.h>
#include <string>
#include <vector>

static const wchar_t* kJ[] = {
    L"https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
    L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/update.json",
    L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
};
static const wchar_t* kPage = L"https://github.com/1lbh1/python-editor";

static HWND g_hw = NULL, g_txt = NULL;

static std::wstring SelfDir() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    std::wstring s = p;
    size_t k = s.find_last_of(L'\\');
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

// 读 PyEditor.exe 的文件版本，比如 "1.4.8"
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

static std::string Field(const std::string& js, const char* key) {
    std::string k = std::string("\"") + key + "\":\"";
    size_t p = js.find(k);
    if (p == std::string::npos) return std::string();
    p += k.size();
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

static DWORD WINAPI Work(LPVOID) {
    std::wstring dir = SelfDir();
    Say(L"正在检查更新…");
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring jf = std::wstring(tmp) + L"pyedit_upd_check.json";

    std::string js;
    for (int i = 0; i < 3 && js.empty(); i++) {
        DeleteFileW(jf.c_str());
        if (SUCCEEDED(URLDownloadToFileW(NULL, kJ[i], jf.c_str(), 0, NULL))) js = ReadText(jf);
    }
    DeleteFileW(jf.c_str());
    if (js.empty()) {
        MessageBoxW(g_hw, L"连不上更新服务器（没网或被墙）。\n\n可以过一会再试，或者直接去发布页看。",
                    L"检查更新", MB_OK | MB_ICONINFORMATION);
        PostMessageW(g_hw, WM_CLOSE, 0, 0);
        return 0;
    }
    std::string newest = Field(js, "ver");
    std::string cur = InstalledVer(dir);
    if (newest.empty() || cur.empty()) {
        MessageBoxW(g_hw, L"版本信息读不出来，没法判断要不要更新。", L"检查更新", MB_OK | MB_ICONWARNING);
        PostMessageW(g_hw, WM_CLOSE, 0, 0);
        return 0;
    }
    std::wstring wnew(newest.begin(), newest.end());
    std::wstring wcur(cur.begin(), cur.end());

    if (CmpVer(newest, cur) <= 0) {
        std::wstring m = L"已经是最新版本了（" + wcur + L"）。";
        MessageBoxW(g_hw, m.c_str(), L"检查更新", MB_OK | MB_ICONINFORMATION);
        PostMessageW(g_hw, WM_CLOSE, 0, 0);
        return 0;
    }

    std::wstring ask = L"有新版本 " + wnew + L"（现在是 " + wcur + L"）。\n\n现在安装吗？";
    if (MessageBoxW(g_hw, ask.c_str(), L"发现新版本", MB_YESNO | MB_ICONQUESTION) != IDYES) {
        PostMessageW(g_hw, WM_CLOSE, 0, 0);
        return 0;
    }

    std::string url = Field(js, "setup");
    if (url.empty()) {
        ShellExecuteW(g_hw, L"open", kPage, NULL, NULL, SW_SHOWNORMAL);
        PostMessageW(g_hw, WM_CLOSE, 0, 0);
        return 0;
    }

    Say(L"正在下载 " + wnew + L" …");
    std::wstring sf = std::wstring(tmp) + L"PyEditSetup_" + wnew + L".exe";
    DeleteFileW(sf.c_str());
    std::wstring wurl(url.begin(), url.end());
    HRESULT hr = URLDownloadToFileW(NULL, wurl.c_str(), sf.c_str(), 0, NULL);
    WIN32_FILE_ATTRIBUTE_DATA fa;
    ZeroMemory(&fa, sizeof(fa));
    bool ok = SUCCEEDED(hr) && GetFileAttributesExW(sf.c_str(), GetFileExInfoStandard, &fa);
    unsigned long long sz = ok ? (((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow) : 0;
    if (!ok || sz < 3ull * 1024 * 1024) {
        DeleteFileW(sf.c_str());
        MessageBoxW(g_hw, L"安装包没下下来（网络问题）。要不要打开下载页自己装？",
                    L"更新失败", MB_OK | MB_ICONWARNING);
        ShellExecuteW(g_hw, L"open", kPage, NULL, NULL, SW_SHOWNORMAL);
        PostMessageW(g_hw, WM_CLOSE, 0, 0);
        return 0;
    }

    Say(L"正在安装 " + wnew + L" …");
    // 真正替换文件的是安装程序：/silent-install <目录>，它自己会切到更新模式
    std::wstring params = L"/silent-install \"" + dir + L"\"";
    SHELLEXECUTEINFOW sei;
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";
    sei.lpFile = sf.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) {
        wchar_t m[256];
        swprintf_s(m, L"启动安装程序失败（错误码 %lu）。", GetLastError());
        MessageBoxW(g_hw, m, L"更新失败", MB_OK | MB_ICONERROR);
        PostMessageW(g_hw, WM_CLOSE, 0, 0);
        return 0;
    }
    if (sei.hProcess) CloseHandle(sei.hProcess);
    PostMessageW(g_hw, WM_CLOSE, 0, 0);
    return 0;
}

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
        CreateThread(NULL, 0, Work, NULL, 0, NULL);
        SetTimer(h, 1, 120, NULL);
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