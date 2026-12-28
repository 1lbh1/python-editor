// Updater.exe —— 检查有没有新版本、把安装包下下来交给安装程序
//
// 这一版把界面整个重做了：跟随设置里的主题（浅色/深色/自定义 + 强调色 + 直角圆角），
// 自绘窗口，下载时有真实进度条（按 Content-Length 算，不再是干巴巴一行字）。
// 以前用 URLDownloadToFile 取不到进度，进度条根本画不出来，只能干等。
//
// 线程约定：窗口、弹框只有主线程能碰。网络和下载都在后台线程，进度用 PostMessage 回主线程。
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlwapi.h>
#include <shellapi.h>
#include <wininet.h>
#include <wincrypt.h>
#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER (WM_USER + 1)
#endif
#include <stdio.h>
#include <string>
#include <vector>
#include <math.h>

#include "theme.h"
#include "updjson.h"
#include "verfile.h"

static void UpdLog(const std::string& line);   // 定义在后面，这里先用

// 五份更新信息：明文 update.json + 两份「两段 base64、顺序相反」的加密版，各带两个入口

// CDN（jsDelivr / raw）会按完整 URL 缓存，purge 经常清不掉老对象，
// 请求时带一个时间戳就能每次都落到新对象上，避免“更新过一次就再也查不到更新”。
// time() 需要 <ctime>；Windows 头文件不保证带进来
#include <ctime>
static std::wstring BustCache(const std::wstring& u) {
    if (u.find(L"?") != std::wstring::npos) return u;
    return u + L"?t=" + std::to_wstring((long long)time(NULL));
}

static const wchar_t* kJ[] = {
    L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/update2.json",
    L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update3.json",
    L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/update.json",
    L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
    L"https://raw.githubusercontent.com/1lbh1/python-editor/main/update.json",
};
static const wchar_t* kPage = L"https://github.com/1lbh1/python-editor";

// 公开 Beta 专属更新源：独立 TXT 清单 beta_latest.txt（jsDelivr 允许一点缓存延迟）
static const wchar_t* kBetaJ[] = {
    L"https://cdn.jsdelivr.net/gh/1lbh1/python-editor@main/beta_latest.txt",
    L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/beta_latest.txt",
    L"https://raw.githubusercontent.com/1lbh1/python-editor/main/beta_latest.txt",
};
// 内测专属实时更新源：beta_internal_latest.txt，直拉 raw / gh-proxy 实时内容，不走 jsDelivr 缓存
static const wchar_t* kBetaIntJ[] = {
    L"https://gh-proxy.com/https://raw.githubusercontent.com/1lbh1/python-editor/main/beta_internal_latest.txt",
    L"https://raw.githubusercontent.com/1lbh1/python-editor/main/beta_internal_latest.txt",
};
// 两个 Beta 密钥的 SHA-256（密钥 1 公开 Beta；密钥 2 内测实时源）
static const char* kKeyHash1 = "48c49c4090deb780a3c276aa2f7b4426f0d3bab27d2ba0f86fc211f5a5dd9b0c";
static const char* kKeyHash2 = "80e7adfa8361a3a4997b26bfd3b6095131502394fdef33e2b58f5d48ff38ed57";
// 打开「更新源设置」窗口所需的命令行参数哈希（--updcfg=<哈希>）
static const char* kCfgParamHash = "06f4a08e7ee6a19dc209faa266a789a19bdd46a2181bfc0beb0bfbb31fa6f4f3";

#define WM_UPD_INFO (WM_APP + 1)   // wParam: 1 拿到 / 0 失败；lParam = new std::string(json)
#define WM_UPD_PCT  (WM_APP + 2)   // wParam: 百分比（-1 表示总长度未知）；lParam: 1 有确定总长
#define WM_UPD_FILE (WM_APP + 3)   // wParam: 1 成功 / 0 失败；lParam = new std::wstring(路径)

// ── 配色（跟三端统一）───────────────────────────────────────────
static COLORREF C_BG, C_CARD, C_BORDER, C_TEXT, C_DIM, C_ACCENT, C_ACCENT_HI, C_TRACK;

static int g_dpi = 96;
static int S(int v) { return MulDiv(v, g_dpi, 96); }

static void LoadPalette() {
    int mode = theme::LoadMode();
    bool light = theme::EffectiveLight(mode);
    C_ACCENT = theme::LoadAccent();
    C_ACCENT_HI = theme::Shade(C_ACCENT, light ? -18 : 24);
    if (mode == THEME_CUSTOM) {
        COLORREF c = theme::LoadCustomColor();
        C_BG = c;
        C_CARD = theme::Shade(c, light ? -12 : 12);
        C_BORDER = theme::Shade(c, light ? -30 : 36);
        C_TRACK = theme::Shade(c, light ? -24 : 26);
        C_TEXT = light ? RGB(28, 32, 40) : RGB(232, 234, 240);
        C_DIM = light ? RGB(108, 116, 128) : RGB(150, 155, 168);
    } else if (light) {
        C_BG = RGB(247, 248, 250);
        C_CARD = RGB(255, 255, 255);
        C_BORDER = RGB(216, 221, 229);
        C_TRACK = RGB(228, 232, 238);
        C_TEXT = RGB(28, 32, 40);
        C_DIM = RGB(112, 120, 132);
    } else {
        C_BG = RGB(26, 28, 34);
        C_CARD = RGB(38, 41, 49);
        C_BORDER = RGB(60, 64, 76);
        C_TRACK = RGB(54, 58, 68);
        C_TEXT = RGB(228, 230, 236);
        C_DIM = RGB(146, 151, 164);
    }
}

// ── 状态 ────────────────────────────────────────────────────────
enum { ST_CHECK = 0, ST_UPTODATE, ST_NEW, ST_DOWN, ST_DONE, ST_FAIL, ST_INSTALLED };

static HWND g_hw = NULL;
static HFONT g_fTitle = NULL, g_fState = NULL, g_fBody = NULL, g_fBtn = NULL;
static int  g_state = ST_CHECK;
static int  g_pct = 0, g_known = 0;
static int  g_hover = 0;           // 1 主按钮 / 2 次按钮 / 3 关闭
static volatile LONG g_cancel = 0;
static std::string  g_url, g_newest, g_sha;   // g_sha: manifest 里的 sha256，空表示这版清单没带
static std::wstring g_wnew, g_wcur, g_err;
static HBRUSH g_brBg = NULL;

static std::wstring SelfDir() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    std::wstring s = p;
    size_t k = s.find_last_of(L'\\');
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

static std::string VerOfExe(const std::wstring& exe);

static std::wstring RegInstallDir() {
    HKEY k = NULL;
    std::wstring out;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PyEditor",
                      0, KEY_READ, &k) == ERROR_SUCCESS) {
        wchar_t b[MAX_PATH * 2] = L"";
        DWORD sz = sizeof(b), ty = 0;
        if (RegQueryValueExW(k, L"InstallLocation", NULL, &ty, (LPBYTE)b, &sz) == ERROR_SUCCESS)
            out = b;
        RegCloseKey(k);
    }
    return out;
}

// 先找自己所在目录，再问注册表，最后猜默认安装位置。
// Updater 被单独拷出来用的时候，前一条必然落空，不至于直接判「读不到版本」。
static std::string InstalledVer(const std::wstring& dir) {
    // 先看安装目录里的 version.json：那是安装程序写的完整四段版本号。
    // 以前只认 exe 的版本资源，而资源里第四段一直是 0，所以 1.7.3.1 和 1.7.3.2
    // 在更新器眼里都是「1.7.3」，装完新版照样喊有新版本，像个复读机。
    {
        HANDLE f = CreateFileW((dir + L"\\version.json").c_str(), GENERIC_READ,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD sz = GetFileSize(f, NULL);
            std::string body;
            if (sz != INVALID_FILE_SIZE && sz > 0 && sz < 65536) {
                body.resize(sz);
                DWORD got = 0;
                ReadFile(f, &body[0], sz, &got, NULL);
                body.resize(got);
            }
            CloseHandle(f);
            std::string v = VerParseBlob(body);
            if (!v.empty()) { UpdLog("version.json ver=" + v); return v; }
            UpdLog("version.json unparsable len=" + std::to_string(body.size()));
        }
    }
    std::string v = VerOfExe(dir + L"\\PyEditor.exe");
    if (!v.empty()) return v;
    std::wstring rd = RegInstallDir();
    if (!rd.empty()) {
        v = VerOfExe(rd + L"\\PyEditor.exe");
        if (!v.empty()) return v;
    }
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    if (lad[0]) {
        v = VerOfExe(std::wstring(lad) + L"\\Programs\\PyEditor\\PyEditor.exe");
        if (!v.empty()) return v;
    }
    return std::string();
}

static std::string VerOfExe(const std::wstring& exe) {
    DWORD dummy = 0, sz = GetFileVersionInfoSizeW(exe.c_str(), &dummy);
    if (!sz) return std::string();
    std::vector<BYTE> buf(sz);
    if (!GetFileVersionInfoW(exe.c_str(), 0, sz, buf.data())) return std::string();
    VS_FIXEDFILEINFO* fi = NULL; UINT len = 0;
    if (VerQueryValueW(buf.data(), L"\\", (LPVOID*)&fi, &len) && fi) {
        char out[64];
        // 四段都取出来：第四段藏在 dwFileVersionLS 的低位，以前漏了它，
        // 1.7.3.1 / 1.7.3.2 就分不出来
        sprintf_s(out, "%u.%u.%u.%u",
                  HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS),
                  HIWORD(fi->dwFileVersionLS), LOWORD(fi->dwFileVersionLS));
        return std::string(out);
    }
    return std::string();
}

static int CmpVer(const std::string& a, const std::string& b) {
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
    std::string o;
    while (p < js.size()) {
        char c = js[p];
        if (c == '"') break;
        if (c == '\\' && p + 1 < js.size()) {
            char n = js[p + 1];
            switch (n) {
                case 'n': o += '\n'; break;
                case 'r': o += '\r'; break;
                case 't': o += '\t'; break;
                case 'b': o += '\b'; break;
                case 'f': o += '\f'; break;
                case 'u': {                       // \uXXXX：够用的最小实现
                    if (p + 5 < js.size()) {
                        unsigned cp = 0;
                        for (int k = 2; k < 6; k++) {
                            char h = js[p + k];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                        }
                        if (cp < 0x80) o += (char)cp;
                        else if (cp < 0x800) {
                            o += (char)(0xC0 | (cp >> 6));
                            o += (char)(0x80 | (cp & 0x3F));
                        } else {
                            o += (char)(0xE0 | (cp >> 12));
                            o += (char)(0x80 | ((cp >> 6) & 0x3F));
                            o += (char)(0x80 | (cp & 0x3F));
                        }
                        p += 6;
                        continue;
                    }
                    break;
                }
                default: o += n; break;
            }
            p += 2;
            continue;
        }
        o += c;
        p++;
    }
    return o;
}

// ── HTTP（WinINet：带超时，也不会像 urlmon 那样把线程挂死）────────
// 会话和请求必须成对关闭，以前只留一个静态 lastSes，最后一次永远关不掉。
// 这里两个句柄一起交出去，用完 CloseUrl 一次性收干净。
struct UrlConn {
    HINTERNET ses = NULL;
    HINTERNET req = NULL;
    bool ok() const { return req != NULL; }
};

static UrlConn OpenUrl(const std::wstring& url) {
    UrlConn c;
    HINTERNET ses = InternetOpenW(L"PyEditUpdater/1.1", INTERNET_OPEN_TYPE_PRECONFIG,
                                  NULL, NULL, 0);
    if (!ses) return c;
    DWORD to = 15000;
    InternetSetOptionW(ses, INTERNET_OPTION_CONNECT_TIMEOUT, &to, sizeof(to));
    InternetSetOptionW(ses, INTERNET_OPTION_RECEIVE_TIMEOUT, &to, sizeof(to));
    DWORD flags = INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE |
                  INTERNET_FLAG_KEEP_CONNECTION;
    HINTERNET r = InternetOpenUrlW(ses, url.c_str(), NULL, 0, flags, 0);
    if (!r) { InternetCloseHandle(ses); return c; }
    c.ses = ses;
    c.req = r;
    return c;
}

static void CloseUrl(UrlConn& c) {
    if (c.req) { InternetCloseHandle(c.req); c.req = NULL; }
    if (c.ses) { InternetCloseHandle(c.ses); c.ses = NULL; }
}

static bool GetText(const std::wstring& url, std::string& out, int* httpCode = NULL) {
    UrlConn c = OpenUrl(url);
    if (!c.ok()) return false;
    if (httpCode) {
        DWORD sc = 0, sl = sizeof(sc);
        if (HttpQueryInfoW(c.req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &sc, &sl, NULL))
            *httpCode = (int)sc;
    }
    char buf[4096];
    DWORD rd = 0;
    out.clear();
    while (InternetReadFile(c.req, buf, sizeof(buf), &rd) && rd > 0) {
        out.append(buf, rd);
        if (out.size() > 1u << 20) break;
    }
    CloseUrl(c);
    return !out.empty();
}

static unsigned long long ContentLength(HINTERNET r) {
    wchar_t cl[64] = L"";
    DWORD cbl = sizeof(cl), idx = 0;
    if (HttpQueryInfoW(r, HTTP_QUERY_CONTENT_LENGTH, cl, &cbl, &idx))
        return _wcstoui64(cl, NULL, 10);
    return 0;
}

// ── SHA-256（走 CryptoAPI，不自己写轮函数）──────────────────────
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

static std::string LowerAscii(std::string v) {
    for (auto& c : v) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return v;
}

// 更新过程中的问题都往这个文件里落一行，排查时不用靠猜
static void UpdLog(const std::string& line) {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    if (!lad[0]) return;
    std::wstring dir = std::wstring(lad) + L"\\PyEditor\\logs";
    CreateDirectoryW((std::wstring(lad) + L"\\PyEditor").c_str(), NULL);
    CreateDirectoryW(dir.c_str(), NULL);
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t name[MAX_PATH] = L"";
    swprintf_s(name, L"%s\\updater-%04d%02d%02d.log", dir.c_str(), st.wYear, st.wMonth, st.wDay);
    HANDLE f = CreateFileW(name, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    char head[32];
    sprintf_s(head, "[%02d:%02d:%02d] ", st.wHour, st.wMinute, st.wSecond);
    DWORD wr = 0;
    SetFilePointer(f, 0, NULL, FILE_END);
    WriteFile(f, head, (DWORD)strlen(head), &wr, NULL);
    WriteFile(f, line.data(), (DWORD)line.size(), &wr, NULL);
    WriteFile(f, "\r\n", 2, &wr, NULL);
    CloseHandle(f);
}

// 第二个参数返回失败原因，调用方据此区分「没网」和「包不对」
static bool DownloadFile(const std::wstring& url, const std::wstring& dst, std::wstring* why) {
    UrlConn c = OpenUrl(url);
    if (!c.ok()) { if (why) *why = L"net"; return false; }
    DWORD sc = 0, sl = sizeof(sc);
    if (HttpQueryInfoW(c.req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &sc, &sl, NULL) && sc != 200) {
        CloseUrl(c);
        if (why) *why = L"http" + std::to_wstring(sc);
        UpdLog("download http " + std::to_string(sc));
        return false;
    }
    unsigned long long total = ContentLength(c.req);
    HANDLE f = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) { CloseUrl(c); if (why) *why = L"file"; return false; }

    PostMessageW(g_hw, WM_UPD_PCT, 0, (LPARAM)(total ? 1 : 0));

    std::vector<char> buf(64 * 1024);
    unsigned long long got = 0;
    bool ok = true;
    for (;;) {
        if (InterlockedCompareExchange(&g_cancel, 0, 0) != 0) { ok = false; if (why) *why = L"cancel"; break; }
        DWORD rd = 0;
        if (!InternetReadFile(c.req, buf.data(), (DWORD)buf.size(), &rd)) {
            ok = false; if (why) *why = L"net"; break;
        }
        if (rd == 0) break;
        DWORD wr = 0;
        WriteFile(f, buf.data(), rd, &wr, NULL);
        got += rd;
        int pct = total ? (int)(got * 100 / total) : 0;
        if (pct > 99) pct = 99;
        PostMessageW(g_hw, WM_UPD_PCT, (WPARAM)pct, (LPARAM)(total ? 1 : 0));
    }
    CloseHandle(f);
    CloseUrl(c);

    if (!ok) { DeleteFileW(dst.c_str()); return false; }
    if (got < 3ull * 1024 * 1024) {
        UpdLog("download too small: " + std::to_string(got));
        DeleteFileW(dst.c_str());
        if (why) *why = L"size";
        return false;
    }
    // 清单给了哈希就必须对得上；CDN 缓存错包、下到半截、被人换过包，都在这一步拦下
    if (!g_sha.empty()) {
        std::string h = Sha256HexFile(dst);
        std::string want = LowerAscii(g_sha);
        if (h != want) {
            UpdLog("sha mismatch got=" + h + " want=" + want);
            DeleteFileW(dst.c_str());
            if (why) *why = L"sha";
            return false;
        }
        UpdLog("sha ok " + h);
    } else {
        UpdLog("sha256 absent in manifest, skip verify (size=" + std::to_string(got) + ")");
    }
    return true;
}

// ── 更新通道与密钥 / 参数工具 ─────────────────────────────────────
static std::wstring PrefsIniPath() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    return std::wstring(lad) + L"\\PyEditor\\prefs.ini";
}

static std::string ReadPrefRaw() {
    HANDLE f = CreateFileW(PrefsIniPath().c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return std::string();
    DWORD sz = GetFileSize(f, NULL);
    std::string body;
    if (sz != INVALID_FILE_SIZE && sz > 0 && sz < 262144) {
        body.resize(sz);
        DWORD got = 0;
        ReadFile(f, &body[0], sz, &got, NULL);
        body.resize(got);
    }
    CloseHandle(f);
    return body;
}

static std::string ReadUpdateChan() {
    std::string body = ReadPrefRaw();
    std::string k = "updatechan=";
    size_t q = 0;
    while ((q = body.find(k, q)) != std::string::npos) {
        if (q == 0 || body[q - 1] == '\n' || body[q - 1] == '\r') {
            size_t e = body.find_first_of("\r\n", q);
            std::string v = body.substr(q + k.size(),
                                        e == std::string::npos ? std::string::npos : e - q - k.size());
            while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
            if (v == "beta" || v == "beta_internal") return v;
            return "stable";
        }
        q += k.size();
    }
    return "stable";
}

// 只改 prefs.ini 里的某一个键（按原始字节替换/追加，其它配置一行不动）
static bool WritePrefKeyRaw(const std::string& key, const std::string& val) {
    std::wstring dir = PrefsIniPath();
    size_t bs = dir.find_last_of(L'\\');
    if (bs != std::wstring::npos) CreateDirectoryW(dir.substr(0, bs).c_str(), NULL);
    std::string body = ReadPrefRaw();
    std::string pat = key + "=";
    size_t q = 0; bool replaced = false;
    while ((q = body.find(pat, q)) != std::string::npos) {
        if (q == 0 || body[q - 1] == '\n' || body[q - 1] == '\r') {
            size_t e = body.find_first_of("\r\n", q);
            std::string tail = (e == std::string::npos) ? std::string() : body.substr(e);
            body = body.substr(0, q) + pat + val + tail;
            replaced = true;
            break;
        }
        q += pat.size();
    }
    if (!replaced) {
        if (!body.empty() && body.back() != '\n' && body.back() != '\r') body += "\r\n";
        body += pat + val + "\r\n";
    }
    HANDLE f = CreateFileW(dir.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = WriteFile(f, body.data(), (DWORD)body.size(), &wr, NULL);
    CloseHandle(f);
    return ok == TRUE;
}

static std::string Sha256HexBytes(const std::string& data) {
    HCRYPTPROV prov = 0;
    HCRYPTHASH h = 0;
    std::string out;
    if (!CryptAcquireContextW(&prov, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return out;
    if (CryptCreateHash(prov, CALG_SHA_256, 0, 0, &h)) {
        if (CryptHashData(h, (const BYTE*)data.data(), (DWORD)data.size(), 0)) {
            BYTE dig[32]; DWORD len = 32;
            if (CryptGetHashParam(h, HP_HASHVAL, dig, &len, 0) && len == 32) {
                static const char* hx = "0123456789abcdef";
                for (int i = 0; i < 32; i++) { out.push_back(hx[dig[i] >> 4]); out.push_back(hx[dig[i] & 15]); }
            }
        }
        CryptDestroyHash(h);
    }
    CryptReleaseContext(prov, 0);
    return out;
}

static std::string WideToU8(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), NULL, 0, NULL, NULL);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, NULL, NULL);
    return s;
}

static std::string LowerTrim(const std::string& s) {
    std::string t = s;
    while (!t.empty() && (t.front() == ' ' || t.front() == '\t' || t.front() == '"' || t.front() == '\r' || t.front() == '\n')) t.erase(t.begin());
    while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '"' || t.back() == '\r' || t.back() == '\n')) t.pop_back();
    for (size_t i = 0; i < t.size(); i++) if (t[i] >= 'A' && t[i] <= 'Z') t[i] += 32;
    return t;
}

// 输入可以是口令短语或 64 位 SHA-256 哈希；返回 1=密钥1(公开Beta)，2=密钥2(内测)，0=无效
static int VerifyBetaKeyInput(const std::wstring& inW) {
    std::wstring w = inW;
    while (!w.empty() && (w.front() == L' ' || w.front() == L'\t')) w.erase(w.begin());
    while (!w.empty() && (w.back() == L' ' || w.back() == L'\t' || w.back() == L'\r' || w.back() == L'\n')) w.pop_back();
    if (w.empty()) return 0;
    std::string u8 = WideToU8(w);
    std::string lo = LowerTrim(u8);
    bool isHex64 = (lo.size() == 64);
    if (isHex64) for (char c : lo) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) { isHex64 = false; break; }
    if (isHex64) {
        if (lo == kKeyHash1) return 1;
        if (lo == kKeyHash2) return 2;
    }
    std::string h = Sha256HexBytes(u8);
    if (h == kKeyHash1) return 1;
    if (h == kKeyHash2) return 2;
    return 0;
}

// 本地有没有「已装 Beta 安装包」的票证标记（由带票 Beta 安装包安装成功后写入）
static bool HasBetaLicense() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    if (lad[0] && PathFileExistsW((std::wstring(lad) + L"\\PyEditor\\beta_channel.lic").c_str())) return true;
    if (PathFileExistsW((SelfDir() + L"\\beta_channel.lic").c_str())) return true;
    return false;
}

// 兼容明文 JSON、加密 JSON 以及 Beta TXT（key=value 逐行）三种格式，统一返回明文 JSON
static std::string NormalizeAnyManifest(const std::string& raw) {
    std::string norm = updjson::Normalize(raw);
    if (!norm.empty()) return norm;
    std::string ver, setup, sha, size, note;
    size_t p = 0;
    while (p <= raw.size()) {
        size_t e = raw.find_first_of("\r\n", p);
        std::string line = raw.substr(p, e == std::string::npos ? std::string::npos : e - p);
        size_t eq = line.find('=');
        if (eq != std::string::npos) {
            std::string k = line.substr(0, eq);
            std::string v = line.substr(eq + 1);
            while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.pop_back();
            while (!k.empty() && (k.back() == ' ' || k.back() == '\t')) k.pop_back();
            if (k == "ver") ver = v;
            else if (k == "setup") setup = v;
            else if (k == "sha256") sha = v;
            else if (k == "size") size = v;
            else if (k == "note") note = v;
        }
        if (e == std::string::npos) break;
        p = e + 1;
    }
    if (ver.empty()) return std::string();
    auto esc = [](std::string x) {
        std::string o;
        for (char c : x) { if (c == '"') o += "'"; else if (c == '\\') continue; else o += c; }
        return o;
    };
    std::string js = "{\"ver\":\"" + esc(ver) + "\",\"setup\":\"" + esc(setup) +
                     "\",\"sha256\":\"" + esc(sha) + "\"";
    if (!size.empty()) js += ",\"size\":\"" + esc(size) + "\"";
    if (!note.empty()) js += ",\"note\":\"" + esc(note) + "\"";
    js += "}";
    return js;
}

static void ClearUpdateStampAfterSwitch() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    if (!lad[0]) return;
    std::wstring d = std::wstring(lad) + L"\\PyEditor";
    DeleteFileW((d + L"\\update.state").c_str());
    DeleteFileW((d + L"\\lastupd.txt").c_str());
}

// ── 后台线程 ────────────────────────────────────────────────────
// 统一的一轮「问所有源」，顺手记诊断，出错时能看清是哪个源、哪一步
static std::string QuerySources(const std::string& cur, const std::string& skip,
                                std::string& bestVer, bool& anyNet, bool& anyParse) {
    std::string best;
    anyNet = false;
    anyParse = false;
    std::string chan = ReadUpdateChan();
    int nsrc = 5;
    const wchar_t* const* srcList = kJ;
    if (chan == "beta") { nsrc = 3; srcList = kBetaJ; }
    else if (chan == "beta_internal") { nsrc = 2; srcList = kBetaIntJ; }
    UpdLog("update channel = " + chan);
    for (int i = 0; i < nsrc; i++) {
        std::string js;
        int code = 0;
        bool got = GetText(BustCache(srcList[i]), js, &code);
        if (!got) {
            anyNet = true;
            UpdLog("src" + std::to_string(i) + " net fail http=" + std::to_string(code));
            continue;
        }
        std::string norm = NormalizeAnyManifest(js);
        if (norm.empty()) {
            anyParse = true;
            UpdLog("src" + std::to_string(i) + " parse fail len=" + std::to_string(js.size()) +
                   " http=" + std::to_string(code));
            continue;
        }
        std::string v = Field(norm, "ver");
        if (v.empty()) {
            anyParse = true;
            UpdLog("src" + std::to_string(i) + " no ver field");
            continue;
        }
        UpdLog("src" + std::to_string(i) + " ok ver=" + v);
        if (!skip.empty() && CmpVer(v, skip) == 0) continue;   // 回退掉的版本别再推
        if (best.empty() || CmpVer(v, bestVer) > 0) { best = norm; bestVer = v; }
        if (!cur.empty() && CmpVer(v, cur) > 0) break;   // 已经比本机高，后面不用问了
    }

    // 五个源全躺了：退一步读安装目录里自带的那份 update.json。
    // 只在正式通道回退本地正式清单；Beta / 内测通道断网时不回退正式包，免得误把 Beta 刷回正式版。
    if (best.empty() && chan == "stable") {
        HANDLE f = CreateFileW((SelfDir() + L"\\update.json").c_str(), GENERIC_READ,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD sz = GetFileSize(f, NULL);
            std::string body;
            if (sz != INVALID_FILE_SIZE && sz > 0 && sz < 262144) {
                body.resize(sz);
                DWORD got = 0;
                ReadFile(f, &body[0], sz, &got, NULL);
                body.resize(got);
            }
            CloseHandle(f);
            std::string norm = updjson::Normalize(body);
            std::string v = Field(norm, "ver");
            if (!v.empty()) {
                UpdLog("local update.json ver=" + v);
                best = norm; bestVer = v;
            }
        }
    }
    return best;
}

static DWORD WINAPI CheckWork(LPVOID) {
    std::string bestVer, cur = InstalledVer(SelfDir());
    bool anyNet = false, anyParse = false;
    std::string best = QuerySources(cur, std::string(), bestVer, anyNet, anyParse);
    if (best.empty() && anyParse && !anyNet) best = "!PARSE";   // 让 UI 知道是格式坏了，不是没网
    std::string* p = new std::string(best);
    if (!PostMessageW(g_hw, WM_UPD_INFO, best.empty() ? 0 : 1, (LPARAM)p)) delete p;
    return 0;
}

static DWORD WINAPI DownloadWork(LPVOID) {
    wchar_t tmp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tmp);
    std::wstring sf = std::wstring(tmp) + L"PyEditSetup_" + g_wnew + L".exe";
    DeleteFileW(sf.c_str());
    std::wstring wurl(g_url.begin(), g_url.end());
    std::wstring why;
    bool ok = DownloadFile(wurl, sf, &why);
    if (!ok && why != L"net") {
        // sha 不对 / 大小不对，多半是 CDN 第一下还是旧包或者只给了一半。
        // 隔一分钟再要一次基本就能拿到新的，比让用户自己点重试靠谱。
        UpdLog("retry download after " + std::string(why.begin(), why.end()));
        Sleep(2500);
        DeleteFileW(sf.c_str());
        why.clear();
        ok = DownloadFile(wurl, sf, &why);
    }
    if (!ok) {
        sf = why;          // 借用这个字段把失败原因带回 UI
    }
    std::wstring* p = new std::wstring(sf);
    if (!PostMessageW(g_hw, WM_UPD_FILE, ok ? 1 : 0, (LPARAM)p)) delete p;
    return 0;
}

// ── 布局 ────────────────────────────────────────────────────────
struct Layout {
    RECT card, btnMain, btnSub, btnX, bar;
};
static Layout L;

static void CalcLayout(HWND h) {
    RECT rc;
    GetClientRect(h, &rc);
    L.card = rc;
    L.btnX.left = rc.right - S(44); L.btnX.top = S(10);
    L.btnX.right = rc.right - S(12); L.btnX.bottom = S(42);

    int bw = S(112), bh = S(38), gap = S(10);
    L.btnMain.right = rc.right - S(24);
    L.btnMain.left = L.btnMain.right - bw;
    L.btnMain.top = rc.bottom - S(24) - bh;
    L.btnMain.bottom = rc.bottom - S(24);
    L.btnSub.right = L.btnMain.left - gap;
    L.btnSub.left = L.btnSub.right - bw;
    L.btnSub.top = L.btnMain.top;
    L.btnSub.bottom = L.btnMain.bottom;

    L.bar.left = S(28);
    L.bar.right = rc.right - S(28);
    L.bar.top = rc.bottom - S(24) - bh - S(46);
    L.bar.bottom = L.bar.top + S(8);
}

static void CenterCard(HWND h) {
    RECT pr = { 0, 0, 0, 0 };
    if (GetWindowRect(h, &pr)) { /* 保持原地 */ }
}

// ── 绘制 ────────────────────────────────────────────────────────
static void Fill(HDC dc, const RECT& r, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

static void RoundFill(HDC dc, const RECT& r, int rad, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    HGDIOBJ ob = SelectObject(dc, b);
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, rad, rad);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(b);
}

static void TextIn(HDC dc, const std::wstring& s, RECT r, COLORREF c, HFONT f, UINT fmt) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    HGDIOBJ of = SelectObject(dc, f);
    DrawTextW(dc, s.c_str(), -1, &r, fmt | DT_NOPREFIX);
    SelectObject(dc, of);
}

static void DrawUI(HWND h) {
    PAINTSTRUCT ps;
    HDC dc0 = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) { EndPaint(h, &ps); return; }

    // 双缓冲：整张卡片先在内存里画完，最后一次贴到窗口上。
    // 之前直接画在窗口 DC 上，局部重绘（比如按钮悬停）时圆角按钮外侧的四个角
    // 不在脏区里，就留着上一次的像素 —— 看着就是「按钮缺几个角、发白、乱闪」。
    HDC dc = CreateCompatibleDC(dc0);
    HBITMAP bmp = CreateCompatibleBitmap(dc0, rc.right, rc.bottom);
    HGDIOBJ obmp = SelectObject(dc, bmp);
    Fill(dc, rc, C_BG);          // 先整块铺底，四个角绝不漏白

    // 整个窗口就是一张卡片：圆角背景 + 一道细边
    int rad = theme::LoadRound() ? S(14) : 0;
    RoundFill(dc, rc, rad, C_BG);
    HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, 0, 0, rc.right, rc.bottom, rad, rad);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(pen);

    // 标题
    RECT tr = { S(28), S(18), rc.right - S(56), S(50) };
    TextIn(dc, L"检查更新", tr, C_TEXT, g_fTitle, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    // 关闭按钮
    if (g_hover == 3) RoundFill(dc, L.btnX, S(6), C_TRACK);
    {
        int cx = (L.btnX.left + L.btnX.right) / 2, cy = (L.btnX.top + L.btnX.bottom) / 2;
        int d = S(5);
        HPEN xp = CreatePen(PS_SOLID, S(2), g_hover == 3 ? C_TEXT : C_DIM);
        HGDIOBJ oxp = SelectObject(dc, xp);
        MoveToEx(dc, cx - d, cy - d, NULL); LineTo(dc, cx + d, cy + d);
        MoveToEx(dc, cx + d, cy - d, NULL); LineTo(dc, cx - d, cy + d);
        SelectObject(dc, oxp);
        DeleteObject(xp);
    }

    // 状态主行 + 说明行
    std::wstring line1, line2;
    switch (g_state) {
    case ST_CHECK:
        line1 = L"正在检查…";
        line2 = L"当前版本 " + (g_wcur.empty() ? std::wstring(L"读不到") : g_wcur);
        break;
    case ST_UPTODATE:
        line1 = L"已经是最新版本";
        line2 = L"当前 " + g_wcur + L" · 没有可更新的内容";
        break;
    case ST_NEW:
        line1 = L"发现新版本 " + g_wnew;
        line2 = L"当前 " + g_wcur + L" → 可以点右边直接更新";
        break;
    case ST_DOWN:
        line1 = L"正在下载 " + g_wnew;
        line2 = g_known ? (L"安装包正在下载，进度 " + std::to_wstring(g_pct) + L"%")
                        : std::wstring(L"正在下载安装包…");
        break;
    case ST_DONE:
        line1 = L"正在安装";
        line2 = L"安装程序已接管，它装完会告诉你结果";
        break;
    case ST_INSTALLED:
        line1 = L"更新完成";
        line2 = L"新版本已经装好，点「启动编辑器」就能用";
        break;
    case ST_FAIL:
        line1 = L"没能完成";
        line2 = g_err;
        break;
    }

    RECT r1 = { S(28), S(62), rc.right - S(28), S(96) };
    COLORREF c1 = (g_state == ST_FAIL) ? RGB(226, 96, 96) : C_TEXT;
    TextIn(dc, line1, r1, c1, g_fState, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    RECT r2 = { S(28), S(98), rc.right - S(28), S(122) };
    TextIn(dc, line2, r2, C_DIM, g_fBody, DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    // 进度条
    {
        RECT trk = L.bar;
        int bh = trk.bottom - trk.top;
        RoundFill(dc, trk, bh, C_TRACK);
        if (g_pct > 0) {
            int fw = (trk.right - trk.left) * g_pct / 100;
            if (fw < bh) fw = bh;
            RECT fb = { trk.left, trk.top, trk.left + fw, trk.bottom };
            RoundFill(dc, fb, bh, (g_state == ST_FAIL) ? RGB(210, 76, 76) : C_ACCENT);
        }
    }
    // 进度条下面一行小字：把「满 = 检查完成」说明白，不用猜
    if (g_state == ST_CHECK) {
        RECT pr = { L.bar.left, L.bar.bottom + S(4), L.bar.right, L.bar.bottom + S(22) };
        TextIn(dc, g_pct >= 100 ? L"检查完成" : L"正在检查更新 " + std::to_wstring(g_pct) + L"%",
               pr, C_DIM, g_fBody, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
    }

    // 按钮
    auto drawBtn = [&](const RECT& r, const std::wstring& label, bool primary, bool hov) {
        int br = theme::LoadRound() ? S(8) : 0;
        // 先把按钮连同外框一圈刷成卡片底色：圆角以外的四个角必须有底，
        // 否则就是用户看到的「按钮有 3 个角是白的」
        RECT bg = { r.left - 1, r.top - 1, r.right + 1, r.bottom + 1 };
        Fill(dc, bg, C_BG);
        COLORREF fill = primary ? (hov ? C_ACCENT_HI : C_ACCENT) : (hov ? C_TRACK : C_BG);
        RoundFill(dc, r, br, fill);
        if (!primary) {
            // 悬停时边框也换成强调色：只换填充色在浅色主题下几乎看不出来，
            // 用户会以为按钮根本没有悬停效果
            HPEN bp = CreatePen(PS_SOLID, 1, hov ? C_ACCENT : C_BORDER);
            HGDIOBJ obp = SelectObject(dc, bp);
            HGDIOBJ obb = SelectObject(dc, GetStockObject(NULL_BRUSH));
            RoundRect(dc, r.left, r.top, r.right, r.bottom, br, br);
            SelectObject(dc, obb); SelectObject(dc, obp);
            DeleteObject(bp);
        }
        TextIn(dc, label, r, primary ? RGB(255, 255, 255) : C_TEXT, g_fBtn,
               DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    };

    std::wstring mLabel, sLabel;
    switch (g_state) {
    case ST_CHECK:    mLabel = L"取消";                        break;
    case ST_UPTODATE: mLabel = L"关闭";                        break;
    case ST_NEW:      mLabel = L"立即更新"; sLabel = L"稍后";   break;
    case ST_DOWN:     mLabel = L"取消下载"; sLabel = L"发布页"; break;
    case ST_DONE:     mLabel = L"安装中…";                     break;
    case ST_INSTALLED:mLabel = L"启动编辑器";                   break;
    case ST_FAIL:     mLabel = L"重试";     sLabel = L"手动修复"; break;
    }
    drawBtn(L.btnMain, mLabel, true, g_hover == 1);
    if (!sLabel.empty()) drawBtn(L.btnSub, sLabel, false, g_hover == 2);

    BitBlt(dc0, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, obmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(h, &ps);
}

// ── 窗口过程 ────────────────────────────────────────────────────
static void SetState(int st) {
    g_state = st;
    CalcLayout(g_hw);
    // FALSE：不让系统擦背景再画，全靠双缓冲一次贴上去，不然换状态那一下会闪白
    InvalidateRect(g_hw, NULL, FALSE);
}

static void StartCheck() {
    InterlockedExchange(&g_cancel, 0);
    g_pct = 0;
    g_state = ST_CHECK;
    HANDLE t = CreateThread(NULL, 0, CheckWork, NULL, 0, NULL);
    if (t) CloseHandle(t); else SetState(ST_FAIL);
}

static void StartDownload() {
    InterlockedExchange(&g_cancel, 0);
    g_pct = 0;
    g_known = 0;
    SetState(ST_DOWN);
    HANDLE t = CreateThread(NULL, 0, DownloadWork, NULL, 0, NULL);
    if (t) CloseHandle(t); else { g_err = L"下载线程起不来"; SetState(ST_FAIL); }
}

// 拉起主程序前先悄悄跑一次完整性校验：它把两个比特写好后，主程序就是秒开，不弹任何窗。
// 校验程序不在/起不来也不拦：主程序自己还有一层静默补跑的兜底。
static void RunCheckBeforeLaunch() {
    std::wstring dir = SelfDir();
    std::wstring chk = dir + L"\\PyEditCheck.exe";
    if (GetFileAttributesW(chk.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::wstring cmd = L"\"" + chk + L"\"";
    if (CreateProcessW(NULL, &cmd[0], NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, dir.c_str(), &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 10000);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

static void LaunchEditor() {
    RunCheckBeforeLaunch();
    std::wstring exe = SelfDir() + L"\\PyEditor.exe";
    ShellExecuteW(NULL, L"open", exe.c_str(), NULL, SelfDir().c_str(), SW_SHOWNORMAL);
}

static void LaunchInstall(const std::wstring& setup) {
    std::wstring params = L"/silent-install \"" + SelfDir() + L"\"";
    SHELLEXECUTEINFOW sei;
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";
    sei.lpFile = setup.c_str();
    sei.lpParameters = params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) {
        g_err = L"启动安装程序失败（可能取消了管理员授权）";
        SetState(ST_FAIL);
        return;
    }
    // 句柄不留：安装器一起来这边就得退。Updater.exe 一直开着的话，它自己就是
    // 一个锁，安装器删不掉它，最后只能报「更新未完成」——这就是之前更新失败的根因。
    if (sei.hProcess) CloseHandle(sei.hProcess);
    g_pct = 100;
    SetState(ST_DONE);
    SetTimer(g_hw, 3, 900, NULL);   // 显示一下「正在安装」，然后自己退出
}

static int HitTest(POINT pt) {
    if (PtInRect(&L.btnX, pt)) return 3;
    if (PtInRect(&L.btnMain, pt)) return 1;
    if (!IsRectEmpty(&L.btnSub) && PtInRect(&L.btnSub, pt)) return 2;
    return 0;
}

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_hw = h;
        LoadPalette();
        g_brBg = CreateSolidBrush(C_BG);
        g_fTitle = CreateFontW(-S(20), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        g_fState = CreateFontW(-S(17), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        g_fBody = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        g_fBtn = CreateFontW(-S(14), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");

        g_wcur.assign(InstalledVer(SelfDir()).begin(), InstalledVer(SelfDir()).end());
        CalcLayout(h);
        // 圆角窗口交给 WM_SIZE 统一设，别在 WM_CREATE 里算：那时候客户区尺寸
        // 有时还是 0，圆角区域算错就是一整块方块或者缺角
        theme::ApplyDarkTitle(h, !theme::EffectiveLight(theme::LoadMode()));
        SetTimer(h, 1, 120, NULL);   // 不确定进度动画（放慢一点，别一直闪）
        StartCheck();
        return 0;
    }

    case WM_SIZE: {
        int nw = (int)LOWORD(l), nh = (int)HIWORD(l);
        if (nw > 0 && nh > 0) {
            int rad = theme::LoadRound() ? S(14) : 0;
            HRGN rg = CreateRoundRectRgn(0, 0, nw + 1, nh + 1, rad, rad);
            if (rg) SetWindowRgn(h, rg, TRUE);
        }
        return 0;
    }

    case WM_TIMER:
        if (w == 1) {
            if (g_state == ST_CHECK) {
                // 阶段进度：问清单这几步走完就满格，满了才代表「检查完成」
                if (g_pct < 96) { g_pct += 12; if (g_pct > 96) g_pct = 96; }
                InvalidateRect(h, NULL, FALSE);
            }
            return 0;
        }
        if (w == 3) {
            KillTimer(h, 3);
            PostMessageW(h, WM_CLOSE, 0, 0);
            return 0;
        }
        return 0;

    case WM_UPD_INFO: {
        std::string* p = (std::string*)l;
        std::string js = p ? *p : std::string();
        delete p;
        if (w != 1 || js.empty()) {
            // 失败不弹框：窗口里写清楚，按钮给「重试」和「发布页」
            g_err = L"连不上更新服务器（没网或被墙），稍后再试";
            SetState(ST_FAIL);
            return 0;
        }
        if (js == "!PARSE") {
            g_err = L"更新信息格式坏了：源能连上，但解析不出内容";
            SetState(ST_FAIL);
            return 0;
        }
        std::string newest = Field(js, "ver");
        std::string cur = InstalledVer(SelfDir());
        if (newest.empty() || cur.empty()) {
            g_err = cur.empty() ? L"读不到 PyEditor.exe 的版本号，建议重装一次"
                                : L"更新信息格式不对";
            SetState(ST_FAIL);
            return 0;
        }
        g_newest = newest;
        g_wnew.assign(newest.begin(), newest.end());
        g_wcur.assign(cur.begin(), cur.end());
        g_pct = 100;
        if (CmpVer(newest, cur) <= 0) { SetState(ST_UPTODATE); return 0; }

        g_url = Field(js, "setup");
        if (g_url.empty()) {
            g_err = L"更新信息里没有安装包直链";
            SetState(ST_FAIL);
            return 0;
        }
        g_sha = Field(js, "sha256");     // 旧清单没这个字段就留空，下载时只做大小校验
        SetState(ST_NEW);
        return 0;
    }

    case WM_UPD_PCT:
        if (g_state != ST_DOWN) return 0;
        g_known = (int)l;
        if ((int)w >= 0) g_pct = (int)w;
        InvalidateRect(h, NULL, FALSE);
        return 0;

    case WM_UPD_FILE: {
        std::wstring* p = (std::wstring*)l;
        std::wstring sf = p ? *p : std::wstring();
        delete p;
        if (w != 1) {
            if (InterlockedCompareExchange(&g_cancel, 0, 0) != 0) { SetState(ST_NEW); return 0; }
            if (sf == L"sha") {
                g_err = L"安装包校验没通过，已经删掉了，重试一次";
                UpdLog("UI: sha fail");
            } else if (sf == L"size") {
                g_err = L"下到的安装包不完整，已经删掉了，重试一次";
            } else if (sf.rfind(L"http", 0) == 0) {
                g_err = L"下载失败（服务器返回 " + sf.substr(4) + L"），稍后再试";
            } else if (sf == L"file") {
                g_err = L"写不进临时目录，检查一下磁盘空间";
            } else {
                g_err = L"安装包没下下来（网络断了），稍后再试";
            }
            SetState(ST_FAIL);
            return 0;
        }
        if (sf.empty()) {
            g_err = L"安装包没下下来，稍后再试";
            SetState(ST_FAIL);
            return 0;
        }
        g_pct = 100;
        LaunchInstall(sf);
        return 0;
    }

    case WM_MOUSEMOVE: {
        POINT pt = { (short)LOWORD(l), (short)HIWORD(l) };
        int hv = HitTest(pt);
        if (hv != g_hover) {
            g_hover = hv;
            TRACKMOUSEEVENT tme;
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = h;
            tme.dwHoverTime = 0;
            TrackMouseEvent(&tme);
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hover) { g_hover = 0; InvalidateRect(h, NULL, FALSE); }
        return 0;

    case WM_SETCURSOR: {
        if (LOWORD(l) == HTCLIENT) {
            POINT sp; GetCursorPos(&sp);
            ScreenToClient(h, &sp);
            int hv = HitTest(sp);
            // 主按钮在检查中不可点，悬停不显示手型
            bool mainOk = !IsRectEmpty(&L.btnMain);
            if (hv == 1) { SetCursor(LoadCursorW(NULL, mainOk ? IDC_HAND : IDC_ARROW)); return TRUE; }
            if (hv == 2 || hv == 3) { SetCursor(LoadCursorW(NULL, IDC_HAND)); return TRUE; }
        }
        SetCursor(LoadCursorW(NULL, IDC_ARROW));
        return TRUE;
    }
        break;

    case WM_NCHITTEST: {
        LRESULT r = DefWindowProcW(h, m, w, l);
        if (r != HTCLIENT) return r;
        POINT pt = { (short)LOWORD(l), (short)HIWORD(l) };
        ScreenToClient(h, &pt);
        RECT rc;
        GetClientRect(h, &rc);
        if (pt.y < S(54) && !PtInRect(&L.btnX, pt)) return HTCAPTION;   // 顶部空白处可以拖窗口
        return HTCLIENT;
    }

    case WM_LBUTTONUP: {
        POINT pt = { (short)LOWORD(l), (short)HIWORD(l) };
        int hv = HitTest(pt);
        if (hv == 3) { PostMessageW(h, WM_CLOSE, 0, 0); return 0; }

        if (hv == 2) {
            if (g_state == ST_NEW) { PostMessageW(h, WM_CLOSE, 0, 0); return 0; }
            if (g_state == ST_FAIL) {
                // 手动修复：交给应急修复程序，它按当前这一版重新拉安装包补齐文件
                std::wstring rs = SelfDir() + L"\\PyEditRescue.exe";
                if (GetFileAttributesW(rs.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    ShellExecuteW(h, L"open", rs.c_str(), L"--repair", SelfDir().c_str(), SW_SHOWNORMAL);
                    PostMessageW(h, WM_CLOSE, 0, 0);
                } else {
                    MessageBoxW(h, L"安装目录里没有修复程序（PyEditRescue.exe）。\n\n"
                                   L"只能重新跑一遍安装包，或者打开发布页手动下载。",
                                L"手动修复", MB_OK | MB_ICONWARNING);
                    ShellExecuteW(h, L"open", kPage, NULL, NULL, SW_SHOWNORMAL);
                }
                return 0;
            }
            ShellExecuteW(h, L"open", kPage, NULL, NULL, SW_SHOWNORMAL);
            return 0;
        }
        if (hv == 1) {
            switch (g_state) {
            case ST_CHECK:
                InterlockedExchange(&g_cancel, 1);
                PostMessageW(h, WM_CLOSE, 0, 0);
                break;
            case ST_NEW:      StartDownload(); break;
            case ST_DOWN:
                InterlockedExchange(&g_cancel, 1);
                g_pct = 0;
                SetState(ST_NEW);
                break;
            case ST_FAIL:
                g_err.clear();
                StartCheck();
                break;
            default:
                PostMessageW(h, WM_CLOSE, 0, 0);
                break;
            }
            return 0;
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (w == VK_ESCAPE) { PostMessageW(h, WM_CLOSE, 0, 0); return 0; }
        break;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        DrawUI(h);
        return 0;

    case WM_CLOSE:
        KillTimer(h, 1);
        KillTimer(h, 3);
        InterlockedExchange(&g_cancel, 1);
        DestroyWindow(h);
        return 0;

    case WM_DESTROY:
        if (g_brBg) DeleteObject(g_brBg);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// /silent：只检查，不建窗口。结果写到 %LOCALAPPDATA%\PyEditor\update.state，
// 主程序读这个文件就知道有没有新版。
// ── 独立「更新源设置」窗口（需哈希参数 --updcfg=<hash> 打开）─────────
#define ID_CFG_KEYEDIT 5101
static HWND g_cfgEdit = NULL;
static bool g_cfgKey1Ok = false, g_cfgKey2Ok = false;
static std::wstring g_cfgKeyMsg;
static HFONT g_cfgF1 = NULL, g_cfgF2 = NULL, g_cfgFB = NULL;
static HBRUSH g_cfgBr = NULL;
static RECT g_cfgRcBtn1, g_cfgRcBtn2, g_cfgRcBtn3, g_cfgRcBtnV;
static int g_cfgHover = 0;

static void DrawCfgBtn(HDC dc, const RECT& r, int id, const std::wstring& text, bool primary) {
    bool hov = (g_cfgHover == id);
    COLORREF fill = primary ? (hov ? C_ACCENT_HI : C_ACCENT) : (hov ? C_TRACK : C_CARD);
    COLORREF border = primary ? C_ACCENT : (hov ? C_ACCENT : C_BORDER);
    COLORREF tc = primary ? RGB(255, 255, 255) : C_TEXT;
    RoundFill(dc, r, theme::LoadRound() ? S(8) : 0, fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ op = SelectObject(dc, pen), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, theme::LoadRound() ? S(8) : 0, theme::LoadRound() ? S(8) : 0);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(pen);
    RECT tr = r;
    TextIn(dc, text, tr, tc, g_cfgFB ? g_cfgFB : g_fBody, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static LRESULT CALLBACK CfgProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        LoadPalette();
        theme::ApplyDarkTitle(h, !theme::EffectiveLight(theme::LoadMode()));
        g_cfgF1 = CreateFontW(-S(22), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        g_cfgF2 = CreateFontW(-S(15), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        g_cfgFB = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        g_fBody = g_cfgFB;
        g_brBg = CreateSolidBrush(C_BG);
        g_cfgBr = CreateSolidBrush(C_CARD);
        g_cfgEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL,
                                    S(24), S(336), S(356), S(34), h, (HMENU)ID_CFG_KEYEDIT, GetModuleHandleW(NULL), NULL);
        SendMessageW(g_cfgEdit, WM_SETFONT, (WPARAM)g_cfgFB, TRUE);
        SendMessageW(g_cfgEdit, EM_SETCUEBANNER, TRUE, (LPARAM)L"在此输入密钥（口令或 64 位哈希）");
        g_cfgKeyMsg = L"密钥验证结果：尚未验证（只有内测密钥会解锁内测入口）";
        return 0;
    }
    case WM_SIZE: {
        int W = LOWORD(l);
        g_cfgRcBtn1 = { S(24), S(128), W - S(24), S(172) };
        g_cfgRcBtn2 = { S(24), S(182), W - S(24), S(226) };
        g_cfgRcBtn3 = { S(24), S(236), W - S(24), S(280) };
        g_cfgRcBtnV = { S(392), S(334), W - S(24), S(372) };
        if (g_cfgEdit) MoveWindow(g_cfgEdit, S(24), S(336), S(356), S(34), TRUE);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_ERASEBKGND: {
        RECT rc; GetClientRect(h, &rc);
        FillRect((HDC)w, &rc, g_brBg);
        return 1;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)w;
        SetTextColor(dc, C_TEXT); SetBkColor(dc, C_CARD);
        return (LRESULT)g_cfgBr;
    }
    case WM_MOUSEMOVE: {
        POINT pt = { (short)LOWORD(l), (short)HIWORD(l) };
        int hov = 0;
        bool lic = HasBetaLicense() || g_cfgKey1Ok;
        if (PtInRect(&g_cfgRcBtn1, pt)) hov = 1;
        else if (lic && PtInRect(&g_cfgRcBtn2, pt)) hov = 2;
        else if (g_cfgKey2Ok && PtInRect(&g_cfgRcBtn3, pt)) hov = 3;
        else if (PtInRect(&g_cfgRcBtnV, pt)) hov = 4;
        if (hov != g_cfgHover) { g_cfgHover = hov; InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT tm = { sizeof(tm), TME_LEAVE, h, 0 };
        TrackMouseEvent(&tm);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_cfgHover) { g_cfgHover = 0; InvalidateRect(h, NULL, FALSE); }
        return 0;
    case WM_SETCURSOR: {
        if (LOWORD(l) == HTCLIENT) {
            POINT pt; GetCursorPos(&pt); ScreenToClient(h, &pt);
            bool lic = HasBetaLicense() || g_cfgKey1Ok;
            bool onBtn = PtInRect(&g_cfgRcBtn1, pt) ||
                         (lic && PtInRect(&g_cfgRcBtn2, pt)) ||
                         (g_cfgKey2Ok && PtInRect(&g_cfgRcBtn3, pt)) ||
                         PtInRect(&g_cfgRcBtnV, pt);
            SetCursor(LoadCursorW(NULL, onBtn ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        FillRect(dc, &rc, g_brBg);
        SetBkMode(dc, TRANSPARENT);
        RECT rT = { S(24), S(16), rc.right - S(24), S(52) };
        TextIn(dc, L"更新源设置", rT, C_TEXT, g_cfgF1, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        std::string chan = ReadUpdateChan();
        std::wstring curTxt = (chan == "beta") ? L"Beta 版（公开测试源）" :
                              (chan == "beta_internal" ? L"内测版（实时源）" : L"正式版（稳定更新源）");
        RECT rC = { S(24), S(58), rc.right - S(24), S(86) };
        TextIn(dc, L"当前更新源：" + curTxt, rC, C_ACCENT, g_cfgF2, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT rSub = { S(24), S(90), rc.right - S(24), S(118) };
        TextIn(dc, L"只切换检查更新的来源，不修改你电脑上的原有文件。", rSub, C_DIM, g_cfgFB, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        DrawCfgBtn(dc, g_cfgRcBtn1, 1, L"正式版（稳定版，推荐日常使用）", chan == "stable");

        bool lic = HasBetaLicense() || g_cfgKey1Ok;
        if (lic) {
            DrawCfgBtn(dc, g_cfgRcBtn2, 2, L"公开 Beta（测试版更新源，TXT 清单）", chan == "beta");
        } else {
            RECT rTip = { S(24), S(184), rc.right - S(24), S(224) };
            TextIn(dc, L"（公开 Beta 选项：从官网首页下载并安装 Beta 安装包后，这里会多出按钮）",
                   rTip, C_DIM, g_cfgFB, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_WORDBREAK);
        }
        // 内测实时源入口：只有内测密钥验证「过关」后才显示，平时在原界面里找不到
        if (g_cfgKey2Ok) {
            DrawCfgBtn(dc, g_cfgRcBtn3, 3, L"内测版（实时更新源，更新最快）", chan == "beta_internal");
        }

        RECT rK = { S(24), S(300), rc.right - S(24), S(326) };
        TextIn(dc, L"密钥验证（输入密钥口令或哈希，验证过关才可使用 Beta / 内测）：", rK, C_DIM, g_cfgFB, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        DrawCfgBtn(dc, g_cfgRcBtnV, 4, L"验证密钥", false);
        RECT rMsg = { S(24), S(380), rc.right - S(24), S(406) };
        TextIn(dc, g_cfgKeyMsg, rMsg, (g_cfgKeyMsg.find(L"过关") != std::wstring::npos) ? C_ACCENT : C_DIM, g_cfgFB, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        RECT rF = { S(24), S(424), rc.right - S(24), S(492) };
        TextIn(dc, L"切换成功并确认后，本窗口会立即退出。\n之后点「检查更新」就会使用新的更新源。", rF, C_DIM, g_cfgFB, DT_LEFT | DT_TOP | DT_WORDBREAK);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT pt = { (short)LOWORD(l), (short)HIWORD(l) };
        int act = 0;
        if (PtInRect(&g_cfgRcBtn1, pt)) act = 1;
        else if ((HasBetaLicense() || g_cfgKey1Ok) && PtInRect(&g_cfgRcBtn2, pt)) act = 2;
        else if (g_cfgKey2Ok && PtInRect(&g_cfgRcBtn3, pt)) act = 3;
        else if (PtInRect(&g_cfgRcBtnV, pt)) act = 4;
        if (!act) return 0;
        if (act == 4) {
            wchar_t buf[256] = L"";
            if (g_cfgEdit) GetWindowTextW(g_cfgEdit, buf, 255);
            int k = VerifyBetaKeyInput(buf);
            if (k == 1) {
                g_cfgKey1Ok = true;
                g_cfgKeyMsg = L"密钥验证结果：过关（公开 Beta 密钥已通过）";
                InvalidateRect(h, NULL, FALSE);
                MessageBoxW(h, L"过关", L"密钥验证", MB_OK | MB_ICONINFORMATION);
            } else if (k == 2) {
                g_cfgKey2Ok = true;
                g_cfgKeyMsg = L"密钥验证结果：过关（内测密钥已通过，已解锁上方内测实时源入口）";
                InvalidateRect(h, NULL, FALSE);
                MessageBoxW(h, L"过关", L"密钥验证", MB_OK | MB_ICONINFORMATION);
            } else {
                g_cfgKeyMsg = L"密钥验证结果：失败（密钥不正确）";
                InvalidateRect(h, NULL, FALSE);
                MessageBoxW(h, L"失败", L"密钥验证", MB_OK | MB_ICONWARNING);
            }
            return 0;
        }
        std::string target;
        std::wstring confirmMsg, confirmTitle;
        if (act == 1) {
            target = "stable";
        } else if (act == 2) {
            target = "beta";
            confirmMsg = L"Beta 版是测试版本，可能有较多 bug，甚至会影响你的 .py 文件！\n\n"
                         L"切换更新源只改变检查更新的来源，不会修改或删除你原有的文件。\n\n"
                         L"确定切换到公开 Beta 更新源吗？";
            confirmTitle = L"切换到 Beta 更新源";
        } else {
            target = "beta_internal";
            confirmMsg = L"内测版是内部实时测试版本，更新最快，bug 也可能最多（甚至影响 .py 文件）！\n\n"
                         L"切换只改检查更新来源，不动本地原有文件。\n\n确定切换到内测实时更新源吗？";
            confirmTitle = L"切换到内测更新源";
        }
        if (act != 1) {
            if (MessageBoxW(h, confirmMsg.c_str(), confirmTitle.c_str(),
                            MB_YESNO | MB_ICONWARNING | MB_SETFOREGROUND) != IDYES) return 0;
        }
        // 只写 updatechan 键，不碰任何本地原有文件
        if (!WritePrefKeyRaw("updatechan", target)) {
            MessageBoxW(h, L"写入 prefs.ini 失败，切换未完成。", L"更新源设置", MB_OK | MB_ICONERROR);
            return 0;
        }
        ClearUpdateStampAfterSwitch();
        UpdLog("updatechan switched to " + target);
        MessageBoxW(h, L"切换成功", L"更新源设置", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
        DestroyWindow(h);   // 提示后退出更新源设置窗口
        return 0;
    }
    case WM_DESTROY:
        if (g_cfgEdit) { DestroyWindow(g_cfgEdit); g_cfgEdit = NULL; }
        if (g_cfgF1) { DeleteObject(g_cfgF1); g_cfgF1 = NULL; }
        if (g_cfgF2) { DeleteObject(g_cfgF2); g_cfgF2 = NULL; }
        if (g_cfgFB) { DeleteObject(g_cfgFB); g_cfgFB = NULL; g_fBody = NULL; }
        if (g_cfgBr) { DeleteObject(g_cfgBr); g_cfgBr = NULL; }
        if (g_brBg) { DeleteObject(g_brBg); g_brBg = NULL; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static int RunUpdateChanCfgWindow(HINSTANCE inst, int nShow) {
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    SetErrorMode(SEM_NOGPFAULTERRORBOX);
    typedef BOOL(WINAPI* SetCtxFn)(void*);
    auto setCtx = (SetCtxFn)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext");
    if (setCtx) setCtx((void*)-4);
    HDC scr = GetDC(NULL);
    if (scr) { g_dpi = GetDeviceCaps(scr, LOGPIXELSX); ReleaseDC(NULL, scr); }
    if (g_dpi < 96) g_dpi = 96;

    WNDCLASSW wc; ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = CfgProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"PyUpdChanCfgWnd";
    RegisterClassW(&wc);

    RECT want = { 0, 0, S(580), S(510) };
    AdjustWindowRectEx(&want, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE, 0);
    int W = want.right - want.left, H = want.bottom - want.top;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    HWND h = CreateWindowExW(WS_EX_TOPMOST, L"PyUpdChanCfgWnd", L"更新源设置 — Python 编辑器",
                             WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                             (sw - W) / 2, (sh - H) / 2, W, H, NULL, NULL, inst, NULL);
    if (!h) return 0;
    ShowWindow(h, SW_SHOW);
    UpdateWindow(h);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}

// 退出码：0 = 有新版，1 = 已是最新，2 = 检查失败（没网/三个源都挂了）。
// 读 prefs 里的 ignorever：应急修复程序回退后会把坏版本写进去，
// 自动检查必须尊重它，否则第二天又被拉回去
static std::string ReadIgnoreVer() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring p = std::wstring(lad) + L"\\PyEditor\\prefs.ini";
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return std::string();
    DWORD sz = GetFileSize(f, NULL);
    std::string body;
    if (sz != INVALID_FILE_SIZE && sz > 0 && sz < 65536) {
        body.resize(sz);
        DWORD got = 0;
        ReadFile(f, &body[0], sz, &got, NULL);
        body.resize(got);
    }
    CloseHandle(f);
    std::string k = "ignorever=";
    size_t q = 0;
    while ((q = body.find(k, q)) != std::string::npos) {
        if (q == 0 || body[q - 1] == '\n' || body[q - 1] == '\r') {
            size_t e = body.find_first_of("\r\n", q);
            std::string v = body.substr(q + k.size(),
                                        e == std::string::npos ? std::string::npos : e - q - k.size());
            while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
            return v;
        }
        q += k.size();
    }
    return std::string();
}

static int RunSilentCheck() {
    std::string bestVer, cur = InstalledVer(SelfDir());
    std::string skip = ReadIgnoreVer();
    bool anyNet = false, anyParse = false;
    std::string best = QuerySources(cur, skip, bestVer, anyNet, anyParse);

    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring dir = std::wstring(lad) + L"\\PyEditor";
    CreateDirectoryW(dir.c_str(), NULL);
    std::wstring path = dir + L"\\update.state";

    int code = 2;
    std::string out;
    if (!best.empty()) {
        code = (CmpVer(bestVer, cur) > 0) ? 0 : 1;
        out = best;                                     // ver / setup / note 原样带过去
        if (!out.empty() && out.back() != '\n') out += "\r\n";
    }
    out += "cur=" + cur + "\r\n";
    out += "checked=1\r\n";
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        WriteFile(f, out.data(), (DWORD)out.size(), &wr, NULL);
        CloseHandle(f);
    }
    return code;
}

// 离线模式：prefs 里 offline=on 就一个字节的网络也不碰，静默检查直接退、界面检查只提示
static bool OfflineOn() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring f = std::wstring(lad) + L"\\PyEditor\\prefs.ini";
    HANDLE hf = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) return false;
    char buf[8192] = {0};
    DWORD got = 0;
    ReadFile(hf, buf, sizeof(buf) - 1, &got, NULL);
    CloseHandle(hf);
    return got > 0 && strstr(buf, "offline=on") != NULL;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmd, int nShow) {
    (void)prev; (void)cmd;
    // 更新源设置：必须带哈希参数 --updcfg=<参数哈希> 才能打开（离线模式下也允许打开改回正式源）
    {
        std::wstring cl = GetCommandLineW() ? GetCommandLineW() : L"";
        std::wstring low = cl;
        for (size_t i = 0; i < low.size(); i++) if (low[i] >= L'A' && low[i] <= L'Z') low[i] += 32;
        size_t p = low.find(L"updcfg");
        if (p != std::wstring::npos) {
            size_t eq = low.find(L'=', p);
            std::wstring val;
            if (eq != std::wstring::npos) {
                size_t b = eq + 1;
                while (b < low.size() && (low[b] == L' ' || low[b] == L'"')) b++;
                size_t e = b;
                while (e < cl.size() && cl[e] != L' ' && cl[e] != L'"') e++;
                val = cl.substr(b, e - b);
            }
            std::string u8 = WideToU8(val);
            bool ok = (LowerTrim(u8) == kCfgParamHash) || (Sha256HexBytes(u8) == kCfgParamHash);
            if (ok) return RunUpdateChanCfgWindow(inst, nShow);
            MessageBoxW(NULL, L"参数不正确，无法打开更新源设置。", L"更新源设置", MB_OK | MB_ICONWARNING);
            return 0;
        }
    }
    if (OfflineOn()) {
        bool silent = (GetCommandLineW() && wcsstr(GetCommandLineW(), L"/silent"));
        // 离线模式下更新器整个不起作用：静默的直接退，带界面的也不去联网，只留一句说明
        if (silent) return 0;
        MessageBoxW(NULL, L"现在是离线模式，更新器不会联网。\n\n要用检查更新，"
                          L"到设置里把「离线模式」关掉。",
                    L"检查更新", MB_OK | MB_ICONINFORMATION);
        return 0;
    }
    // Updater.exe /silent —— 静默检查，检查完直接退，不弹任何窗口
    {
        std::wstring cl = GetCommandLineW();
        if (cl.find(L"/silent") != std::wstring::npos) return RunSilentCheck();
    }
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    SetErrorMode(SEM_NOGPFAULTERRORBOX);

    {
        typedef BOOL(WINAPI* SetCtxFn)(void*);
        auto setCtx = (SetCtxFn)GetProcAddress(GetModuleHandleW(L"user32.dll"),
                                               "SetProcessDpiAwarenessContext");
        if (setCtx) setCtx((void*)-4);
    }
    HDC scr = GetDC(NULL);
    if (scr) { g_dpi = GetDeviceCaps(scr, LOGPIXELSX); ReleaseDC(NULL, scr); }
    if (g_dpi < 96) g_dpi = 96;

    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = Proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"PyEditUpdaterWnd2";
    RegisterClassW(&wc);

    int W = S(520), H = S(250);
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int x = (sw - W) / 2, y = (sh - H) / 2 - S(30);
    HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"PyEditUpdaterWnd2", L"检查更新",
                             WS_POPUP, x, y, W, H, NULL, NULL, inst, NULL);
    if (!h) return 0;
    ShowWindow(h, nShow == SW_SHOWMINIMIZED ? SW_SHOWNORMAL : SW_SHOW);
    UpdateWindow(h);
    SetForegroundWindow(h);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}