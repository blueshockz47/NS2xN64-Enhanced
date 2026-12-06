// SPDX-License-Identifier: GPL-2.0-or-later
#include "settings.h"
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
namespace ns64 {
static bool readBounded(const std::string& path,std::string& out){
 FILE* f=fopen(path.c_str(),"rb");
 if(!f&&errno==ENOENT)f=fopen((path+".previous").c_str(),"rb");
 if(!f)return false;
 char b[4097];const size_t n=fread(b,1,sizeof b,f);
 const bool ok=!ferror(f)&&n<sizeof b;
 fclose(f);
 if(ok)out.assign(b,n);
 return ok;
}
static bool store(const std::string& path,const std::string& value){
 const auto tmp=path+".writing",previous=path+".previous";
 // One UI thread; names are fixed for the app's two config paths only.
 unlink(tmp.c_str());
 int fd=open(tmp.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);
 if(fd<0)return false;
 FILE* f=fdopen(fd,"wb");if(!f){close(fd);unlink(tmp.c_str());return false;}
 bool ok=fwrite(value.data(),1,value.size(),f)==value.size()&&fflush(f)==0&&fsync(fd)==0;
 if(fclose(f)!=0)ok=false;
 if(ok){
   struct stat st{};
   if(lstat(path.c_str(),&st)==0){
     if(!S_ISREG(st.st_mode))ok=false;
     else{unlink(previous.c_str());ok=rename(path.c_str(),previous.c_str())==0;}
   }else if(errno!=ENOENT)ok=false;
 }
 if(ok){
   if(rename(tmp.c_str(),path.c_str())!=0){
      rename(previous.c_str(),path.c_str());
      ok=false;
   }else unlink(previous.c_str());
 }
 if(!ok)unlink(tmp.c_str());
 return ok;
}
Display readDisplay(const std::string& path){
 std::string data;
 if(!readBounded(path,data))return Display::Original;
 if(data=="full2x\n")return Display::Full2x;
 if(data=="performance\n")return Display::Performance;
 return Display::Original;
}
bool writeDisplay(const std::string& path,Display mode){
 return store(path,mode==Display::Full2x?"full2x\n":mode==Display::Performance?"performance\n":"original\n");
}
bool readAutoJit(const std::string& path){
 std::string data;return !readBounded(path,data)||data!="safe\n";
}
bool writeAutoJit(const std::string& path,bool enabled){return store(path,enabled?"auto\n":"safe\n");}
bool readAltCore(const std::string& path){
 std::string data;return readBounded(path,data)&&data=="parallel-lab\n";
}
bool writeAltCore(const std::string& path,bool enabled){return store(path,enabled?"parallel-lab\n":"mupen-next\n");}
bool readSmb(const std::string& path,ns2smb::Config& out){
 std::string data;return readBounded(path,data)&&ns2smb::parse(data,out);
}
bool writeSmb(const std::string& path,const ns2smb::Config& in){
 const auto raw="host="+in.host+"\nshare="+in.share+"\nfolder="+in.folder+"\nuser="+in.user+
     "\npassword="+in.password+"\ndomain="+in.domain+"\n";
 ns2smb::Config parsed;
 return ns2smb::parse(raw,parsed)&&parsed.host==in.host&&parsed.share==in.share&&
     parsed.folder==in.folder&&parsed.user==in.user&&parsed.password==in.password&&
     parsed.domain==in.domain&&store(path,raw);
}
}
