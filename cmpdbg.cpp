#include <windows.h>
#include <stdarg.h>
#include <richedit.h>
#include <stdio.h>
static void W(const wchar_t* fmt, ...) {
    wchar_t b[1024]; va_list ap; va_start(ap, fmt);
    vswprintf_s(b, fmt, ap); va_end(ap);
    char nb[2048];
    WideCharToMultiByte(CP_ACP, 0, b, -1, nb, sizeof(nb), NULL, NULL);
    HANDLE hf = CreateFileA("C:\\cmp.txt", FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (hf != INVALID_HANDLE_VALUE) { DWORD dw; WriteFile(hf, nb, (DWORD)strlen(nb), &dw, NULL); WriteFile(hf, "\n", 1, &dw, NULL); CloseHandle(hf); }
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    DeleteFileW(L"C:\\cmp.txt");
    HWND h = FindWindowW(L"PyEditorMain", NULL);
    W(L"main=%p", (void*)h);
    HWND e = GetDlgItem(h, 1001);
    W(L"edit=%p", (void*)e);
    HWND fe = GetFocus();
    W(L"focus=%p", (void*)fe);
    SetForegroundWindow(h);
    SetActiveWindow(h);
    Sleep(600);
    W(L"focus2=%p", (void*)GetFocus());
    SendMessageW(e, WM_CHAR, 'w', 1);
    Sleep(200);
    SendMessageW(e, WM_CHAR, 'h', 1);
    Sleep(400);
    HWND p = FindWindowExW(h, NULL, L"PyCmp", NULL);
    W(L"cmp=%p vis=%d", (void*)p, p ? IsWindowVisible(p) : -1);
    if (p) { RECT r; GetWindowRect(p, &r); W(L"rect=%d,%d,%d,%d", r.left, r.top, r.right, r.bottom); }
    POINTL ptl; ZeroMemory(&ptl, sizeof(ptl));
    CHARRANGE cr = {0,0};
    SendMessageW(e, EM_EXGETSEL, 0, (LPARAM)&cr);
    LRESULT rr = SendMessageW(e, EM_POSFROMCHAR, (WPARAM)&ptl, (LPARAM)cr.cpMin);
    W(L"caret=%d posfromchar=%ld ptl=%ld,%ld", (int)cr.cpMin, (long)rr, ptl.x, ptl.y);
    return 0;
}
