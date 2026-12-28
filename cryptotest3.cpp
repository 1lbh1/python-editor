#include <windows.h>
#include <wincrypt.h>
#include <string>
#include <vector>
#include <cstdio>
static std::string WideToUtf8(const std::wstring& s){int n=WideCharToMultiByte(CP_UTF8,0,s.c_str(),(int)s.size(),0,0,0,0);std::string o(n,0);WideCharToMultiByte(CP_UTF8,0,s.c_str(),(int)s.size(),&o[0],n,0,0);return o;}
static const unsigned char kEncMagic[8] = {'P','Y','E','N','C','0','1',0x1A};
static bool InitAesKey(const std::wstring& password, const unsigned char* iv,HCRYPTKEY& key, HCRYPTPROV& prov){
 key=0;prov=0;DWORD e=0;
 if(!CryptAcquireContextW(&prov,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)){printf("acq fail %lu\n",GetLastError());return false;}
 HCRYPTHASH hash=0;
 if(!CryptCreateHash(prov,CALG_SHA_256,0,0,&hash)){printf("hash fail %lu\n",GetLastError());CryptReleaseContext(prov,0);prov=0;return false;}
 std::string pw=WideToUtf8(password);
 if(!CryptHashData(hash,(const BYTE*)pw.data(),(DWORD)pw.size(),0)||!CryptDeriveKey(prov,CALG_AES_256,hash,0,&key)){printf("derive fail %lu\n",GetLastError());CryptDestroyHash(hash);CryptReleaseContext(prov,0);prov=0;key=0;return false;}
 CryptDestroyHash(hash);
 if(!CryptSetKeyParam(key,KP_IV,iv,0)){printf("iv fail %lu\n",GetLastError());CryptDestroyKey(key);CryptReleaseContext(prov,0);prov=0;key=0;return false;}
 return true;
}
static bool EncryptBytes(const std::string& plain,const std::wstring& password,std::string& out){
 HCRYPTPROV prov=0;
 if(!CryptAcquireContextW(&prov,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)){printf("acq2 fail %lu\n",GetLastError());return false;}
 unsigned char iv[16]={0};bool ok=CryptGenRandom(prov,sizeof(iv),iv)!=FALSE;
 if(ok){HCRYPTKEY key=0;HCRYPTPROV kp=0;ok=InitAesKey(password,iv,key,kp);if(ok){size_t need=4+plain.size();size_t padded=(need+15)&~(size_t)15;std::vector<BYTE> buf(padded+16,0);DWORD pfx=(DWORD)plain.size();memcpy(&buf[0],&pfx,4);DWORD len=(DWORD)need;if(!plain.empty())memcpy(&buf[4],plain.data(),plain.size());DWORD cap=(DWORD)buf.size();ok=CryptEncrypt(key,0,TRUE,0,&buf[0],&len,cap)!=FALSE;if(!ok)printf("enc fail %lu\n",GetLastError());else { printf("enc len=%lu cap=%lu buf:",len,cap); for(int i=0;i<16;i++) printf(" %02x",buf[i]); printf("\n"); }if(ok){out.assign(8,0);memcpy(&out[0],kEncMagic,8);out.append((char*)iv,16);out.append((char*)&buf[0],len);}CryptDestroyKey(key);CryptReleaseContext(kp,0);}}
 CryptReleaseContext(prov,0);return ok;
}
static bool DecryptBytes(const std::string& raw,const std::wstring& password,std::string& plain){
 const unsigned char* iv=(const unsigned char*)raw.data()+8;size_t clen=raw.size()-8-16;std::vector<BYTE> buf(clen+16,0);memcpy(&buf[0],raw.data()+8+16,clen);
 HCRYPTKEY key=0;HCRYPTPROV prov=0;if(!InitAesKey(password,iv,key,prov))return false;DWORD len=(DWORD)clen;
 bool ok=CryptDecrypt(key,0,TRUE,0,&buf[0],&len)!=FALSE;if(!ok)printf("dec fail %lu\n",GetLastError());else printf("dec len=%lu\n",len); for(int i=0;i<16;i++) printf("%02x ",buf[i]); printf("\n");
 if(ok&&len>=4){DWORD n=0;memcpy(&n,&buf[0],4);printf("n=%lu\n",n);if(n<=len-4&&n<=32u*1024u*1024u)plain.assign((char*)&buf[4],n);else ok=false;}
 CryptDestroyKey(key);CryptReleaseContext(prov,0);return ok;
}
int main(){std::string s="hello world";std::string enc;printf("enc=%d\n",EncryptBytes(s,L"abc123",enc));printf("enc size=%zu\n",enc.size());std::string dec;printf("dec=%d\n",DecryptBytes(enc,L"abc123",dec));printf("dec='%s'\n",dec.c_str());return 0;}
