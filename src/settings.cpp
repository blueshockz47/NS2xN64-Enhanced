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
 for(unsigned i=0;i<renderModes.size();++i)
   if(data==renderModes[i].key)return static_cast<Display>(i);
 return Display::Original;
}
bool writeDisplay(const std::string& path,Display mode){
 return static_cast<unsigned>(mode)<renderModes.size()&&store(path,render_mode(mode).key);
}
bool readAutoJit(const std::string& path){
 std::string data;return !readBounded(path,data)||data!="safe\n";
}
bool writeAutoJit(const std::string& path,bool enabled){return store(path,enabled?"auto\n":"safe\n");}
bool readAltCore(const std::string& path){
 std::string data;return !readBounded(path,data)||data!="mupen-next\n";
}
bool writeAltCore(const std::string& path,bool enabled){return store(path,enabled?"parallel-lab\n":"mupen-next\n");}
void readOptions(const std::string& path,bool& fps,bool& sound){
 std::string data;fps=false;sound=true;
 if(readBounded(path,data)&&data.size()==3&&(data[0]=='0'||data[0]=='1')&&(data[1]=='0'||data[1]=='1')&&data[2]=='\n'){
   fps=data[0]=='1';sound=data[1]=='1';
 }
}
bool writeOptions(const std::string& path,bool fps,bool sound){
 return store(path,std::string{fps?'1':'0',sound?'1':'0','\n'});
}
std::vector<std::string> readList(const std::string& path,size_t limit){
 std::string data;std::vector<std::string> out;
 if(readBounded(path,data)){
   size_t start=0;
   for(size_t end;out.size()<limit&&(end=data.find('\n',start))!=data.npos;start=end+1){
     auto key=data.substr(start,end-start);
     if(key.size()==16&&key.find_first_not_of("0123456789abcdef")==key.npos)out.push_back(std::move(key));
   }
 }
 return out;
}
bool writeList(const std::string& path,const std::vector<std::string>& values){
 std::string data;
 for(const auto& key:values){if(key.size()!=16||key.find_first_not_of("0123456789abcdef")!=key.npos)return false;data+=key+'\n';}
 return data.size()<4097&&store(path,data);
}
Presentation readPresentation(const std::string& path){
 std::string data;
 if(!readBounded(path,data)||data.size()!=4||data[3]!='\n'||data[0]<'0'||
    unsigned(data[0]-'0')>=parallelModes.size()||data.substr(1,2).find_first_not_of("01")!=std::string::npos)return {};
 return {unsigned(data[0]-'0'),data[1]=='1',data[2]=='1'};
}
bool writePresentation(const std::string& path,Presentation p){
 return p.altScale<parallelModes.size()&&store(path,std::string{char('0'+p.altScale),p.altFull?'1':'0',p.motion?'1':'0','\n'});
}
unsigned readTheme(const std::string& path){
 std::string data;
 if(!readBounded(path,data)||data.size()!=2||data[1]!='\n'||data[0]<'0'||unsigned(data[0]-'0')>=themes.size())return 0;
 return unsigned(data[0]-'0');
}
bool writeTheme(const std::string& path,unsigned theme){
 return theme<themes.size()&&store(path,std::string{char('0'+theme),'\n'});
}
bool readHighAudio(const std::string& path){
 std::string data;return !readBounded(path,data)||data!="linear\n";
}
bool writeHighAudio(const std::string& path,bool high){
 return store(path,high?"cubic\n":"linear\n");
}
Controls readControls(const std::string& path){
 std::string data;
 if(!readBounded(path,data)||data.size()!=7||data.back()!='\n'||data.substr(0,6).find_first_not_of("0123456789")!=std::string::npos)return defaultControls;
 Controls m{};
 for(size_t i=0;i<m.size();++i)m[i]=unsigned(data[i]-'0');
 return validControls(m)?m:defaultControls;
}
bool writeControls(const std::string& path,const Controls& m){
 if(!validControls(m))return false;
 std::string data;
 for(const auto a:m)data.push_back(char('0'+a));
 return store(path,data+'\n');
}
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
