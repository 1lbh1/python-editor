#include <windows.h>
#include <stdio.h>
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int){
    HWND h=FindWindowW(L"PyAnnounce2",NULL);
    FILE* f=fopen("C:\\wheel.log","w");
    if(!h){ if(f){fputs("no win\n",f);fclose(f);} return 1; }
    for(int i=0;i<6;i++){
        PostMessageW(h, WM_MOUSEWHEEL, MAKEWPARAM(0,-WHEEL_DELTA), MAKELPARAM(300,200));
        Sleep(120);
    }
    if(f){fputs("sent\n",f);fclose(f);}
    return 0;
}
