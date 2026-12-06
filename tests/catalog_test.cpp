#include "builtin_cheats.h"
#include "control_mapping.h"
#include <cassert>
#include <cstdio>
int main(int argc,char** argv){
 assert(argc==2);
 uint8_t cart[64]={};
 assert(ns64::cartridge_cheat_key(cart,64).empty());
 cart[16]=0x3e;cart[17]=0x50;cart[18]=0x55;cart[19]=0xb6;
 cart[20]=0x2e;cart[21]=0x92;cart[22]=0xda;cart[23]=0x52;cart[62]=0x45;
 auto cheats=ns64::readCatalog(argv[1],ns64::cartridge_cheat_key(cart,64),0x2468);
 assert(cheats.size()==10);
 for(const auto& item:cheats)assert(item.payload.id==0x2468&&!item.name.empty()&&!item.payload.codes.empty());
 cart[62]=0x01;
 assert(ns64::readCatalog(argv[1],ns64::cartridge_cheat_key(cart,64),0x2468).empty());
 auto binds=ns64::defaultControls;
 assert(ns64::mapped(binds,0,ns64::jc::a)&&ns64::mapped(binds,2,ns64::jc::zr));
 binds[0]=2;
 assert(ns64::mapped(binds,0,ns64::jc::x)&&!ns64::mapped(binds,0,ns64::jc::a));
 puts("Offline catalog revision isolation, valid Mario Kart USA codes, and gameplay mapping passed");
}
