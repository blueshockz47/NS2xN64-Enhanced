#include "rom.h"
#include "ns2_smb.h"
#include <cassert>
#include <cstdio>
int main(){
 uint8_t cart[4096]={0x80,0x37,0x12,0x40};
 std::memcpy(cart+0x20,"MARIOKART64",11);
 cart[0x3c]='K';cart[0x3d]='T';
 assert(ns64::mario_kart(cart,sizeof cart));
 assert(!ns64::mario_kart(cart,63));
 cart[0x3d]='X';assert(!ns64::mario_kart(cart,sizeof cart));
 cart[0x3d]='T';cart[0x2c]='X';assert(!ns64::mario_kart(cart,sizeof cart));

 uint8_t rom[4096]={0x80,0x37,0x12,0x40};rom[95]=0x23;
 const auto hash=ns64::game_id(rom,sizeof(rom));
 assert(ns64::format(rom,0)==ns64::Order::Invalid);
 assert(ns64::format(rom,sizeof(rom)-1)==ns64::Order::Invalid);
 for(size_t i=0;i<sizeof(rom);i+=2)std::swap(rom[i],rom[i+1]);
 assert(ns64::format(rom,sizeof(rom))==ns64::Order::ByteSwap);
 assert(ns64::normalize(rom,sizeof(rom))&&ns64::game_id(rom,sizeof(rom))==hash);
 for(size_t i=0;i<sizeof(rom);i+=4)std::reverse(rom+i,rom+i+4);
 assert(ns64::format(rom,sizeof(rom))==ns64::Order::Little);
 assert(ns64::normalize(rom,sizeof(rom))&&ns64::game_id(rom,sizeof(rom))==hash);
 rom[0]=0;assert(!ns64::normalize(rom,sizeof(rom)));
 ns2smb::Config c;
 const std::string base="host=192.0.2.1\nshare=Games\nuser=n64\npassword=demo\n";
 assert(ns2smb::parse(base+"folder=Console/N64\n",c)&&c.folder=="Console/N64");
 assert(!ns2smb::parse(base+"host=192.0.2.2\n",c));
 assert(!ns2smb::parse(base+"folder=../N64\n",c));
 assert(!ns2smb::parse(base+"folder=N64/\n",c));
 assert(!ns2smb::parse("host=192.0.2.999\nshare=Games\nuser=a\npassword=b\n",c));
 assert(ns2smb::game_name("Demo.V64")&&!ns2smb::game_name("../x.z64")&&!ns2smb::game_name("x.zip"));
 puts("ROM byte orders, save identity, and SMB input guardrails PASS");
}
