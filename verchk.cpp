#include <windows.h>
#include <vector>
#include <stdio.h>
static void dump(const wchar_t* p) {
    DWORD d=0; DWORD sz=GetFileVersionInfoSizeW(p,&d);
    if(!sz){ wprintf(L"%ls : no version res\n", p); return; }
    std::vector<BYTE> b(sz);
    if(!GetFileVersionInfoW(p,0,sz,b.data())){ wprintf(L"%ls : read fail\n",p); return; }
    VS_FIXEDFILEINFO* fi=0; UINT len=0;
    if(!VerQueryValueW(b.data(),L"\\",(void**)&fi,&len)||!fi){ wprintf(L"%ls : no fixed info\n",p); return; }
    wprintf(L"%ls : %u.%u.%u.%u\n",p,HIWORD(fi->dwFileVersionMS),LOWORD(fi->dwFileVersionMS),HIWORD(fi->dwFileVersionLS),LOWORD(fi->dwFileVersionLS));
}
int wmain(int argc, wchar_t** argv){
    if(argc<2){ wchar_t s[MAX_PATH]; GetModuleFileNameW(0,s,MAX_PATH); dump(s); return 0; }
    for(int i=1;i<argc;i++) dump(argv[i]);
    return 0;
}
