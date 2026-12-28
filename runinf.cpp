#include <windows.h>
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
  if(target) SendMessageW(target,WM_SETTEXT,0,(LPARAM)L"while True:\n    print(666)\n");
  SendMessageW(h,WM_COMMAND,2004,0);
  return 0;
}
