#include "save_states.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>
int main(){
 namespace s=ns64::states;
 char temp[]="/tmp/ns64-states-XXXXXX";
 assert(mkdtemp(temp));
 const std::string folder=std::string(temp)+"/states";
 assert(s::makeFolder(folder));
 const s::Identity id{0x1234,s::parallelV1};
 const s::Identity other{0x1234,s::mupenV1};
 auto bytes=std::vector<uint8_t>{'M','6','4','+','S','A','V','E',1,2};
 std::vector<uint8_t> result;
 assert(s::pathFor(folder,id,-1).empty()&&s::pathFor(folder,id,10).empty());
 for(int i=0;i<10;++i){
   const auto path=s::pathFor(folder,id,i);
   bytes.back()=static_cast<uint8_t>(i);
   assert(s::inspect(path,id,bytes.size())==s::Slot::Empty);
   assert(s::write(path,id,bytes)&&s::read(path,id,bytes.size(),result)&&result==bytes);
   assert(s::inspect(path,id,bytes.size())==s::Slot::Saved);
   assert(s::inspect(path,other,bytes.size())==s::Slot::Invalid);
   assert(!s::read(path,{10,id.core},bytes.size(),result));
   assert(!s::read(path,id,bytes.size()+1,result));
 }
 const auto a=s::pathFor(folder,id,0);
 const auto previous=a+".previous";
 bytes.back()=41;
 assert(s::write(a,id,bytes)&&s::read(a,id,bytes.size(),result)&&result==bytes);
 assert(unlink(a.c_str())==0);
 assert(s::inspect(a,id,bytes.size())==s::Slot::Recovery);
 assert(s::read(a,id,bytes.size(),result)&&result.back()==0);
 assert(s::write(a,id,bytes));
 std::fstream f(a,std::ios::in|std::ios::out|std::ios::binary);
 f.seekp(-1,std::ios::end);f.put(42);f.close();
 assert(!s::read(a,id,bytes.size(),result)); // Does not silently load an older backup.
 const auto b=s::pathFor(folder,other,0);
 assert(s::inspect(b,other,bytes.size())==s::Slot::Empty);
 assert(symlink(a.c_str(),b.c_str())==0);
 assert(s::inspect(b,other,bytes.size())==s::Slot::Invalid);
 assert(!s::write(b,other,bytes)&&!s::read(b,other,bytes.size(),result));
 std::filesystem::remove_all(temp);
 std::puts("Ten state slots, isolation, checksums, failed-import protection and interrupted-overwrite recovery passed");
}
