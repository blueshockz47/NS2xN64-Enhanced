#!/usr/bin/env python3
"""Exercise the actual N64 pause drawing and guard the state-fault path."""
from pathlib import Path
import subprocess
import tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'src/main.cpp').read_text()
i=s.index('static void pause_menu(')
body=s[i:s.index('static void state_menu(',i)]
for line in ('showStates=false;pauseRow=ns64::ExitGame;',
             'if(down==HidNpadButton_A&&ns64::livePauseSetting(pauseRow,stateFault))',
             'resume=!stateFault&&',
             'if(!stateFault&&down==HidNpadButton_A&&pauseRow==ns64::States)'):
 assert line in s
code=r'''
#include "pause_menu.h"
#include "header_layout.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
constexpr unsigned aqua=1,white=2,lilac=3,muted=4;
static bool activeAlt=false,patchSession=false,stateFault=false,soundOn=true,showFps=false;
static const struct {bool alt2x=false;} presentation;
static const char* mode_label(){return "1x";}
static const char* cpu_status(){return "Auto";}
static unsigned opacity(unsigned c,unsigned){return c;}
namespace gfx {
static unsigned markers=0;
static std::vector<std::string> strings;
static void panel(int x,int y,int w,int h,int,unsigned,bool=false){assert(x>=0&&y>=0&&x+w<=1280&&y+h<=720);if(x==279&&w==4)++markers;}
static void text(int x,int y,int,unsigned,const std::string& str,int w=1280){assert(x>=0&&y>=0&&x+std::min(w,int(str.size())*16)<=1280);strings.push_back(str);}
static float key_width(int size,const std::string& v){return size*v.size()*.55f;}
}
static void centered(int x,int y,int w,int size,unsigned c,const std::string& s){gfx::text(x,y,size,c,s,w);}
static void gbxButton(int x,int y,int w,int h,bool=false){gfx::panel(x,y,w,h,22,0);}
static void gbxAction(int x,int y,int w,int h,const char*,const char*,bool=false,int=32){gbxButton(x,y,w,h);}
BODY
int main(){
 using namespace ns64;
 static_assert(ns2ui::gbxTabH==44 && ns2ui::gbxFooterH==53 && pauseMove(Resume,true)==ExitGame);
 auto has=[](const char* q){return std::find(gfx::strings.begin(),gfx::strings.end(),q)!=gfx::strings.end();};
 for(bool patch:{false,true})for(bool fault:{false,true})for(int row=0;row<PauseCount;++row){
   patchSession=patch;stateFault=fault;
   assert(livePauseSetting(row,fault)==(!fault&&(row==GameAudio||row==FpsCounter)));
   gfx::strings.clear();gfx::markers=0;
   pause_menu(row,"Synthetic cartridge","60 Hz","Ready");
   assert(gfx::markers==1 && has("Game audio") && has("FPS counter") && has("Return to library"));
   assert(has("Unavailable")==(patch||fault));
 }
 std::puts("PASS: real N64 pause drawing, 20 focus/guard cases, live settings blocked on state fault");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'menu.cpp'
 p.write_text(code.replace('BODY',body))
 exe=p.with_suffix('')
 subprocess.run(['c++','-std=c++17','-Wall','-Wextra','-Werror','-I'+str(root/'src'),str(p),'-o',str(exe)],check=True)
 subprocess.run([str(exe)],check=True)
