// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "display.h"
#include "ns2_smb.h"
#include <string>
#include <vector>
namespace ns64 {
Display readDisplay(const std::string& path);
bool writeDisplay(const std::string& path,Display mode);
bool readAutoJit(const std::string& path);
bool writeAutoJit(const std::string& path,bool enabled);
bool readAltCore(const std::string& path);
bool writeAltCore(const std::string& path,bool enabled);
void readOptions(const std::string&,bool&,bool&);
bool writeOptions(const std::string&,bool,bool);
std::vector<std::string> readList(const std::string&,size_t);
bool writeList(const std::string&,const std::vector<std::string>&);
bool readSmb(const std::string& path,ns2smb::Config& out);
bool writeSmb(const std::string& path,const ns2smb::Config& in);
}
