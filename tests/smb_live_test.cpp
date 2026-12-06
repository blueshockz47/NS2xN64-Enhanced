#include "ns2_smb.h"
#include "rom.h"
#include "sd_copy.h"
#include <filesystem>
#include <cassert>
#include <fstream>
#include <iterator>
#include <cstdio>
int main(int argc,char** argv){
 assert(argc==2);
 std::ifstream f(argv[1],std::ios::binary);
 const std::vector<uint8_t> expected((std::istreambuf_iterator<char>(f)),{});
 assert(expected.size()==1024*1024);
 ns2smb::Config cfg{"127.0.0.1:1445","ROMS","N64","fixture","only-for-test",""};
 std::vector<std::string> files;
 assert(ns2smb::games(cfg,files)&&files.size()==2);
 std::vector<uint8_t> r;std::atomic<uint64_t> done{0},total{0};std::atomic<bool> cancel{false};
 assert(ns2smb::read_game(cfg,"Diagnostic.Z64",r,&done,&total,&cancel));
 assert(r==expected&&done==expected.size()&&total==expected.size());
 char sd[]="/tmp/ns64-smb-copy-XXXXXX";
 assert(mkdtemp(sd));
 const std::string folder=std::string(sd)+"/n64";
 done=0;
 assert(ns64::copyToSd(folder,"Diagnostic.Z64",r,cancel,done)==ns64::CopyResult::Ok);
 assert(done==expected.size());
 std::ifstream copied(folder+"/Diagnostic.Z64",std::ios::binary);
 const std::vector<uint8_t> disk((std::istreambuf_iterator<char>(copied)),{});
 assert(disk==expected);
 assert(ns64::copyToSd(folder,"Diagnostic.Z64",r,cancel,done)==ns64::CopyResult::Exists);
 assert(std::filesystem::remove_all(sd)==3);
 assert(!ns2smb::read_game(cfg,"Corrupt.n64",r,&done,&total,&cancel)&&r.empty());
 cancel=true;
 assert(!ns2smb::read_game(cfg,"Diagnostic.Z64",r,&done,&total,&cancel)&&r.empty());
 puts("Authenticated signed SMB2 listing/read, byte-exact SD copy and no overwrite, invalid ROM and cancellation PASS");
}
