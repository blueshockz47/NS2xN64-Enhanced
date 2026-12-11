// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace ns64 {
enum class Display { Original, Full2x, Performance, HD720, HD960, HD1080 };
struct Surface { unsigned w,h; };
struct Mode { Surface size; const char* core; const char* label; const char* key; };
inline constexpr std::array<Mode,6> renderModes{{
 {{640,480},"640x480","640 × 480  /  4:3","original\n"},
 {{1280,960},"1280x960","1280 × 960  /  Stretched (legacy)","full2x\n"},
 {{320,240},"320x240","320 × 240  /  Performance","performance\n"},
 {{960,720},"960x720","960 × 720  /  High","hd720\n"},
 {{1280,960},"1280x960","1280 × 960  /  Higher","hd960\n"},
 {{1440,1080},"1440x1080","1440 × 1080  /  Ultra","hd1080\n"}
}};
constexpr const Mode& render_mode(Display mode){
 const auto i=static_cast<unsigned>(mode);
 return renderModes[i<renderModes.size()?i:0];
}
inline constexpr std::array<Display,5> parallelModes{
 Display::Performance,Display::Original,Display::HD720,Display::HD960,Display::HD1080};
constexpr Display parallel_mode(unsigned index){return parallelModes[index<parallelModes.size()?index:0];}
constexpr Surface game_surface(Display mode){return render_mode(mode).size;}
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
