// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace ns64::states {
inline constexpr int slots=10;
inline constexpr size_t maxBytes=24*1024*1024;
struct Identity {
 uint64_t rom;
 uint32_t core; // Bump when replacing either upstream save-state implementation.
};
inline constexpr uint32_t mupenV1=0x4d000001,parallelV1=0x50000001;
enum class Slot { Empty, Saved, Recovery, Invalid };
std::string pathFor(const std::string& root,Identity,int slot);
Slot inspect(const std::string&,Identity,size_t);
bool write(const std::string&,Identity,const std::vector<uint8_t>&);
bool read(const std::string&,Identity,size_t,std::vector<uint8_t>&);
bool makeFolder(const std::string&);
}
