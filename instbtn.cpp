#include <windows.h>
#include <stdlib.h>
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
    int id = 1008;
    HWND h = FindWindowW(L"PyEditSetup", NULL);
    if(!h) h = FindWindowW(NULL, NULL);
    BOOL ok = h ? PostMessageW(h, WM_COMMAND, (WPARAM)id, 0) : FALSE;
    wchar_t title[128]=L""; if(h) GetWindowTextW(h,title,128);
    return ok?0:1;
}
