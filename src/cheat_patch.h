// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>
#include <system_error>
namespace ns64 {
struct CheatPatch {uint64_t id=0; std::string codes;};
template<class T> inline bool exactHex(std::string_view s,T& value){
 auto r=std::from_chars(s.data(),s.data()+s.size(),value,16);
 return r.ec==std::errc{}&&r.ptr==s.data()+s.size();
}
inline bool parsePatch(std::string_view raw,CheatPatch& out){
 CheatPatch result;
 if(raw.size()>3072)return false;
 auto next=[&](){
   const auto at=raw.find('\n');
   auto line=raw.substr(0,at);
   if(!line.empty()&&line.back()=='\r')line.remove_suffix(1);
   raw=at==raw.npos?std::string_view{}:raw.substr(at+1);
   return line;
 };
 auto key=next();
 if(key.size()!=19||key.substr(0,3)!="id="||!exactHex(key.substr(3),result.id))return false;
 unsigned count=0;
 while(!raw.empty()){
   auto line=next();if(line.empty()||line.front()=='#')continue;
   uint32_t addr=0,val=0;
   if(++count>32||line.size()!=13||line[8]!=' '||
      !exactHex(line.substr(0,8),addr)||!exactHex(line.substr(9),val))return false;
   // Only constant byte/halfword patches confined to base emulated RDRAM.
   const auto opcode=addr>>24,offset=addr&0xffffff;
   if(offset>=0x400000||(opcode==0x80?val>0xff:opcode!=0x81||(offset&1)))return false;
   if(!result.codes.empty())result.codes.push_back('+');
   result.codes.append(line);
 }
 if(!count)return false;
 out=std::move(result);return true;
}
}
