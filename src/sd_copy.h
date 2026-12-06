// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>
namespace ns64 {
enum class CopyResult { Ok, Exists, Invalid, Cancelled, Failed };
CopyResult copyToSd(const std::string& dir,const std::string& name,const std::vector<uint8_t>& rom,
                    std::atomic<bool>& cancel,std::atomic<uint64_t>& written);
}
