#include <windows.h>
#include <bcrypt.h>
#include <string>
#include <vector>
#include <cstdio>
static std::string W2U(const std::wstring& s){int n=WideCharToMultiByte(CP_UTF8,0,s.c_str(),(int)s.size(),0,0,0,0);std::string o(n,0);WideCharToMultiByte(CP_UTF8,0,s.c_str(),(int)s.size(),&o[0],n,0,0);return o;}
static bool MakeKey(const std::wstring& pw, std::vector<BYTE>& key){
 BCRYPT_ALG_HANDLE ha=0;BCRYPT_HASH_HANDLE hh=0;DWORD obj=0,hl=0,sz=0;bool ok=false;
 if(BCryptOpenAlgorithmProvider(&ha,BCRYPT_SHA256_ALGORITHM,0,0)!=0)return false;
 if(BCryptGetProperty(ha,BCRYPT_OBJECT_LENGTH,(PUCHAR)&obj,sizeof(obj),&hl,0)==0){
  std::vector<BYTE> ho(obj);
  if(BCryptCreateHash(ha,&hh,(PUCHAR)ho.data(),obj,0,0,0)==0){
   std::string p=W2U(pw);
   if(BCryptHashData(hh,(PUCHAR)p.data(),(DWORD)p.size(),0)==0){
    key.assign(32,0);sz=32;
    if(BCryptFinishHash(hh,key.data(),sz,0)==0)ok=true;
   }
  }
 }
 if(hh)BCryptDestroyHash(hh);if(ha)BCryptCloseAlgorithmProvider(ha,0);return ok;}
static bool Enc(const std::string& plain,const std::wstring& pw,std::string& out){
 BCRYPT_ALG_HANDLE alg=0;BCRYPT_KEY_HANDLE key=0;DWORD obj=0,hl=0,clen=0;std::vector<BYTE> kb,iv(16);
 if(!MakeKey(pw,kb))return false;
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_AES_ALGORITHM,0,0)!=0)return false;
 if(BCryptSetProperty(alg,BCRYPT_CHAINING_MODE,(PUCHAR)BCRYPT_CHAIN_MODE_CBC,(DWORD)sizeof(BCRYPT_CHAIN_MODE_CBC),0)!=0)return false;
 if(BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,(PUCHAR)&obj,sizeof(obj),&hl,0)!=0)return false;
 std::vector<BYTE> ko(obj);
 if(BCryptGenerateSymmetricKey(alg,&key,(PUCHAR)ko.data(),obj,kb.data(),(DWORD)kb.size(),0)!=0)return false;
 if(BCryptGenRandom(0,iv.data(),16,BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)return false;
 size_t need=4+plain.size(),padded=(need+15)&~(size_t)15;std::vector<BYTE> buf(padded,0);DWORD n=(DWORD)need;memcpy(buf.data(),&n,4);if(!plain.empty())memcpy(buf.data()+4,plain.data(),plain.size());
 DWORD outLen=0;if(BCryptEncrypt(key,buf.data(),(DWORD)buf.size(),0,iv.data(),16,0,0,&outLen,0)!=0)return false;
 std::vector<BYTE> ct(outLen);if(BCryptEncrypt(key,buf.data(),(DWORD)buf.size(),0,iv.data(),16,ct.data(),outLen,&outLen,0)!=0)return false;
 out.assign(8,0);const BYTE mg[8]={'P','Y','E','N','C','0','1',0x1A};memcpy(out.data(),mg,8);out.append((char*)iv.data(),16);out.append((char*)ct.data(),outLen);return true;}
static bool Dec(const std::string& raw,const std::wstring& pw,std::string& plain){
 if(raw.size()<40)return false;BCRYPT_ALG_HANDLE alg=0;BCRYPT_KEY_HANDLE key=0;DWORD obj=0,hl=0;std::vector<BYTE> kb;
 if(!MakeKey(pw,kb))return false;if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_AES_ALGORITHM,0,0)!=0)return false;
 if(BCryptSetProperty(alg,BCRYPT_CHAINING_MODE,(PUCHAR)BCRYPT_CHAIN_MODE_CBC,(DWORD)sizeof(BCRYPT_CHAIN_MODE_CBC),0)!=0)return false;
 if(BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,(PUCHAR)&obj,sizeof(obj),&hl,0)!=0)return false;std::vector<BYTE> ko(obj);
 if(BCryptGenerateSymmetricKey(alg,&key,(PUCHAR)ko.data(),obj,kb.data(),(DWORD)kb.size(),0)!=0)return false;
 std::vector<BYTE> ct(raw.size()-24);memcpy(ct.data(),raw.data()+24,ct.size());DWORD outLen=0;
 if(BCryptDecrypt(key,ct.data(),(DWORD)ct.size(),0,(PUCHAR)raw.data()+8,16,0,0,&outLen,0)!=0)return false;
 std::vector<BYTE> pt(outLen);if(BCryptDecrypt(key,ct.data(),(DWORD)ct.size(),0,(PUCHAR)raw.data()+8,16,pt.data(),outLen,&outLen,0)!=0)return false;
 DWORD n=0;memcpy(&n,pt.data(),4);printf("outLen=%lu n=%lu\n",outLen,n);if(n<=outLen-4&&n<=32u*1024u*1024u){plain.assign((char*)pt.data()+4,n);return true;}return false;}
int main(){std::string s="hello world";std::string e;printf("enc=%d\n",Enc(s,L"abc123",e));printf("size=%zu\n",e.size());std::string d;printf("dec=%d\n",Dec(e,L"abc123",d));printf("d='%s'\n",d.c_str());}
