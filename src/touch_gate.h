// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "header_layout.h"
#include <cstdint>

namespace ns2ui {
// One fresh contact must start and finish in the search bar. No other UI
// commands are exposed here, and release is the only activation edge.
class SearchTouch {
 bool held=true,valid=false;
 int sx=0,sy=0;
 std::uint32_t finger=0;
 std::uint64_t began=0;
public:
 void suspend(){held=true;valid=false;}
 bool sample(unsigned contacts,std::uint32_t id,int x,int y,std::uint64_t now){
   if(contacts>1){suspend();return false;}
   if(!contacts){
     const bool open=held&&valid&&now>=began&&now-began<=420000000ULL;
     held=false;valid=false;return open;
   }
   if(!held){
     held=true;valid=hitSearch(x,y);sx=x;sy=y;finger=id;began=now;
   }else if(!hitSearch(x,y)||id!=finger||x-sx>18||sx-x>18||y-sy>18||sy-y>18){
     valid=false;
   }
   return false;
 }
};
}
