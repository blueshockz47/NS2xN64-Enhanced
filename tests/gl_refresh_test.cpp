// SPDX-License-Identifier: GPL-2.0-or-later
#include "render.h"
#include "theme.h"
#include <cassert>
#include <cstdio>
#include <array>
#include <set>
using namespace ns64;
static std::array<unsigned char,4> read(int x,int y){
 std::array<unsigned char,4> v{};
 glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,v.data());return v;
}
int main(){
 assert(gfx::init("assets/fonts/OpenSans-Regular.ttf",1280,720));
 for(auto m:parallelModes)for(bool fill:{false,true}){
   assert(gfx::configure_game(m,fill));
   const auto dim=game_surface(m);
   glBindFramebuffer(GL_FRAMEBUFFER,gfx::target());
   assert(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
   GLint depth=0,w=0,h=0;
   glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME,&depth);
   glBindRenderbuffer(GL_RENDERBUFFER,depth);
   glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&w);
   glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_HEIGHT,&h);
   assert(w==int(dim.w)&&h==int(dim.h));
   glDisable(GL_SCISSOR_TEST);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
   glClearColor(.25f,.5f,.75f,1.f);glClear(GL_COLOR_BUFFER_BIT);
   gfx::game(dim.w,dim.h,false);
   gfx::begin(false,true);gfx::draw_game();
   auto middle=read(640,350),side=read(25,350);
   gfx::begin(false,false);gfx::draw_game();
   assert(middle==read(640,350)&&side==read(25,350));
   assert(middle[0]>=63&&middle[0]<=65&&middle[1]>=127&&middle[1]<=129&&middle[2]>=190);
   assert(fill?side==middle:(side[0]==0&&side[1]==0&&side[2]==0));
   assert(glGetError()==GL_NO_ERROR);
 }
 gfx::motion(false);
 std::set<std::array<unsigned char,4>> bg,accent;
 for(unsigned i=0;i<themes.size();++i){
   gfx::theme(i);gfx::begin();bg.insert(read(1023,650));
   gfx::panel(25,25,100,100,8,0x443368ff);accent.insert(read(75,650));
   assert(glGetError()==GL_NO_ERROR);
 }
 assert(bg.size()==themes.size()&&accent.size()==themes.size());
 gfx::end();
 puts("PASS: real GLES framebuffer bounds, fit/full render parity on gameplay fast path, and four distinct rendered themes");
}
