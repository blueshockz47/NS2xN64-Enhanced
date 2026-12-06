// SPDX-License-Identifier: GPL-2.0-or-later
#include "audio_stream.h"
#include <cassert>
#include <cstdio>
#include <vector>
using ns2ui::AudioStream;
static void drain(AudioStream& a,std::vector<int16_t>& data){
 const size_t n=a.pending(),start=data.size();
 data.resize(start+n*2);
 if(n)a.peek(data.data()+start,n);
 a.consume(n);
}
struct Run {size_t produced=0,projectedStarves=0;uint64_t dropped=0;};
static Run cadence(unsigned fps){
 AudioStream a; assert(a.start(44100,48000));
 constexpr size_t frames=5*48000;
 std::vector<int16_t> input(44100/fps*2,750);
 size_t emulated=0,produced=0,slots=0,empty=0;bool running=false;
 uint64_t event=0,lastRelease=0;
 for(unsigned step=0;step<5*fps;++step){
   if((step%47==30)||(step%79==52)||(step%79==53)){event+=1000000000ull/fps;continue;} // one or two frontend ticks missed
   if(running) {
     while(slots&&event-lastRelease>=10666667){--slots;lastRelease+=10666667;}
     if(!slots)++empty;
   }
   const size_t due=step+1;
   while(emulated<due){a.add(input.data(),input.size()/2);++emulated;}
   while(slots<ns2ui::audioBuffers&&a.pending()>=ns2ui::audioBlock){
     a.consume(ns2ui::audioBlock);++slots;produced+=ns2ui::audioBlock;
   }
   if(!running&&slots>=ns2ui::audioPrime){running=true;lastRelease=event;}
   event+=1000000000ull/fps;
 }
 assert(running&&emulated==fps*5&&produced+a.pending()==frames-1);
 return {produced+a.pending(),empty,a.overflow()};
}
int main(){
 AudioStream a,b;
 assert(!a.start(0,48000));
 assert(a.start(44100,48000)&&b.start(44100,48000));
 std::vector<int16_t> src; src.reserve(2048*2);
 for(int i=0;i<2048;++i){src.push_back((i*37)%14000-7000);src.push_back(7000-(i*19)%14000);}
 a.add(src.data(),src.size()/2);
 std::vector<int16_t> once,split;
 drain(a,once);
 for(size_t at=0;at<src.size()/2;){
   const auto n=std::min(((at*17)%380)+1,src.size()/2-at);
   b.add(src.data()+at*2,n);
   drain(b,split);at+=n;
 }
 assert(once==split);
 assert(once.size()/2==((2048ull-1)*48000+44099)/44100);
 // Check the release/retry contract: peeking samples never commits them.
 assert(a.start(48000,48000));
 a.add(src.data(),src.size()/2);
 assert(a.pending()==2048);
 std::array<int16_t,ns2ui::audioBlock*2> first{},second{};
 a.peek(first.data(),ns2ui::audioBlock);a.peek(second.data(),ns2ui::audioBlock);
 assert(first==second&&a.pending()==2048);
 a.consume(777);
 a.add(src.data(),src.size()/2);
 a.add(src.data(),src.size()/2);
 assert(a.pending()==4096&&a.overflow()==2048*3-777-4096);
 assert(a.start(44100,48000)&&!a.pending()&&!a.overflow());
 a.add(src.data(),1);assert(!a.pending());
 a.add(src.data()+2,1);assert(a.pending()==2);
 const auto ntsc=cadence(60),pal=cadence(50);
 assert(ntsc.produced==239999&&pal.produced==239999);
 assert(!ntsc.dropped&&!pal.dropped&&!ntsc.projectedStarves&&!pal.projectedStarves);
 std::puts("Audio: phase continuity, FIFO bounds, non-destructive retry, NTSC/PAL cadence and simulated one- and two-frame stalls passed");
}
