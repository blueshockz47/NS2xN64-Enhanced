#include "settings.h"
#include "defaults.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>
int main(){
 char dir[]="/tmp/ns64-settings-XXXXXX";
 assert(mkdtemp(dir));
 const std::string p=std::string(dir)+"/smb.conf",d=std::string(dir)+"/display.mode";
 const auto engine=std::string(dir)+"/core.mode";
 assert(ns64::readAltCore(engine));
 assert(ns64::writeAltCore(engine,true)&&ns64::readAltCore(engine));
 assert(ns64::writeAltCore(engine,false)&&!ns64::readAltCore(engine));
 assert(unlink(engine.c_str())==0);
 const auto prefs=std::string(dir)+"/options.mode";
 bool fps=true,sound=false;ns64::readOptions(prefs,fps,sound);assert(!fps&&sound);
 assert(ns64::writeOptions(prefs,true,false));ns64::readOptions(prefs,fps,sound);assert(fps&&!sound);
 const auto list=std::string(dir)+"/recent.list";
 assert(ns64::writeList(list,{"0123456789abcdef","aaaaaaaaaaaaaaaa"}));
 assert(!ns64::writeList(list,{"not a game key"}));
 const auto restored=ns64::readList(list,1);
 assert(restored.size()==1&&restored[0]=="0123456789abcdef");
 assert(unlink(prefs.c_str())==0&&unlink(list.c_str())==0);
 const auto presentation=std::string(dir)+"/presentation.mode";
 auto v=ns64::readPresentation(presentation);assert(!v.altScale&&!v.altFull&&v.motion);
 assert(ns64::writePresentation(presentation,{false,true,false}));
 v=ns64::readPresentation(presentation);assert(!v.altScale&&v.altFull&&!v.motion);
 assert(ns64::writePresentation(presentation,{true,false,true}));
 v=ns64::readPresentation(presentation);assert(v.altScale&&!v.altFull&&v.motion);
 assert(ns64::writePresentation(presentation,{4,true,false}));
 v=ns64::readPresentation(presentation);assert(v.altScale==4&&v.altFull&&!v.motion);
 assert(!ns64::writePresentation(presentation,{5,false,true})&&ns64::readPresentation(presentation).altScale==4);
 const auto theme=std::string(dir)+"/theme.mode",quality=std::string(dir)+"/audio-quality.mode";
 assert(ns64::readTheme(theme)==0&&ns64::readHighAudio(quality));
 for(unsigned i=0;i<ns64::themes.size();++i)assert(ns64::writeTheme(theme,i)&&ns64::readTheme(theme)==i);
 assert(!ns64::writeTheme(theme,4)&&ns64::readTheme(theme)==3);
 assert(ns64::writeHighAudio(quality,false)&&!ns64::readHighAudio(quality));
 assert(ns64::writeHighAudio(quality,true)&&ns64::readHighAudio(quality));
 assert(unlink(theme.c_str())==0&&unlink(quality.c_str())==0);
 for(auto high:{ns64::Display::HD720,ns64::Display::HD960,ns64::Display::HD1080}){
   assert(ns64::writeDisplay(d,high)&&ns64::readDisplay(d)==high);
   auto sz=ns64::game_surface(high);
   auto vp=ns64::viewport(high,sz.w,sz.h);
   assert(sz.w*3==sz.h*4&&vp.x==160&&vp.w==960&&vp.h==720);
 }
 assert(ns64::writeDisplay(d,ns64::Display::Original));
 const auto controls=std::string(dir)+"/controls.mode";
 assert(ns64::readControls(controls)==ns64::defaultControls);
 auto bindings=ns64::defaultControls;bindings[0]=2;
 assert(ns64::writeControls(controls,bindings)&&ns64::readControls(controls)==bindings);
 bindings[0]=99;assert(!ns64::writeControls(controls,bindings));
 assert(unlink(controls.c_str())==0&&unlink(presentation.c_str())==0);
 const auto c=std::string(dir)+"/cpu.mode";
 assert(ns64::readAutoJit(c));
 assert(ns64::writeAutoJit(c,false)&&!ns64::readAutoJit(c));
 assert(ns64::writeAutoJit(c,true)&&ns64::readAutoJit(c));
 assert(unlink(c.c_str())==0);
 assert(ns64::readDisplay(d)==ns64::Display::Original);
 assert(ns64::writeDisplay(d,ns64::Display::Full2x));
 assert(ns64::readDisplay(d)==ns64::Display::Full2x);
 assert(ns64::writeDisplay(d,ns64::Display::Original));
 assert(ns64::readDisplay(d)==ns64::Display::Original);
 assert(!std::strcmp(ns64::coreOption("mupen64plus-EnableNativeResFactor",ns64::Display::Full2x),"2"));
 assert(ns64::writeDisplay(d,ns64::Display::Performance));
 assert(ns64::readDisplay(d)==ns64::Display::Performance);
 assert(!std::strcmp(ns64::coreOption("mupen64plus-43screensize",ns64::Display::Performance),"320x240"));
 constexpr auto fast=ns64::game_surface(ns64::Display::Performance);
 static_assert(fast.w==320&&fast.h==240);
 auto x=ns64::viewport(ns64::Display::Original,640,480),y=ns64::viewport(ns64::Display::Full2x,1280,960);
 assert(x.x==160&&x.y==0&&x.w==960&&x.h==720);
 assert(y.x==0&&y.y==0&&y.w==1280&&y.h==720);
 assert(ns64::pixel_size(20,720)==20&&ns64::pixel_size(20,1080)==30&&ns64::pixel_size(20,2160)==60);
 ns2smb::Config a{"192.0.2.1","Games","N64","reader","testing-only","HOME"},b;
 assert(ns64::writeSmb(p,a)&&ns64::readSmb(p,b)&&b.password==a.password&&b.domain==a.domain);
 struct stat st{};assert(stat(p.c_str(),&st)==0&&(st.st_mode&077)==0);
 a.folder="../bad";assert(!ns64::writeSmb(p,a)&&ns64::readSmb(p,b)&&b.folder=="N64");
 a.folder="N64";a.password="a\ndomain=fake";assert(!ns64::writeSmb(p,a));
 assert(rename(p.c_str(),(p+".previous").c_str())==0&&ns64::readSmb(p,b)&&b.folder=="N64");
 assert(unlink((p+".previous").c_str())==0&&unlink(d.c_str())==0&&rmdir(dir)==0);
 puts("Saved display modes, full-screen geometry, native text scale, and validated SMB config PASS");
}
