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
static Link open_share(const Config& cfg){
 Link link{smb2_init_context()};if(!link)return link;
 auto* c=link.get();
 smb2_set_timeout(c,4);smb2_set_version(c,SMB2_VERSION_ANY);smb2_set_sign(c,1);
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
bool games(const Config& cfg,std::vector<std::string>& names){
 names.clear();
 auto link=open_share(cfg);if(!link)return false;
 auto* c=link.get();auto* list=smb2_opendir(c,cfg.folder.c_str());if(!list)return false;
 for(unsigned scanned=0;scanned<8192&&names.size()<1024;++scanned){
   const auto* entry=smb2_readdir(c,list);if(!entry)break;
   if(entry->name&&regular(entry->st)&&game_name(entry->name))names.emplace_back(entry->name);
 }
 smb2_closedir(c,list);std::sort(names.begin(),names.end());return true;
}
bool read_game(const Config& cfg,const std::string& name,std::vector<uint8_t>& bytes,
               std::atomic<uint64_t>* progress,std::atomic<uint64_t>* total,const std::atomic<bool>* cancel){
 bytes.clear();if(!game_name(name)||(cancel&&cancel->load()))return false;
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
