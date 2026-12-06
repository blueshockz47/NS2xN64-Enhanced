// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace ns2smb {
struct Config {std::string host,share,folder,user,password,domain;};
constexpr std::size_t max_rom=64*1024*1024;
bool parse(const std::string&,Config&);
bool game_name(const std::string&);
bool games(const Config&,std::vector<std::string>&);
bool read_game(const Config&,const std::string&,std::vector<uint8_t>&,std::atomic<uint64_t>*,
               std::atomic<uint64_t>*,const std::atomic<bool>*);
}
