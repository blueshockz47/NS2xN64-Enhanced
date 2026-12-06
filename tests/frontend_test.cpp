#include "cheat_patch.h"
#include "exit_confirm.h"
#include "joycon.h"
#include "touch_gate.h"
#include <cassert>
#include <cstdio>
int main(){
 ns64::CheatPatch patch{};
 constexpr auto id="id=9876abc012345678\n";
 assert(ns64::parsePatch(std::string(id)+"# regular byte and halfword\n80002ef5 00AA\n813FFFFE 1234\n",patch));
 assert(patch.id==0x9876abc012345678ull&&patch.codes=="80002ef5 00AA+813FFFFE 1234");
 for(const auto* raw:{"803FFFFF FF00","81400000 1111","81000001 1111","813FFFFE GGGG","D0000000 0000","00800000 0000"})assert(!ns64::parsePatch(std::string(id)+raw,patch));
 std::string tooMany=id;for(int i=0;i<33;++i)tooMany+="80000000 00AB\n";
 assert(!ns64::parsePatch(tooMany,patch));
 assert(!ns64::parsePatch("id=xxxxxxxxxxxxxxxx\n80000000 00AB",patch));
 ns2ui::SearchTouch search;
 assert(!search.sample(0,0,0,0,1)&&!search.sample(1,0,70,173,2)&&search.sample(0,0,0,0,3));
 assert(!search.sample(1,0,70,173,4)&&!search.sample(1,0,1110,180,5)&&!search.sample(0,0,0,0,6));
 ns2ui::ExitConfirm exit;
 assert(!exit.press(0)&&exit.pending(1)&&exit.press(2)&&!exit.pending(3));
 assert(!exit.press(4)&&!exit.pending(4+exit.window)&&!exit.press(4+exit.window));
 namespace jc=ns2ui::joycon;
 static_assert(jc::map(jc::Side::Left,jc::down|jc::lsl).game==(jc::a|jc::l));
 static_assert(jc::map(jc::Side::Right,jc::x|jc::rsr).game==(jc::a|jc::r));
 static_assert(jc::map(jc::Side::Right,jc::rsl|jc::rsr|jc::clickR).pause);
 static_assert(jc::map(jc::Side::Left,jc::lsl|jc::lsr|jc::clickL).game==0);
 static_assert(jc::menuSlot(jc::Side::Disconnected,jc::Side::Right)==1);
 puts("Patch parser, touch-only search, double-B exit and sideways Joy-Con routing PASS");
}
