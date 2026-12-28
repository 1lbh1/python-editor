#include <windows.h>
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int){
  HWND h=FindWindowW(L"PyEditorMain",NULL);
  if(!h){MessageBoxW(0,L"no window",L"x",0);return 1;}
  SendMessageW(h,WM_COMMAND,2001,0);
  return 0;
}
