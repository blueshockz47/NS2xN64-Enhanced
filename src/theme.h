// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
namespace ns64 {
struct Theme { const char* name; unsigned r,g,b; };
inline constexpr std::array<Theme,4> themes{{
 {"Prism Violet",180,93,255},{"Glacier Blue",32,155,255},
 {"Emerald Glass",28,255,158},{"Amber Glass",255,157,24}
}};
constexpr unsigned tint(unsigned rgba,unsigned theme) {
 if(theme==0||theme>=themes.size())return rgba;
 const unsigned r=rgba>>24,g=(rgba>>16)&255,b=(rgba>>8)&255;
 // Recolor only the violet UI palette. Neutral text, status colors,
 // and the alpha channel carry the same meaning in each theme.
 if(b<r||r<g||b-g<8)return rgba;
 const auto& t=themes[theme];const unsigned c=b-g;
 return ((g+c*t.r/255)<<24)|((g+c*t.g/255)<<16)|((g+c*t.b/255)<<8)|(rgba&255);
}
}
