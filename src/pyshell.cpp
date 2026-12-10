// PyEditShell.exe —— 命令行入口
// 双击就是原版 Python 的交互式 shell，不加载编辑器界面、不建窗口，起来就能敲代码。
// 带参数时原样传给 Python：PyEditShell.exe a.py / -c "print(1)" / -m http.server
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <cstdio>
#include <string>
#include <vector>
#include "version.h"

static std::wstring SelfDir() {
    wchar_t p[MAX_PATH * 2] = L"";
    GetModuleFileNameW(NULL, p, MAX_PATH * 2);
    std::wstring s = p;
    size_t k = s.find_last_of(L'\\');
    return (k == std::wstring::npos) ? std::wstring(L".") : s.substr(0, k);
}

static bool FileOk(const std::wstring& p) {
    return PathFileExistsW(p.c_str()) && !PathIsDirectoryW(p.c_str());
}

// 找解释器：先内置那份（装编辑器时解出来的），再退回系统 PATH 里的 python
static std::wstring FindPython(const std::wstring& dir) {
    std::wstring bundled = dir + L"\\python\\python.exe";
    if (FileOk(bundled)) return bundled;
    wchar_t buf[MAX_PATH * 2] = L"";
    DWORD n = SearchPathW(NULL, L"python.exe", NULL, MAX_PATH * 2, buf, NULL);
    if (n > 0 && n < MAX_PATH * 2 && FileOk(buf)) return std::wstring(buf);
    return std::wstring();
}

int main() {
    SetConsoleTitleW(L"Python 命令行 — Python 编辑器");

    std::wstring dir = SelfDir();
    std::wstring py = FindPython(dir);
    if (py.empty()) {
        printf("没有找到 Python 3。\n");
        printf("装一个 Python，或者重装一次「Python 编辑器」（自带运行时）再来。\n");
        return 1;
    }

    // 控制台和 Python 都用 UTF-8，中文和 emoji 不会变成问号
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring cmd = L"\"" + py + L"\"";
    if (argc <= 1) {
        cmd += L" -i";   // 不带参数：进交互式，和直接开 python.exe 一模一样
    } else {
        for (int i = 1; i < argc; i++) {
            cmd += L" \"";
            cmd += argv[i];
            cmd += L"\"";
        }
    }
    if (argv) LocalFree(argv);

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    std::vector<wchar_t> b(cmd.begin(), cmd.end());
    b.push_back(L'\0');

    // 继承本进程的控制台：Python 的输入输出直接就是用户眼前这一个窗口
    if (!CreateProcessW(NULL, b.data(), NULL, NULL, TRUE, 0, NULL, dir.c_str(), &si, &pi)) {
        printf("启动 Python 失败（错误码 %lu）。\n", GetLastError());
        return 2;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD ec = 0;
    GetExitCodeProcess(pi.hProcess, &ec);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return (int)ec;
}