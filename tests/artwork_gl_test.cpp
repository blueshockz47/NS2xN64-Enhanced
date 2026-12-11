// SPDX-License-Identifier: GPL-2.0-or-later
#include "artwork/gallery.h"
#include "artwork/layout.h"
#include "render.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
using namespace ns2art;
using namespace std::chrono_literals;
namespace fs=std::filesystem;
static std::array<uint8_t,4> sample(int x,int y){
 std::array<uint8_t,4> px{};
 glReadPixels(x,719-y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
 return px;
}
int main(int argc,char** argv){
 constexpr auto wideList=fit_cover(ListCover,280,196),wideGrid=fit_cover(GridCover,280,196);
 constexpr auto tallList=fit_cover(ListCover,320,460),tallGrid=fit_cover(GridCover,320,460);
 static_assert(wideList.w>315&&wideList.h<=ListCover.h&&wideGrid.w==160&&wideGrid.h<128);
 static_assert(tallList.h==ListCover.h&&tallList.w<ListCover.w&&tallGrid.h==128&&tallGrid.w<160);
 assert(argc>=3);
 assert(gfx::init("assets/fonts/OpenSans-Regular.ttf",1280,720));
 gfx::motion(false);
 const auto root=fs::path(argv[1]);
 std::ifstream in(root/"reference.png",std::ios::binary);
 const Bytes png(std::istreambuf_iterator<char>(in),{});
 assert(!png.empty());
 {
   Sources s;s.smb=[&](auto& p,auto& out,auto&){
     if(p.find("Missing")!=std::string::npos)return Fetch::Missing;
     out=png;return Fetch::Found;
   };
   Gallery gallery(s,"n64","Nintendo 64");
   std::vector<std::string> list;
   for(int i=0;i<30;i++)list.push_back("Region/Game"+std::to_string(i)+".z64");
   list.push_back("Missing.z64");
   const auto before=sample(54,24);
   for(int i=0;i<200;i++){
     gfx::begin();
     gallery.frame(list,i%30,i%30,5,i%2);
     assert(glGetError()==GL_NO_ERROR);
   }
   for(int i=0;i<30;i++){
     const bool nas=i%2;
     bool drawn=false;
     for(int tries=0;tries<300&&!drawn;tries++){
       gfx::begin();
       gallery.frame(list,i,i,6,nas);
       drawn=gallery.draw(list[i],nas,30,20,168,210,14);
       if(!drawn)std::this_thread::sleep_for(2ms);
     }
     assert(drawn&&glGetError()==GL_NO_ERROR);
     const auto middle=sample(108,105);
     assert(middle[0]==224&&middle[1]==52&&middle[2]==18);
     const auto corner=sample(31,21);
     assert(corner!=middle&&corner!=before);
   }
   gfx::begin();
   assert(!gallery.draw("Missing.z64",false,30,20,168,210,14));
   assert(!gallery.draw(list.front(),false,30,20,168,210,14)); // LRU eviction
   gallery.release_textures();
   assert(!gallery.draw(list[29],true,30,20,168,210,14));
 }
 gfx::end();
 puts("PASS: real GLES artwork upload, fit, rounded alpha edges, rapid movement, and fixed-size texture eviction");
}
