// PyEditLaunch.exe —— .py 关联用的引导程序（很小，几十 KB）
// 做的事只有三件：
//   1. 读 prefs.ini 里的 openmode，知道用户要“编辑”还是“直接运行”；
//   2. 用同一个目录（安装目录）里的 PyEditor.exe 启动；
//   3. 把文件路径原样带过去，自己立刻退出。
// 桌面/开始菜单的快捷方式不走这里，直连主程序。
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlwapi.h>
#include <string>
#include <vector>

static std::wstring SelfDir() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    std::wstring s = p;
    size_t k = s.find_last_of(L'\\');
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

static bool ReadOpenModeRun() {
    wchar_t lad[MAX_PATH * 2] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH * 2);
    std::wstring p = std::wstring(lad) + L"\\PyEditor\\prefs.ini";
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD sz = GetFileSize(h, NULL);
    if (sz == 0 || sz > 256 * 1024) { CloseHandle(h); return false; }
    std::string raw;
    raw.resize(sz);
    DWORD got = 0;
    ReadFile(h, &raw[0], sz, &got, NULL);
    raw.resize(got);
    CloseHandle(h);
    int need = MultiByteToWideChar(CP_UTF8, 0, raw.data(), (int)raw.size(), NULL, 0);
    if (need <= 0) return false;
    std::wstring w;
    w.resize(need);
    MultiByteToWideChar(CP_UTF8, 0, raw.data(), (int)raw.size(), &w[0], need);
    // 按行解析，最后一行为准（和主程序一致）
    bool run = false;
    size_t pos = 0;
    while (pos < w.size()) {
        size_t e = w.find(L'\n', pos);
        std::wstring line = (e == std::wstring::npos) ? w.substr(pos) : w.substr(pos, e - pos);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        size_t b = line.find_first_not_of(L" \t");
        if (b != std::wstring::npos && b > 0) line = line.substr(b);
        if (line.rfind(L"openmode=", 0) == 0) run = (line.substr(9) == L"run");
        if (e == std::wstring::npos) break;
        pos = e + 1;
    }
    return run;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPWSTR cmdLine, int nShow) {
    (void)hInstance; (void)hPrev; (void)nShow;
    std::wstring dir = SelfDir();
    std::wstring exe = dir + L"\\PyEditor.exe";
    if (!PathFileExistsW(exe.c_str())) {
        MessageBoxW(NULL,
            L"找不到主程序 PyEditor.exe。\n\n"
            L"请重新安装「Python 编辑器」，或者把这个文件放回安装目录。",
            L"Python 编辑器", MB_ICONERROR | MB_OK);
        return 2;
    }

    // 只取第一个存在的文件参数，其余（--shot 之类）不拦，原样保留
    std::wstring cl = cmdLine ? cmdLine : L"";
    std::vector<std::wstring> args;
    {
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
    }

    std::wstring target;
    for (size_t k = 0; k < args.size(); k++) {
        if (args[k].size() > 1 && args[k][0] == L'-') continue;   // 开关参数先跳过
        if (PathFileExistsW(args[k].c_str()) && !PathIsDirectoryW(args[k].c_str())) { target = args[k]; break; }
    }

    std::wstring cmd = L"\"" + exe + L"\"";
    if (!target.empty()) {
        if (ReadOpenModeRun()) cmd += L" --run";
        cmd += L" \"" + target + L"\"";
    } else {
        // 没带文件：把原参数原样转过去（比如 --shot），都没有就是普通启动
        for (size_t k = 0; k < args.size(); k++) cmd += L" \"" + args[k] + L"\"";
    }
#ifdef PYEL_DEBUG
    {
        FILE* f = _wfopen(L"C:\\PyEditLaunch.log", L"a");
        if (f) { fwprintf(f, L"cl=%ls\nargs=%zu target=%ls\ncmd=%ls\nrun=%d\n\n",
                          cl.c_str(), args.size(), target.c_str(), cmd.c_str(),
                          ReadOpenModeRun() ? 1 : 0); fclose(f); }
    }
#endif

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    // 工作目录固定成安装目录：脚本里的相对路径、日志目录都不会跑到别处
    if (!CreateProcessW(NULL, buf.data(), NULL, NULL, FALSE, 0, NULL, dir.c_str(), &si, &pi)) {
        wchar_t msg[256];
        swprintf_s(msg, L"启动主程序失败（错误码 %lu）。", GetLastError());
        MessageBoxW(NULL, msg, L"Python 编辑器", MB_ICONERROR | MB_OK);
        return 3;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}