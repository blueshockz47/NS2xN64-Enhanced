// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <chrono>
namespace ns64 {
class Pacer {
 using Clock=std::chrono::steady_clock;
 Clock::time_point next{};
 Clock::duration period{};
public:
 static constexpr unsigned maxSteps=2;
 // Allow bounded catch-up after a brief stall without changing the core's clock.
 void reset(Clock::time_point t,double hz){
   next=t;
   period=std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1./hz));
 }
 bool due(Clock::time_point now)const{return now>=next;}
 void step(){next+=period;}
 void capDebt(Clock::time_point now){
   if(now-next>std::chrono::milliseconds(100))next=now+period;
 }
};
}
