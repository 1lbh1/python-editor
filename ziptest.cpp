#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <string>
#include "miniz.h"
static std::wstring U2W(const char* s){ int n=MultiByteToWideChar(CP_UTF8,0,s,-1,NULL,0); std::wstring w(n?n:1,L'\0'); MultiByteToWideChar(CP_UTF8,0,s,-1,&w[0],n); if(n) w.resize(n-1); return w; }
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int){
    HANDLE f=CreateFileW(L"C:\\runtime.zip",GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    if(f==INVALID_HANDLE_VALUE){MessageBoxW(0,L"no zip",L"x",0);return 1;}
    DWORD sz=GetFileSize(f,NULL); char* data=(char*)malloc(sz); DWORD rd=0; ReadFile(f,data,sz,&rd,NULL); CloseHandle(f);
    SHCreateDirectoryExW(NULL,L"C:\\pytest",NULL);
    mz_zip_archive z; ZeroMemory(&z,sizeof(z));
    if(!mz_zip_reader_init_mem(&z,data,sz,0)){MessageBoxW(0,L"init fail",L"x",0);return 2;}
    int nfile=0, failed=0;
    mz_uint n=mz_zip_reader_get_num_files(&z);
    for(mz_uint i=0;i<n;i++){
        mz_zip_archive_file_stat st; if(!mz_zip_reader_file_stat(&z,i,&st))continue;
        std::wstring rel=U2W(st.m_filename);
        for(size_t k=0;k<rel.size();k++) if(rel[k]==L'/') rel[k]=L'\\';
        std::wstring out=L"C:\\pytest\\"+rel;
        if(mz_zip_reader_is_file_a_directory(&z,i)){SHCreateDirectoryExW(NULL,out.c_str(),NULL);continue;}
        size_t sl=out.find_last_of(L'\\'); if(sl!=std::wstring::npos) SHCreateDirectoryExW(NULL,out.substr(0,sl).c_str(),NULL);
        size_t osz=0; void* buf=mz_zip_reader_extract_to_heap(&z,i,&osz,0);
        if(!buf){failed++;continue;}
        HANDLE h=CreateFileW(out.c_str(),GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
        if(h!=INVALID_HANDLE_VALUE){DWORD w=0;WriteFile(h,buf,(DWORD)osz,&w,NULL);CloseHandle(h);nfile++;} else failed++;
        mz_free(buf);
    }
    mz_zip_reader_end(&z);
    wchar_t msg[128]; swprintf_s(msg,L"files=%d failed=%d total=%u",nfile,failed,n);
    MessageBoxW(0,msg,L"done",0);
    return 0;
}
