// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
namespace ns64 {
enum class Display { Original, Full2x, Performance };
struct Surface { unsigned w,h; };
constexpr Surface game_surface(Display mode){
 return mode==Display::Full2x?Surface{1280,960}:mode==Display::Performance?Surface{320,240}:Surface{640,480};
}
struct Rect {float x,y,w,h;};
inline Rect viewport(Display mode,unsigned w,unsigned h){
 if(!w||!h)return {0,0,0,0};
 if(mode==Display::Full2x)return {0,0,1280,720};
 const float s=std::min(1280.f/w,720.f/h);
 return {(1280-w*s)*.5f,(720-h*s)*.5f,w*s,h*s};
}
inline int pixel_size(int logical,int height){
 return std::clamp(int(std::lround(logical*(height/720.f))),1,256);
}
inline float snap(float logical,float scale){return std::round(logical*scale)/scale;}
}
