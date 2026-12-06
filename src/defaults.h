// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string_view>
#include "display.h"
namespace ns64 {
inline constexpr unsigned coreAudioRate=44100;
inline constexpr unsigned outputAudioFallback=48000;
inline constexpr unsigned audioBlock=512, audioPrime=6, audioBuffers=8;
inline constexpr float fallbackFps=60.0f;

inline const char* coreOption(std::string_view key,Display mode=Display::Original){
 constexpr std::string_view prefix="mupen64plus-";
 if(key.substr(0,prefix.size())!=prefix)return nullptr;
 key.remove_prefix(prefix.size());
 if(mode==Display::Full2x){
   if(key=="43screensize")return "1280x960";
   if(key=="EnableNativeResFactor")return "2";
 }
 if(mode==Display::Performance&&key=="43screensize")return "320x240";
 struct Option {std::string_view name;const char* value;};
 constexpr Option profile[]={
   {"cpucore","cached_interpreter"},{"rdp-plugin","gliden64"},{"rsp-plugin","hle"},
   {"43screensize","640x480"},{"aspect","4:3"},{"EnableNativeResFactor","1"},
   {"ThreadedRenderer","False"},{"MultiSampling","0"},{"FXAA","0"},
   {"EnableFBEmulation","True"},{"FrameDuping","True"},{"BilinearMode","standard"},
   {"EnableLODEmulation","True"},{"EnableShadersStorage","False"},{"txHiresEnable","False"},
   {"GLideN64IniBehaviour","late"},{"pak1","memory"}
 };
 for(auto& e:profile)if(e.name==key)return e.value;
 return nullptr;
}
}
