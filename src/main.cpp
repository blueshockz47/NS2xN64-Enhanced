// SPDX-License-Identifier: GPL-2.0-or-later
#include "audio_stream.h"
#include "defaults.h"
#include "ns2_smb.h"
#include "render.h"
#include "rom.h"
#include "settings.h"
#include "pacing.h"
#include "sd_copy.h"
#include "core_select.h"
#include <EGL/egl.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>
#ifdef __SWITCH__
#include <switch.h>
#endif
using namespace std::chrono;
static constexpr unsigned white=0xf5f2ffff, muted=0xbeb9d6ff, lilac=0xc3acffff, aqua=0x9df6ddff;
#ifdef __SWITCH__
static const char* dataDir="sdmc:/switch/NS2xN64";
static const char* romDir="sdmc:/roms/n64";
#else
static const char* dataDir="./test-data";
static const char* romDir="./test-data/roms";
#endif
static std::string savDir,sysDir;
static retro_hw_render_callback hw{};
static retro_system_av_info av{};
static ns2ui::AudioStream pcm;
static bool inCore=false,started=false,paused=false;
static ns64::Display displayMode=ns64::Display::Original;
static std::string smbPath,displayPath,cpuPath;
static bool autoJit=true,activeJit=false,kartProfile=false,selectedAlt=false,activeAlt=false;
static const CoreApi* engine=&primaryCore;
static std::string enginePath,labSaveDir,labSystemDir;
#ifdef __SWITCH__
extern "C" int ns64_prepare_jit(void);
extern "C" void ns64_release_jit(void);
#endif
static const char* cpu_status(){
 return activeJit?"ARM64 JIT":autoJit?"Interpreter (JIT unavailable)":"Interpreter (Safe mode)";
}
static unsigned coreFrames=0,audioFrames=0;
static uint64_t gameKey=0,savedKey=0;
static std::string current;
static std::array<int16_t,4> axes{};
static uint16_t buttons=0;
#ifdef __SWITCH__
static bool audioOn=false,playing=false;
alignas(4096) static std::array<int16_t,2048> audioMem[ns2ui::audioBuffers];
static AudioOutBuffer audioBuf[ns2ui::audioBuffers];
static bool busy[ns2ui::audioBuffers];
#endif
static void log_cb(retro_log_level level,const char* fmt,...){
 if(level<RETRO_LOG_WARN)return;
 va_list v;va_start(v,fmt);vfprintf(stderr,fmt,v);va_end(v);
}
static bool env(unsigned cmd,void* arg){
 switch(cmd){
 case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:static_cast<retro_log_callback*>(arg)->log=log_cb;return true;
 case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:*static_cast<const char**>(arg)=(activeAlt?labSystemDir:sysDir).c_str();return true;
 case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:*static_cast<const char**>(arg)=(activeAlt?labSaveDir:savDir).c_str();return true;
 case RETRO_ENVIRONMENT_GET_CAN_DUPE:*static_cast<bool*>(arg)=true;return true;
 case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:return true;
 case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:return true;
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:return *static_cast<retro_pixel_format*>(arg)==RETRO_PIXEL_FORMAT_XRGB8888;
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:*static_cast<bool*>(arg)=false;return true;
 case RETRO_ENVIRONMENT_SET_GEOMETRY:av.geometry=*static_cast<retro_game_geometry*>(arg);return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE:{
   auto& v=*static_cast<retro_variable*>(arg);v.value=nullptr;
   if(activeAlt&&v.key){
     const std::string_view key=v.key;
     if(key=="parallel-n64-gfxplugin")v.value="glide64";
     else if(key=="parallel-n64-rspplugin")v.value="hle";
     else if(key=="parallel-n64-cpucore")v.value=activeJit?"dynamic_recompiler":"cached_interpreter";
     else if(key=="parallel-n64-screensize")v.value="320x240";
     else if(key=="parallel-n64-virefresh")v.value="auto";
   }else v.value=v.key?ns64::coreOption(v.key,displayMode,activeJit,kartProfile):nullptr;
   return v.value!=nullptr;
 }
 case RETRO_ENVIRONMENT_SET_HW_RENDER:{
   auto& v=*static_cast<retro_hw_render_callback*>(arg);
   if(v.context_type!=RETRO_HW_CONTEXT_OPENGLES3&&
     (v.context_type!=RETRO_HW_CONTEXT_OPENGLES_VERSION||v.version_major!=3||v.version_minor>1))return false;
   v.get_current_framebuffer=[]()->uintptr_t{return gfx::target();};
   v.get_proc_address=[](const char* n)->retro_proc_address_t{return reinterpret_cast<retro_proc_address_t>(eglGetProcAddress(n));};
   hw=v;return true;
 }
 default:return false;
 }
}
static void video(const void* ptr,unsigned w,unsigned h,size_t){
 if(ptr==RETRO_HW_FRAME_BUFFER_VALID){gfx::game(w,h,hw.bottom_left_origin);++coreFrames;}
}
static size_t sound(const int16_t* d,size_t n){audioFrames+=static_cast<unsigned>(n);pcm.add(d,n);return n;}
static void noop(){}
static void oneSample(int16_t l,int16_t r){const int16_t pair[]={l,r};sound(pair,1);}
static int16_t input(unsigned p,unsigned dev,unsigned index,unsigned id){
 if(p)return 0;
 if(dev==RETRO_DEVICE_JOYPAD){
  if(id==RETRO_DEVICE_ID_JOYPAD_MASK)return buttons;
  return id<16?((buttons>>id)&1):0;
 }
 if(dev==RETRO_DEVICE_ANALOG&&index<2&&id<2)return axes[index*2+id];
 return 0;
}
static void audio_off(){
#ifdef __SWITCH__
 if(audioOn){if(playing)audoutStopAudioOut();bool flushed=false;audoutFlushAudioOutBuffers(&flushed);audoutExit();audioOn=playing=false;}
#endif
}
static void audio_on(){
 pcm.start(static_cast<uint32_t>(av.timing.sample_rate),ns64::outputAudioFallback);
#ifdef __SWITCH__
 if(R_FAILED(audoutInitialize()))return;
 if(audoutGetChannelCount()!=2||audoutGetPcmFormat()!=PcmFormat_Int16||
    !pcm.start(static_cast<uint32_t>(av.timing.sample_rate),audoutGetSampleRate())){audoutExit();return;}
 std::fill(std::begin(busy),std::end(busy),false);audioOn=true;playing=false;
#endif
}
static void audio_push(){
#ifdef __SWITCH__
 if(!audioOn)return;
 for(size_t j=0;j<ns2ui::audioBuffers;j++){
   AudioOutBuffer* r=nullptr;u32 n=0;if(R_FAILED(audoutGetReleasedAudioOutBuffer(&r,&n))||!n||!r)break;
   for(size_t i=0;i<ns2ui::audioBuffers;i++)if(r==&audioBuf[i])busy[i]=false;
 }
 size_t queued=std::count(std::begin(busy),std::end(busy),true);
 for(size_t i=0;i<ns2ui::audioBuffers&&pcm.pending()>=ns2ui::audioBlock;i++){
   if(busy[i])continue;
   auto& b=audioBuf[i];b={};b.buffer=audioMem[i].data();b.buffer_size=sizeof(audioMem[i]);b.data_size=4*ns2ui::audioBlock;
   pcm.peek(audioMem[i].data(),ns2ui::audioBlock);
   auto rc=audoutAppendAudioOutBuffer(&b);
   if(R_FAILED(rc)&&!playing&&queued==0){
      if(R_FAILED(audoutStartAudioOut())){audio_off();return;}
      playing=true;rc=audoutAppendAudioOutBuffer(&b);
   }
   if(R_FAILED(rc))break;
   busy[i]=true;++queued;pcm.consume(ns2ui::audioBlock);
 }
 if(!playing&&queued>=ns2ui::audioPrime){
   if(R_FAILED(audoutStartAudioOut()))audio_off();else playing=true;
 }
#else
 pcm.consume(pcm.pending());
#endif
}
static std::string save_name(){
 char key[24];snprintf(key,sizeof key,"%016llx.srm",(unsigned long long)gameKey);
 return (activeAlt?labSaveDir:savDir)+"/"+key;
}
static bool load_save(const std::string& path,void* d,size_t n){
 FILE* f=fopen(path.c_str(),"rb");if(!f)return false;
 std::vector<uint8_t> v(n);bool ok=fread(v.data(),1,n,f)==n&&fgetc(f)==EOF&&!ferror(f);
 fclose(f);if(ok)memcpy(d,v.data(),n);return ok;
}
static bool save(){
 if(!inCore)return true;
 auto* d=static_cast<uint8_t*>(engine->retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));const auto n=engine->retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
 if(!d||!n||n>1024*1024)return false;
 uint64_t h=ns64::game_id(d,n);if(h==savedKey)return true;
 const auto path=save_name(),tmp=path+".writing",bak=path+".backup";
 FILE* f=fopen(tmp.c_str(),"wb");if(!f)return false;
 bool ok=fwrite(d,1,n,f)==n&&fflush(f)==0&&fsync(fileno(f))==0;
 if(fclose(f)!=0)ok=false;
 if(ok){
   struct stat st{};bool existing=stat(path.c_str(),&st)==0;
   if(existing){unlink(bak.c_str());ok=rename(path.c_str(),bak.c_str())==0;}
   if(ok&&rename(tmp.c_str(),path.c_str())!=0){if(existing)rename(bak.c_str(),path.c_str());ok=false;}
 }
 if(!ok){unlink(tmp.c_str());return false;}savedKey=h;return true;
}
static void close_game(){
 if(inCore){save();engine->retro_unload_game();}
 if(started){engine->retro_deinit();if(hw.context_destroy)hw.context_destroy();}
#ifdef __SWITCH__
 ns64_release_jit();
#endif
 audio_off();inCore=started=paused=activeJit=kartProfile=false;hw={};gfx::game(0,0,false);
}
static bool boot(std::vector<uint8_t>& rom,const std::string& name){
 if(!ns64::normalize(rom.data(),rom.size())||
    !gfx::configure_game(selectedAlt?ns64::Display::Performance:displayMode))return false;
 activeAlt=selectedAlt;
 engine=activeAlt?&parallelCore:&primaryCore;
 gameKey=ns64::game_id(rom.data(),rom.size());
 kartProfile=ns64::mario_kart(rom.data(),rom.size());
#ifdef __SWITCH__
 activeJit=autoJit&&ns64_prepare_jit();
 if(activeAlt&&activeJit)ns64_release_jit(); // The alternate core allocates its own arena.
#endif
 engine->retro_set_environment(env);engine->retro_set_video_refresh(video);engine->retro_set_audio_sample(oneSample);engine->retro_set_audio_sample_batch(sound);
 engine->retro_set_input_poll(noop);engine->retro_set_input_state(input);
 engine->retro_init();started=true;
 retro_game_info info{};info.data=rom.data();info.size=rom.size(); // No implicit adjacent disc, BIOS or Transfer Pak paths.
 if(!engine->retro_load_game(&info)){close_game();return false;}
 if(activeAlt)activeJit=activeJit&&alt_r4300_emumode>=2;
 inCore=true;
 if(!hw.context_reset){close_game();return false;}
 glBindFramebuffer(GL_FRAMEBUFFER,gfx::target());hw.context_reset();
 engine->retro_get_system_av_info(&av);
 if(!std::isfinite(av.timing.fps)||av.timing.fps<40||av.timing.fps>70)av.timing.fps=ns64::fallbackFps;
 auto* d=static_cast<uint8_t*>(engine->retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));const auto n=engine->retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
 if(d&&n&&n<=1024*1024){
   if(!load_save(save_name(),d,n))load_save(save_name()+".backup",d,n);
   savedKey=ns64::game_id(d,n);
 }
 if(!std::isfinite(av.timing.sample_rate)||av.timing.sample_rate<8000||av.timing.sample_rate>192000)av.timing.sample_rate=ns64::coreAudioRate;
 coreFrames=audioFrames=0;current=name;audio_on();return true;
}
struct Queue {
 std::thread worker;
 std::atomic<bool> done{true},cancel{false},writing{false};
 std::atomic<uint64_t> read{0},total{0};
 std::vector<std::string> names;
 std::vector<uint8_t> rom;
 bool ok=false,fetch=false,copy=false;
 ns64::CopyResult copyResult=ns64::CopyResult::Failed;
 ~Queue(){cancel=true;if(worker.joinable())worker.join();}
 template<typename F> void run(bool load,F cb,bool sdCopy=false){
   if(worker.joinable())worker.join();
   done=false;cancel=false;writing=false;read=total=0;fetch=load;copy=sdCopy;ok=false;
   copyResult=ns64::CopyResult::Failed;rom.clear();names.clear();
   try{worker=std::thread([this,cb](){try{ok=cb();}catch(...){ok=false;}done.store(true,std::memory_order_release);});}
   catch(...){done=true;}
 }
};
static std::vector<std::string> local_games(){
 std::vector<std::string> games;auto* d=opendir(romDir);
 if(d){
  for(unsigned i=0;i<8192&&games.size()<1024;i++){
    auto* e=readdir(d);if(!e)break;
    if(!ns2smb::game_name(e->d_name))continue;
    std::string p=std::string(romDir)+"/"+e->d_name;struct stat st{};
    if(lstat(p.c_str(),&st)==0&&S_ISREG(st.st_mode)&&st.st_size>=4096&&st.st_size<=static_cast<off_t>(ns2smb::max_rom))games.emplace_back(e->d_name);
  }closedir(d);
 }
 std::sort(games.begin(),games.end());return games;
}
static bool local_read(const std::string& path,Queue& q){
 FILE* f=fopen(path.c_str(),"rb");if(!f)return false;
 struct stat st{};bool ok=fstat(fileno(f),&st)==0&&S_ISREG(st.st_mode)&&st.st_size>=4096&&st.st_size<=static_cast<off_t>(ns2smb::max_rom);
 if(ok){
   q.rom.resize(static_cast<size_t>(st.st_size));q.total=q.rom.size();
   for(size_t off=0;off<q.rom.size()&&!q.cancel;){
     const auto n=fread(q.rom.data()+off,1,std::min<size_t>(65536,q.rom.size()-off),f);
     if(!n){ok=false;break;}off+=n;q.read=off;
   }
 }fclose(f);return ok&&!q.cancel;
}
static bool load_config(ns2smb::Config& c){return ns64::readSmb(smbPath,c);}
static const char* mode_label(){
 switch(displayMode){
 case ns64::Display::Full2x:return "Full Screen 2x";
 case ns64::Display::Performance:return "Performance";
 default:return "Original 4:3";
 }
}
static const char* mode_detail(){
 switch(displayMode){
 case ns64::Display::Full2x:return "1280 x 960. Fills the screen.";
 case ns64::Display::Performance:return "320 x 240. Lower GPU load, 4:3.";
 default:return "640 x 480. Native scale, 4:3.";
 }
}
static bool change_mode(int dir){
 constexpr ns64::Display modes[]={ns64::Display::Original,ns64::Display::Performance,ns64::Display::Full2x};
 int i=0;while(i<2&&modes[i]!=displayMode)++i;
 const auto next=modes[(i+3+dir)%3];
 if(!ns64::writeDisplay(displayPath,next))return false;
 displayMode=next;return true;
}
static constexpr const char* names[]={
 "Game display","NAS IPv4 address","Share name","Folder (optional)","Username","Password","Domain (optional)","Save NAS settings"
};
static std::array<std::string*,6> edit_fields(ns2smb::Config& cfg){
 return {&cfg.host,&cfg.share,&cfg.folder,&cfg.user,&cfg.password,&cfg.domain};
}
static unsigned opacity(unsigned col,unsigned a){return (col&~255u)|(((col&255u)*a+127u)/255u);}
static void keycap(int x,int y,int w,const char* key,bool active=false,unsigned alpha=255){
 gfx::panel(x,y,w,31,9,opacity(active?0xc1acffff:0x746791ff,alpha));
 gfx::panel(x+1,y+1,w-2,29,8,opacity(active?0x6853a7ff:0x3c315aff,alpha));
 const float inset=std::max(3.f,(w-gfx::key_width(17,key))*.5f);
 gfx::text(x+inset,y+3,17,opacity(white,alpha),key,w-inset-3);
}
static void hint(int x,int y,int w,const char* key,const char* label,bool active=false,int keyWidth=32){
 keycap(x,y,keyWidth,key,active);
 gfx::text(x+keyWidth+9,y+3,16,active?white:muted,label,w-keyWidth-9);
}
static void binding(int x,int y,int w,const char* key,const char* label,bool active=false,int keyWidth=33){
 gfx::panel(x-6,y-5,w,41,15,active?0x50357bf1:0x33284ce9,active);
 keycap(x,y,keyWidth,key,active);
 gfx::text(x+keyWidth+9,y+1,19,white,label,w-keyWidth-20);
}
static void launch_hint(unsigned alpha){
 gfx::panel(380,43,520,62,16,opacity(0x171126e4,alpha));
 gfx::panel(397,47,486,3,1,opacity(lilac,alpha));
 keycap(400,59,108,"L + R + +",true,alpha);
 gfx::text(523,58,23,opacity(white,alpha),"Open in-game menu",337);
}
static void menu_row(int y,const char* name,const std::string& value,bool selected){
 gfx::panel(260,y,760,41,10,selected?0x392463ef:0x241839df,selected);
 if(selected)gfx::panel(265,y+9,3,23,1,0xc3acffff);
 gfx::text(281,y+6,21,white,name,255);
 gfx::text(554,y+8,17,value.empty()?muted:lilac,value.empty()?"Not set":value,448);
}
static void settings(ns2smb::Config& cfg,bool nasTab,int selected,const std::string& msg){
 gfx::panel(0,0,1280,720,0,0x0806129c);
 gfx::panel(218,50,844,620,26,0x282044fc);
 gfx::text(259,74,34,white,"Settings");
 gfx::text(260,123,17,lilac,nasTab?"Configure your network library":"Choose how your games run");
 keycap(260,155,35,"L");
 for(int i=0;i<2;++i){
   const int x=307+i*170;
   const bool active=(i==1)==nasTab;
   gfx::panel(x,153,158,36,10,active?0x614792fe:0x382d55fa,active);
   if(active)gfx::panel(x+15,183,128,2,1,lilac);
   const char* label=i?"NAS / SMB":"Display";
   gfx::text(x+(158-gfx::key_width(19,label))*.5f,157,19,white,label,148);
 }
 keycap(985,155,35,"R");
 if(!nasTab){
   menu_row(222,names[0],std::string(mode_label())+"  /  "+mode_detail(),selected==0);
   menu_row(276,"CPU engine",autoJit?"Auto JIT (recommended)":"Safe interpreter",selected==1);
   menu_row(330,"Emulator core",selectedAlt?"ParaLLEl-N64 + Glide64 (Lab)":"Mupen64Plus-Next + GLideN64",selected==2);
   gfx::text(273,405,18,muted,"Changes apply at next launch. The Lab core has its own save folder.");
   gfx::text(273,440,18,muted,"Compare both cores at native resolution using the same game.");
 }else{
   const auto a=edit_fields(cfg);
   for(int i=1;i<=7;i++){
     std::string value=i==7?"Save and return to the library":*a[i-1];
     if(i==5&&!value.empty())value="Set (hidden)";
     menu_row(209+(i-1)*47,names[i],value,i==selected);
   }
 }
 gfx::text(261,551,17,lilac,msg,757);
 gfx::panel(260,590,760,1,1,0x8c79b095);
 binding(260,611,166,"A",nasTab?"Select":"Change",true);
 binding(450,611,214,"D-pad","Navigate",false,58);
 binding(865,611,155,"B","Back");
}
static void pause_menu(int selected,const std::string& title,const std::string& pace){
 gfx::panel(0,0,1280,720,0,0x090619b0);
 gfx::panel(228,135,824,450,28,0x231b44fb,true);
 gfx::text(267,166,35,white,"Game paused");
 gfx::text(269,222,21,lilac,title,735);
 gfx::text(269,253,17,muted,pace,735);
 gfx::text(269,277,16,aqua,std::string(cpu_status())+"   /   "+(activeAlt?"ParaLLEl-N64":mode_label()),735);
 const char* rows[]={"Resume game","Return to library"};
 for(int i=0;i<2;++i){
   const int y=305+63*i;
   gfx::panel(268,y,744,49,12,i==selected?0x4a347cf8:0x2d244adf,i==selected);
   if(i==selected)gfx::panel(280,y+11,3,27,1,aqua);
   gfx::text(297,y+9,22,white,rows[i]);
 }
 gfx::panel(268,487,744,1,1,0x8c79b095);
 binding(269,509,166,"A","Select",true);
 binding(450,509,205,"D-pad","Navigate",false,58);
 binding(850,509,162,"B","Resume");
}
#ifdef __SWITCH__
static bool edit_keyboard(int i,std::string& value){
 const bool secret=i==5;SwkbdConfig k;
 if(R_FAILED(swkbdCreate(&k,0)))return false;
 if(secret){swkbdConfigMakePresetPassword(&k);swkbdConfigSetDicFlag(&k,0);}
 else swkbdConfigMakePresetDefault(&k);
 swkbdConfigSetHeaderText(&k,i<0?"Search library":names[i]);
 swkbdConfigSetStringLenMax(&k,i==1?15:128);
 if(secret)swkbdConfigSetGuideText(&k,"Enter a new password. Leave empty to keep the current one.");
 else swkbdConfigSetInitialText(&k,value.c_str());
 char buf[513]{};
 const auto result=swkbdShow(&k,buf,sizeof buf);swkbdClose(&k);
 if(R_SUCCEEDED(result)&&(!secret||buf[0]))value=buf;
 volatile char* clear=buf;for(size_t n=0;n<sizeof buf;n++)clear[n]=0;
 return R_SUCCEEDED(result);
}
#endif
static void game_actions(const std::string& name,bool nas=true){
 gfx::panel(0,0,1280,720,0,0x090619b8);
 gfx::panel(242,176,796,368,27,0x231b44fb,true);
 gfx::text(280,209,34,white,nas?"NAS game":"Game options");
 gfx::text(282,265,24,lilac,name,712);
 binding(282,322,265,nas?"X":"A","Launch game",true);
 if(nas){
   gfx::text(571,329,18,muted,"Load to RAM, no SD copy.");
   binding(282,377,265,"Y","Copy to SD");
   gfx::text(571,383,18,muted,"Keep a copy for offline play.");
 }
 binding(282,455,139,"B","Back");
}
static void library(const std::vector<std::string>& list,bool nas,int selection,int first,const std::string& status,const Queue* q,const std::string& query={},bool grid=false){
 gfx::panel(30,26,1220,98,23,0x211c42e0);
 gfx::panel(48,45,65,58,14,0x56408bea,true);gfx::text(65,49,32,white,"64");
 gfx::text(138,37,41,white,"NS2xN64");
 gfx::text(140,90,16,lilac,"SWITCHNEST / NINTENDO 64");
 hint(595,63,173,"+",grid?"Grid view":"List view");
 keycap(802,63,42,"ZL");
 gfx::panel(855,58,149,41,12,0x3c315cdf,!nas);
 gfx::text(883,64,18,nas?muted:white,"SD CARD");
 gfx::panel(1016,58,151,41,12,0x3c315cdf,nas);
 gfx::text(1040,64,18,nas?white:muted,"NAS / SMB");
 keycap(1179,63,42,"ZR");
 gfx::panel(30,146,810,494,23,0x1d1b3dcb);
 gfx::panel(856,146,394,494,23,0x30214bdc);
 gfx::text(55,164,23,white,nas?"NAS library":"SD library");
 if(!query.empty())gfx::text(300,171,17,lilac,"Search: "+query,390);
 gfx::text(714,172,16,muted,std::to_string(list.size())+" titles");
 if(list.empty())gfx::text(57,232,21,muted,!query.empty()?"No matches. Press - to change search.":nas?"No ROMs to display. Press X to retry.":"Copy ROM files into /roms/n64/.");
 for(int n=0;n<8&&first+n<static_cast<int>(list.size());n++){
   const int at=first+n;
   if(grid){
     const int x=54+(n%2)*385,y=212+(n/2)*97;
     gfx::panel(x,y,375,85,13,at==selection?0x594e8eef:0x332b57c4,at==selection);
     gfx::panel(x+11,y+10,58,65,11,0x48366fea);
     gfx::text(x+24,y+31,19,lilac,"64");
     gfx::text(x+80,y+16,18,at==selection?white:muted,list[at],286);
     gfx::text(x+80,y+49,15,lilac,nas?"NAS":"SD");
   }else{
     const int y=212+n*49;
     gfx::panel(54,y,760,40,12,at==selection?0x594e8eef:0x332b57c4,at==selection);
     gfx::text(71,y+7,17,at==selection?white:muted,list[at],706);
   }
 }
 gfx::text(883,165,18,aqua,nas?"NETWORK STORAGE":"LOCAL STORAGE");
 gfx::panel(885,210,336,198,23,0x463266e0);gfx::text(981,250,70,lilac,"N64");
 gfx::text(913,365,16,white,"NINTENDO 64");
 gfx::text(885,436,24,white,list.empty()?"Game library":list[selection],327);
 gfx::text(885,496,16,muted,nas?"Signed SMB 2/3   /   Read-only":"Z64   /   V64   /   N64");
 gfx::text(885,535,16,muted,"Cartridge saves are kept on SD.");
 gfx::text(885,569,18,white,mode_label());
 gfx::panel(36,640,1208,1,1,0x8373a595);
 gfx::text(36,646,14,muted,status,1180);
 hint(36,676,140,"A","Options",true);
 hint(184,676,154,"Y","Settings");
 hint(345,676,150,"X","Refresh");
 hint(507,676,156,"-","Search");
 hint(679,676,200,"L/R","Page / Hold",false,46);
 hint(1019,676,150,"B","Exit");
 if(q&&!q->done){
   gfx::panel(320,262,640,182,23,0x38264ef8,true);
   gfx::text(357,283,27,white,q->copy?(q->writing?"Writing to SD":"Downloading from NAS"):q->fetch?"Loading cartridge":"Refreshing library");
   const uint64_t total=q->total,read=q->read;
   const float f=total?std::min(1.f,float(read)/float(total)):0;
   gfx::panel(358,350,560,12,6,0x6f5c90fc);
   if(f>0)gfx::panel(358,350,560*f,12,6,0xb09dffff);
   gfx::text(358,389,17,muted,q->fetch?"B  Cancel":"Files will appear when the source responds.");
 }
}
static void init_dirs(){
 savDir=std::string(dataDir)+"/saves";labSaveDir=std::string(dataDir)+"/lab-saves";labSystemDir=std::string(dataDir)+"/lab-system";enginePath=std::string(dataDir)+"/core.mode";sysDir=std::string(dataDir)+"/system";
 smbPath=std::string(dataDir)+"/smb.conf";displayPath=std::string(dataDir)+"/display.mode";cpuPath=std::string(dataDir)+"/cpu.mode";
 mkdir(dataDir,0777);mkdir(savDir.c_str(),0777);mkdir(labSaveDir.c_str(),0777);mkdir(labSystemDir.c_str(),0777);mkdir(sysDir.c_str(),0777);
 displayMode=ns64::readDisplay(displayPath);autoJit=ns64::readAutoJit(cpuPath);selectedAlt=ns64::readAltCore(enginePath);
}
#ifdef __SWITCH__
static std::string fold_search(std::string s){
 for(char& c:s)if(c>='A'&&c<='Z')c=char(c+('a'-'A'));
 return s;
}
static void padInput(PadState& pad){
 const auto b=padGetButtons(&pad);
 const struct {u64 mask;unsigned id;} map[]={
 {HidNpadButton_A,RETRO_DEVICE_ID_JOYPAD_B},{HidNpadButton_B,RETRO_DEVICE_ID_JOYPAD_Y},
 {HidNpadButton_Plus,RETRO_DEVICE_ID_JOYPAD_START},
 {HidNpadButton_Up,RETRO_DEVICE_ID_JOYPAD_UP},{HidNpadButton_Down,RETRO_DEVICE_ID_JOYPAD_DOWN},
 {HidNpadButton_Left,RETRO_DEVICE_ID_JOYPAD_LEFT},{HidNpadButton_Right,RETRO_DEVICE_ID_JOYPAD_RIGHT},
 {HidNpadButton_L,RETRO_DEVICE_ID_JOYPAD_SELECT},{HidNpadButton_R,RETRO_DEVICE_ID_JOYPAD_R2},
 {HidNpadButton_ZL|HidNpadButton_ZR,RETRO_DEVICE_ID_JOYPAD_L2}};
 buttons=0;for(auto m:map)if(b&m.mask)buttons|=uint16_t(1u<<m.id);
 for(unsigned i=0;i<2;i++){auto a=padGetStickPos(&pad,i);axes[2*i]=int16_t(std::clamp(a.x,-32767,32767));axes[2*i+1]=int16_t(-std::clamp(a.y,-32767,32767));}
}
int main(){
 if(R_FAILED(romfsInit()))return 1;
 init_dirs();const bool net=R_SUCCEEDED(socketInitializeDefault());
 if(!gfx::init("romfs:/OpenSans-Regular.ttf")){gfx::end();if(net)socketExit();romfsExit();return 1;}
 padConfigureInput(1,HidNpadStyleSet_NpadStandard);PadState pad;padInitializeDefault(&pad);
 {
 Queue q;auto all=local_games(),listing=all;int selection=0,first=0;bool nas=false,task=false,grid=false;
 std::string msg="Choose a cartridge",pending,settingsMsg,query;
 bool showSettings=false,nasSettings=false,showNasActions=false;int setting=1,pauseRow=0;ns2smb::Config draft;
 auto repeatAt=steady_clock::now(),saveAt=repeatAt,launchAt=repeatAt,paceAt=repeatAt;
 auto pageAt=repeatAt,exitAt=steady_clock::time_point{};
 const auto filter=[&](){
   listing.clear();selection=first=0;
   const auto term=fold_search(query);
   for(const auto& item:all)if(term.empty()||fold_search(item).find(term)!=std::string::npos)listing.push_back(item);
 };
 ns64::Pacer pacer;
 unsigned measured=0,lastPresented=0;unsigned oldHint=0;bool oldPaused=false;std::string pace="Measuring emulation pace...";
 const auto refresh=[&](){
   if(task)return;
   if(nas){
     ns2smb::Config conf;
     if(!net||!load_config(conf)){all.clear();filter();msg="Press Y, then R for NAS settings.";return;}
     q.run(false,[&,conf](){return ns2smb::games(conf,q.names);});
   }else q.run(false,[&](){q.names=local_games();return true;});
   task=true;
 };
 const auto nasTransfer=[&](bool copy){
   ns2smb::Config conf;
   if(!net||!load_config(conf)){msg="Press Y, then R for NAS settings.";return;}
   auto name=pending;
   q.run(true,[&,name,conf,copy](){
     if(!ns2smb::read_game(conf,name,q.rom,&q.read,&q.total,&q.cancel))return false;
     if(!copy)return true;
     if(q.cancel)return false;
     q.read=0;q.writing=true;
     mkdir("sdmc:/roms",0777);
     q.copyResult=ns64::copyToSd(romDir,name,q.rom,q.cancel,q.read);
     return q.copyResult==ns64::CopyResult::Ok;
   },copy);
   task=true;
 };
 while(appletMainLoop()){
   padUpdate(&pad);const auto down=padGetButtonsDown(&pad),held=padGetButtons(&pad);
   auto now=steady_clock::now();padInput(pad);
   if(inCore){
     constexpr auto menu=HidNpadButton_L|HidNpadButton_R|HidNpadButton_Plus;
     constexpr auto legacy=HidNpadButton_StickL|HidNpadButton_StickR;
     const bool menuPress=((held&menu)==menu&&(down&menu))||
                         ((held&legacy)==legacy&&(down&legacy))||(down&HidNpadButton_Minus);
     if(!paused&&menuPress){paused=true;pauseRow=0;audio_off();save();}
     else if(paused){
       if(down&(HidNpadButton_AnyUp|HidNpadButton_AnyDown))pauseRow=1-pauseRow;
       if((down&HidNpadButton_X)||((down&HidNpadButton_A)&&pauseRow==1)){
         close_game();msg="Returned to library";continue;
       }
       if(menuPress||(down&(HidNpadButton_B|HidNpadButton_A))){
         paused=false;audio_on();pacer.reset(now,av.timing.fps);paceAt=now;measured=0;
         buttons=0; // Do not leak the Resume menu input into the first core step.
       }
     }
     if(!paused){
       if(!pacer.due(now)){svcSleepThread(500000);continue;}
       unsigned steps=0;
       do{
         glBindFramebuffer(GL_FRAMEBUFFER,gfx::target());engine->retro_run();audio_push();
         pacer.step();++steps;++measured;
       }while(steps<ns64::Pacer::maxSteps&&pacer.due(steady_clock::now()));
       const auto after=steady_clock::now();
       pacer.capDebt(after);
       const double elapsed=duration<double>(after-paceAt).count();
       if(elapsed>=2.0){
         char report[100];
         snprintf(report,sizeof report,"Emulation pace: %.0f%%  /  %.2f of %.2f Hz",100.0*measured/elapsed/av.timing.fps,measured/elapsed,av.timing.fps);
         pace=report;paceAt=after;measured=0;
       }
       if(after>=saveAt){save();saveAt=after+seconds(20);}
     }
     const auto hintMs=duration_cast<milliseconds>(now-launchAt).count();
     const unsigned showHint=paused||hintMs>=3200?0:hintMs<=2200?255:unsigned((3200-hintMs)*255/1000);
     // No need to redraw or swap a duplicate frame. Changes to the pause
     // overlay and the start hint still update immediately.
     if(paused||oldPaused!=paused||oldHint!=showHint||lastPresented!=coreFrames){
       gfx::begin(false);gfx::draw_game();
       if(paused)pause_menu(pauseRow,current,pace);
       else if(showHint)launch_hint(showHint);
       gfx::present();oldHint=showHint;oldPaused=paused;lastPresented=coreFrames;
     }
     if(paused)svcSleepThread(10000000);
     continue;
   }

   if(task&&q.done){
     if(q.worker.joinable())q.worker.join();
     if(q.fetch){
        if(q.copy){
          if(q.ok)msg="Copied to SD. Press L to find it in the SD library.";
          else if(q.copyResult==ns64::CopyResult::Exists)msg="This name already exists on SD. The existing game was kept.";
          else if(q.copyResult==ns64::CopyResult::Invalid)msg="Not a valid N64 cartridge. Nothing copied.";
          else if(q.cancel)msg="Copy cancelled.";
          else msg="Copy failed. Check the NAS connection and available SD space.";
        }else if(!q.cancel&&q.ok&&boot(q.rom,pending)){
          launchAt=paceAt=steady_clock::now();measured=0;lastPresented=0;oldHint=false;oldPaused=false;pace="Measuring emulation pace...";
          pacer.reset(launchAt,av.timing.fps);saveAt=launchAt+seconds(20);
        }
        else msg=q.cancel?"Loading cancelled":"Unable to open cartridge.";
        std::vector<uint8_t>().swap(q.rom);
     }else{
       all=q.ok?std::move(q.names):std::vector<std::string>{};filter();
       msg=q.ok?"Library refreshed":"Cannot reach NAS. Check NAS settings and SMB signing.";
     }
     task=false;if(inCore)continue;
   }
   if(showNasActions){
     if(down&HidNpadButton_B)showNasActions=false;
     else if(nas&&(down&(HidNpadButton_X|HidNpadButton_Y))){
       showNasActions=false;nasTransfer(!(down&HidNpadButton_X));
     }else if(!nas&&(down&HidNpadButton_A)){
       showNasActions=false;auto name=pending;
       q.run(true,[&,name](){return local_read(std::string(romDir)+"/"+name,q);});task=true;
     }
     gfx::begin();library(listing,nas,selection,first,msg,task?&q:nullptr,query,grid);
     if(showNasActions)game_actions(pending,nas);
     gfx::present();svcSleepThread(15000000);continue;
   }
   if(showSettings){
     if(down&HidNpadButton_B){showSettings=false;draft={};}
     else{
       if(down&HidNpadButton_L){nasSettings=false;setting=0;settingsMsg.clear();}
       if(down&HidNpadButton_R){nasSettings=true;setting=1;settingsMsg="Use a read-only NAS account. Password is stored on the SD card.";}
       if(!nasSettings){
         if(down&HidNpadButton_AnyUp)setting=(setting+2)%3;
         if(down&HidNpadButton_AnyDown)setting=(setting+1)%3;
         if(down&(HidNpadButton_A|HidNpadButton_AnyLeft|HidNpadButton_AnyRight)){
           bool ok=false;
           if(setting==0)ok=change_mode((down&HidNpadButton_AnyLeft)?-1:1);
           else if(setting==1){if((ok=ns64::writeAutoJit(cpuPath,!autoJit)))autoJit=!autoJit;}
           else if((ok=ns64::writeAltCore(enginePath,!selectedAlt)))selectedAlt=!selectedAlt;
           settingsMsg=ok?"Saved for the next game.":"Could not save this setting.";
         }
       }else{
         if(down&HidNpadButton_AnyUp)setting=setting==1?7:setting-1;
         if(down&HidNpadButton_AnyDown)setting=setting==7?1:setting+1;
         if(down&HidNpadButton_A){
           if(setting==7){
             if(ns64::writeSmb(smbPath,draft)){
               showSettings=false;draft={};msg="NAS settings saved.";if(nas)refresh();
             }else settingsMsg="Check IPv4 address, share, user and password. Make sure SD is writable.";
           }else{
             auto fields=edit_fields(draft);if(edit_keyboard(setting,*fields[setting-1]))settingsMsg="Select Save NAS settings when finished.";
           }
         }
       }
     }
     if(showSettings){gfx::begin();settings(draft,nasSettings,setting,settingsMsg);gfx::present();}
     svcSleepThread(15000000);continue;
   }
   if(task){if(down&HidNpadButton_B)q.cancel=true;}
   else{
     if(down&HidNpadButton_B){
       if(now<exitAt)break;
       exitAt=now+seconds(2);msg="Press B again to exit";
     }else if((down||now>=exitAt)&&msg=="Press B again to exit"){exitAt={};msg="Choose a cartridge";}
     if(down&(HidNpadButton_Y|HidNpadButton_StickR)){
       draft={};load_config(draft);showSettings=true;nasSettings=nas;setting=nas?1:0;
       settingsMsg=nas?"Use a read-only NAS account. Password is stored on the SD card.":"";
       continue;
     }
     if((down&HidNpadButton_ZR)&&!nas){nas=true;all.clear();filter();refresh();}
     if((down&HidNpadButton_ZL)&&nas){nas=false;all.clear();filter();refresh();}
     if((down&HidNpadButton_Minus)&&!task){
       if(edit_keyboard(-1,query))filter();
     }
     if(down&HidNpadButton_X)refresh();
     if(down&HidNpadButton_Plus){grid=!grid;first=0;}
     if(!listing.empty()&&!task){
       const auto mask=(HidNpadButton_AnyUp|HidNpadButton_AnyDown)|(grid?(HidNpadButton_AnyLeft|HidNpadButton_AnyRight):0);
       if((held&mask)&&((down&mask)||now>=repeatAt)){
         const int delta=(held&HidNpadButton_AnyUp)?(grid?-2:-1):(held&HidNpadButton_AnyDown)?(grid?2:1):(held&HidNpadButton_AnyLeft)?-1:1;
         selection=std::clamp(selection+delta,0,int(listing.size())-1);
         repeatAt=now+milliseconds((down&mask)?230:90);
       }
       constexpr auto pages=HidNpadButton_L|HidNpadButton_R;
       if((held&pages)&&((down&pages)||now>=pageAt)){
         selection=std::clamp(selection+((held&HidNpadButton_L)?-8:8),0,int(listing.size())-1);
         pageAt=now+milliseconds((down&pages)?245:90);
       }
       if(grid){
         int top=first/2,row=selection/2;
         first=2*std::clamp(top,std::max(0,row-3),row);
       }else first=std::clamp(first,std::max(0,selection-7),selection);
       if(down&HidNpadButton_A){
         pending=listing[selection];showNasActions=true;
       }
     }
   }
   gfx::begin();library(listing,nas,selection,first,msg,task?&q:nullptr,query,grid);if(showNasActions)game_actions(pending,nas);gfx::present();svcSleepThread(15000000);
 }
 close_game();
 }
 gfx::end();if(net)socketExit();romfsExit();return 0;
}
#else
int main(int argc,char** argv){
 init_dirs();
 const std::string view=argc==3?argv[1]:"";
 const bool hi=view=="--settings"||view=="--display"||view=="--pause"||view=="--nas-options"||view=="--grid";
 if(!gfx::init("assets/fonts/OpenSans-Regular.ttf",hi?1920:1280,hi?1080:720))return 1;
 if(hi){
   gfx::begin();ns2smb::Config sample{"192.0.2.14","Games","Nintendo 64","read-only","hidden-never-rendered",""};
   if(view=="--grid")library({"Sample cartridge 01.z64","Sample cartridge 02.v64","Homebrew test.n64"},false,0,0,"Choose a cartridge",nullptr,"",true);
   else if(view=="--nas-options"){library({"Sample cartridge.z64"},true,0,0,"Choose a cartridge",nullptr);game_actions("Sample cartridge.z64");}
   else if(view=="--pause")pause_menu(0,"Sample cartridge","Emulation pace: 100%  /  59.94 of 59.94 Hz");
   else settings(sample,view=="--settings",view=="--settings"?5:1,view=="--settings"?"Save NAS settings to use this share.":"");
   const bool ok=gfx::capture(argv[2]);gfx::end();return ok?0:2;
 }
 const bool testFull=argc==4&&std::string(argv[3])=="--full";
 const bool testPerf=argc==4&&std::string(argv[3])=="--performance";
 displayMode=testFull?ns64::Display::Full2x:testPerf?ns64::Display::Performance:ns64::Display::Original;
 if(argc==3&&std::string(argv[1])=="--preview"){
   gfx::begin();library({"Sample cartridge 01.z64","Sample cartridge 02.v64","Homebrew test.n64"},false,0,0,"Choose a cartridge",nullptr);
   bool ok=gfx::capture(argv[2]);gfx::end();return ok?0:2;
 }
 const bool testAlt=argc==4&&std::string(argv[3])=="--alt";
 if(argc!=3&&!testFull&&!testPerf&&!testAlt)return 2;
 Queue q;if(!local_read(argv[1],q))return 3;
 for(unsigned cycle=0;cycle<3;cycle++){
   selectedAlt=testAlt&&(cycle!=1);
   if(!boot(q.rom,"Test cartridge"))return 3;
   const auto expected=ns64::game_surface(activeAlt?ns64::Display::Performance:displayMode);
   if(av.geometry.base_width!=expected.w||av.geometry.base_height!=expected.h){
     fprintf(stderr,"unexpected geometry %ux%u for %s\n",av.geometry.base_width,av.geometry.base_height,activeAlt?"LAB":"MAIN");return 5;
   }
   for(int i=0;i<180;i++){glBindFramebuffer(GL_FRAMEBUFFER,gfx::target());engine->retro_run();audio_push();}
   gfx::begin(false);gfx::draw_game();
   if(cycle==2&&!gfx::capture(argv[2]))return 4;
   fprintf(stderr,"%s cycle %u: %u frames, %u audio samples\n",activeAlt?"ParaLLEl-N64":"Mupen64Plus-Next",cycle+1,coreFrames,audioFrames);
   if(coreFrames<160||audioFrames<110000)return 4;
   close_game();
 }
 gfx::end();return 0;
}
#endif
