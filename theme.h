// 主题（三个组件共用）：跟随系统 / 白色 / 黑色 / 自定义色
#ifndef THEME_H
#define THEME_H
#include <windows.h>
#include <string>
#include <stdlib.h>

#define THEME_SYSTEM 0
#define THEME_LIGHT  1
#define THEME_DARK   2
#define THEME_CUSTOM 3

namespace theme {

inline std::wstring PrefsPathW() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    return std::wstring(lad) + L"\\PyEditor\\prefs.ini";
}

inline bool ReadAllW(const std::wstring& p, std::string& out) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD sz = GetFileSize(h, NULL);
    if (sz > 1 << 20) sz = 1 << 20;
    out.assign((size_t)sz, '\0');
    DWORD rd = 0;
    ReadFile(h, out.data(), sz, &rd, NULL);
    out.resize((size_t)rd);
    CloseHandle(h);
    return true;
}

inline bool SystemIsLight() {
    HKEY k;
    bool light = true;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_READ, &k) == ERROR_SUCCESS) {
        DWORD v = 1, sz = sizeof(DWORD), t = 0;
        if (RegQueryValueExW(k, L"AppsUseLightTheme", NULL, &t, (BYTE*)&v, &sz) == ERROR_SUCCESS)
            light = (v != 0);
        RegCloseKey(k);
    }
    return light;
}

inline int ParseMode(const std::string& raw) {
    std::string s = raw;
    if (s.find("theme=custom") != std::string::npos) return THEME_CUSTOM;
    if (s.find("theme=light")  != std::string::npos) return THEME_LIGHT;
    if (s.find("theme=dark")   != std::string::npos) return THEME_DARK;
    if (s.find("theme=system") != std::string::npos) return THEME_SYSTEM;
    return THEME_SYSTEM;
}

inline COLORREF ParseColor(const std::string& raw) {
    size_t k = raw.find("themecolor=");
    if (k == std::string::npos) return RGB(45, 48, 56);
    std::string hex;
    for (size_t i = k + 11; i < raw.size(); i++) {
        char c = raw[i];
        if (c == '\r' || c == '\n' || c == ' ' || c == '\t') break;
        hex.push_back(c);
    }
    if (hex.size() < 6) return RGB(45, 48, 56);
    int v = (int)strtol(hex.c_str(), NULL, 16);
    return RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
}

inline int LoadMode() {
    std::string raw;
    if (!ReadAllW(PrefsPathW(), raw)) return THEME_SYSTEM;
    return ParseMode(raw);
}

inline COLORREF LoadCustomColor() {
    std::string raw;
    if (!ReadAllW(PrefsPathW(), raw)) return RGB(45, 48, 56);
    return ParseColor(raw);
}

inline bool EffectiveLight(int mode) {
    if (mode == THEME_LIGHT) return true;
    if (mode == THEME_DARK) return false;
    if (mode == THEME_SYSTEM) return SystemIsLight();
    // 自定义：按亮度判断
    COLORREF c = LoadCustomColor();
    int lum = (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000;
    return lum >= 128;
}

inline COLORREF Shade(COLORREF c, int d) {
    int r = (int)GetRValue(c) + d, g = (int)GetGValue(c) + d, b = (int)GetBValue(c) + d;
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (b < 0) b = 0; if (b > 255) b = 255;
    return RGB(r, g, b);
}


// ── 强调色 / 圆角（两个可选的界面设置，三端共用）────────────────────
inline COLORREF AccentByName(const std::string& n) {
    if (n == "teal")   return RGB(23, 162, 160);
    if (n == "green")  return RGB(34, 160, 107);
    if (n == "amber")  return RGB(224, 138, 60);
    if (n == "violet") return RGB(139, 92, 246);
    if (n == "rose")   return RGB(224, 84, 110);
    return RGB(59, 130, 246);   // blue 默认
}
inline std::string AccentName() {
    std::string raw;
    if (!ReadAllW(PrefsPathW(), raw)) return "blue";
    size_t k = raw.find("accent=");
    if (k == std::string::npos) return "blue";
    std::string v;
    for (size_t i = k + 7; i < raw.size(); i++) {
        char c = raw[i];
        if (c == '\r' || c == '\n' || c == ' ' || c == '\t') break;
        v.push_back(c);
    }
    if (v != "teal" && v != "green" && v != "amber" && v != "violet" && v != "rose" && v != "blue") return "blue";
    return v;
}
inline COLORREF LoadAccent() { return AccentByName(AccentName()); }
inline const wchar_t* AccentLabel() {
    std::string n = AccentName();
    if (n == "teal")   return L"青";
    if (n == "green")  return L"绿";
    if (n == "amber")  return L"橙";
    if (n == "violet") return L"紫";
    if (n == "rose")   return L"玫红";
    return L"蓝";
}
inline bool LoadRound() {
    std::string raw;
    if (!ReadAllW(PrefsPathW(), raw)) return true;
    return raw.find("corner=flat") == std::string::npos;
}


inline bool WriteAllW(const std::wstring& p, const std::string& d) {
    for (int attempt = 0; attempt < 5; attempt++) {
        HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD w = 0;
            bool ok = d.empty() || WriteFile(h, d.data(), (DWORD)d.size(), &w, NULL);
            CloseHandle(h);
            if (ok) return true;
        }
        Sleep(50);
    }
    return false;
}
inline std::wstring AccentNameW() {
    std::string n = AccentName();
    return std::wstring(n.begin(), n.end());
}
// 读一个键的当前值（没有就返回空）
inline std::string GetPrefKey(const char* key) {
    std::string raw;
    if (!ReadAllW(PrefsPathW(), raw)) return std::string();
    std::string k = std::string(key) + "=";
    size_t pos = 0;
    std::string found;
    while (pos < raw.size()) {
        size_t e = raw.find('\n', pos);
        std::string line = raw.substr(pos, (e == std::string::npos ? raw.size() : e) - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind(k, 0) == 0) found = line.substr(k.size());   // 同名键以最后一行为准
        if (e == std::string::npos) break;
        pos = e + 1;
    }
    return found;
}

// 把强调色/圆角/已忽略版本这几个键追加到 prefs 全文（各组件写 prefs 时调用，避免被覆盖丢失）
inline void AppendExtraKeys(std::wstring& s) {
    s += L"accent=" + AccentNameW() + L"\r\n";
    s += std::wstring(L"corner=") + (LoadRound() ? L"round" : L"flat") + L"\r\n";
    // ignorever（用户点过「忽略此版本」）以前没人带，主程序一存设置就被冲掉了，
    // 结果每次启动又弹一遍同样的更新提示
    std::string ig = GetPrefKey("ignorever");
    if (!ig.empty()) s += L"ignorever=" + std::wstring(ig.begin(), ig.end()) + L"\r\n";
}
// 只改一个键，保留其它所有行
inline bool SetPrefKey(const char* key, const std::string& val) {
    std::string raw;
    ReadAllW(PrefsPathW(), raw);
    std::string out;
    std::string k = std::string(key) + "=";
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t e = raw.find('\n', pos);
        std::string line = raw.substr(pos, (e == std::string::npos ? raw.size() : e) - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind(k, 0) != 0 && !line.empty()) out += line + "\r\n";
        if (e == std::string::npos) break;
        pos = e + 1;
    }
    out += k + val + "\r\n";
    return WriteAllW(PrefsPathW(), out);
}

// ── 深色标题栏 / 深色滚动条（Win10 1809+，无 API 时静默跳过）──────────
inline void ApplyDarkTitle(HWND h, bool dark) {
    typedef HRESULT (WINAPI *PFN_DWM)(HWND, DWORD, LPCVOID, DWORD);
    typedef HRESULT (WINAPI *PFN_SWT)(HWND, LPCWSTR, LPCWSTR);
    static PFN_DWM pDwm = NULL;
    static PFN_SWT pSwt = NULL;
    static bool tried = false;
    if (!tried) {
        tried = true;
        HMODULE dm = LoadLibraryW(L"dwmapi.dll");
        if (dm) pDwm = (PFN_DWM)GetProcAddress(dm, "DwmSetWindowAttribute");
        HMODULE ut = LoadLibraryW(L"uxtheme.dll");
        if (ut) pSwt = (PFN_SWT)GetProcAddress(ut, "SetWindowTheme");
    }
    if (pDwm && h) {
        BOOL d = dark ? TRUE : FALSE;
        if (FAILED(pDwm(h, 20, &d, sizeof(d)))) pDwm(h, 19, &d, sizeof(d));
    }
    if (pSwt && h) pSwt(h, dark ? L"DarkMode_Explorer" : L"Explorer", NULL);
}

}  // namespace theme
#endif
