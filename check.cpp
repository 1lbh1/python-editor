// PyEditCheck.exe —— 文件完整性校验程序
// 由主程序在启动时拉起（或者 Windows 任务计划顺带跑）。它只做一件事：
//   把安装目录里的程序文件逐个算 SHA-256，跟安装时写下的清单比对，
//   结果写进共享内存的那一个比特（1 = 通过，0 = 不通过），然后自己退出。
// 清单在 %LOCALAPPDATA%\PyEditor\files.sha256，一行一个：
//   <64 位小写 sha256>  <tab>  <相对安装目录的路径>
// 用户数据（prefs.ini / 会话 / 日志 / 缓存）不在清单里，不会被碰。
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <string>
#include <vector>
#include <stdio.h>
#include "integrity.h"
#include "version.h"

#ifndef APP_VER_TEXT
#define STR2(x) #x
#define STR1(x) STR2(x)
#if VER_REV > 0
#define APP_VER_TEXT STR1(VER_MAJOR) "." STR1(VER_MINOR) "." STR1(VER_PATCH) "." STR1(VER_REV)
#else
#define APP_VER_TEXT STR1(VER_MAJOR) "." STR1(VER_MINOR) "." STR1(VER_PATCH)
#endif
#endif

static std::wstring ExeDir() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    std::wstring s = p;
    size_t k = s.find_last_of(L'\\');
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

static std::wstring DataDir() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring d = std::wstring(lad) + L"\\PyEditor";
    CreateDirectoryW(d.c_str(), NULL);
    return d;
}

static std::string Sha256File(const std::wstring& path, bool& ok) {
    ok = false;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return std::string();
    HCRYPTPROV prov = 0;
    HCRYPTHASH hash = 0;
    std::string hex;
    if (CryptAcquireContextW(&prov, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) {
        if (CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hash)) {
            std::vector<BYTE> buf(128 * 1024);
            DWORD rd = 0;
            ok = true;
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
                } else ok = false;
            }
            CryptDestroyHash(hash);
        }
        CryptReleaseContext(prov, 0);
    }
    CloseHandle(f);
    return hex;
}

static void AppendLog(const std::wstring& line) {
    std::wstring dir = DataDir() + L"\\logs";
    CreateDirectoryW(dir.c_str(), NULL);
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t fn[64];
    swprintf_s(fn, L"\\integrity-%04d%02d%02d.log", st.wYear, st.wMonth, st.wDay);
    HANDLE f = CreateFileW((dir + fn).c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    std::string u8;
    int n = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), (int)line.size(), NULL, 0, NULL, NULL);
    if (n > 0) {
        u8.resize(n);
        WideCharToMultiByte(CP_UTF8, 0, line.c_str(), (int)line.size(), &u8[0], n, NULL, NULL);
    }
    DWORD w = 0;
    WriteFile(f, u8.data(), (DWORD)u8.size(), &w, NULL);
    CloseHandle(f);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    SetErrorMode(SEM_NOGPFAULTERRORBOX);
    std::wstring dir = ExeDir();
    // 修复程序只记存在性：它不在不影响启动，只是出事了没得修
    bool hasRescue = (GetFileAttributesW((dir + L"\\PyEditRescue.exe").c_str()) != INVALID_FILE_ATTRIBUTES);
    integrity::WriteRescueBit(hasRescue);
    std::wstring manifest = DataDir() + L"\\files.sha256";

    // 清单不存在（老版本装上来、或者刚被清过）：不拦人，记一笔就放行
    if (GetFileAttributesW(manifest.c_str()) == INVALID_FILE_ATTRIBUTES) {
        AppendLog(L"清单不存在，跳过校验（老安装或首次运行）\r\n");
        integrity::WriteBit(1);
        return 0;
    }

    FILE* fp = _wfopen(manifest.c_str(), L"rb");
    if (!fp) {
        integrity::WriteBit(1);
        return 0;
    }
    std::vector<std::pair<std::string, std::string> > items;   // (hash, relpath)
    {
        char line[1024];
        while (fgets(line, sizeof(line), fp)) {
            std::string s(line);
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
            if (s.size() < 66) continue;
            if (s[0] == '#') continue;
            size_t tab = s.find('\t');
            if (tab == std::string::npos) continue;
            items.push_back(std::make_pair(s.substr(0, tab), s.substr(tab + 1)));
        }
    }
    fclose(fp);

    int bad = 0;
    int checked = 0;
    for (size_t i = 0; i < items.size(); i++) {
        std::wstring rel(items[i].second.begin(), items[i].second.end());
        for (size_t k = 0; k < rel.size(); k++) if (rel[k] == L'/') rel[k] = L'\\';
        std::wstring full = dir + L"\\" + rel;
        bool okFile = false;
        std::string got = Sha256File(full, okFile);
        checked++;
        if (!okFile) {
            AppendLog(L"缺失或读不了：" + rel + L"\r\n");
            bad++;
        } else if (got != items[i].first) {
            AppendLog(L"哈希不对：" + rel + L"\r\n  清单 " + std::wstring(items[i].first.begin(), items[i].first.end()) +
                      L"\r\n  实际 " + std::wstring(got.begin(), got.end()) + L"\r\n");
            bad++;
        }
    }

    {
        wchar_t buf[256];
        swprintf_s(buf, L"校验完成：共 %d 个文件，异常 %d 个（版本 %hs）\r\n", checked, bad, APP_VER_TEXT);
        AppendLog(buf);
    }

    integrity::WriteBit(bad == 0 ? 1 : 0, checked, checked);
    integrity::WriteRescueBit(hasRescue);
    return bad == 0 ? 0 : 1;
}