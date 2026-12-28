#include <windows.h>
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    HWND h = FindWindowW(L"PyEditorMain", NULL);
    if (!h) return 1;
    HWND e = GetDlgItem(h, 1001);
    if (!e) return 1;
    const wchar_t* code = L"import time\rprint('start')\rwhile True:\r    time.sleep(0.2)\r";
    SendMessageW(e, EM_SETSEL, 0, -1);
    SendMessageW(e, EM_REPLACESEL, TRUE, (LPARAM)code);
    return 0;
}
