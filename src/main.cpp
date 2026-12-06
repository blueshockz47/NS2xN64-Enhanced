// SPDX-License-Identifier: GPL-2.0-or-later
#include "audio_stream.h"
#include "defaults.h"
#include "ns2_smb.h"
#include "render.h"
#include "rom.h"
#include "settings.h"
#include <libretro.h>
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
static std::string smbPath,displayPath;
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
 case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:*static_cast<const char**>(arg)=sysDir.c_str();return true;
 case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:*static_cast<const char**>(arg)=savDir.c_str();return true;
 case RETRO_ENVIRONMENT_GET_CAN_DUPE:*static_cast<bool*>(arg)=true;return true;
 case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:return true;
 case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:return true;
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:return *static_cast<retro_pixel_format*>(arg)==RETRO_PIXEL_FORMAT_XRGB8888;
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:*static_cast<bool*>(arg)=false;return true;
 case RETRO_ENVIRONMENT_SET_GEOMETRY:av.geometry=*static_cast<retro_game_geometry*>(arg);return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE:{
   auto& v=*static_cast<retro_variable*>(arg);v.value=nullptr;
   v.value=v.key?ns64::coreOption(v.key,displayMode):nullptr;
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
 return savDir+"/"+key;
}
static bool load_save(const std::string& path,void* d,size_t n){
 FILE* f=fopen(path.c_str(),"rb");if(!f)return false;
 std::vector<uint8_t> v(n);bool ok=fread(v.data(),1,n,f)==n&&fgetc(f)==EOF&&!ferror(f);
 fclose(f);if(ok)memcpy(d,v.data(),n);return ok;
}
static bool save(){
 if(!inCore)return true;
 auto* d=static_cast<uint8_t*>(retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));const auto n=retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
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
 if(inCore){save();retro_unload_game();}
 if(started){retro_deinit();if(hw.context_destroy)hw.context_destroy();}
 audio_off();inCore=started=paused=false;hw={};gfx::game(0,0,false);
}
static bool boot(std::vector<uint8_t>& rom,const std::string& name){
 if(!ns64::normalize(rom.data(),rom.size())||!gfx::configure_game(displayMode))return false;
 gameKey=ns64::game_id(rom.data(),rom.size());
 retro_set_environment(env);retro_set_video_refresh(video);retro_set_audio_sample(oneSample);retro_set_audio_sample_batch(sound);
 retro_set_input_poll(noop);retro_set_input_state(input);
 retro_init();started=true;
 retro_game_info info{};info.data=rom.data();info.size=rom.size(); // No implicit adjacent disc, BIOS or Transfer Pak paths.
 if(!retro_load_game(&info)){close_game();return false;}
 inCore=true;
 if(!hw.context_reset){close_game();return false;}
 glBindFramebuffer(GL_FRAMEBUFFER,gfx::target());hw.context_reset();
 retro_get_system_av_info(&av);
 if(!std::isfinite(av.timing.fps)||av.timing.fps<40||av.timing.fps>70)av.timing.fps=ns64::fallbackFps;
 auto* d=static_cast<uint8_t*>(retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));const auto n=retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
 if(d&&n&&n<=1024*1024){
   if(!load_save(save_name(),d,n))load_save(save_name()+".backup",d,n);
   savedKey=ns64::game_id(d,n);
 }
 if(!std::isfinite(av.timing.sample_rate)||av.timing.sample_rate<8000||av.timing.sample_rate>192000)av.timing.sample_rate=ns64::coreAudioRate;
 coreFrames=audioFrames=0;current=name;audio_on();return true;
}
struct Queue {
 std::thread worker;
 std::atomic<bool> done{true},cancel{false};
 std::atomic<uint64_t> read{0},total{0};
 std::vector<std::string> names;
 std::vector<uint8_t> rom;
 bool ok=false,fetch=false;
 ~Queue(){cancel=true;if(worker.joinable())worker.join();}
 template<typename F> void run(bool load,F cb){
   if(worker.joinable())worker.join();
   done=false;cancel=false;read=total=0;fetch=load;ok=false;rom.clear();names.clear();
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
 return displayMode==ns64::Display::Full2x?"Full Screen 2x":"Original 4:3";
}
static const char* mode_detail(){
 return displayMode==ns64::Display::Full2x?"Fills the screen. Higher GPU load.":"1x native rendering. Keeps 4:3.";
}
static bool change_mode(){
 const auto next=displayMode==ns64::Display::Full2x?ns64::Display::Original:ns64::Display::Full2x;
 if(!ns64::writeDisplay(displayPath,next))return false;
 displayMode=next;return true;
}
static constexpr const char* names[]={
 "Game display","NAS IPv4 address","Share name","Folder (optional)","Username","Password","Domain (optional)","Save NAS settings"
};
static std::array<std::string*,6> edit_fields(ns2smb::Config& cfg){
 return {&cfg.host,&cfg.share,&cfg.folder,&cfg.user,&cfg.password,&cfg.domain};
}
static void settings(ns2smb::Config& cfg,int selected,const std::string& msg){
 gfx::panel(115,30,1050,660,28,0x231b44fa);
 gfx::text(153,54,38,white,"Settings");
 gfx::text(155,113,18,aqua,"DISPLAY & NETWORK STORAGE");
 const auto a=edit_fields(cfg);
 for(int i=0;i<8;i++){
   const int y=150+i*54;
   gfx::panel(152,y,976,46,12,i==selected?0x392463ef:0x241839df,i==selected);
   gfx::text(173,y+8,21,white,names[i]);
   if(i==0){gfx::text(535,y+10,18,lilac,std::string(mode_label())+"  /  "+mode_detail(),560);}
   if(i>=1&&i<=6){
     const auto& val=*a[i-1];
     const std::string display=i==5?(val.empty()?"Not set":"Set (hidden)"):val;
     gfx::text(535,y+10,18,val.empty()?muted:white,display.empty()?"Not set":display,560);
   }
   if(i==7)gfx::text(535,y+10,18,lilac,"Save and return to the library",560);
 }
 gfx::text(154,603,18,white,msg,960);
 gfx::text(154,643,17,muted,"A  Edit / select     B  Back without saving NAS changes");
}
#ifdef __SWITCH__
static bool edit_keyboard(int i,std::string& value){
 const bool secret=i==5;SwkbdConfig k;
 if(R_FAILED(swkbdCreate(&k,0)))return false;
 if(secret){swkbdConfigMakePresetPassword(&k);swkbdConfigSetDicFlag(&k,0);}
 else swkbdConfigMakePresetDefault(&k);
 swkbdConfigSetHeaderText(&k,names[i]);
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
static void library(const std::vector<std::string>& list,bool nas,int selection,int first,const std::string& status,const Queue* q){
 gfx::panel(30,26,1220,98,23,0x211c42e0);
 gfx::panel(48,45,65,58,14,0x56408bea,true);gfx::text(65,49,32,white,"64");
 gfx::text(138,37,41,white,"NS2xN64");
 gfx::text(140,90,16,lilac,"SWITCHNEST / NINTENDO 64");
 gfx::panel(830,57,168,41,15,0x322658d8,!nas);gfx::text(852,63,18,nas?muted:white,"L   SD CARD");
 gfx::panel(1016,57,193,41,15,0x322658d8,nas);gfx::text(1038,63,18,nas?white:muted,"R   NAS / SMB");
 gfx::panel(30,146,810,494,23,0x1d1b3dcb);
 gfx::panel(856,146,394,494,23,0x30214bdc);
 gfx::text(55,164,23,white,nas?"NAS library":"SD library");
 gfx::text(714,172,16,muted,std::to_string(list.size())+" titles");
 if(list.empty())gfx::text(57,232,21,muted,nas?"No ROMs to display. Press X to retry.":"Copy ROM files into /roms/n64/.");
 for(int n=0;n<8&&first+n<static_cast<int>(list.size());n++){
   const int at=first+n,y=212+n*49;
   gfx::panel(54,y,760,40,12,at==selection?0x594e8eef:0x332b57c4,at==selection);
   gfx::text(71,y+7,17,at==selection?white:muted,list[at],706);
 }
 gfx::text(883,165,18,aqua,nas?"NETWORK STORAGE":"LOCAL STORAGE");
 gfx::panel(885,210,336,198,23,0x463266e0);gfx::text(981,250,70,lilac,"N64");
 gfx::text(913,365,16,white,"NINTENDO 64");
 gfx::text(885,436,24,white,list.empty()?"Game library":list[selection],327);
 gfx::text(885,496,16,muted,nas?"Signed SMB 2/3   /   Read-only":"Z64   /   V64   /   N64");
 gfx::text(885,535,16,muted,"Cartridge saves are kept on SD.");
 gfx::text(885,569,18,white,mode_label());
 gfx::text(885,602,16,lilac,"R3   Settings");
 gfx::panel(30,654,1220,44,14,0x231e40e5);
 gfx::text(49,665,16,muted,"A  Play    X  Refresh    Y  Display    B  Exit",385);
 gfx::text(440,665,16,white,status,780);
 if(q&&!q->done){
   gfx::panel(320,262,640,182,23,0x38264ef8,true);
   gfx::text(357,283,27,white,q->fetch?"Loading cartridge":"Refreshing library");
   const uint64_t total=q->total,read=q->read;
   const float f=total?std::min(1.f,float(read)/float(total)):0;
   gfx::panel(358,350,560,12,6,0x6f5c90fc);
   if(f>0)gfx::panel(358,350,560*f,12,6,0xb09dffff);
   gfx::text(358,389,17,muted,q->fetch?"B  Cancel":"Files will appear when the source responds.");
 }
}
static void init_dirs(){
 savDir=std::string(dataDir)+"/saves";sysDir=std::string(dataDir)+"/system";
 smbPath=std::string(dataDir)+"/smb.conf";displayPath=std::string(dataDir)+"/display.mode";
 mkdir(dataDir,0777);mkdir(savDir.c_str(),0777);mkdir(sysDir.c_str(),0777);
 displayMode=ns64::readDisplay(displayPath);
}
#ifdef __SWITCH__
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
 Queue q;auto listing=local_games();int selection=0,first=0;bool nas=false,task=false;
 std::string msg="Choose a cartridge",pending,settingsMsg;
 bool showSettings=false;int setting=0;ns2smb::Config draft;
 auto repeatAt=steady_clock::now(),deadline=repeatAt,saveAt=repeatAt;
 const auto refresh=[&](){
   if(task)return;
   if(nas){
     ns2smb::Config conf;
     if(!net||!load_config(conf)){listing.clear();msg="Press R3 and enter your NAS details in Settings.";return;}
     q.run(false,[&,conf](){return ns2smb::games(conf,q.names);});
   }else q.run(false,[&](){q.names=local_games();return true;});
   task=true;
 };
 while(appletMainLoop()){
   padUpdate(&pad);const auto down=padGetButtonsDown(&pad),held=padGetButtons(&pad);
   auto now=steady_clock::now();padInput(pad);
   if(inCore){
     constexpr auto menu=HidNpadButton_StickL|HidNpadButton_StickR;
     if((held&menu)==menu&&(down&menu)){
       paused=!paused;if(paused){save();audio_off();}else{audio_on();deadline=now;}
     }
     if(paused&&(down&HidNpadButton_X)){close_game();msg="Returned to library";continue;}
     if(!paused&&now>=deadline){
       glBindFramebuffer(GL_FRAMEBUFFER,gfx::target());retro_run();audio_push();
       deadline+=nanoseconds(static_cast<int64_t>(1e9/av.timing.fps));
       if(now-deadline>milliseconds(100))deadline=now;
       if(now>=saveAt){save();saveAt=now+seconds(20);}
     }else if(!paused){svcSleepThread(1000000);continue;}
     gfx::begin(false);gfx::draw_game();
     if(paused){gfx::panel(340,263,600,190,24,0x392659f8,true);gfx::text(376,283,30,white,"Game paused");gfx::text(376,336,20,lilac,current,510);gfx::text(376,401,19,white,"L3 + R3  Resume      X  Return to library");}
     gfx::present();if(paused)svcSleepThread(10000000);continue;
   }
   if(task&&q.done){
     if(q.worker.joinable())q.worker.join();
     if(q.fetch){
        if(!q.cancel&&q.ok&&boot(q.rom,pending)){deadline=now;saveAt=now+seconds(20);}
        else msg=q.cancel?"Loading cancelled":"Unable to open cartridge.";
        std::vector<uint8_t>().swap(q.rom);
     }else{
       listing=q.ok?std::move(q.names):std::vector<std::string>{};selection=first=0;
       msg=q.ok?"Library refreshed":"Cannot reach NAS. Check smb.conf and signing.";
     }
     task=false;if(inCore)continue;
   }
   if(showSettings){
     if(down&HidNpadButton_B){showSettings=false;draft={};}
     else{
       if(down&HidNpadButton_AnyUp)setting=(setting+7)%8;
       if(down&HidNpadButton_AnyDown)setting=(setting+1)%8;
       if(down&HidNpadButton_A){
         if(setting==0)settingsMsg=change_mode()?"Display saved for the next game.":"Could not save display mode.";
         else if(setting==7){
           if(ns64::writeSmb(smbPath,draft)){
             showSettings=false;draft={};msg="NAS settings saved.";if(nas)refresh();
           }else settingsMsg="Check IPv4 address, share, user and password. Make sure SD is writable.";
         }else{
           auto fields=edit_fields(draft);if(edit_keyboard(setting,*fields[setting-1]))settingsMsg="Select Save NAS settings when finished.";
         }
       }
     }
     if(showSettings){gfx::begin();settings(draft,setting,settingsMsg);gfx::present();}
     svcSleepThread(15000000);continue;
   }
   if(task){if(down&HidNpadButton_B)q.cancel=true;}
   else{
     if(down&HidNpadButton_B)break;
     if(down&HidNpadButton_StickR){
       draft={};load_config(draft);showSettings=true;setting=0;
       settingsMsg="Use a read-only NAS account. Password is stored on the SD card.";
       continue;
     }
     if(down&HidNpadButton_Y)msg=change_mode()?std::string(mode_label())+" selected.":"Could not save display mode.";
     if((down&HidNpadButton_R)&&!nas){nas=true;listing.clear();selection=first=0;refresh();}
     if((down&HidNpadButton_L)&&nas){nas=false;listing.clear();selection=first=0;refresh();}
     if(down&HidNpadButton_X)refresh();
     if(!listing.empty()&&!task){
       constexpr auto mask=HidNpadButton_AnyUp|HidNpadButton_AnyDown;
       if((held&mask)&&((down&mask)||now>=repeatAt)){
         selection=std::clamp(selection+((held&HidNpadButton_AnyUp)?-1:1),0,int(listing.size())-1);
         repeatAt=now+milliseconds((down&mask)?230:90);
       }
       first=std::clamp(first,std::max(0,selection-7),selection);
       if(down&HidNpadButton_A){
         pending=listing[selection];auto name=pending;
         if(nas){
           ns2smb::Config conf;
           if(net&&load_config(conf)){q.run(true,[&,name,conf](){return ns2smb::read_game(conf,name,q.rom,&q.read,&q.total,&q.cancel);});task=true;}
           else msg="Press R3 and enter your NAS details in Settings.";
         }else{q.run(true,[&,name](){return local_read(std::string(romDir)+"/"+name,q);});task=true;}
       }
     }
   }
   gfx::begin();library(listing,nas,selection,first,msg,task?&q:nullptr);gfx::present();svcSleepThread(15000000);
 }
 close_game();
 }
 gfx::end();if(net)socketExit();romfsExit();return 0;
}
#else
int main(int argc,char** argv){
 init_dirs();
 const bool hi=argc==3&&std::string(argv[1])=="--settings";
 if(!gfx::init("assets/fonts/OpenSans-Regular.ttf",hi?1920:1280,hi?1080:720))return 1;
 if(hi){
   gfx::begin();ns2smb::Config sample{"192.0.2.14","Games","Nintendo 64","read-only","hidden-never-rendered",""};
   settings(sample,5,"Save NAS settings to use this share.");const bool ok=gfx::capture(argv[2]);gfx::end();return ok?0:2;
 }
 const bool testFull=argc==4&&std::string(argv[3])=="--full";
 displayMode=testFull?ns64::Display::Full2x:ns64::Display::Original;
 if(argc==3&&std::string(argv[1])=="--preview"){
   gfx::begin();library({"Sample cartridge 01.z64","Sample cartridge 02.v64","Homebrew test.n64"},false,0,0,"Choose a cartridge",nullptr);
   bool ok=gfx::capture(argv[2]);gfx::end();return ok?0:2;
 }
 if(argc!=3&&!testFull)return 2;
 Queue q;if(!local_read(argv[1],q))return 3;
 for(unsigned cycle=0;cycle<3;cycle++){
   if(!boot(q.rom,"Test cartridge"))return 3;
   const auto expected=ns64::game_surface(displayMode);
   if(av.geometry.base_width!=expected.w||av.geometry.base_height!=expected.h)return 5;
   for(int i=0;i<180;i++){glBindFramebuffer(GL_FRAMEBUFFER,gfx::target());retro_run();audio_push();}
   gfx::begin(false);gfx::draw_game();
   if(cycle==2&&!gfx::capture(argv[2]))return 4;
   fprintf(stderr,"Core cycle %u: %u frames, %u audio samples\n",cycle+1,coreFrames,audioFrames);
   if(coreFrames<160||audioFrames<110000)return 4;
   close_game();
 }
 gfx::end();return 0;
}
#endif
