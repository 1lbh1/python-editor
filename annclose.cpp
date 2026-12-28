#include <windows.h>
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    HWND a = FindWindowW(L"PyAnnounce2", NULL);
    if (!a) return 1;
    PostMessageW(a, WM_KEYDOWN, VK_ESCAPE, 0);
    return 0;
}
