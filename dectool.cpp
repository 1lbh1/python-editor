#include <windows.h>
#include <wincrypt.h>
#include <string>
#include <vector>
#include <cstdio>
static std::string W2U(const std::wstring& s){int n=WideCharToMultiByte(CP_UTF8,0,s.c_str(),(int)s.size(),0,0,0,0);std::string o(n,0);WideCharToMultiByte(CP_UTF8,0,s.c_str(),(int)s.size(),&o[0],n,0,0);return o;}
static bool Key(const std::wstring& p,const unsigned char* iv,HCRYPTKEY& k,HCRYPTPROV& pr){if(!CryptAcquireContextW(&pr,0,0,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)){printf("acq %lu\n",GetLastError());return false;}HCRYPTHASH h=0;if(!CryptCreateHash(pr,CALG_SHA_256,0,0,&h))return false;std::string u=W2U(p);if(!CryptHashData(h,(BYTE*)u.data(),u.size(),0)||!CryptDeriveKey(pr,CALG_AES_256,h,0,&k)){printf("key %lu\n",GetLastError());CryptDestroyHash(h);return false;}CryptDestroyHash(h);if(!CryptSetKeyParam(k,KP_IV,iv,0)){printf("iv %lu\n",GetLastError());return false;}return true;}
int wmain(int argc,wchar_t**argv){FILE* f=_wfopen(argv[1],L"rb");std::string r;char c;while(f&&fread(&c,1,1,f)==1)r+=c;if(f)fclose(f);printf("size=%zu\n",r.size());if(r.size()<40)return 2;const unsigned char*iv=(unsigned char*)r.data()+8;size_t cl=r.size()-24;std::vector<BYTE>b(cl+16,0);memcpy(b.data(),r.data()+24,cl);HCRYPTKEY k=0;HCRYPTPROV p=0;if(!Key(argv[2],iv,k,p))return 3;DWORD len=cl;if(!CryptDecrypt(k,0,TRUE,0,b.data(),&len)){printf("dec %lu\n",GetLastError());return 4;}printf("len=%lu bytes:",len);for(int i=0;i<24;i++)printf(" %02x",b[i]);printf("\n");DWORD n=0;memcpy(&n,b.data(),4);printf("n=%lu\n",n);if(n<=len-4)printf("TEXT=[%s]\n",std::string((char*)b.data()+4,n).c_str());return 0;}
