// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <cstring>
namespace ns64 {
enum class Order { Invalid, Big, ByteSwap, Little };
inline Order format(const uint8_t* d,size_t n){
  if(!d||n<4096||n>64*1024*1024||(n&3))return Order::Invalid;
  const uint32_t m=uint32_t(d[0])<<24|uint32_t(d[1])<<16|uint32_t(d[2])<<8|d[3];
  return m==0x80371240?Order::Big:m==0x37804012?Order::ByteSwap:m==0x40123780?Order::Little:Order::Invalid;
}
inline bool normalize(uint8_t* d,size_t n){
  const auto order=format(d,n);
  if(order==Order::Invalid)return false;
  if(order==Order::ByteSwap)for(size_t i=0;i<n;i+=2)std::swap(d[i],d[i+1]);
  if(order==Order::Little)for(size_t i=0;i<n;i+=4){std::swap(d[i],d[i+3]);std::swap(d[i+1],d[i+2]);}
  return true;
}
inline bool mario_kart(const uint8_t* d,size_t n){
 // Called after byte-order normalization. A filename never activates this.
 if(!d||n<64)return false;
 return std::memcmp(d+0x20,"MARIOKART64",11)==0&&
        std::all_of(d+0x2b,d+0x34,[](uint8_t b){return b==0||b==' ';})&&
        d[0x3c]=='K'&&d[0x3d]=='T';
}
inline uint64_t game_id(const uint8_t* d,size_t n){
  uint64_t h=14695981039346656037ull;
  for(size_t i=0;i<n;++i){h^=d[i];h*=1099511628211ull;}
  return h;
}
}
