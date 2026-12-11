// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace ns2ui {
struct Span { int x,w; constexpr int end() const { return x+w; } };
inline constexpr Span Zl{46,39}, Zr{1195,39}, TopRight{856,388}, SearchBar{36,753};
inline constexpr int gbxRailY=83,gbxRailH=64,gbxTabY=93,gbxTabH=44;
inline constexpr int gbxFooterY=654,gbxFooterH=53;
static_assert(gbxTabY>=gbxRailY&&gbxTabY+gbxTabH<gbxRailY+gbxRailH);
static_assert(gbxFooterY+gbxFooterH+3<720);
inline constexpr int searchTop=153,searchHeight=49;
inline constexpr bool hitSearch(int x,int y){
 return x>=SearchBar.x&&x<SearchBar.end()&&y>=searchTop&&y<searchTop+searchHeight;
}
inline constexpr int exitButtonX=1104, exitPromptTop=607, exitPromptHeight=41;
inline constexpr Span exitPrompt{997,247};
static_assert(exitPrompt.x<exitButtonX && exitPrompt.end()>=exitButtonX+140);
static_assert(exitPromptTop+exitPromptHeight+7<663);
inline constexpr Span category(int i){return {97+275*i,269};}
inline constexpr int headerGap=8;
inline constexpr int rightCellWidth=(TopRight.w-2*headerGap)/3;
inline constexpr Span topRightCell(int i){
 const int x=TopRight.x+i*(rightCellWidth+headerGap);
 return {x,i==2?TopRight.end()-x:rightCellWidth};
}
static_assert(Zl.end()<category(0).x && category(3).end()<Zr.x);
static_assert(SearchBar.end()<TopRight.x && searchTop>=140);
static_assert(topRightCell(0).x==TopRight.x && topRightCell(2).end()==TopRight.end());
inline constexpr int libraryColumns=3,libraryRows=2,libraryListRows=8;
inline constexpr int gridX(int col){return 36+col*402;}
inline constexpr int gridY(int row){return 249+row*181;}
inline constexpr int gridW=389,gridH=168;
static_assert(gridX(libraryColumns-1)+gridW<=1244);
static_assert(gridY(libraryRows-1)+gridH<=603);
}
