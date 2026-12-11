// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "joycon.h"
#include <array>
namespace ns64 {
namespace jc=ns2ui::joycon;
inline constexpr const char* mappedControls[]={"N64 A","N64 B","N64 Z","N64 L","N64 R","N64 Start"};
inline constexpr const char* buttonLabels[]={"A","B","X","Y","L","R","ZL","ZR","(+)","ZL or ZR"};
inline constexpr jc::Bits buttonMasks[]={jc::a,jc::b,jc::x,jc::y,jc::l,jc::r,jc::zl,jc::zr,jc::plus,jc::zl|jc::zr};
inline constexpr unsigned bindingCount=sizeof buttonLabels/sizeof *buttonLabels;
using Controls=std::array<unsigned,6>;
inline constexpr Controls defaultControls={0,1,9,4,5,8};
constexpr bool validControls(const Controls& m){
 for(const auto a:m)if(a>=bindingCount)return false;
 return true;
}
constexpr bool mapped(const Controls& m,unsigned action,jc::Bits input){
 return action<m.size()&&m[action]<bindingCount&&(input&buttonMasks[m[action]]);
}
}
