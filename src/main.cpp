#include "artwork/gallery.h"
#include "artwork/layout.h"
#ifdef __SWITCH__
#include <curl/curl.h>
#endif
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
#include "header_layout.h"
#include "pause_menu.h"
#include "touch_gate.h"
#include "cheat_patch.h"
#include "builtin_cheats.h"
#include "save_states.h"
#include "joycon.h"
#include "exit_confirm.h"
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
#include <tuple>
#include <unistd.h>
#include <vector>
#ifdef __SWITCH__
#include <switch.h>
#endif
using namespace std::chrono;
static constexpr unsigned white=0xf5f2ffff, muted=0xd4cceaff, lilac=0xc3acffff, aqua=0x9df6ddff;
#ifdef __SWITCH__
static const char* catalogPath="romfs:/cheats.tsv";
static const char* dataDir="sdmc:/switch/NS2xN64";
static const char* romDir="sdmc:/roms/n64";
#else
static const char* catalogPath="build/catalog/cheats.tsv";
static const char* dataDir="./test-data";
static const char* romDir="./test-data/roms";
#endif
static std::string savDir,sysDir;
static retro_hw_render_callback hw{};
static retro_system_av_info av{};
static ns2ui::AudioStream pcm;
static bool inCore=false,started=false,paused=false;
static ns64::Display displayMode=ns64::Display::Original,runMode=ns64::Display::Original;
static bool highAudio=true;
static unsigned themeIndex=0;
static std::string themePath,audioQualityPath;
static std::string smbPath,displayPath,cpuPath;
static bool showFps=false,soundOn=true,patchSession=false,secondController=false;
static bool stateFault=false;
static std::string statesRoot;
namespace states=ns64::states;
using StateSlots=std::array<states::Slot,states::slots>;
static std::string optionsPath,presentationPath,controlsPath;
static ns64::Controls controlMap=ns64::defaultControls;
static ns64::Presentation presentation;
static float badgeX=0,badgeY=0;
static ns64::Display game_mode(bool alt){
 return alt?ns64::parallel_mode(presentation.altScale):displayMode;
}
static bool autoJit=true,activeJit=false,kartProfile=false,selectedAlt=true,activeAlt=false;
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
static std::array<std::array<int16_t,4>,2> axes{};
static std::array<uint16_t,2> buttons{};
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
     else if(key=="parallel-n64-screensize")v.value=ns64::render_mode(runMode).core;
     else if(key=="parallel-n64-virefresh")v.value="auto";
     else if(key=="parallel-n64-alt-map")v.value="enabled";
   }else v.value=v.key?ns64::coreOption(v.key,runMode,activeJit,kartProfile):nullptr;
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
static size_t sound(const int16_t* d,size_t n){audioFrames+=static_cast<unsigned>(n);if(soundOn)pcm.add(d,n);return n;}
static void noop(){}
static void oneSample(int16_t l,int16_t r){const int16_t pair[]={l,r};sound(pair,1);}
static int16_t input(unsigned p,unsigned dev,unsigned index,unsigned id){
 if(p>=2)return 0;
 if(dev==RETRO_DEVICE_JOYPAD){
  if(id==RETRO_DEVICE_ID_JOYPAD_MASK)return buttons[p];
  return id<16?((buttons[p]>>id)&1):0;
 }
 if(dev==RETRO_DEVICE_ANALOG&&index<2&&id<2)return axes[p][index*2+id];
 return 0;
}
static void audio_off(){
#ifdef __SWITCH__
 if(audioOn){if(playing)audoutStopAudioOut();bool flushed=false;audoutFlushAudioOutBuffers(&flushed);audoutExit();audioOn=playing=false;}
#endif
}
static void audio_on(){
 if(!soundOn)return;
 pcm.start(static_cast<uint32_t>(av.timing.sample_rate),ns64::outputAudioFallback,highAudio);
#ifdef __SWITCH__
 if(R_FAILED(audoutInitialize()))return;
 if(audoutGetChannelCount()!=2||audoutGetPcmFormat()!=PcmFormat_Int16||
    !pcm.start(static_cast<uint32_t>(av.timing.sample_rate),audoutGetSampleRate(),highAudio)){audoutExit();return;}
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
 if(!inCore||patchSession||stateFault)return true;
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
 if(inCore){save();if(patchSession)engine->retro_cheat_reset();engine->retro_unload_game();}
 if(started){engine->retro_deinit();if(hw.context_destroy)hw.context_destroy();}
#ifdef __SWITCH__
 ns64_release_jit();
#endif
 audio_off();inCore=started=paused=activeJit=kartProfile=patchSession=stateFault=false;hw={};gfx::game(0,0,false);
}
static bool boot(std::vector<uint8_t>& rom,const std::string& name,const ns64::CheatPatch* patch=nullptr){
 if(!ns64::normalize(rom.data(),rom.size()))return false;
 gameKey=ns64::game_id(rom.data(),rom.size());
 if(patch&&patch->id!=gameKey)return false;
 runMode=game_mode(selectedAlt);
 if(!gfx::configure_game(runMode,selectedAlt&&presentation.altFull)){
   runMode=selectedAlt?ns64::Display::Performance:ns64::Display::Original;
   if(!gfx::configure_game(runMode,selectedAlt&&presentation.altFull))return false;
 }
 patchSession=patch!=nullptr;
 activeAlt=selectedAlt;
 engine=activeAlt?&parallelCore:&primaryCore;
 kartProfile=ns64::mario_kart(rom.data(),rom.size());
#ifdef __SWITCH__
 activeJit=autoJit&&ns64_prepare_jit();
 if(activeAlt&&activeJit)ns64_release_jit(); // The alternate core allocates its own arena.
#endif
 engine->retro_set_environment(env);engine->retro_set_video_refresh(video);engine->retro_set_audio_sample(oneSample);engine->retro_set_audio_sample_batch(sound);
 engine->retro_set_input_poll(noop);engine->retro_set_input_state(input);
 engine->retro_init();started=true;
 for(unsigned p=0;p<4;++p)engine->retro_set_controller_port_device(p,p==0||(p==1&&secondController)?RETRO_DEVICE_JOYPAD:RETRO_DEVICE_NONE);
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
 if(patch)engine->retro_cheat_set(0,true,patch->codes.c_str());
 coreFrames=audioFrames=0;current=name;audio_on();return true;
}
static states::Identity state_id(){
 return {gameKey,activeAlt?states::parallelV1:states::mupenV1};
}
static size_t state_size(){
 if(!inCore||patchSession||stateFault||!coreFrames)return 0;
 const size_t n=engine->retro_serialize_size();
 return n>states::maxBytes?0:n;
}
static bool capture_state(size_t n,std::vector<uint8_t>& out){
 if(!n||n>states::maxBytes)return false;
 try{out.assign(n,0);}catch(...){return false;}
 glBindFramebuffer(GL_FRAMEBUFFER,gfx::target());
 buttons={};axes={};
 return engine->retro_serialize(out.data(),out.size());
}
static bool save_state(int slot){
 std::vector<uint8_t> bytes;
 const auto n=state_size();
 return n&&states::makeFolder(statesRoot)&&capture_state(n,bytes)&&
    states::write(states::pathFor(statesRoot,state_id(),slot),state_id(),bytes);
}
enum class LoadState { Loaded, Invalid, Rejected, Halt };
static LoadState load_state(int slot){
 std::vector<uint8_t> incoming,rollback;
 const auto n=state_size();
 if(!n||!states::read(states::pathFor(statesRoot,state_id(),slot),state_id(),n,incoming))return LoadState::Invalid;
 const auto saveSize=engine->retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
 const auto* data=static_cast<uint8_t*>(engine->retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
 if(saveSize>1024*1024||(!data&&saveSize))return LoadState::Rejected;
 std::vector<uint8_t> cart;
 try{if(saveSize)cart.assign(data,data+saveSize);}catch(...){return LoadState::Rejected;}
 if(!capture_state(n,rollback))return LoadState::Rejected;
 auto apply=[&](const std::vector<uint8_t>& bytes){
   glBindFramebuffer(GL_FRAMEBUFFER,gfx::target());
   return engine->retro_unserialize(bytes.data(),bytes.size());
 };
 const bool loaded=apply(incoming);
 const bool recovered=loaded||apply(rollback);
 auto* currentData=static_cast<uint8_t*>(engine->retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
 const bool saveIntact=!saveSize||(currentData&&engine->retro_get_memory_size(RETRO_MEMORY_SAVE_RAM)==saveSize);
 if(saveIntact&&saveSize)memcpy(currentData,cart.data(),saveSize);
 if(!recovered||!saveIntact){stateFault=true;return LoadState::Halt;}
 return loaded?LoadState::Loaded:LoadState::Rejected;
}
static StateSlots state_slots(){
 StateSlots statuses{};
 const auto n=state_size();
 if(n)for(int i=0;i<states::slots;++i)statuses[i]=states::inspect(states::pathFor(statesRoot,state_id(),i),state_id(),n);
 return statuses;
}
struct Queue {
 std::thread worker;
 std::atomic<bool> done{true},cancel{false},writing{false};
 std::atomic<uint64_t> read{0},total{0};
 std::vector<std::string> names;
 std::vector<uint8_t> rom;
 bool ok=false,fetch=false,copy=false,openCatalog=false;
 ns64::CopyResult copyResult=ns64::CopyResult::Failed;
 ~Queue(){cancel=true;if(worker.joinable())worker.join();}
 template<typename F> void run(bool load,F cb,bool sdCopy=false,bool cheats=false){
   if(worker.joinable())worker.join();
   done=false;cancel=false;writing=false;read=total=0;fetch=load;copy=sdCopy;openCatalog=cheats;ok=false;
   copyResult=ns64::CopyResult::Failed;rom.clear();names.clear();
   try{worker=std::thread([this,cb](){try{ok=cb();}catch(...){ok=false;}done.store(true,std::memory_order_release);});}
   catch(...){done=true;}
 }
};
static std::vector<std::string> local_games(){
 std::vector<std::string> games;
 std::vector<std::pair<std::string,unsigned>> dirs{{"",0}};
 unsigned scanned=0;
 for(size_t curr=0;curr<dirs.size()&&scanned<8192&&games.size()<1024;curr++){
  const auto [sub,depth]=dirs[curr];
  const std::string base=std::string(romDir)+(sub.empty()?"":"/"+sub);
  auto* d=opendir(base.c_str());if(!d)continue;
  for(;scanned<8192&&games.size()<1024;scanned++){
    const auto* e=readdir(d);if(!e)break;
    if(sub.empty()&&(std::string_view(e->d_name)=="covers"||std::string_view(e->d_name)=="Covers"))continue;
    const std::string rel=sub.empty()?e->d_name:sub+"/"+e->d_name;
    if(!ns2art::safe_path(rel))continue;
    std::string p=std::string(romDir)+"/"+rel;struct stat st{};
    if(lstat(p.c_str(),&st)!=0)continue;
    if(S_ISDIR(st.st_mode)&&depth<7&&dirs.size()<256)dirs.emplace_back(rel,depth+1);
    else if(S_ISREG(st.st_mode)&&ns2smb::game_path(rel)&&st.st_size>=4096&&st.st_size<=static_cast<off_t>(ns2smb::max_rom))
      games.push_back(rel);
  }
  closedir(d);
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
static bool change_mode(int dir){
 constexpr ns64::Display modes[]={ns64::Display::Performance,ns64::Display::Original,
   ns64::Display::HD720,ns64::Display::HD960,ns64::Display::HD1080,ns64::Display::Full2x};
 constexpr int count=sizeof modes/sizeof modes[0];
 int i=0;while(i<count-1&&modes[i]!=displayMode)++i;
 const auto next=modes[(i+count+dir)%count];
 if(!ns64::writeDisplay(displayPath,next))return false;
 displayMode=next;return true;
}
enum NasRow { NasHost=1,NasShare,NasFolder,NasUser,NasPassword,NasDomain,NasSave,NasDownload,NasMissing,NasEnd };
static constexpr const char* names[]={
 "Game display","NAS IPv4 address","Share name","Folder (optional)","Username","Password","Domain (optional)","Save NAS settings",
 "Download Covers from SMB","Download Missing Covers"
};
static std::array<std::string*,6> edit_fields(ns2smb::Config& cfg){
 return {&cfg.host,&cfg.share,&cfg.folder,&cfg.user,&cfg.password,&cfg.domain};
}
static unsigned opacity(unsigned col,unsigned a){return (col&~255u)|(((col&255u)*a+127u)/255u);}
static void keycap(int x,int y,int w,const char* key,bool active=false,unsigned alpha=255){
 gfx::panel(x,y,w,31,9,opacity(active?0xe0ceffff:0x8977b5ff,alpha));
 gfx::panel(x+1,y+1,w-2,29,8,opacity(active?0x9c6edfff:0x564578ff,alpha));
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
static void gbxButton(int x,int y,int w,int h,bool focus=false){
 const int r=std::min({w/2,h/2,22});
 gfx::panel(x,y+3,w,h,r,0x000000a0);
 gfx::panel(x,y,w,h,r,focus?0x50357bf1:0x33284ce9,focus);
 if(w>2*r+4)gfx::panel(x+r,y+2,w-2*r,1,1,opacity(lilac,focus?135:68));
}
static void gbxAction(int x,int y,int w,int h,const char* key,const char* label,bool active=false,int keyWidth=32){
 gbxButton(x,y,w,h,active);
 const int ky=y+(h-31)/2;
 keycap(x+8,ky,keyWidth,key,active);
 gfx::text(x+keyWidth+20,ky+2,18,white,label,w-keyWidth-27);
}
static void launch_hint(unsigned alpha,bool sideways=false){
 gfx::panel(380,329,520,62,16,opacity(0x171126e4,alpha));
 gfx::panel(397,333,486,3,1,opacity(lilac,alpha));
 keycap(400,345,sideways?161:108,sideways?"SL + SR + Stick":"L3 + R3",true,alpha);
 gfx::text(sideways?577:523,344,23,opacity(white,alpha),"Open in-game menu",sideways?283:337);
}
static void menu_row(int y,const char* name,const std::string& value,bool selected,bool compact=false){
 gfx::panel(260,y,760,compact?36:41,10,selected?0x392463ef:0x241839df,selected);
 if(selected)gfx::panel(265,y+9,3,23,1,0xc3acffff);
 gfx::text(281,y+(compact?5:6),compact?18:21,white,name,compact?292:255);
 gfx::text(compact?590:554,y+(compact?6:8),compact?16:17,value.empty()?muted:lilac,value.empty()?"Not set":value,compact?408:448);
}
static void centered(int,int,int,int,unsigned,const std::string&);
static constexpr int displayTab=0,audioTab=1,controlsTab=2,nasTab=3;
enum GeneralRow { CoreChoice,CpuChoice,ResolutionChoice,FullscreenChoice,FpsChoice,MotionChoice,ThemeChoice,GeneralCount };
static void settings(ns2smb::Config& cfg,int tab,int selected,const std::string& msg,bool mapping=false){
 gfx::panel(0,0,1280,720,0,0x0806129c);
 gfx::panel(218,50,844,620,26,0x282044fc,true);
 gfx::text(259,74,34,white,"Settings");
 const char* labels[]={"General","Audio","Controllers","NAS / SMB"};
 const char* descriptions[]={"Choose how your games run","Playback and stereo sound","Local controllers and button layout","Configure your network library"};
 gfx::text(260,123,17,lilac,descriptions[tab]);
 gfx::panel(260,146,760,52,21,0x443368f4);
 keycap(268,156,33,"L");
 for(int i=0;i<4;++i){
   const int x=309+i*165;
   const bool active=i==tab;
   gbxButton(x,150,160,44,active);
   centered(x,159,160,18,active?white:muted,labels[i]);
 }
 keycap(979,156,33,"R");
 if(tab==displayTab){
   gfx::text(268,201,13,aqua,"EMULATION");
   menu_row(223,"Emulator core",selectedAlt?"ParaLLEl-N64 + Glide64":"Mupen64Plus-Next + GLideN64",selected==CoreChoice);
   menu_row(269,"CPU engine",autoJit?"Auto JIT (recommended)":"Safe interpreter",selected==CpuChoice);
   gfx::text(268,318,13,aqua,"GAME DISPLAY");
   menu_row(340,"Render resolution",ns64::render_mode(game_mode(selectedAlt)).label,selected==ResolutionChoice);
   if(selectedAlt)menu_row(386,"Fullscreen",presentation.altFull?"On  /  Fill screen (stretched)":"Off  /  Original 4:3",selected==FullscreenChoice);
   const int interface=selectedAlt?435:389;
   gfx::text(268,interface,13,aqua,"INTERFACE");
   menu_row(interface+22,"FPS counter",showFps?"On  /  Game video frames per second":"Off",selected==FpsChoice);
   menu_row(interface+65,"Moving XMB waves",presentation.motion?"On":"Off  /  Still background",selected==MotionChoice);
   menu_row(interface+108,"Glass theme",ns64::themes[themeIndex].name,selected==ThemeChoice);
 }else if(tab==audioTab){
   menu_row(222,"Game sound",soundOn?"On  /  Stereo":"Muted",selected==0);
   menu_row(269,"Audio resampler",highAudio?"High  /  Cubic (default)":"Standard  /  Linear",selected==1);
   gfx::text(273,329,18,muted,"Sound follows the game's original tempo.");
   gfx::text(273,364,17,muted,"High quality smooths 48 kHz playback when upsampling.");
 }else if(tab==controlsTab){
   if(mapping){
     for(int i=0;i<6;++i)menu_row(209+47*i,ns64::mappedControls[i],ns64::buttonLabels[controlMap[i]],selected==i);
     gfx::text(273,505,17,muted,"A or Left / Right to change. X restores defaults. Shared by both players.");
   }else{
   menu_row(222,"Pair Two Joy-Con",secondController?"Player 2 connected":"Open Nintendo controller pairing",selected==0);
   menu_row(270,"Button mapping","Configure gameplay buttons",selected==1);
   gfx::text(272,324,18,white,"Hold SL + SR on each sideways Joy-Con.");
   gfx::text(272,361,17,muted,"Stick: N64 analog   /   SL, SR: N64 L, R   /   Outer shoulder: Z");
   gfx::text(272,395,17,muted,"Sideways: hold SL + SR and click the stick for the game menu.");
   gfx::text(272,429,17,muted,"Full controller: click both sticks (L3 + R3) for the game menu.");
   gfx::text(272,463,17,muted,"Sideways C-buttons: hold the stick click and use face buttons.");
   }
 }else{
   const auto a=edit_fields(cfg);
   for(int i=NasHost;i<NasEnd;i++){
     std::string value=i==NasSave?"Save and return to the library":i==NasDownload?"Download and refresh saved covers":
         i==NasMissing?"Only covers not already on SD":*a[i-1];
     if(i==NasPassword&&!value.empty())value="Set (hidden)";
     menu_row(204+(i-1)*41,names[i],value,i==selected,true);
   }
 }
 gfx::text(261,587,17,lilac,msg,757);
 gfx::panel(260,609,760,1,1,0x8c79b095);
 binding(260,618,166,"A",tab==nasTab||(tab==controlsTab&&!mapping)?"Select":"Change",true);
 binding(450,618,214,"D-pad","Navigate",false,58);
 binding(865,618,155,"B","Back");
}
static void pause_menu(int selected,const std::string& title,const std::string& pace,const std::string& status={}){
 gfx::panel(0,0,1280,720,0,0x090619b0);
 gfx::panel(228,78,824,552,28,0x231b44fb,true);
 gfx::panel(251,101,3,68,1,aqua);
 gfx::text(268,104,14,lilac,"IN-GAME MENU");
 gfx::text(266,129,34,white,"Game paused");
 gbxButton(925,111,85,42);
 centered(925,120,85,19,lilac,"N64");
 gfx::text(269,172,19,white,title,735);
 gfx::text(269,200,16,muted,pace,735);
 gfx::text(269,224,16,aqua,std::string(cpu_status())+"   /   "+ns64::render_mode(runMode).label,735);
 gfx::panel(268,249,744,1,1,opacity(lilac,70));
 const char* labels[ns64::PauseCount]={"Resume game","Save / Load State","Game audio","FPS counter","Return to library"};
 for(int i=0;i<ns64::PauseCount;++i){
   const int y=262+51*i;
   const bool active=i==selected;
   const bool blocked=(stateFault&&i!=ns64::ExitGame)||(i==ns64::States&&patchSession);
   gbxButton(268,y,744,44,active);
   if(active)gfx::panel(279,y+8,4,28,2,white);
   gfx::text(295,y+8,20,blocked?muted:white,labels[i],400);
   const std::string value=blocked?"Unavailable":i==ns64::States?"10 slots":i==ns64::GameAudio?(soundOn?"On":"Muted"):i==ns64::FpsCounter?(showFps?"On":"Off"):i==ns64::ExitGame?"Save and return":"";
   if(!value.empty()){
     const int w=std::clamp(int(gfx::key_width(17,value))+32,90,246),x=997-w;
     gfx::panel(x,y+6,w,32,14,active?0x241d42ff:0x1b1534ff);
     centered(x,y+12,w,16,muted,value);
   }
 }
 gfx::text(269,519,16,lilac,status,735);
 gfx::panel(268,548,744,1,1,0x8c79b095);
 gbxAction(268,561,175,48,"A","Select",true);
 gbxAction(462,561,207,48,"D-pad","Navigate",false,58);
 gbxAction(833,561,179,48,"B","Resume");
}
static void state_menu(const std::string& title,const StateSlots& slots,int selected,const std::string& msg){
 gfx::panel(0,0,1280,720,0,0x090619b5);
 gfx::panel(195,83,890,554,26,0x231b44fb,true);
 gfx::text(231,111,34,white,"Save / Load State");
 gfx::text(233,163,17,lilac,title,821);
 const char* names[]={"Empty","Saved","Recovery copy","Invalid"};
 for(int i=0;i<states::slots;++i){
   const int x=231+(i/5)*421,y=207+(i%5)*61;
   const bool active=i==selected;
   const bool valid=slots[i]==states::Slot::Saved||slots[i]==states::Slot::Recovery;
   gfx::panel(x,y,397,50,12,active?0x4c3680f8:0x30274cdf,active);
   if(active)gfx::panel(x+5,y+12,3,26,1,aqua);
   gfx::text(x+21,y+9,22,white,"Slot "+std::to_string(i+1),167);
   gfx::text(x+190,y+13,17,valid?aqua:muted,names[static_cast<unsigned>(slots[i])],190);
 }
 gfx::text(232,520,17,lilac,msg.empty()?"Ten slots per game and core. Cartridge saves are kept separately.":msg,805);
 gfx::panel(231,552,818,1,1,0x8c79b095);
 binding(231,577,195,"X","Save",true);
 binding(455,577,188,"Y","Load");
 binding(895,577,148,"B","Back");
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
static bool read_menu_patch(const std::string& name,ns64::CheatPatch& patch){
 const auto path=std::string(dataDir)+"/patches/"+name+".patch";
 struct stat st{};
 if(!ns2smb::game_name(name)||lstat(path.c_str(),&st)||!S_ISREG(st.st_mode)||st.st_size>3072)return false;
 FILE* f=fopen(path.c_str(),"rb");if(!f)return false;
 char buf[3073];const auto n=fread(buf,1,sizeof buf,f);const bool ok=!ferror(f);
 fclose(f);return ok&&ns64::parsePatch(std::string_view(buf,n),patch);
}
static void game_actions(const std::string& name,bool nas=true,bool patchAvailable=false,bool patchEnabled=false){
 gfx::panel(0,0,1280,720,0,0x090619b8);
 gfx::panel(242,144,796,432,27,0x231b44fb,true);
 gfx::text(280,176,34,white,nas?"NAS game":"Game options");
 gfx::text(282,230,24,lilac,name,712);
 binding(282,286,265,nas?"X":"A","Launch game",true);
 if(nas){
   gfx::text(571,292,18,muted,"Load to RAM, no SD copy.");
   binding(282,342,265,"Y","Copy to SD");
   gfx::text(571,347,18,muted,"Keep a copy for offline play.");
 }
 const int y=nas?398:342;
 if(patchAvailable)binding(282,y,265,"+",patchEnabled?"Patch on":"Patch off",patchEnabled);

 if(patchAvailable)gfx::text(595,y+5,16,patchEnabled?aqua:muted,patchEnabled?"Saves won’t be written.":"Press (+) to enable for one launch.",402);
 binding(282,454,265,"L","Offline cheats");
 gfx::text(595,460,16,muted,"Browse built-in codes for this cartridge.",402);
 binding(282,506,139,"B","Back");
}
static void centered(int x,int y,int w,int size,unsigned c,const std::string& value){
 const float inset=std::max(6.f,(w-gfx::key_width(size,value))*.5f);
 gfx::text(x+inset,y,size,c,value,w-inset-6);
}
static void cheats_menu(const std::string& title,const std::vector<ns64::NamedCheat>& rows,int at,int armed){
 gfx::panel(0,0,1280,720,0,0x080612b0);
 gfx::panel(210,59,860,602,24,0x231b44ff,true);
 gfx::text(250,79,34,white,"Offline cheats");
 gfx::text(252,132,17,lilac,title,760);
 if(rows.empty())gfx::text(252,254,21,muted,"No supported built-in codes match this cartridge revision.",770);
 const int count=static_cast<int>(rows.size());
 const int first=std::max(0,std::min(at-6,count-7));
 for(int n=0;n<7&&first+n<count;++n){
   const int index=first+n;
   menu_row(183+n*48,armed==index?"On":"Off",rows[index].name,at==index);
 }
 if(count)gfx::text(252,525,16,muted,std::to_string(at+1)+" / "+std::to_string(count)
    +(armed<0?"  /  All cheats off":"  /  One cheat enabled. Saving paused."),755);
 binding(252,587,197,"A","Toggle",count!=0);
 binding(474,587,196,"X","Launch",true);
 binding(902,587,117,"B","Back");
}
static void source_tag(int x,int y,bool nas){
 const auto color=nas?0xc3acffff:aqua;
 gfx::panel(x,y,60,24,12,nas?0x66548cf5:0x285c67f5);
 gfx::panel(x+8,y+9,6,6,3,color);
 gfx::text(x+20,y+3,12,color,nas?"NAS":"SD",36);
}
static void brand(){
 gfx::panel(36,20,76,51,17,0x594285fa,true);
 gfx::panel(46,34,56,17,8,0xddd2f2ff);
 gfx::panel(46,41,12,16,6,0xc0b1deff);
 gfx::panel(68,45,12,19,6,0xddd2f2ff);
 gfx::panel(90,41,12,16,6,0xc0b1deff);
 gfx::panel(53,38,10,3,1,0x514470ff);
 gfx::panel(56,35,3,9,1,0x514470ff);
 gfx::panel(67,42,14,14,7,0x685787ff);
 gfx::panel(69+badgeX,44+badgeY,10,10,5,0xa99ac9ff);
 gfx::panel(71+badgeX,45+badgeY,5,5,2,0xd3c6eeff);
 gfx::panel(84,42,4,4,2,0x44bfb3ff);
 gfx::panel(89,39,4,4,2,0x607bf2ff);
 gfx::panel(94,35,4,4,2,0xfcc46aff);
 gfx::text(127,23,30,white,"NS2x",85);
 gfx::text(127+gfx::key_width(30,"NS2x")+1,23,30,aqua,"N64",120);
 gfx::text(129,56,12,lilac,"NINTENDO 64 LIBRARY  /  SWITCHNEST",478);
}
static void grid_title(int x,int y,int width,const std::string& path){
 auto title=ns2art::leaf(path);
 if(title.size()>=4)title.resize(title.size()-4);
 if(gfx::key_width(19,title)<=width){
   gfx::text(x,y,19,white,title,width);return;
 }
 size_t split=title.rfind(' ');
 while(split!=std::string::npos&&split>0&&gfx::key_width(19,title.substr(0,split))>width)
   split=title.rfind(' ',split-1);
 if(split!=std::string::npos&&split){
   gfx::text(x,y,19,white,title.substr(0,split),width);
   gfx::text(x,y+24,19,white,title.substr(split+1),width);
 }else gfx::text(x,y,19,white,title,width);
}
static void library(const std::vector<std::string>& list,int tab,int selection,int first,const std::string& status,const Queue* q,const std::string& query={},bool grid=false,ns2art::Gallery* artwork=nullptr){
 using namespace ns2ui;
 const bool nas=tab==3;
 const char* tabs[]={"All Games","Favourites","Recent","NAS"};
 brand();
 gfx::panel(1048,29,196,35,10,0x3d305df0);
 centered(1048,34,196,14,aqua,"SWITCH 2  /  N64");

 gfx::panel(36,gbxRailY,1208,gbxRailH,23,0x3c315dca);
 keycap(Zl.x,100,Zl.w,"ZL");
 keycap(Zr.x,100,Zr.w,"ZR");
 for(int i=0;i<4;i++){
   const auto t=category(i);
   gbxButton(t.x,gbxTabY,t.w,gbxTabH,i==tab);
   centered(t.x,gbxTabY+9,t.w,19,i==tab?white:muted,tabs[i]);
 }
 constexpr auto search=SearchBar;
 gfx::panel(search.x,searchTop,search.w,searchHeight,16,0x3c315ddd);
 gfx::panel(search.x+18,searchTop+13,18,18,9,aqua);
 gfx::panel(search.x+21,searchTop+16,12,12,6,0x30264bff);
 gfx::panel(search.x+31,searchTop+27,8,3,1,aqua);
 gfx::text(search.x+48,163,19,query.empty()?muted:white,query.empty()?"Search your library":query,search.w-186);
 gfx::text(search.end()-125,166,15,muted,"Tap to search",108);
 const auto pg=topRightCell(0),total=topRightCell(1),view=topRightCell(2);
 for(auto r:{pg,total,view})gfx::panel(r.x,158,r.w,39,13,0x48386cd9);
 keycap(view.x+7,162,28,"+");
 gfx::text(view.x+42,166,16,white,grid?"Grid":"List",view.w-45);
 const int pageSize=grid?libraryColumns*libraryRows:libraryListRows;
 const int size=static_cast<int>(list.size()),pages=std::max(1,(size+pageSize-1)/pageSize);
 centered(pg.x,168,pg.w,14,muted,"Page "+std::to_string(selection/pageSize+1)+" / "+std::to_string(pages));
 centered(total.x,168,total.w,14,muted,std::to_string(size)+(size==1?" game":" games"));
 gfx::text(36,201,26,white,query.empty()?tabs[tab]:"Search results",720);
 if(list.empty()){
   gfx::panel(36,249,1208,279,24,0x2a2049d2);
   gfx::text(65,285,30,white,query.empty()?"No games in this view":"No matching cartridges",1130);
   gfx::text(65,342,19,muted,!query.empty()?"Tap Search or press (-) to change the filter.":nas?"Press X to refresh NAS or Y to open Settings.":tab==1?"Press RS on a game to add it to Favourites.":tab==2?"Games you've opened from SD appear here.":"Copy cartridges into /roms/n64/.",1130);
 }
 for(int n=0;n<pageSize&&first+n<size;n++){
   const int at=first+n;
   const bool active=at==selection;
   if(grid){
     const int x=gridX(n%libraryColumns),y=gridY(n/libraryColumns);
     gfx::panel(x,y,gridW,gridH,23,active?0x684ba1eb:0x3a2d5ade,active);
     if(active)gfx::panel(x+3,y+42,3,77,1,aqua);
     gfx::panel(x+13,y+15,170,138,14,0x503674f0);
     constexpr auto g=ns2art::GridCover;
     if(!artwork||!artwork->draw(list[at],nas,x+g.x,y+g.y,g.w,g.h,10))centered(x+13,y+64,170,32,lilac,"N64");
     grid_title(x+195,y+20,gridW-210,list[at]);
     gfx::text(x+195,y+73,15,muted,nas?"Network library":"SD card library",gridW-210);
     source_tag(x+195,y+101,nas);
     if(active)gfx::text(x+195,y+132,14,aqua,"A  Game options",gridW-210);
   }else{
     const int y=246+n*44;
     gfx::panel(36,y,796,40,13,active?0x684ba1eb:0x3a2d5ade,active);
     if(active)gfx::panel(39,y+9,3,21,1,aqua);
     gfx::text(55,y+7,18,white,ns2art::leaf(list[at]),674);
     source_tag(752,y+8,nas);
   }
 }
 if(!grid&&!list.empty()){
   const int rail=348,thumb=std::min(rail,std::max(24,rail*libraryListRows/size));
   gfx::panel(842,246,4,rail,2,0x8c79b095);
   gfx::panel(842,246+(rail-thumb)*first/std::max(1,size-libraryListRows),4,thumb,2,aqua);
   gfx::panel(861,246,383,348,23,0x3a2d5ade);
   gfx::panel(877,260,351,237,17,0x503674f0);
   constexpr auto g=ns2art::ListCover;
   if(!artwork||!artwork->draw(list[selection],nas,g.x,g.y,g.w,g.h,13)){
     centered(877,333,351,46,lilac,"N64");
     if(artwork)centered(877,427,351,15,muted,artwork->hint(list[selection],nas));
   }
   centered(873,509,359,20,white,ns2art::leaf(list[selection]));
   source_tag(1022,551,nas);
 }
 gfx::panel(36,632,1208,1,1,0x8c79b095);
 gfx::text(36,635,14,muted,status=="Press B again to exit"?"Nintendo 64 library":status,920);
 gbxAction(36,gbxFooterY,145,gbxFooterH,"A","Options",true);
 gbxAction(184,gbxFooterY,154,gbxFooterH,"Y","Settings");
 gbxAction(345,gbxFooterY,150,gbxFooterH,"X","Refresh");
 if(!nas)gbxAction(507,gbxFooterY,156,gbxFooterH,"RS","Favourite",false,38);
 gbxAction(679,gbxFooterY,200,gbxFooterH,"L/R","Page / Hold",false,46);
 gbxAction(exitButtonX,gbxFooterY,140,gbxFooterH,"B","Exit");
 if(status=="Press B again to exit"){
   gfx::panel(exitPrompt.x,exitPromptTop,exitPrompt.w,exitPromptHeight,13,0x4c376dff,true);
   centered(exitPrompt.x,exitPromptTop+8,exitPrompt.w,16,white,status);
   gfx::panel(exitButtonX+16,exitPromptTop+exitPromptHeight,3,7,1,aqua);
 }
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
 optionsPath=std::string(dataDir)+"/options.mode";ns64::readOptions(optionsPath,showFps,soundOn);
 themePath=std::string(dataDir)+"/theme.mode";themeIndex=ns64::readTheme(themePath);gfx::theme(themeIndex);
 audioQualityPath=std::string(dataDir)+"/audio-quality.mode";highAudio=ns64::readHighAudio(audioQualityPath);
 controlsPath=std::string(dataDir)+"/controls.mode";controlMap=ns64::readControls(controlsPath);
 presentationPath=std::string(dataDir)+"/presentation.mode";presentation=ns64::readPresentation(presentationPath);gfx::motion(presentation.motion);
 smbPath=std::string(dataDir)+"/smb.conf";displayPath=std::string(dataDir)+"/display.mode";cpuPath=std::string(dataDir)+"/cpu.mode";
 statesRoot=std::string(dataDir)+"/states";
 mkdir(dataDir,0777);mkdir((std::string(dataDir)+"/patches").c_str(),0777);mkdir(savDir.c_str(),0777);mkdir(labSaveDir.c_str(),0777);mkdir(labSystemDir.c_str(),0777);mkdir(sysDir.c_str(),0777);
 displayMode=ns64::readDisplay(displayPath);autoJit=ns64::readAutoJit(cpuPath);selectedAlt=ns64::readAltCore(enginePath);
}
#ifdef __SWITCH__
static std::string fold_search(std::string s){
 for(char& c:s)if(c>='A'&&c<='Z')c=char(c+('a'-'A'));
 return s;
}
namespace jc=ns2ui::joycon;
static void padInput(const PadState& pad,jc::Side side,unsigned p){
 const auto raw=padGetButtons(&pad);
 const auto mapped=jc::map(side,raw);
 const auto b=mapped.game;
 const struct {u64 mask;unsigned id;} map[]={
 {HidNpadButton_Up,RETRO_DEVICE_ID_JOYPAD_UP},{HidNpadButton_Down,RETRO_DEVICE_ID_JOYPAD_DOWN},
 {HidNpadButton_Left,RETRO_DEVICE_ID_JOYPAD_LEFT},{HidNpadButton_Right,RETRO_DEVICE_ID_JOYPAD_RIGHT}};
 buttons[p]=0;axes[p]={};if(side==jc::Side::Disconnected||mapped.pause)return;
 for(auto m:map)if(b&m.mask)buttons[p]|=uint16_t(1u<<m.id);
 const unsigned ids[]={RETRO_DEVICE_ID_JOYPAD_B,RETRO_DEVICE_ID_JOYPAD_Y,RETRO_DEVICE_ID_JOYPAD_L2,
     RETRO_DEVICE_ID_JOYPAD_SELECT,RETRO_DEVICE_ID_JOYPAD_R2,RETRO_DEVICE_ID_JOYPAD_START};
 for(unsigned i=0;i<controlMap.size();++i)if(ns64::mapped(controlMap,i,b))buttons[p]|=uint16_t(1u<<ids[i]);
 const auto norm=[](int v){return int16_t(std::clamp(v,-32767,32767));};
 if(jc::sideways(side)){
   const bool left=side==jc::Side::Left;
   const auto stick=padGetStickPos(&pad,left?0:1);
   axes[p][0]=norm(left?-stick.y:stick.y);
   axes[p][1]=norm(left?-stick.x:stick.x);
   const bool cMode=raw&(left?jc::clickL:jc::clickR);
   if(cMode){
     axes[p][2]=(b&HidNpadButton_A)?32767:(b&HidNpadButton_Y)?-32767:0;
     axes[p][3]=(b&HidNpadButton_X)?32767:(b&HidNpadButton_B)?-32767:0;
     buttons[p]&=~((1u<<RETRO_DEVICE_ID_JOYPAD_B)|(1u<<RETRO_DEVICE_ID_JOYPAD_Y));
   }
 }else for(unsigned i=0;i<2;++i){
   const auto stick=padGetStickPos(&pad,i);
   axes[p][2*i]=norm(stick.x);axes[p][2*i+1]=norm(-stick.y);
 }
}
static jc::Side pad_side(const PadState& pad){
 if(!padIsConnected(&pad))return jc::Side::Disconnected;
 const auto st=padGetStyleSet(&pad);
 return st==HidNpadStyleTag_NpadJoyLeft?jc::Side::Left:st==HidNpadStyleTag_NpadJoyRight?jc::Side::Right:jc::Side::Full;
}
static bool pair_joycon(){
 if(R_FAILED(hidSetNpadJoyHoldType(HidNpadJoyHoldType_Horizontal)))return false;
 HidLaControllerSupportArg arg{};hidLaCreateControllerSupportArg(&arg);
 arg.hdr.player_count_min=2;arg.hdr.player_count_max=2;
 arg.hdr.enable_single_mode=0;arg.hdr.enable_permit_joy_dual=0;
 HidLaControllerSupportResultInfo info{};
 return R_SUCCEEDED(hidLaShowControllerSupport(&info,&arg))&&info.player_count>=2;
}
static std::string menu_key(const std::string& item){
 char key[17];
 snprintf(key,sizeof key,"%016llx",(unsigned long long)ns64::game_id(reinterpret_cast<const uint8_t*>(item.data()),item.size()));
 return key;
}
static ns2art::Sources cover_sources(bool net,bool http,bool batch=false){
 ns2art::Sources s;
 std::string root=dataDir;
 s.local_dir=std::string(romDir)+"/covers";
 s.legacy_local_dir=root+"/covers";
 s.cache_dir=root+"/artwork-cache";
 std::array<char,4097> content{};
 if(auto* f=fopen((root+"/artwork.conf").c_str(),"rb")){
   const auto n=fread(content.data(),1,content.size(),f);
   const bool readOk=!ferror(f);
   fclose(f);
   if(!readOk||!ns2art::parse({content.data(),n},s.config))s.config.enabled=false;
 }
 ns2smb::Config smb;
 if(load_config(smb)){
   if(s.config.host.empty())s.config.host=smb.host;
   // Do not forward the ROM share's credentials to a different host.
   if(s.config.host==smb.host){
     smb.share=s.config.share.empty()?smb.share:s.config.share;
     smb.folder.clear();
     s.config.share=smb.share;
     s.cache_scope=smb.user+"@"+smb.domain;
     if(net&&batch)s.smb=ns2smb::artwork_reader(smb);
     else if(net)s.smb=[smb](const std::string& path,ns2art::Bytes& data,const ns2art::Cancel& stop){
       return ns2smb::read_art(smb,path,data,stop);
     };
   }
 }
 if(s.config.http_base.empty()&&!s.config.host.empty())s.config.http_base="http://"+s.config.host+":8095";
 if(http)s.http=ns2art::http_get;
 return s;
}
static void cover_progress(const Queue& q,bool missing){
 gfx::panel(0,0,1280,720,0,0x080612ae);
 gfx::panel(302,220,676,270,24,0x282044ff,true);
 gfx::text(337,244,27,white,missing?"Downloading missing covers":"Downloading covers from SMB");
 gfx::text(337,290,17,muted,"Saving PNGs to /roms/n64/covers/");
 const uint64_t count=q.total.load(), done=q.read.load();
 gfx::panel(338,333,604,13,6,0x574677ff);
 if(count&&done)gfx::panel(338,333,604.f*std::min(done,count)/count,13,6,aqua);
 const auto note=q.cancel.load()?"Cancelling after the current operation...":
     count?std::to_string(done)+" / "+std::to_string(count)+" covers checked":"Checking SD and NAS libraries...";
 gfx::text(337,365,19,lilac,note,610);
 if(!q.cancel)binding(337,421,171,"B","Cancel");
}
int main(){
 if(R_FAILED(romfsInit()))return 1;
 init_dirs();const bool net=R_SUCCEEDED(socketInitializeDefault());
 if(!gfx::init("romfs:/OpenSans-Regular.ttf")){gfx::end();if(net)socketExit();romfsExit();return 1;}
 const bool http=net&&curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK;
 padConfigureInput(2,HidNpadStyleSet_NpadStandard);
 PadState pads[2]{};padInitialize(&pads[0],HidNpadIdType_Handheld,HidNpadIdType_No1);
 padInitialize(&pads[1],HidNpadIdType_No2);
 hidInitializeTouchScreen();
 jc::Side side[2]={jc::Side::Disconnected,jc::Side::Disconnected};
 int lastMenuPad=-1;u64 lastUi=0;bool oldPauseHeld=false;
 ns2ui::SearchTouch searchTouch;
 const auto sampled=[&](bool consume=false){
   const auto previousSide=lastMenuPad<0?jc::Side::Disconnected:side[lastMenuPad];
   for(unsigned p=0;p<2;++p){padUpdate(&pads[p]);side[p]=pad_side(pads[p]);padInput(pads[p],side[p],p);}
   secondController=side[1]!=jc::Side::Disconnected;
   const int menuPad=jc::menuSlot(side[0],side[1]);
   const auto mapped=menuPad<0?jc::Buttons{}:jc::map(side[menuPad],padGetButtons(&pads[menuPad]));
   const bool stable=!consume&&menuPad>=0&&menuPad==lastMenuPad&&side[menuPad]==previousSide;
   const u64 held=mapped.ui;
   const u64 pressed=stable?held&~lastUi:0;
   const bool pause=stable&&jc::sideways(side[menuPad])&&mapped.pause&&!oldPauseHeld;
   lastMenuPad=menuPad;lastUi=held;oldPauseHeld=mapped.pause;
   return std::tuple<u64,u64,bool>{pressed,held,pause};
 };
 {
 ns2art::Gallery artwork(cover_sources(net,http),"n64","Nintendo 64");
 Queue q;auto sd=local_games();std::vector<std::string> network,listing=sd;
 int selection=0,first=0,tab=0;bool task=false,grid=false;
 const auto favouritesPath=std::string(dataDir)+"/favourites.list",recentPath=std::string(dataDir)+"/recent.list";
 auto favourites=ns64::readList(favouritesPath,200),recent=ns64::readList(recentPath,32);
 ns64::CheatPatch patch{};
 bool patchAvailable=false,patchEnabled=false,showCheats=false;
 std::vector<ns64::NamedCheat> cheats;std::vector<uint8_t> cheatRom;
 int cheatAt=0,armedCheat=-1;
 const auto nas=[&]{return tab==3;};
 std::string msg="Choose a cartridge",pending,settingsMsg,query;
 bool showSettings=false,showNasActions=false,showMapping=false;int settingsPage=displayTab,setting=0,pauseRow=0;
 int stateSlot=0,confirmState=0;bool showStates=false;
 std::string stateStatus,pauseStatus;
 StateSlots slots{};
 ns2smb::Config draft;
 bool coverTask=false,coverMissing=false,nasScanFailed=false;
 ns2art::BatchReport coverReport;
 auto repeatAt=steady_clock::now(),saveAt=repeatAt,launchAt=repeatAt,paceAt=repeatAt;
 auto pageAt=repeatAt;ns2ui::ExitConfirm exitConfirm;
 const auto filter=[&](){
   listing.clear();selection=first=0;
   const auto term=fold_search(query);
   const auto eligible=[&](const std::string& item){return term.empty()||fold_search(item).find(term)!=std::string::npos;};
   if(tab==2){
     for(const auto& key:recent)
       for(const auto& item:sd)if(menu_key(item)==key&&eligible(item)){listing.push_back(item);break;}
   }else for(const auto& item:nas()?network:sd)
     if(eligible(item)&&(tab!=1||std::find(favourites.begin(),favourites.end(),menu_key(item))!=favourites.end()))listing.push_back(item);
 };
 const auto open_search=[&](){
   artwork.suspend();searchTouch.suspend();exitConfirm.reset();
   if(edit_keyboard(-1,query))filter();
   sampled(true);
 };
 const auto remember_recent=[&](){
   if(nas())return;
   const auto key=menu_key(pending);
   recent.erase(std::remove(recent.begin(),recent.end(),key),recent.end());
   recent.insert(recent.begin(),key);if(recent.size()>32)recent.pop_back();
   ns64::writeList(recentPath,recent);
   if(tab==2)filter();
 };
 ns64::Pacer pacer;
 auto lastUiRefresh=steady_clock::time_point{};
 unsigned measured=0,lastPresented=0,fpsFrom=0;int videoFps=-1;unsigned oldHint=0;bool oldPaused=false;std::string pace="Measuring emulation pace...";
 const auto refresh=[&](){
   if(task)return;
   if(nas()){
     ns2smb::Config conf;
     if(!net||!load_config(conf)){network.clear();filter();msg="Press Y for NAS / SMB settings.";return;}
     q.run(false,[&,conf](){return ns2smb::games(conf,q.names);});
   }else q.run(false,[&](){q.names=local_games();return true;});
   artwork.suspend();task=true;
 };
 const auto downloadCovers=[&](bool missing){
   auto sources=cover_sources(net,http,true);
   ns2smb::Config romSmb;
   if(!sources.config.enabled||!sources.smb||!load_config(romSmb)){
     settingsMsg="Save working SMB settings first. Cover downloads require SMB access.";
     return;
   }
   coverTask=true;coverMissing=missing;coverReport={};nasScanFailed=false;
   artwork.suspend();
   q.run(false,[&,sources,romSmb,missing](){
     while(!q.cancel&&!artwork.idle())std::this_thread::sleep_for(milliseconds(10));
     if(q.cancel)return false;
     const auto local=local_games();
     std::vector<std::string> remote;
     nasScanFailed=!ns2smb::games(romSmb,remote,&q.cancel);
     if(q.cancel)return false;
     if(nasScanFailed)remote=network; // use the last known list if ROM scanning failed
     mkdir("sdmc:/roms",0777);
     mkdir(romDir,0777);
     std::vector<ns2art::Query> jobs;
     jobs.reserve(local.size()+remote.size());
     for(const auto& item:local)jobs.push_back(ns2art::library_query("n64",item,"Nintendo 64",false));
     for(const auto& item:remote)jobs.push_back(ns2art::library_query("n64",item,"Nintendo 64",true));
     coverReport=ns2art::download_smb(sources,jobs,missing?ns2art::BatchMode::Missing:ns2art::BatchMode::All,q.cancel,&q.read,&q.total);
     return true;
   });
 };
 const auto nasTransfer=[&](bool copy,bool openCatalog=false){
   ns2smb::Config conf;
   if(!net||!load_config(conf)){msg="Press Y for NAS / SMB settings.";return;}
   auto name=pending;
   q.run(true,[&,name,conf,copy](){
     if(!ns2smb::read_game(conf,name,q.rom,&q.read,&q.total,&q.cancel))return false;
     if(!copy)return true;
     if(q.cancel)return false;
     q.read=0;q.writing=true;
     mkdir("sdmc:/roms",0777);
     q.copyResult=ns64::copyToSd(romDir,ns2art::leaf(name),q.rom,q.cancel,q.read);
     return q.copyResult==ns64::CopyResult::Ok;
   },copy,openCatalog);
   artwork.suspend();task=true;
 };
 const auto start_game=[&](std::vector<uint8_t>& rom,const ns64::CheatPatch* active){
   artwork.release_textures();
   if(!boot(rom,ns2art::leaf(pending),active))return false;
   remember_recent();fpsFrom=0;videoFps=-1;stateSlot=0;showStates=false;confirmState=0;
   launchAt=paceAt=steady_clock::now();measured=0;lastPresented=0;oldHint=false;oldPaused=false;pace="Measuring emulation pace...";
   pacer.reset(launchAt,av.timing.fps);saveAt=launchAt+seconds(20);
   return true;
 };
 while(appletMainLoop()){
   const auto [down,held,sidePause]=sampled();
   auto now=steady_clock::now();
   if(!inCore){
     const unsigned p=lastMenuPad==1?1:0;
     const float x=held&HidNpadButton_Left?-1.f:held&HidNpadButton_Right?1.f:axes[p][0]/32767.f;
     const float y=held&HidNpadButton_Up?-1.f:held&HidNpadButton_Down?1.f:axes[p][1]/32767.f;
     badgeX+=(std::clamp(x,-1.f,1.f)*3.f-badgeX)*.55f;
     badgeY+=(std::clamp(y,-1.f,1.f)*3.f-badgeY)*.55f;
   }
   if(showSettings||showCheats||inCore||showNasActions||task||held||down)searchTouch.suspend();
   else {
     HidTouchScreenState state{};
     if(hidGetTouchScreenStates(&state,1)>0){
       const bool one=state.count==1;
       if(searchTouch.sample(state.count,one?state.touches[0].finger_id:0,one?int(state.touches[0].x):0,
          one?int(state.touches[0].y):0,duration_cast<nanoseconds>(now.time_since_epoch()).count())){open_search();continue;}
     }else searchTouch.suspend();
   }
   if(inCore){
     constexpr auto menu=HidNpadButton_StickL|HidNpadButton_StickR;
     const bool menuPress=sidePause||((held&menu)==menu&&(down&menu))||(down&HidNpadButton_Minus);
     bool resume=false;
     if(!paused&&menuPress){
       paused=true;pauseRow=0;showStates=false;confirmState=0;pauseStatus.clear();audio_off();save();
     }else if(paused&&showStates){
       if(down==HidNpadButton_B||menuPress){
         if(confirmState){confirmState=0;stateStatus="Cancelled. Nothing changed.";}
         else{showStates=false;pauseRow=1;}
       }else{
         const auto before=stateSlot;
         if(down&HidNpadButton_AnyUp)stateSlot=(stateSlot%5+4)%5+stateSlot/5*5;
         if(down&HidNpadButton_AnyDown)stateSlot=(stateSlot%5+1)%5+stateSlot/5*5;
         if(down&(HidNpadButton_AnyLeft|HidNpadButton_AnyRight))stateSlot=(stateSlot+5)%10;
         if(before!=stateSlot){confirmState=0;stateStatus.clear();}
         const auto st=slots[stateSlot];
         if(down==HidNpadButton_X){
           if(st!=states::Slot::Empty&&confirmState!=1){
             confirmState=1;stateStatus="Press X again to overwrite this slot, or B to cancel.";
           }else{
             confirmState=0;
             stateStatus=save_state(stateSlot)?"State saved to slot "+std::to_string(stateSlot+1)+".":"Could not save this slot. Check the SD card.";
             slots=state_slots();
           }
         }else if(down==HidNpadButton_Y){
           if(st!=states::Slot::Saved&&st!=states::Slot::Recovery){
             confirmState=0;stateStatus=st==states::Slot::Empty?"This slot is empty.":"This slot is invalid and won’t be loaded.";
           }else if(confirmState!=2){
             confirmState=2;stateStatus="Press Y again to restore this slot, or B to cancel.";
           }else{
             confirmState=0;
             switch(load_state(stateSlot)){
              case LoadState::Loaded:
               stateStatus="Loaded slot "+std::to_string(stateSlot+1)+". Cartridge saves preserved.";break;
              case LoadState::Invalid:stateStatus="State is corrupt or incompatible. Game unchanged.";slots[stateSlot]=states::Slot::Invalid;break;
              case LoadState::Rejected:stateStatus="The core rejected this state. Game not changed.";break;
              case LoadState::Halt:
               showStates=false;pauseRow=ns64::ExitGame;pauseStatus="Load failed. Return to the library; cartridge saves were not written.";break;
             }
           }
         }
       }
     }else if(paused){
       if(!stateFault){
         if(down&HidNpadButton_AnyUp)pauseRow=ns64::pauseMove(pauseRow,true);
         if(down&HidNpadButton_AnyDown)pauseRow=ns64::pauseMove(pauseRow,false);
       }
       if(down==HidNpadButton_A&&ns64::livePauseSetting(pauseRow,stateFault)){
         const bool nextFps=pauseRow==ns64::FpsCounter?!showFps:showFps;
         const bool nextAudio=pauseRow==ns64::GameAudio?!soundOn:soundOn;
         if(ns64::writeOptions(optionsPath,nextFps,nextAudio)){
           showFps=nextFps;soundOn=nextAudio;pauseStatus="Saved. Takes effect on resume.";
         }else pauseStatus="Could not save this setting.";
       }
       if(down==HidNpadButton_A&&pauseRow==ns64::ExitGame){close_game();msg="Returned to library";continue;}
       if(!stateFault&&down==HidNpadButton_A&&pauseRow==ns64::States){
         if(!state_size())pauseStatus=patchSession?"Save states are off for this cheat or patch session.":"The game is not ready to save yet.";
         else{showStates=true;slots=state_slots();confirmState=0;stateStatus.clear();}
       }
       resume=!stateFault&&(menuPress||down==HidNpadButton_B||(down==HidNpadButton_A&&pauseRow==ns64::Resume));
     }
     if(resume){
       paused=false;audio_on();pacer.reset(now,av.timing.fps);paceAt=now;measured=0;fpsFrom=coreFrames;videoFps=-1;
       buttons={};axes={};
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
         videoFps=int(std::lround((coreFrames-fpsFrom)/elapsed));fpsFrom=coreFrames;
         pace=report;paceAt=after;measured=0;
       }
       if(after>=saveAt){save();saveAt=after+seconds(20);}
     }
     const auto hintMs=duration_cast<milliseconds>(now-launchAt).count();
     const unsigned showHint=paused||hintMs>=3200?0:hintMs<=2200?255:unsigned((3200-hintMs)*255/1000);
     // No need to redraw or swap a duplicate frame. Changes to the pause
     // overlay and the start hint still update immediately.
     const bool redrawPaused=paused&&(down||menuPress||now>=lastUiRefresh+milliseconds(250));
     if(redrawPaused||oldPaused!=paused||oldHint!=showHint||lastPresented!=coreFrames){
       const bool overlay=paused||showHint||(showFps&&videoFps>=0)||patchSession;
       gfx::begin(false,overlay);gfx::draw_game();
       if(paused&&showStates)state_menu(current,slots,stateSlot,stateStatus);
       else if(paused)pause_menu(pauseRow,current,pace,pauseStatus);
       else{
         if(showHint)launch_hint(showHint,jc::sideways(side[0]));
         if(showFps&&videoFps>=0){gfx::panel(1104,23,147,35,10,0x231b44ed);centered(1104,29,147,16,white,std::to_string(videoFps)+" video FPS");}
         if(patchSession){gfx::panel(26,23,265,35,10,0x231b44ed);gfx::text(39,29,16,aqua,"Patch on / Saves paused",230);}
       }
       gfx::present();lastUiRefresh=now;oldHint=showHint;oldPaused=paused;lastPresented=coreFrames;
     }
     if(paused)svcSleepThread(10000000);
     continue;
   }

   if(task&&q.done&&artwork.idle()){
     if(q.worker.joinable())q.worker.join();
     if(q.fetch){
        if(q.openCatalog){
          if(!q.cancel&&q.ok&&ns64::normalize(q.rom.data(),q.rom.size())){
            const auto key=ns64::cartridge_cheat_key(q.rom.data(),q.rom.size());
            const auto id=ns64::game_id(q.rom.data(),q.rom.size());
            cheats=ns64::readCatalog(catalogPath,key,id);
            cheatRom.swap(q.rom);cheatAt=0;armedCheat=-1;showCheats=true;
          }else msg=q.cancel?"Cheat lookup cancelled.":"Unable to read cartridge for cheats.";
        }else if(q.copy){
          if(q.ok){sd=local_games();msg="Copied to SD. Find it under All Games.";}
          else if(q.copyResult==ns64::CopyResult::Exists)msg="This name already exists on SD. The existing game was kept.";
          else if(q.copyResult==ns64::CopyResult::Invalid)msg="Not a valid N64 cartridge. Nothing copied.";
          else if(q.cancel)msg="Copy cancelled.";
          else msg="Copy failed. Check the NAS connection and available SD space.";
        }else if(!q.cancel&&q.ok&&start_game(q.rom,patchEnabled?&patch:nullptr)){
          // Start completed; the core now owns its cartridge memory.
        }else msg=q.cancel?"Loading cancelled":patchEnabled?"Patch launch refused. Check the ROM ID or launch with Patch off.":"Unable to open cartridge.";
        patchEnabled=false;
        std::vector<uint8_t>().swap(q.rom);
     }else{
       (nas()?network:sd)=q.ok?std::move(q.names):std::vector<std::string>{};filter();
       msg=q.ok?"Library refreshed":"Cannot reach NAS. Check NAS settings and SMB signing.";
     }
     task=false;if(inCore)continue;
   }
   if(showCheats){
     if(down==HidNpadButton_B){
       showCheats=false;showNasActions=true;std::vector<uint8_t>().swap(cheatRom);cheats.clear();
       gfx::begin();library(listing,tab,selection,first,msg,nullptr,query,grid);
       game_actions(pending,nas(),patchAvailable,patchEnabled);gfx::present();svcSleepThread(15000000);continue;
     }else if(down==HidNpadButton_X){
       showCheats=false;
       const auto* code=armedCheat<0?nullptr:&cheats[armedCheat].payload;
       if(!start_game(cheatRom,code))msg="Could not launch this cartridge.";
       std::vector<uint8_t>().swap(cheatRom);cheats.clear();
       if(inCore)continue;
     }else if(!cheats.empty()){
       const int max=static_cast<int>(cheats.size())-1;
       if(down&HidNpadButton_AnyUp)cheatAt=std::max(0,cheatAt-1);
       if(down&HidNpadButton_AnyDown)cheatAt=std::min(max,cheatAt+1);
       if(down&HidNpadButton_R)cheatAt=std::min(max,cheatAt+7);
       if(down&HidNpadButton_L)cheatAt=std::max(0,cheatAt-7);
       if(down==HidNpadButton_A)armedCheat=armedCheat==cheatAt?-1:cheatAt;
     }
     if(showCheats){gfx::begin();cheats_menu(pending,cheats,cheatAt,armedCheat);gfx::present();svcSleepThread(15000000);continue;}
   }
   if(showNasActions){
     if(down&HidNpadButton_B)showNasActions=false;
     else if(down==HidNpadButton_L){
       showNasActions=false;patchEnabled=false;
       if(nas())nasTransfer(false,true);
       else{
         auto name=pending;
         q.run(true,[&,name](){return local_read(std::string(romDir)+"/"+name,q);},false,true);
         task=true;
       }
     }
     else if(patchAvailable&&down==HidNpadButton_Plus)patchEnabled=!patchEnabled;
     else if(nas()&&(down&(HidNpadButton_X|HidNpadButton_Y))){
       showNasActions=false;nasTransfer(!(down&HidNpadButton_X));
     }else if(!nas()&&(down&HidNpadButton_A)){
       showNasActions=false;auto name=pending;
       q.run(true,[&,name](){return local_read(std::string(romDir)+"/"+name,q);});task=true;
     }
     gfx::begin();library(listing,tab,selection,first,msg,task?&q:nullptr,query,grid);
     if(showNasActions)game_actions(pending,nas(),patchAvailable,patchEnabled);
     gfx::present();svcSleepThread(15000000);continue;
   }
   if(coverTask){
     if(down&HidNpadButton_B)q.cancel=true;
     if(!q.done){
       gfx::begin();cover_progress(q,coverMissing);gfx::present();svcSleepThread(15000000);continue;
     }
     if(q.worker.joinable())q.worker.join();
     coverTask=false;
     artwork.refresh(cover_sources(net,http),false);
     const std::string summary=std::to_string(coverReport.saved)+" saved, "+std::to_string(coverReport.kept)+
       " kept, "+std::to_string(coverReport.missing)+" not found, "+std::to_string(coverReport.failed)+" failed.";
     settingsMsg=q.cancel?"Cancelled. "+summary:!q.ok?"Could not start the cover download.":
         coverReport.unavailable?"SMB unavailable. "+summary:coverReport.limited?"512 MiB limit reached. "+summary:
         nasScanFailed?"NAS ROM scan incomplete. "+summary:summary;
     gfx::begin();settings(draft,settingsPage,setting,settingsMsg,showMapping);gfx::present();svcSleepThread(15000000);continue;
   }
   if(showSettings){
     if(down&HidNpadButton_B){
       if(showMapping){showMapping=false;setting=1;settingsMsg.clear();}
       else{showSettings=false;draft={};}
     }
     else{
       if(!showMapping&&(down&(HidNpadButton_L|HidNpadButton_R))){
         settingsPage=(settingsPage+((down&HidNpadButton_R)?1:3))%4;
         setting=settingsPage==nasTab?1:0;settingsMsg.clear();
       }else if(settingsPage==displayTab){
         const auto move=[&](int direction){
           setting=(setting+GeneralCount+direction)%GeneralCount;
           if(!selectedAlt&&setting==FullscreenChoice)setting=(setting+GeneralCount+direction)%GeneralCount;
         };
         if(down&HidNpadButton_AnyUp)move(-1);
         if(down&HidNpadButton_AnyDown)move(1);
         if(down&(HidNpadButton_A|HidNpadButton_AnyLeft|HidNpadButton_AnyRight)){
           bool ok=false;
           if(setting==ResolutionChoice&&!selectedAlt)ok=change_mode((down&HidNpadButton_AnyLeft)?-1:1);
           else if(setting==CpuChoice){if((ok=ns64::writeAutoJit(cpuPath,!autoJit)))autoJit=!autoJit;}
           else if(setting==CoreChoice){if((ok=ns64::writeAltCore(enginePath,!selectedAlt)))selectedAlt=!selectedAlt;}
           else if(setting==FpsChoice){if((ok=ns64::writeOptions(optionsPath,!showFps,soundOn)))showFps=!showFps;}
           else if(setting==ThemeChoice){
             const unsigned count=ns64::themes.size();
             const unsigned next=(themeIndex+((down&HidNpadButton_AnyLeft)?count-1:1))%count;
             if((ok=ns64::writeTheme(themePath,next))){themeIndex=next;gfx::theme(next);}
           }else {
             auto next=presentation;
             const unsigned count=ns64::parallelModes.size();
             if(setting==ResolutionChoice)next.altScale=(next.altScale+((down&HidNpadButton_AnyLeft)?count-1:1))%count;
             else if(setting==FullscreenChoice)next.altFull=!next.altFull;
             else next.motion=!next.motion;
             if((ok=ns64::writePresentation(presentationPath,next))){presentation=next;gfx::motion(presentation.motion);}
           }
           settingsMsg=ok?(setting<=FullscreenChoice?"Saved. Applies the next time you launch a game.":"Preference saved."):"Could not save this setting.";
         }
       }else if(settingsPage==audioTab){
         if(down&(HidNpadButton_AnyUp|HidNpadButton_AnyDown))setting=1-setting;
         if(down&(HidNpadButton_A|HidNpadButton_AnyLeft|HidNpadButton_AnyRight)){
           bool ok=false;
           if(setting==0){if((ok=ns64::writeOptions(optionsPath,showFps,!soundOn)))soundOn=!soundOn;}
           else if((ok=ns64::writeHighAudio(audioQualityPath,!highAudio)))highAudio=!highAudio;
           settingsMsg=ok?"Sound preference saved.":"Could not save this setting.";
         }
       }else if(settingsPage==controlsTab){
         if(showMapping){
           if(down&HidNpadButton_AnyUp)setting=(setting+5)%6;
           if(down&HidNpadButton_AnyDown)setting=(setting+1)%6;
           if(down&(HidNpadButton_A|HidNpadButton_X|HidNpadButton_AnyLeft|HidNpadButton_AnyRight)){
             auto next=controlMap;
             if(down&HidNpadButton_X)next=ns64::defaultControls;
             else next[setting]=(next[setting]+((down&HidNpadButton_AnyLeft)?ns64::bindingCount-1:1))%ns64::bindingCount;
             const bool ok=ns64::writeControls(controlsPath,next);
             if(ok)controlMap=next;
             settingsMsg=ok?"Button mapping saved.":"Could not save button mapping.";
           }
         }else{
           if(down&(HidNpadButton_AnyUp|HidNpadButton_AnyDown))setting=1-setting;
           if(down==HidNpadButton_A&&setting==1){showMapping=true;setting=0;settingsMsg.clear();}
           else if(down==HidNpadButton_A){
             const bool ok=pair_joycon();sampled(true);
             settingsMsg=ok?"Two controllers ready for local multiplayer.":"Open HOME → Controllers → Change Grip/Order and pair separately.";
           }
         }
       }else{
         if(down&HidNpadButton_AnyUp)setting=setting==NasHost?NasEnd-1:setting-1;
         if(down&HidNpadButton_AnyDown)setting=setting==NasEnd-1?NasHost:setting+1;
         if(down&HidNpadButton_A){
           if(setting==NasSave){
             if(ns64::writeSmb(smbPath,draft)){
               showSettings=false;draft={};msg="NAS settings saved.";artwork.refresh(cover_sources(net,http),false);if(nas())refresh();
             }else settingsMsg="Check IPv4 address, share, user and password. Make sure SD is writable.";
           }else if(setting==NasDownload||setting==NasMissing){
             const bool missing=setting==NasMissing;
             ns2smb::Config current;
             if(!load_config(current)||std::tie(current.host,current.share,current.folder,current.user,current.password,current.domain)!=
                std::tie(draft.host,draft.share,draft.folder,draft.user,draft.password,draft.domain))
               settingsMsg="Save NAS settings first, then reopen Settings to download.";
             else downloadCovers(missing);
           }else{
             auto fields=edit_fields(draft);if(edit_keyboard(setting,*fields[setting-1]))settingsMsg="Select Save NAS settings when finished.";sampled(true);
           }
         }
       }
     }
     if(showSettings){gfx::begin();settings(draft,settingsPage,setting,settingsMsg,showMapping);gfx::present();}
     svcSleepThread(15000000);continue;
   }
   if(task){if(down&HidNpadButton_B)q.cancel=true;}
   else{
     const auto ticks=duration_cast<nanoseconds>(now.time_since_epoch()).count();
     if(down==HidNpadButton_B){
       if(exitConfirm.press(ticks))break;
     }else if(down)exitConfirm.reset();
     if(down&HidNpadButton_Y){
       artwork.suspend();draft={};load_config(draft);showSettings=true;settingsPage=nas()?nasTab:displayTab;setting=nas()?1:0;
       settingsMsg=nas()?"Use a read-only NAS account. Password is stored on the SD card.":"";
       continue;
     }
     if(down&(HidNpadButton_ZR|HidNpadButton_ZL)){
       tab=(tab+((down&HidNpadButton_ZR)?1:3))%4;filter();msg="Nintendo 64 library / Cartridge saves stay on SD";
       if(nas())refresh();
     }
     if((down&HidNpadButton_Minus)&&!task){open_search();continue;}
     if((down&HidNpadButton_StickR)&&!nas()&&!listing.empty()&&!task){
       const auto key=menu_key(listing[selection]);auto next=favourites;
       const auto it=std::find(next.begin(),next.end(),key);
       if(it==next.end()){next.insert(next.begin(),key);if(next.size()>200)next.pop_back();}else next.erase(it);
       if(ns64::writeList(favouritesPath,next)){favourites.swap(next);if(tab==1)filter();msg="Favourites updated.";}
       else msg="Could not save Favourites.";
     }
     if(down&HidNpadButton_X){artwork.refresh(cover_sources(net,http),true);refresh();}
     if(down&HidNpadButton_Plus){grid=!grid;first=0;}
     if(!listing.empty()&&!task){
       if(held&(HidNpadButton_L|HidNpadButton_R|HidNpadButton_AnyUp|HidNpadButton_AnyDown))exitConfirm.reset();
       const auto mask=(HidNpadButton_AnyUp|HidNpadButton_AnyDown)|(grid?(HidNpadButton_AnyLeft|HidNpadButton_AnyRight):0);
       if((held&mask)&&((down&mask)||now>=repeatAt)){
         const int delta=(held&HidNpadButton_AnyUp)?(grid?-ns2ui::libraryColumns:-1):(held&HidNpadButton_AnyDown)?(grid?ns2ui::libraryColumns:1):(held&HidNpadButton_AnyLeft)?-1:1;
         selection=std::clamp(selection+delta,0,int(listing.size())-1);
         repeatAt=now+milliseconds((down&mask)?230:90);
       }
       constexpr auto pages=HidNpadButton_L|HidNpadButton_R;
       if((held&pages)&&((down&pages)||now>=pageAt)){
         selection=std::clamp(selection+((held&HidNpadButton_L)?-1:1)*(grid?ns2ui::libraryColumns*ns2ui::libraryRows:ns2ui::libraryListRows),0,int(listing.size())-1);
         pageAt=now+milliseconds((down&pages)?245:90);
       }
       if(grid){
         constexpr int page=ns2ui::libraryColumns*ns2ui::libraryRows;
         first=selection/page*page;
       }else first=std::clamp(first,std::max(0,selection-7),selection);
       if(down&HidNpadButton_A){
         artwork.suspend();pending=listing[selection];patchEnabled=false;patchAvailable=read_menu_patch(pending,patch);showNasActions=true;
       }
     }
   }
   gfx::begin();if(!task&&!showNasActions)artwork.frame(listing,selection,first,grid?ns2ui::libraryColumns*ns2ui::libraryRows:0,nas());library(listing,tab,selection,first,!task&&!showNasActions&&exitConfirm.pending(duration_cast<nanoseconds>(now.time_since_epoch()).count())?"Press B again to exit":msg,task?&q:nullptr,query,grid,&artwork);if(showNasActions)game_actions(pending,nas(),patchAvailable,patchEnabled);gfx::present();svcSleepThread(15000000);
 }
 q.cancel=true;if(q.worker.joinable())q.worker.join();
 close_game();
 }
 gfx::end();if(http)curl_global_cleanup();if(net)socketExit();romfsExit();return 0;
}
#else
int main(int argc,char** argv){
 init_dirs();
 const std::string view=argc==3?argv[1]:"";
 const bool hi=view=="--settings"||view=="--display"||view=="--pause"||view=="--nas-options"||view=="--grid"||view=="--preview"||view=="--audio"||view=="--controllers"||view=="--exit"||view=="--mapping"||view=="--cheats"||view=="--wave-a"||view=="--wave-b"||view=="--still-a"||view=="--still-b"||view=="--launch-hint"||view=="--states";
 if(!gfx::init("assets/fonts/OpenSans-Regular.ttf",hi?1920:1280,hi?1080:720))return 1;
 if(hi){
   if(view.find("--wave-")==0||view.find("--still-")==0){
     gfx::motion(view.find("--wave-")==0);gfx::preview_phase(view.back()=='a'?0.f:3.f);
     badgeX=view.back()=='a'?-2.f:2.f;
     if(view.find("--still-")==0)badgeX=0.f;
   }
   gfx::begin();ns2smb::Config sample{"192.0.2.14","Games","Nintendo 64","read-only","hidden-never-rendered",""};
   if(view=="--grid")library({"Sample cartridge 01.z64","Sample cartridge 02.v64","Homebrew test.n64"},0,0,0,"Nintendo 64 library / Cartridge saves stay on SD",nullptr,"",true);
   else if(view=="--exit")library({"Mario Kart 64.z64"},0,0,0,"Press B again to exit",nullptr);
   else if(view=="--cheats")cheats_menu("Mario Kart 64 (USA)",ns64::readCatalog(catalogPath,"3E5055B62E92DA5245",1),0,-1);
   else if(view=="--mapping")settings(sample,controlsTab,0,"",true);
   else if(view=="--preview"||view.find("--wave-")==0||view.find("--still-")==0)library({"Mario Kart 64.z64","Sample cartridge 02.v64","Homebrew test.n64"},0,0,0,"Nintendo 64 library / Cartridge saves stay on SD",nullptr);
   else if(view=="--nas-options"){library({"Sample cartridge.z64"},3,0,0,"Nintendo 64 library / Cartridge saves stay on SD",nullptr);game_actions("Sample cartridge.z64",true,true,true);}
   else if(view=="--states"){StateSlots example{};example[1]=states::Slot::Saved;example[2]=states::Slot::Recovery;state_menu("Mario Kart 64 (USA)",example,1,"");}
   else if(view=="--launch-hint")launch_hint(255);
   else if(view=="--pause")pause_menu(0,"Sample cartridge","Emulation pace: 100%  /  59.94 of 59.94 Hz");
   else settings(sample,view=="--settings"?nasTab:view=="--audio"?audioTab:view=="--controllers"?controlsTab:displayTab,view=="--settings"?5:0,"");
   const bool ok=gfx::capture(argv[2]);gfx::end();return ok?0:2;
 }
 const bool testFull=argc==4&&std::string(argv[3])=="--full";
 const std::string_view arg=argc==4?argv[3]:"";
 const bool testPerf=arg=="--performance";
 const bool testHd=arg=="--hd720"||arg=="--hd960"||arg=="--hd1080";
 displayMode=testFull?ns64::Display::Full2x:testPerf?ns64::Display::Performance:
             arg=="--hd720"?ns64::Display::HD720:arg=="--hd960"?ns64::Display::HD960:
             arg=="--hd1080"?ns64::Display::HD1080:ns64::Display::Original;
 if(argc==3&&std::string(argv[1])=="--preview"){
   gfx::begin();library({"Sample cartridge 01.z64","Sample cartridge 02.v64","Homebrew test.n64"},0,0,0,"Nintendo 64 library / Cartridge saves stay on SD",nullptr);
   bool ok=gfx::capture(argv[2]);gfx::end();return ok?0:2;
 }
 const bool testAlt=argc==4&&std::string(argv[3])=="--alt";
 const bool testPatch=argc==4&&std::string(argv[3])=="--patch";
 const bool testStates=argc==4&&std::string(argv[3])=="--states-test";
 const bool testAltDisplay=argc==4&&std::string_view(argv[3]).substr(0,14)=="--alt-display-";
 if(argc!=3&&!testFull&&!testPerf&&!testHd&&!testAlt&&!testPatch&&!testAltDisplay&&!testStates)return 2;
 if(testAltDisplay){
   const auto option=std::string_view(argv[3]).substr(14);
   if(option.empty()||option.front()<'1'||unsigned(option.front()-'1')>=ns64::parallelModes.size()||
      (option.substr(1)!="fit"&&option.substr(1)!="full"))return 2;
   presentation.altScale=unsigned(option.front()-'1');
   presentation.altFull=option.substr(1)=="full";
 }
 Queue q;if(!local_read(argv[1],q))return 3;
 ns64::CheatPatch samplePatch{ns64::game_id(q.rom.data(),q.rom.size()),"81200000 1234"};
 for(unsigned cycle=0;cycle<((testPatch||testStates)?4u:3u);cycle++){
   selectedAlt=testStates?(cycle%2==0):testAltDisplay||(testPatch?cycle<2:testAlt&&(cycle!=1));
   const bool activePatch=testPatch&&cycle%2==0;
   secondController=testPatch&&cycle%2==0;
   if(activePatch){
     auto wrong=samplePatch;++wrong.id;
     if(boot(q.rom,"Wrong ROM fingerprint",&wrong))return 8;
   }
   if(!boot(q.rom,"Test cartridge",activePatch?&samplePatch:nullptr))return 3;
   const auto expected=ns64::game_surface(game_mode(activeAlt));
   if(av.geometry.base_width!=expected.w||av.geometry.base_height!=expected.h){
     fprintf(stderr,"unexpected geometry %ux%u for %s\n",av.geometry.base_width,av.geometry.base_height,activeAlt?"LAB":"MAIN");return 5;
   }
   for(int i=0;i<180;i++){glBindFramebuffer(GL_FRAMEBUFFER,gfx::target());engine->retro_run();audio_push();}
   gfx::begin(false);gfx::draw_game();
   if(cycle==2&&!gfx::capture(argv[2]))return 4;
   if(testStates){
     auto* rdram=static_cast<uint8_t*>(engine->retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
     const auto memSize=engine->retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
     auto* cart=static_cast<uint8_t*>(engine->retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
     const auto cartSize=engine->retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
     if(!rdram||memSize<=0x200008||!cart||!cartSize)return 10;
     if(cycle>=2){
       rdram[0x200001]=0xab;cart[0]=0x66;
       if(load_state(0)!=LoadState::Loaded||rdram[0x200001]!=0x93||cart[0]!=0x66)return 19;
       fprintf(stderr,"%s: saved slot reopened after complete core shutdown and restart.\n",activeAlt?"ParaLLEl-N64":"Mupen64Plus-Next");
       close_game();continue;
     }
     rdram[0x200001]=0x4c;cart[0]=0x12;
     if(!save_state(0))return 11;
     rdram[0x200001]=0x93;cart[0]=0x39;
     if(!save_state(9))return 12;
     rdram[0x200001]=0xef;cart[0]=0x7d;
     if(load_state(0)!=LoadState::Loaded||rdram[0x200001]!=0x4c||cart[0]!=0x7d)return 13;
     if(load_state(9)!=LoadState::Loaded||rdram[0x200001]!=0x93||cart[0]!=0x7d)return 14;
     glBindFramebuffer(GL_FRAMEBUFFER,gfx::target());engine->retro_run();
     if(!save_state(0))return 15;
     const auto statuses=state_slots();
     if(statuses[0]!=states::Slot::Saved||statuses[9]!=states::Slot::Saved||statuses[1]!=states::Slot::Empty)return 16;
     const auto path=states::pathFor(statesRoot,state_id(),9);
     FILE* corrupt=fopen(path.c_str(),"r+b");
     if(!corrupt)return 17;
     const int old=fseek(corrupt,40+100,SEEK_SET)==0?fgetc(corrupt):EOF;
     const bool changed=old!=EOF&&fseek(corrupt,40+100,SEEK_SET)==0&&fputc(old^0x80,corrupt)!=EOF;
     fclose(corrupt);
     if(!changed||load_state(9)!=LoadState::Invalid||cart[0]!=0x7d)return 18;
     if(cycle==1&&!gfx::capture(argv[2]))return 4;
     fprintf(stderr,"%s: slots 1 and 10 restored RDRAM, preserved cartridge RAM, and rejected corruption.\n",activeAlt?"ParaLLEl-N64":"Mupen64Plus-Next");
   }
   if(testPatch){
     const auto* memory=static_cast<const uint8_t*>(engine->retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
     uint16_t value=0;
     if(!memory||engine->retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)<=0x200004)return 6;
     memcpy(&value,memory+0x200002,sizeof(value)); // N64 RDRAM is word-swapped on this little-endian host.
     fprintf(stderr,"Patch test: active=%d RDRAM=%04x\n",activePatch,value);
     if(activePatch?value!=0x1234:value==0x1234)return 7;
     if(activePatch){
       ++savedKey;
       if(!save()||access(save_name().c_str(),F_OK)==0)return 9;
     }
   }
   fprintf(stderr,"%s cycle %u: %ux%u, %u frames, %u audio samples\n",activeAlt?"ParaLLEl-N64":"Mupen64Plus-Next",cycle+1,expected.w,expected.h,coreFrames,audioFrames);
   if(coreFrames<160||audioFrames<110000)return 4;
   close_game();
 }
 gfx::end();return 0;
}
#endif
