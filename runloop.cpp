#include <windows.h>
#include <string>
static HWND target=0;
static BOOL CALLBACK cb(HWND h,LPARAM p){
  wchar_t cls[128]={0}; GetClassNameW(h,cls,128);
  if(wcsstr(cls,L"RICHEDIT")||wcsstr(cls,L"RichEdit")){target=h;return FALSE;}
  return TRUE;
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int){
  HWND h=FindWindowW(L"PyEditorMain",NULL);
  if(!h) return 1;
  EnumChildWindows(h,cb,0);
  const wchar_t* code =
    L"import time\n"
    L"n = 0\n"
    L"while True:\n"
    L"    print(666)\n"
    L"    n += 1\n";
  if(target) SendMessageW(target,WM_SETTEXT,0,(LPARAM)code);
  PostMessageW(h,WM_COMMAND,2004,0);
  return 0;
}
