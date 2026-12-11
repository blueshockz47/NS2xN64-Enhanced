// SPDX-License-Identifier: GPL-2.0-or-later
#include "ns2_smb.h"
#include "rom.h"
#include <array>
#include <charconv>
#include <string_view>
#include <sstream>
#ifndef NS2N64_PARSE_ONLY
#include <fcntl.h>
#include <memory>
#include <cerrno>
#include <smb2/smb2.h>
#include <smb2/libsmb2.h>
#endif
namespace ns2smb {
static bool field(std::string_view s){
 if(s.empty()||s.size()>255||s.front()=='.'||s.back()=='.'||s.back()==' ')return false;
 for(unsigned char c:s)if(c<32||c==127||std::string_view("/\\:\"<>|*?").find(c)!=std::string_view::npos)return false;
 return true;
}
bool game_name(const std::string& n){
 if(!field(n)||n.size()<5)return false;
 std::string ext=n.substr(n.size()-4);
 for(char& c:ext)if(c>='A'&&c<='Z')c=char(c+('a'-'A'));
 return ext==".z64"||ext==".v64"||ext==".n64";
}
static bool ipv4(std::string_view host){
 unsigned parts=0;
 while(!host.empty()){
  auto split=host.find('.');
  auto part=host.substr(0,split);unsigned octet=999;
  if(part.empty()||part.size()>3||(part.size()>1&&part[0]=='0'))return false;
  auto result=std::from_chars(part.data(),part.data()+part.size(),octet);
  if(result.ec!=std::errc{}||result.ptr!=part.data()+part.size()||octet>255)return false;
  ++parts;
  if(split==std::string_view::npos)return parts==4;
  host.remove_prefix(split+1);
 }
 return false;
}
bool game_path(const std::string& name){
 if(name.empty()||name.size()>720)return false;
 std::string_view rest=name;
 for(;;){
   const auto at=rest.find('/');
   if(at==std::string_view::npos)return game_name(std::string(rest));
   if(!field(rest.substr(0,at)))return false;
   rest.remove_prefix(at+1);
 }
}
bool parse(const std::string& text,Config& out){
 if(text.empty()||text.size()>4096)return false;
 Config c;
 const std::array<std::string_view,6> keys={"host","share","folder","user","password","domain"};
 const std::array<std::string*,6> fields={&c.host,&c.share,&c.folder,&c.user,&c.password,&c.domain};
 unsigned seen=0;
 std::istringstream input(text);
 for(std::string line;std::getline(input,line);){
   if(!line.empty()&&line.back()=='\r')line.pop_back();
   if(line.empty()||line.front()=='#')continue;
   const auto at=line.find('=');if(at==std::string::npos)return false;
   auto key=std::string_view(line).substr(0,at),val=std::string_view(line).substr(at+1);
   size_t i=0;while(i<keys.size()&&keys[i]!=key)++i;
   if(i==keys.size()||(seen&(1u<<i))||val.size()>512)return false;
   for(unsigned char a:val)if(a<32||a==127)return false;
   seen|=1u<<i;fields[i]->assign(val);
 }
 if(!ipv4(c.host)||!field(c.share)||c.user.empty()||c.password.empty())return false;
 if(!c.folder.empty()){
   std::string_view rest=c.folder;
   for(;;){
     const auto end=rest.find('/');
     if(!field(rest.substr(0,end)))return false;
     if(end==std::string_view::npos)break;
     rest.remove_prefix(end+1);
   }
 }
 out=std::move(c);return true;
}
#ifndef NS2N64_PARSE_ONLY
struct Smb {void operator()(smb2_context* ctx)const{smb2_destroy_context(ctx);}};
using Link=std::unique_ptr<smb2_context,Smb>;
static Link open_share(const Config& cfg,int timeout=4){
 Link link{smb2_init_context()};if(!link)return link;
 auto* c=link.get();
 smb2_set_timeout(c,timeout);smb2_set_version(c,SMB2_VERSION_ANY);smb2_set_sign(c,1);
 smb2_set_security_mode(c,SMB2_NEGOTIATE_SIGNING_ENABLED|SMB2_NEGOTIATE_SIGNING_REQUIRED);
 smb2_set_authentication(c,SMB2_SEC_NTLMSSP);
 smb2_set_password(c,cfg.password.c_str());
 if(!cfg.domain.empty())smb2_set_domain(c,cfg.domain.c_str());
 if(smb2_connect_share(c,cfg.host.c_str(),cfg.share.c_str(),cfg.user.c_str())!=0)link.reset();
 return link;
}
static bool regular(const smb2_stat_64& st){
 return st.smb2_type==SMB2_TYPE_FILE&&!(st.smb2_attributes&SMB2_FILE_ATTRIBUTE_REPARSE_POINT)&&
    st.smb2_size>=4096&&st.smb2_size<=max_rom;
}
bool games(const Config& cfg,std::vector<std::string>& names,const ns2art::Cancel* stop){
 names.clear();
 if(stop&&*stop)return false;
 auto link=open_share(cfg);if(!link)return false;
 auto* c=link.get();
 std::vector<std::pair<std::string,unsigned>> dirs{{"",0}};
 unsigned scanned=0;
 for(size_t i=0;i<dirs.size()&&scanned<8192&&names.size()<1024&&(!stop||!*stop);i++){
   auto [sub,depth]=dirs[i];
   std::string root=cfg.folder;
   if(!sub.empty())root+=(root.empty()?"":"/")+sub;
   auto* dir=smb2_opendir(c,root.c_str());if(!dir){if(i==0)return false;continue;}
   for(;scanned<8192&&names.size()<1024&&(!stop||!*stop);scanned++){
     const auto* entry=smb2_readdir(c,dir);if(!entry)break;
     if(!entry->name||!field(entry->name))continue;
     std::string path=sub.empty()?entry->name:sub+"/"+entry->name;
     if(path.size()>720)continue;
     if(entry->st.smb2_type==SMB2_TYPE_DIRECTORY&&!(entry->st.smb2_attributes&SMB2_FILE_ATTRIBUTE_REPARSE_POINT)&&depth<7&&dirs.size()<256)
       dirs.emplace_back(std::move(path),depth+1);
     else if(regular(entry->st)&&game_name(entry->name))names.push_back(std::move(path));
   }
   smb2_closedir(c,dir);
 }
 std::sort(names.begin(),names.end());return !stop||!*stop;
}
static ns2art::Fetch read_art_at(smb2_context* c,const std::string& path,ns2art::Bytes& out,const ns2art::Cancel& stop){
 using ns2art::Fetch;
 out.clear();
 if(stop||!ns2art::safe_path(path))return Fetch::Missing;
 if(!c)return Fetch::Unavailable;
 // Resolve each component from signed listings. This also distinguishes a
 // missing cover from a connection failure without following reparse points.
 std::string folder;
 smb2_stat_64 st{};
 for(size_t off=0;;){
   const auto at=path.find('/',off);
   const auto part=path.substr(off,at==std::string::npos?at:at-off);
   auto* dir=smb2_opendir(c,folder.c_str());
   if(!dir)return Fetch::Unavailable;
   bool found=false;
   for(unsigned scanned=0;!stop&&scanned<8192;scanned++){
     const auto* entry=smb2_readdir(c,dir);if(!entry)break;
     if(entry->name&&part==entry->name){st=entry->st;found=true;break;}
   }
   smb2_closedir(c,dir);
   if(stop||!found||(st.smb2_attributes&SMB2_FILE_ATTRIBUTE_REPARSE_POINT))return Fetch::Missing;
   if(at==std::string::npos)break;
   if(st.smb2_type!=SMB2_TYPE_DIRECTORY)return Fetch::Missing;
   folder=path.substr(0,at);off=at+1;
 }
 if(st.smb2_type!=SMB2_TYPE_FILE||st.smb2_size<33)return Fetch::Missing;
 if(st.smb2_size>ns2art::MaxPng)return Fetch::TooLarge;
 out.resize(st.smb2_size);
 auto* fd=smb2_open(c,path.c_str(),O_RDONLY);
 if(!fd){out.clear();return Fetch::Unavailable;}
 smb2_stat_64 initial{};
 bool ok=smb2_fstat(c,fd,&initial)==0&&initial.smb2_type==SMB2_TYPE_FILE&&
    !(initial.smb2_attributes&SMB2_FILE_ATTRIBUTE_REPARSE_POINT)&&initial.smb2_size==st.smb2_size;
 size_t off=0;
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(8);
 for(;ok&&!stop&&off<out.size()&&std::chrono::steady_clock::now()<deadline;){
   const auto count=static_cast<uint32_t>(std::min<size_t>(256*1024,out.size()-off));
   const auto got=smb2_pread(c,fd,out.data()+off,count,off);
   if(got<1||static_cast<uint32_t>(got)>count){ok=false;break;}off+=size_t(got);
 }
 smb2_stat_64 after{};
 ok=ok&&!stop&&off==out.size()&&smb2_fstat(c,fd,&after)==0&&st.smb2_size==after.smb2_size&&initial.smb2_mtime==after.smb2_mtime&&initial.smb2_mtime_nsec==after.smb2_mtime_nsec;
 if(smb2_close(c,fd)!=0)ok=false;
 if(!ok){out.clear();return Fetch::Unavailable;}
 return Fetch::Found;
}
ns2art::Fetch read_art(const Config& cfg,const std::string& path,ns2art::Bytes& out,const ns2art::Cancel& stop){
 if(stop||!ns2art::safe_path(path)){out.clear();return ns2art::Fetch::Missing;}
 auto link=open_share(cfg,2);
 return read_art_at(link.get(),path,out,stop);
}
ns2art::Reader artwork_reader(const Config& cfg){
 auto link=std::make_shared<Link>();
 return [cfg,link](const std::string& path,ns2art::Bytes& out,const ns2art::Cancel& stop){
   if(stop||!ns2art::safe_path(path)){out.clear();return ns2art::Fetch::Missing;}
   if(!*link)*link=open_share(cfg,2);
   return read_art_at(link->get(),path,out,stop);
 };
}
bool read_game(const Config& cfg,const std::string& name,std::vector<uint8_t>& bytes,
               std::atomic<uint64_t>* progress,std::atomic<uint64_t>* total,const std::atomic<bool>* cancel){
 bytes.clear();if(!game_path(name)||(cancel&&cancel->load()))return false;
 auto link=open_share(cfg);if(!link)return false;
 auto* c=link.get();
 const auto nameOnShare=cfg.folder.empty()?name:cfg.folder+"/"+name;
 auto* fd=smb2_open(c,nameOnShare.c_str(),O_RDONLY);
 if(!fd)return false;
 smb2_stat_64 st{};bool ok=smb2_fstat(c,fd,&st)==0&&regular(st);
 if(ok){
   std::array<uint8_t,4096> head{};
   auto got=smb2_pread(c,fd,head.data(),head.size(),0);
   ok=got==int(head.size())&&ns64::format(head.data(),st.smb2_size)!=ns64::Order::Invalid;
   if(ok){
    bytes.resize(st.smb2_size);std::copy(head.begin(),head.end(),bytes.begin());
    size_t off=head.size();if(total)total->store(bytes.size());if(progress)progress->store(off);
    while(off<bytes.size()){
      if(cancel&&cancel->load()){ok=false;break;}
      const auto count=static_cast<uint32_t>(std::min<size_t>(256*1024,bytes.size()-off));
      got=smb2_pread(c,fd,bytes.data()+off,count,off);
      if(got<1||static_cast<uint32_t>(got)>count){ok=false;break;}
      off+=size_t(got);if(progress)progress->store(off);
    }
    smb2_stat_64 after{};
    ok=ok&&smb2_fstat(c,fd,&after)==0&&after.smb2_size==st.smb2_size&&after.smb2_mtime==st.smb2_mtime&&after.smb2_mtime_nsec==st.smb2_mtime_nsec;
   }
 }
 if(smb2_close(c,fd)!=0)ok=false;
 if(!ok||(cancel&&cancel->load())){bytes.clear();return false;}
 return true;
}
#endif
}
