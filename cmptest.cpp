#include <windows.h>
#include <stdio.h>
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    HWND h = FindWindowW(L"PyEditorMain", NULL);
    if (!h) { MessageBoxW(NULL, L"no window", L"x", 0); return 1; }
    HWND e = GetDlgItem(h, 1001);
    if (!e) { MessageBoxW(NULL, L"no edit", L"x", 0); return 1; }
    SetForegroundWindow(h);
    SendMessageW(e, WM_CHAR, 'w', 1);
    Sleep(300);
    SendMessageW(e, WM_CHAR, 'h', 1);
    Sleep(300);
    SendMessageW(e, WM_CHAR, 'i', 1);
    Sleep(300);
    SendMessageW(e, WM_CHAR, 'l', 1);
    Sleep(300);
    SendMessageW(e, WM_CHAR, 'e', 1);
    return 0;
}
