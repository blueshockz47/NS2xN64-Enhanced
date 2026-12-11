// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
namespace ns2ui::joycon {
using Bits=std::uint64_t;
constexpr Bits bit(unsigned n){return Bits{1}<<n;}
inline constexpr Bits a=bit(0),b=bit(1),x=bit(2),y=bit(3),clickL=bit(4),clickR=bit(5);
inline constexpr Bits l=bit(6),r=bit(7),zl=bit(8),zr=bit(9),plus=bit(10),minus=bit(11);
inline constexpr Bits left=bit(12),up=bit(13),right=bit(14),down=bit(15);
inline constexpr Bits lsL=bit(16),lsU=bit(17),lsR=bit(18),lsD=bit(19);
inline constexpr Bits rsL=bit(20),rsU=bit(21),rsR=bit(22),rsD=bit(23);
inline constexpr Bits lsl=bit(24),lsr=bit(25),rsl=bit(26),rsr=bit(27);
enum class Side { Disconnected, Full, Left, Right };
struct Buttons { Bits game,ui; bool pause; };
constexpr Bits route(Bits raw,Bits from,Bits to){return raw&from?to:0;}
constexpr bool sideways(Side s){return s==Side::Left||s==Side::Right;}
constexpr Buttons map(Side side,Bits raw){
 if(side==Side::Disconnected)return {};
 if(side==Side::Full)return {raw,raw,(raw&(l|r|plus))==(l|r|plus)};
 const bool isLeft=side==Side::Left;
 // Rotate in opposite directions with both rails facing away.
 const Bits faces=isLeft?(route(raw,down,a)|route(raw,left,b)|route(raw,right,x)|route(raw,up,y))
                        :(route(raw,x,a)|route(raw,a,b)|route(raw,y,x)|route(raw,b,y));
 const Bits dirs=isLeft?(route(raw,lsD,right)|route(raw,lsU,left)|route(raw,lsL,down)|route(raw,lsR,up))
                       :(route(raw,rsU,right)|route(raw,rsD,left)|route(raw,rsR,down)|route(raw,rsL,up));
 const Bits sl=isLeft?lsl:rsl,sr=isLeft?lsr:rsr,stick=isLeft?clickL:clickR;
 const Bits shoulders=route(raw,sl,l)|route(raw,sr,r);
 const Bits triggers=route(raw,isLeft?l:r,zl)|route(raw,isLeft?zl:zr,zr);
 const Bits chord=sl|sr|stick;
 const bool pause=(raw&chord)==chord;
 const Bits game=faces|dirs|shoulders|triggers|route(raw,isLeft?minus:plus,plus)|route(raw,stick,minus);
 const Bits ui=faces|dirs|shoulders|triggers|(raw&(plus|minus))|route(raw,stick,isLeft?plus:minus);
 return {pause?0:game,pause?0:ui,pause};
}
constexpr int menuSlot(Side first,Side second){
 return first!=Side::Disconnected?0:second!=Side::Disconnected?1:-1;
}
}
