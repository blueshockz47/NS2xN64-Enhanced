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
 assert(ns2smb::games(cfg,files)&&files.size()==3&&files.back()=="Nested/Other.z64");
 std::vector<uint8_t> r;std::atomic<uint64_t> done{0},total{0};std::atomic<bool> cancel{false};
 assert(ns2smb::read_game(cfg,"Diagnostic.Z64",r,&done,&total,&cancel));
 assert(r==expected&&done==expected.size()&&total==expected.size());
 assert(ns2smb::read_game(cfg,"Nested/Other.z64",r,&done,&total,&cancel)&&r==expected);
 assert(!ns2smb::read_game(cfg,"Nested/../Diagnostic.Z64",r,&done,&total,&cancel));
 assert(ns2smb::read_game(cfg,"Diagnostic.Z64",r,&done,&total,&cancel)&&r==expected);
 ns2art::Bytes art;
 using ns2art::Fetch;
 assert(ns2smb::read_art(cfg,"Artwork/Nintendo 64/Nested/Other.png",art,cancel)==Fetch::Found);
 ns2art::Image thumb;
 assert(ns2art::decode(art,thumb)&&thumb.w==204&&thumb.rgba.front()==224);
 for(const auto* name:{"../Other.png","Artwork/Nintendo 64/Nested/Missing.png"})
   assert(ns2smb::read_art(cfg,name,art,cancel)==Fetch::Missing&&art.empty());
 assert(ns2smb::read_art(cfg,"Artwork/Nintendo 64/Nested/Huge.png",art,cancel)==Fetch::TooLarge&&art.empty());
 assert(ns2smb::read_art(cfg,"Artwork/Nintendo 64/Nested/Large.png",art,cancel)==Fetch::Found&&art.size()>9*1024*1024);
 assert(ns2art::decode(art,thumb)&&thumb.w==263&&thumb.h==256);
 assert(ns2smb::read_art(cfg,"Artwork/Nintendo 64/Nested/Other.png",art,std::atomic<bool>{true})==Fetch::Missing);
 char coverSd[]="/tmp/ns64-smb-bulk-XXXXXX";
 assert(mkdtemp(coverSd));
 ns2art::Sources coverSources;
 coverSources.local_dir=std::string(coverSd)+"/covers";
 coverSources.cache_dir=std::string(coverSd)+"/cache";
 coverSources.smb=ns2smb::artwork_reader(cfg);
 const std::vector<ns2art::Query> jobs={{"n64","Nested/Other.z64","Nintendo 64"},{"n64","Nested/Large.z64","Nintendo 64"}};
 auto report=ns2art::download_smb(coverSources,jobs,ns2art::BatchMode::Missing,cancel);
 assert(report.saved==2&&report.failed==0);
 std::ifstream savedCover(coverSources.local_dir+"/Nested/Large.png",std::ios::binary);
 const ns2art::Bytes diskArt(std::istreambuf_iterator<char>(savedCover),{});
 assert(diskArt.size()>9*1024*1024&&ns2art::decode(diskArt,thumb));
 report=ns2art::download_smb(coverSources,jobs,ns2art::BatchMode::All,cancel);
 assert(report.kept==2&&report.failed==0);
 std::filesystem::remove_all(coverSd);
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
 puts("Authenticated signed SMB2 nested cartridge and cover reads, bulk original cover download and recheck, byte-exact SD copy and no overwrite, invalid ROM and cancellation PASS");
}
