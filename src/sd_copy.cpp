// SPDX-License-Identifier: GPL-2.0-or-later
#include "sd_copy.h"
#include "ns2_smb.h"
#include "rom.h"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __SWITCH__
#include <switch.h>
#endif
namespace ns64 {
CopyResult copyToSd(const std::string& dir,const std::string& name,const std::vector<uint8_t>& rom,
                    std::atomic<bool>& cancel,std::atomic<uint64_t>& written){
 if(cancel)return CopyResult::Cancelled;
 if(!ns2smb::game_name(name)||format(rom.data(),rom.size())==Order::Invalid)return CopyResult::Invalid;
 struct stat st{};
 if(mkdir(dir.c_str(),0777)!=0&&errno!=EEXIST)return CopyResult::Failed;
 if(lstat(dir.c_str(),&st)!=0||!S_ISDIR(st.st_mode))return CopyResult::Failed;
 const std::string dest=dir+"/"+name;
 if(lstat(dest.c_str(),&st)==0)return CopyResult::Exists;
 if(errno!=ENOENT)return CopyResult::Failed;
 auto part=dir+"/.ns64-transfer-XXXXXX";
 const int fd=mkstemp(part.data());
 if(fd<0)return CopyResult::Failed;
 bool ok=true;
 for(size_t off=0;ok&&off<rom.size()&&!cancel;){
   const auto n=write(fd,rom.data()+off,std::min<size_t>(65536,rom.size()-off));
   if(n<0&&errno==EINTR)continue;
   if(n<=0)ok=false;
   else{off+=static_cast<size_t>(n);written=off;}
 }
 if(ok&&!cancel)ok=fsync(fd)==0;
 if(close(fd)!=0)ok=false;
 CopyResult result=CopyResult::Failed;
 if(cancel)result=CopyResult::Cancelled;
 else if(ok){
#ifdef __SWITCH__
   // The native filesystem rename rejects an existing target; do not use
   // POSIX replacement semantics for the destination.
   char a[FS_MAX_PATH]{},b[FS_MAX_PATH]{};
   FsFileSystem *afs=nullptr,*bfs=nullptr;
   if(fsdevTranslatePath(part.c_str(),&afs,a)==0&&fsdevTranslatePath(dest.c_str(),&bfs,b)==0&&afs==bfs&&afs){
     if(R_SUCCEEDED(fsFsRenameFile(afs,a,b)))result=CopyResult::Ok;
     else if(lstat(dest.c_str(),&st)==0)result=CopyResult::Exists;
   }
#else
   if(link(part.c_str(),dest.c_str())==0)result=CopyResult::Ok;
   else if(errno==EEXIST)result=CopyResult::Exists;
#endif
 }
 unlink(part.c_str());
 return result;
}
}
