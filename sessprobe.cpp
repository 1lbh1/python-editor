#include <windows.h>
#include <shellapi.h>
#include <stdlib.h>
#include <stdio.h>
#include <string>

struct Ctx { DWORD pid; HWND found; };

static BOOL CALLBACK EnumProc(HWND h, LPARAM lp) {
    Ctx* c = (Ctx*)lp;
    wchar_t cls[64] = {0};
    GetClassNameW(h, cls, 64);
    if (_wcsicmp(cls, L"PyEditorMain") != 0) return TRUE;
    DWORD p = 0;
    GetWindowThreadProcessId(h, &p);
    if (c->pid && p != c->pid) return TRUE;
    c->found = h;
    return FALSE;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring act = (argc >= 2) ? argv[1] : L"";
    DWORD pid = (argc >= 3) ? (DWORD)_wtoi(argv[2]) : 0;
    if (argv) LocalFree(argv);

    Ctx c; c.pid = pid; c.found = NULL;
    EnumWindows(EnumProc, (LPARAM)&c);
    FILE* f = fopen("C:\\sessprobe.log", "a");
    if (!c.found) { if (f) { fprintf(f, "no window pid=%lu\n", pid); fclose(f); } return 1; }

    if (act == L"close") {
        PostMessageW(c.found, WM_CLOSE, 0, 0);
        if (f) { fprintf(f, "close hwnd=%p pid=%lu\n", (void*)c.found, pid); fclose(f); }
    } else if (act == L"put") {
        HWND e = GetDlgItem(c.found, 1001);
        const wchar_t* code = L"x = 1\rprint('hello from slot test')\r";
        SendMessageW(e, EM_SETSEL, 0, -1);
        SendMessageW(e, EM_REPLACESEL, TRUE, (LPARAM)code);
        if (f) { fprintf(f, "put hwnd=%p pid=%lu\n", (void*)c.found, pid); fclose(f); }
    }
    return 0;
}