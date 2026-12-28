#include <windows.h>
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int){
  HWND h=FindWindowW(L"PyEditorMain",NULL);
  if(!h){return 1;}
  SendMessageW(h,WM_COMMAND,2004,0);
  return 0;
}
