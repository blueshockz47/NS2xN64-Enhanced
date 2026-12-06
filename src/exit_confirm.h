// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
namespace ns2ui {
class ExitConfirm {
 bool armed=false;
 std::uint64_t start=0;
public:
 static constexpr std::uint64_t window=2000000000ULL;
 bool pending(std::uint64_t now) const {return armed&&now>=start&&now-start<window;}
 void reset(){armed=false;}
 bool press(std::uint64_t now){
   if(pending(now)){reset();return true;}
   start=now;armed=true;return false;
 }
};
}
