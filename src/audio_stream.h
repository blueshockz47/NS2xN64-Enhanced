// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "defaults.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace ns2ui {
using ns64::audioBlock;
using ns64::audioPrime;
using ns64::audioBuffers;
class AudioStream {
 static constexpr std::size_t capacity=4096, mask=capacity-1;
 std::array<int16_t,capacity*2> pcm{};
 std::size_t head=0,count=0;
 uint32_t src=44100,dst=48000,phase=0;
 int16_t prevL=0,prevR=0;
 bool previous=false,quality=false;
 unsigned history=0;
 std::array<int16_t,2> prior{},left{},right{};
 uint64_t dropped=0;
 void put(int16_t l,int16_t r) {
   if(count==capacity){++dropped;return;}
   const auto at=((head+count)&mask)*2;
   pcm[at]=l;pcm[at+1]=r;++count;
 }
 static int16_t lerp(int16_t a,int16_t b,uint32_t n,uint32_t d) {
   return static_cast<int16_t>(static_cast<int>(a)+(static_cast<int64_t>(b-a)*n)/d);
 }
 static int16_t cubic(int32_t a,int32_t b,int32_t c,int32_t d,int64_t t) {
   // Four-point Catmull-Rom in Q16. Limit overshoot to the active
   // segment to prevent ringing/clipping on abrupt cartridge audio.
   constexpr int64_t one=65536;
   const int64_t A=-a+3*b-3*c+d,B=2*a-5*b+4*c-d,C=c-a;
   const auto curve=((((A*t/one+B)*t/one+C)*t/one)+2*b)/2;
   return static_cast<int16_t>(std::clamp<int64_t>(curve,std::min(b,c),std::max(b,c)));
 }
 void high(const int16_t* stereo,std::size_t frames){
   for(std::size_t i=0;i<frames;++i){
     const std::array<int16_t,2> next{stereo[2*i],stereo[2*i+1]};
     if(history==0){prior=left=next;history=1;continue;}
     if(history==1){right=next;history=2;continue;}
     while(phase<dst){
       const int64_t t=(uint64_t(phase)<<16)/dst;
       put(cubic(prior[0],left[0],right[0],next[0],t),
           cubic(prior[1],left[1],right[1],next[1],t));
       phase+=src;
     }
     phase-=dst;prior=left;left=right;right=next;
   }
 }

public:
 bool start(uint32_t source,uint32_t output,bool highQuality=false) {
   head=count=0;dropped=0;phase=0;previous=false;history=0;quality=false;
   if(source<8000||source>192000||output<8000||output>192000){src=dst=0;return false;}
   src=source;dst=output;quality=highQuality&&src<dst;return true;
 }
 void add(const int16_t* stereo,std::size_t frames) {
   if(!stereo||!frames||!src||!dst)return;
   if(src==dst){
     for(std::size_t i=0;i<frames;++i)put(stereo[2*i],stereo[2*i+1]);
     return;
   }
   if(quality){high(stereo,frames);return;}
   for(std::size_t i=0;i<frames;++i) {
     const auto l=stereo[2*i],r=stereo[2*i+1];
     if(previous){
       // The next sample from the core closes the previous interval, even
       // when it is delivered in a separate retro_run() audio callback.
       while(phase<dst){
         put(lerp(prevL,l,phase,dst),lerp(prevR,r,phase,dst));
         phase+=src;
       }
       phase-=dst;
     }
     prevL=l;prevR=r;previous=true;
   }
 }
 std::size_t pending() const {return count;}
 uint64_t overflow() const {return dropped;}
 void peek(int16_t* out,std::size_t frames) const {
   frames=std::min(frames,count);
   const auto first=std::min(frames,capacity-head);
   std::copy_n(pcm.data()+head*2,first*2,out);
   std::copy_n(pcm.data(),(frames-first)*2,out+first*2);
 }
 void consume(std::size_t frames) {
   frames=std::min(frames,count);
   head=(head+frames)&mask;count-=frames;
 }
};
}
