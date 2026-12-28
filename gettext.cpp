#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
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
  if(!target) return 2;
  wchar_t* buf=(wchar_t*)malloc(600000);
  int n=(int)SendMessageW(target,WM_GETTEXT,299999,(LPARAM)buf);
  int need=WideCharToMultiByte(CP_UTF8,0,buf,n,NULL,0,NULL,NULL);
  char* u=(char*)malloc(need+1); WideCharToMultiByte(CP_UTF8,0,buf,n,u,need,NULL,NULL); u[need]=0;
  FILE* f=fopen("C:\\out.txt","wb"); if(f){fwrite(u,1,need,f);fclose(f);}
  return 0;
}
