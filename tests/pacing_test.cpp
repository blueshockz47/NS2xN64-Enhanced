#include "pacing.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <initializer_list>
using namespace std::chrono;
static unsigned run(ns64::Pacer& p,steady_clock::time_point t){
 unsigned n=0;
 while(n<ns64::Pacer::maxSteps&&p.due(t)){p.step();++n;}
 p.capDebt(t);return n;
}
int main(){
 const steady_clock::time_point start{};
 ns64::Pacer p;
 for(const double hz:{50.,59.94,60.}){
   p.reset(start,hz);
   unsigned n=0;
   for(int i=0;i<10000;++i)n+=run(p,start+milliseconds(i));
   assert(n==unsigned(hz*10+0.99));
 }
 p.reset(start,60);
 assert(run(p,start)==1&&run(p,start+milliseconds(10))==0);
 assert(run(p,start+milliseconds(35))==2&&run(p,start+milliseconds(40))==0);
 assert(run(p,start+milliseconds(500))==2&&run(p,start+milliseconds(501))==0);
 assert(run(p,start+milliseconds(517))==1);
 puts("Core pace and bounded catch-up PASS (50 / 59.94 / 60 Hz)");
}
