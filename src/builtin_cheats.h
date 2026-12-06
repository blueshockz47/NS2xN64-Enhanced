// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "cheat_patch.h"
#include <cstdio>
#include <vector>
namespace ns64 {
struct NamedCheat { std::string name; CheatPatch payload; };
inline std::string cartridge_cheat_key(const uint8_t* d,size_t n){
 // Byte-order normalization is required before interpreting the header.
 if(!d||n<64)return {};
 std::string key;
 const char* hex="0123456789ABCDEF";
 for(const auto i:{16,17,18,19,20,21,22,23,62}){
   key.push_back(hex[d[i]>>4]);key.push_back(hex[d[i]&15]);
 }
 return key.substr(0,16)=="0000000000000000"?std::string{}:key;
}
inline std::vector<NamedCheat> readCatalog(const char* path,const std::string& key,uint64_t id){
 std::vector<NamedCheat> entries;
 if(key.size()!=18)return entries;
 FILE* f=fopen(path,"rb");if(!f)return entries;
 char prefix[24];snprintf(prefix,sizeof prefix,"id=%016llx\n",(unsigned long long)id);
 char buf[1024];
 for(unsigned i=0;i<20000&&entries.size()<256&&fgets(buf,sizeof buf,f);++i){
   const std::string_view line(buf);
   if(line.empty()||line.back()!='\n')break;
   if(line.size()<23||line[18]!='\t'||line.substr(0,18)!=key)continue;
   const auto at=line.find('\t',19);
   if(at==line.npos||at==19||at-19>400)continue;
   std::string raw=prefix;
   for(char c:line.substr(at+1))raw.push_back(c=='+'?'\n':c);
   CheatPatch payload;
   if(parsePatch(raw,payload))entries.push_back({std::string(line.substr(19,at-19)),std::move(payload)});
 }
 fclose(f);return entries;
}
}
