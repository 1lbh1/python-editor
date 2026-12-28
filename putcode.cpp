#include <windows.h>
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    HWND h = FindWindowW(L"PyEditorMain", NULL);
    if (!h) return 1;
    HWND e = GetDlgItem(h, 1001);
    if (!e) return 1;
    SetForegroundWindow(h);
    const wchar_t* code = L"i=0\rwhile True:\r    print(666)\r    i+=1\r";
    SendMessageW(e, EM_SETSEL, 0, -1);
    SendMessageW(e, EM_REPLACESEL, TRUE, (LPARAM)code);
    return 0;
}
