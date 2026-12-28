#include <windows.h>
#include <wincrypt.h>
#include <string>
#include <vector>
#include <cstdio>
static std::string W2U(const std::wstring& s){int n=WideCharToMultiByte(CP_UTF8,0,s.c_str(),(int)s.size(),0,0,0,0);std::string o(n,0);WideCharToMultiByte(CP_UTF8,0,s.c_str(),(int)s.size(),&o[0],n,0,0);return o;}
static const unsigned char M[8]={'P','Y','E','N','C','0','1',0x1A};
static bool Key(const std::wstring& p,const unsigned char* iv,HCRYPTKEY& k,HCRYPTPROV& pr){DWORD e;if(!CryptAcquireContextW(&pr,0,0,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))return false;HCRYPTHASH h=0;if(!CryptCreateHash(pr,CALG_SHA_256,0,0,&h))return false;std::string u=W2U(p);if(!CryptHashData(h,(BYTE*)u.data(),u.size(),0)||!CryptDeriveKey(pr,CALG_AES_256,h,0,&k)){CryptDestroyHash(h);return false;}CryptDestroyHash(h);return CryptSetKeyParam(k,KP_IV,iv,0)!=FALSE;}
int wmain(int argc,wchar_t**argv){if(argc<4)return 2;FILE* f=_wfopen(argv[1],L"rb");if(!f)return 3;std::string in;char c;while(fread(&c,1,1,f)==1)in+=c;fclose(f);
HCRYPTPROV pr=0;if(!CryptAcquireContextW(&pr,0,0,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))return 4;unsigned char iv[16];CryptGenRandom(pr,16,iv);HCRYPTKEY k=0;HCRYPTPROV kp=0;if(!Key(argv[3],iv,k,kp))return 5;
size_t need=4+in.size(),pad=(need+15)&~(size_t)15;std::vector<BYTE> b(pad,0);DWORD n=in.size();memcpy(b.data(),&n,4);if(!in.empty())memcpy(b.data()+4,in.data(),in.size());DWORD len=(DWORD)need,cap=(DWORD)b.size();if(!CryptEncrypt(k,0,TRUE,0,b.data(),&len,cap))return 6;
std::string out;out.assign((char*)M,8);out.append((char*)iv,16);out.append((char*)b.data(),len);FILE* g=_wfopen(argv[2],L"wb");if(!g)return 7;fwrite(out.data(),1,out.size(),g);fclose(g);printf("ok %zu\n",out.size());return 0;}
