// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace ns2art {
struct Box { float x,y,w,h; };
constexpr Box ListCover{884,267,337,223};
constexpr Box GridCover{18,20,160,128}; // relative to the cell
constexpr Box fit_cover(Box box,float width,float height){
    if(width<=0||height<=0||box.w<=0||box.h<=0)return {box.x,box.y,0,0};
    const bool byWidth=box.w/width<=box.h/height;
    const auto scaledWidth=box.h*(width/height),scaledHeight=box.w*(height/width);
    const auto w=byWidth||scaledWidth>box.w?box.w:scaledWidth;
    const auto h=!byWidth||scaledHeight>box.h?box.h:scaledHeight;
    return {box.x+(box.w-w)*0.5f,box.y+(box.h-h)*0.5f,w,h};
}
}
