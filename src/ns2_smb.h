// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "artwork/artwork.h"
namespace ns2smb {
struct Config {std::string host,share,folder,user,password,domain;};
constexpr std::size_t max_rom=64*1024*1024;
bool parse(const std::string&,Config&);
ns2art::Fetch read_art(const Config&,const std::string&,ns2art::Bytes&,const ns2art::Cancel&);
ns2art::Reader artwork_reader(const Config&);
bool game_path(const std::string&);
bool game_name(const std::string&);
bool games(const Config&,std::vector<std::string>&,const ns2art::Cancel* = nullptr);
bool read_game(const Config&,const std::string&,std::vector<uint8_t>&,std::atomic<uint64_t>*,
               std::atomic<uint64_t>*,const std::atomic<bool>*);
}
