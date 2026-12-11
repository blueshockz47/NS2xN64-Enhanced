// SPDX-License-Identifier: GPL-2.0-or-later
#include "save_states.h"
#include "rom.h"
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>
namespace ns64::states {
namespace {
using Header=std::array<uint8_t,40>;
constexpr char magic[]="NS64ST01";
constexpr char coreMagic[]="M64+SAVE";
enum class File { Missing, Regular, Other };
File kind(const std::string& path){
 struct stat s{};
 if(lstat(path.c_str(),&s)==0)return S_ISREG(s.st_mode)?File::Regular:File::Other;
 return errno==ENOENT?File::Missing:File::Other;
}
void put(Header& h,unsigned at,unsigned size,uint64_t v){
 for(unsigned i=0;i<size;++i)h[at+i]=uint8_t(v>>(i*8));
}
uint64_t get(const Header& h,unsigned at,unsigned size){
 uint64_t v=0;for(unsigned i=0;i<size;++i)v|=uint64_t(h[at+i])<<(i*8);return v;
}
Header header(Identity id,const std::vector<uint8_t>& v){
 Header h{};
 memcpy(h.data(),magic,8);
 put(h,8,4,id.core);put(h,16,8,id.rom);put(h,24,8,v.size());put(h,32,8,game_id(v.data(),v.size()));
 return h;
}
bool hasPayloadMagic(const uint8_t* d,size_t size){
 return size>=8&&memcmp(d,coreMagic,8)==0;
}
bool readHeader(FILE* f,Identity id,size_t n,Header& h){
 struct stat s{};
 return n>=8&&n<=maxBytes&&fstat(fileno(f),&s)==0&&S_ISREG(s.st_mode)&&
   s.st_size==static_cast<off_t>(n+h.size())&&fread(h.data(),1,h.size(),f)==h.size()&&
   memcmp(h.data(),magic,8)==0&&get(h,8,4)==id.core&&get(h,12,4)==0&&
   get(h,16,8)==id.rom&&get(h,24,8)==n;
}
}
bool makeFolder(const std::string& name){
 if(mkdir(name.c_str(),0777)!=0&&errno!=EEXIST)return false;
 struct stat s{};return lstat(name.c_str(),&s)==0&&S_ISDIR(s.st_mode);
}
std::string pathFor(const std::string& root,Identity id,int slot){
 if(slot<0||slot>=slots)return {};
 char name[48];
 snprintf(name,sizeof name,"/%08x-%016llx-slot%02d.n64s",unsigned(id.core),(unsigned long long)id.rom,slot+1);
 return root+name;
}
Slot inspect(const std::string& path,Identity id,size_t n){
 const auto final=kind(path),prior=final==File::Missing?kind(path+".previous"):File::Missing;
 if(final==File::Missing&&prior==File::Missing)return Slot::Empty;
 if(final==File::Other||prior==File::Other)return Slot::Invalid;
 const bool recovery=final==File::Missing;
 const auto chosen=recovery?path+".previous":path;
 FILE* f=fopen(chosen.c_str(),"rb");if(!f)return Slot::Invalid;
 Header h{};
 const bool ok=readHeader(f,id,n,h);fclose(f);
 return !ok?Slot::Invalid:recovery?Slot::Recovery:Slot::Saved;
}
bool read(const std::string& path,Identity id,size_t n,std::vector<uint8_t>& out){
 if(path.empty())return false;
 const auto final=kind(path);
 const auto chosen=final==File::Missing?path+".previous":path;
 if(kind(chosen)!=File::Regular)return false;
 FILE* f=fopen(chosen.c_str(),"rb");if(!f)return false;
 Header h{};
 if(!readHeader(f,id,n,h)){fclose(f);return false;}
 std::vector<uint8_t> v;
 try{v.resize(n);}catch(...){fclose(f);return false;}
 const bool ok=fread(v.data(),1,n,f)==n&&!ferror(f)&&fgetc(f)==EOF&&
   hasPayloadMagic(v.data(),n)&&game_id(v.data(),v.size())==get(h,32,8);
 fclose(f);
 if(ok)out.swap(v);
 return ok;
}
bool write(const std::string& path,Identity id,const std::vector<uint8_t>& v){
 if(path.empty()||v.size()>maxBytes||!hasPayloadMagic(v.data(),v.size()))return false;
 const auto final=kind(path);
 const auto prior=path+".previous";
 const auto old=kind(prior);
 if(final==File::Other||old==File::Other)return false;
 auto tmp=path+".writing-XXXXXX";
 const int fd=mkstemp(tmp.data());if(fd<0)return false;
 auto* f=fdopen(fd,"w+b");if(!f){close(fd);unlink(tmp.c_str());return false;}
 const auto h=header(id,v);
 bool ok=fwrite(h.data(),1,h.size(),f)==h.size()&&fwrite(v.data(),1,v.size(),f)==v.size()&&
   fflush(f)==0&&fsync(fd)==0&&fseek(f,0,SEEK_SET)==0;
 Header verify{};
 if(ok)ok=readHeader(f,id,v.size(),verify)&&verify==h;
 std::array<uint8_t,16*1024> scratch{};
 for(size_t offset=0;ok&&offset<v.size();){
   const auto n=std::min(scratch.size(),v.size()-offset);
   ok=fread(scratch.data(),1,n,f)==n&&memcmp(scratch.data(),v.data()+offset,n)==0;
   offset+=n;
 }
 if(fclose(f)!=0)ok=false;
 if(ok&&final==File::Regular){
   if(old==File::Regular&&unlink(prior.c_str())!=0)ok=false;
   if(ok)ok=rename(path.c_str(),prior.c_str())==0;
 }
 if(ok&&rename(tmp.c_str(),path.c_str())!=0){
   if(final==File::Regular)rename(prior.c_str(),path.c_str());
   ok=false;
 }
 if(!ok)unlink(tmp.c_str());
 return ok;
}
}
