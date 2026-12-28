#include <windows.h>
#include <stdio.h>
static HWND target=0;
static BOOL CALLBACK cb(HWND h,LPARAM p){
  wchar_t cls[128]={0}; GetClassNameW(h,cls,128);
  if(wcsstr(cls,L"RICHEDIT")||wcsstr(cls,L"RichEdit")){target=h;return FALSE;}
  return TRUE;
}
static void Dump(HWND ed,const char* path){
  wchar_t buf[65536]={0};
  int n=(int)SendMessageW(ed,WM_GETTEXT,65535,(LPARAM)buf);
  int need=WideCharToMultiByte(CP_UTF8,0,buf,n,NULL,0,NULL,NULL);
  char* u=(char*)malloc(need+1); WideCharToMultiByte(CP_UTF8,0,buf,n,u,need,NULL,NULL); u[need]=0;
  FILE* f=fopen(path,"wb"); if(f){fwrite(u,1,need,f);fclose(f);} free(u);
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int){
  HWND h=FindWindowW(L"PyEditorMain",NULL);
  if(!h) return 1;
  EnumChildWindows(h,cb,0);
  if(!target) return 2;
  const wchar_t* code=
    L"#!/usr/bin/env python3\n"
    L"name = \"tom\"\n"
    L"count = 10\n"
    L"price = 3.5\n"
    L"def f():\n"
    L"    x = 1\n"
    L"    return count\n"
    L"name = \"jerry\"\n"
    L"print(count, price)\n";
  SendMessageW(target,WM_SETTEXT,0,(LPARAM)code);
  SendMessageW(h,WM_COMMAND,3025,0);
  return 0;
}
int WINAPI WinMain(HINSTANCE a,HINSTANCE b,LPSTR c,int d){return wWinMain(a,b,0,d);}
