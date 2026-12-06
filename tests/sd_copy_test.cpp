#include "sd_copy.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unistd.h>
int main(){
 char dir[]="/tmp/ns64-copy-XXXXXX";
 assert(mkdtemp(dir));
 const std::string root=std::string(dir)+"/n64";
 std::vector<uint8_t> data(1024*1024);
 data[0]=0x80;data[1]=0x37;data[2]=0x12;data[3]=0x40;data.back()=0xfe;
 std::atomic<bool> cancel{true};
 std::atomic<uint64_t> written{0};
 using ns64::CopyResult;
 assert(ns64::copyToSd(root,"test.z64",data,cancel,written)==CopyResult::Cancelled);
 cancel=false;
 assert(ns64::copyToSd(root,"../bad.z64",data,cancel,written)==CopyResult::Invalid);
 assert(ns64::copyToSd(root,"test.z64",{},cancel,written)==CopyResult::Invalid);
 assert(ns64::copyToSd(root,"test.z64",data,cancel,written)==CopyResult::Ok&&written==data.size());
 std::ifstream f(root+"/test.z64",std::ios::binary);
 const std::vector<uint8_t> copy((std::istreambuf_iterator<char>(f)),{});
 assert(copy==data);
 data.back()=0;
 assert(ns64::copyToSd(root,"test.z64",data,cancel,written)==CopyResult::Exists);
 std::ifstream g(root+"/test.z64",std::ios::binary);
 const std::vector<uint8_t> after((std::istreambuf_iterator<char>(g)),{});
 assert(after==copy);
 assert(std::distance(std::filesystem::directory_iterator(root),{})==1);
 assert(std::filesystem::remove_all(dir)==3);
 puts("SD copy validation, exact bytes, cancellation, and no overwrite PASS");
}
