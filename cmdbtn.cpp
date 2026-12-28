#include <windows.h>
#include <shellapi.h>
#include <stdlib.h>
#include <stdio.h>
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    int id = (argc >= 2) ? _wtoi(argv[1]) : 0;
    if (argv) LocalFree(argv);
    HWND h = FindWindowW(L"PyEditorMain", NULL);
    DWORD pid = 0; if (h) GetWindowThreadProcessId(h, &pid);
    wchar_t title[128] = L""; if (h) GetWindowTextW(h, title, 128);
    BOOL ok = FALSE;
    if (h && id) ok = PostMessageW(h, WM_COMMAND, (WPARAM)id, 0);
    char b[512];
    sprintf(b, "h=%p pid=%lu vis=%d en=%d title=%ls id=%d ok=%d\n",
            (void*)h, pid, h?IsWindowVisible(h):-1, h?IsWindowEnabled(h):-1, title, id, ok);
    FILE* f = fopen("C:\\cmdbtn.log", "a");
    if (f) { fputs(b, f); fclose(f); }
    return 0;
}
