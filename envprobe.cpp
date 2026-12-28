#include <windows.h>
#include <stdio.h>
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
    wchar_t lad[MAX_PATH*2]={0};
    GetEnvironmentVariableW(L"LOCALAPPDATA", lad, MAX_PATH*2);
    FILE* f=fopen("C:\\envprobe.log","w");
    if(f){ fwprintf(f,L"LOCALAPPDATA=%ls\n", lad); fclose(f); }
    return 0;
}
