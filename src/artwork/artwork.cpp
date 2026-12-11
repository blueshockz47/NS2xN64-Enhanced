// SPDX-License-Identifier: GPL-2.0-or-later
#include "artwork.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <png.h>
#include <sstream>
#include <unordered_set>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __SWITCH__
#include <switch.h>
#else
#include <sys/statvfs.h>
#endif

namespace ns2art {
bool safe_path(const std::string& p) {
    if(p.empty() || p.size()>720) return false;
    size_t off=0;
    for(;;) {
        const auto end=p.find('/',off);
        const auto len=end==std::string::npos?p.size()-off:end-off;
        auto part=std::string_view(p).substr(off,len);
        if(!len || len>255 || part.front()=='.' || part.back()=='.' || part.back()==' ') return false;
        for(unsigned char c:part)
            if(c<32 || c==127 || std::string_view("\\:\"<>|*?").find(c)!=std::string_view::npos) return false;
        if(end==std::string::npos) return true;
        off=end+1;
    }
}
std::string leaf(const std::string& p) {
    auto at=p.rfind('/');
    return at==std::string::npos?p:p.substr(at+1);
}
bool parse(const std::string& text,Config& out) {
    if(text.size()>4096) return false;
    Config c;
    unsigned seen=0;
    std::istringstream input(text);
    for(std::string line;std::getline(input,line);) {
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line.empty()||line.front()=='#')continue;
        auto at=line.find('=');
        if(at==std::string::npos)return false;
        auto key=line.substr(0,at),v=line.substr(at+1);
        const std::array<std::string,8> keys={"enabled","flat_fallback","nas_host","smb_share","smb_directory","http_base","http_root","http_platform"};
        auto index=std::find(keys.begin(),keys.end(),key)-keys.begin();
        if(index==8||(seen&(1u<<index)))return false;
        seen|=1u<<index;
        if(index<=1) {
            if(v!="0"&&v!="1")return false;
            (index==0?c.enabled:c.flat)=v=="1";
        } else if(index==2) {
            if(!v.empty() && (v.size()>253 || v.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")!=std::string::npos))return false;
            c.host=v;
        } else if(index==5) {
            if(!v.empty()) {
                if(v.rfind("http://",0)!=0||v.size()>270)return false;
                const auto authority=v.substr(7);
                if(authority.empty()||authority.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:-")!=std::string::npos)return false;
                if(auto colon=authority.find(':');colon!=std::string::npos) {
                    auto port=authority.substr(colon+1);
                    if(colon==0||port.empty()||port.size()>5||port.find_first_not_of("0123456789")!=std::string::npos||
                       std::stoi(port)<1||std::stoi(port)>65535)return false;
                }
            }
            c.http_base=v;
        } else {
            if(!v.empty()&&!safe_path(v))return false;
            if((index==3||index==7)&&v.find('/')!=std::string::npos)return false;
            auto* target=index==3?&c.share:index==4?&c.directory:index==6?&c.http_root:&c.http_platform;
            *target=v;
        }
    }
    out=std::move(c);return true;
}
namespace {
constexpr unsigned MaxDimension=8192;
constexpr uint64_t MaxPixels=24*1024*1024;
struct Sum { uint64_t rgb[3],alpha,count; };
struct DecodeState {
    const uint8_t* src;
    size_t size, offset;
    uint8_t* row;
    Sum* sums;
    Problem trouble;
};
void read_png(png_structp png,png_bytep out,png_size_t n){
    auto* s=static_cast<DecodeState*>(png_get_io_ptr(png));
    if(n>s->size-s->offset)png_error(png,"Truncated PNG");
    std::memcpy(out,s->src+s->offset,n);
    s->offset+=n;
}
void quiet_warning(png_structp,png_const_charp){}
void quiet_error(png_structp png,png_const_charp){png_longjmp(png,1);}
bool valid_dimensions(unsigned w,unsigned h){
    return w&&h&&w<=MaxDimension&&h<=MaxDimension&&uint64_t(w)*h<=MaxPixels;
}
bool write_thumbnail(const Image& image,Bytes& bytes){
    png_image p{};p.version=PNG_IMAGE_VERSION;p.width=image.w;p.height=image.h;p.format=PNG_FORMAT_RGBA;
    png_alloc_size_t size=0;
    if(!png_image_write_to_memory(&p,nullptr,&size,0,image.rgba.data(),0,nullptr)||size>512*1024){
        png_image_free(&p);return false;
    }
    try{bytes.resize(size);}catch(...){png_image_free(&p);throw;}
    bool ok=png_image_write_to_memory(&p,bytes.data(),&size,0,image.rgba.data(),0,nullptr)!=0;
    png_image_free(&p);if(ok)bytes.resize(size);return ok;
}
}
bool decode(const Bytes& b,Image& out,const Cancel* cancel,Problem* problem) {
    out={};if(problem)*problem=Problem::Invalid;
    if(b.size()>MaxPng){if(problem)*problem=Problem::TooLarge;return false;}
    if(b.size()<33||png_sig_cmp(b.data(),0,8)!=0||std::memcmp(b.data()+12,"IHDR",4)!=0)return false;
    const auto u32=[&](size_t k){return (uint32_t(b[k])<<24)|(uint32_t(b[k+1])<<16)|(uint32_t(b[k+2])<<8)|b[k+3];};
    if(u32(8)!=13)return false;
    const auto sw=u32(16),sh=u32(20);
    if(!valid_dimensions(sw,sh)){if(problem)*problem=Problem::TooLarge;return false;}
    const double scale=std::min({1.0,double(ThumbW)/sw,double(ThumbH)/sh});
    const auto dw=std::max(1u,unsigned(sw*scale)),dh=std::max(1u,unsigned(sh*scale));
    auto png=png_create_read_struct(PNG_LIBPNG_VER_STRING,nullptr,quiet_error,quiet_warning);
    if(!png)return false;
    auto info=png_create_info_struct(png);
    if(!info){png_destroy_read_struct(&png,nullptr,nullptr);return false;}
    // State is on the heap so libpng's longjmp does not cross C++ objects
    // or invalidate locals changed after setjmp.
    DecodeState* state=static_cast<DecodeState*>(std::malloc(sizeof(DecodeState)));
    if(!state){png_destroy_read_struct(&png,&info,nullptr);return false;}
    *state={b.data(),b.size(),0,nullptr,nullptr,Problem::Invalid};
    auto release=[&]{
        png_destroy_read_struct(&png,&info,nullptr);
        std::free(state->row);std::free(state->sums);std::free(state);
    };
    if(setjmp(png_jmpbuf(png))){
        if(problem)*problem=state->trouble;
        release();return false;
    }
    png_set_read_fn(png,state,read_png);
    png_set_user_limits(png,MaxDimension,MaxDimension);
    png_set_chunk_cache_max(png,32);
    png_set_chunk_malloc_max(png,1024*1024);
    png_set_crc_action(png,PNG_CRC_ERROR_QUIT,PNG_CRC_ERROR_QUIT);
    png_read_info(png,info);
    if(png_get_image_width(png,info)!=sw||png_get_image_height(png,info)!=sh)png_error(png,"Unexpected PNG dimensions");
    const auto color=png_get_color_type(png,info), depth=png_get_bit_depth(png,info);
    if(depth==16)png_set_scale_16(png);
    if(color==PNG_COLOR_TYPE_PALETTE)png_set_palette_to_rgb(png);
    if(color==PNG_COLOR_TYPE_GRAY&&depth<8)png_set_expand_gray_1_2_4_to_8(png);
    const bool transparent=png_get_valid(png,info,PNG_INFO_tRNS)!=0;
    if(transparent)png_set_tRNS_to_alpha(png);
    if(color==PNG_COLOR_TYPE_GRAY||color==PNG_COLOR_TYPE_GRAY_ALPHA)png_set_gray_to_rgb(png);
    if(!(color&PNG_COLOR_MASK_ALPHA)&&!transparent)png_set_add_alpha(png,255,PNG_FILLER_AFTER);
    const int passes=png_set_interlace_handling(png);
    png_read_update_info(png,info);
    if(png_get_rowbytes(png,info)!=size_t(sw)*4)png_error(png,"Unexpected PNG channels");
    state->row=static_cast<uint8_t*>(std::calloc(size_t(sw),4));
    state->sums=static_cast<Sum*>(std::calloc(size_t(dw)*dh,sizeof(Sum)));
    if(!state->row||!state->sums){release();return false;}
    // Adam7: only read the newly supplied pixels from each pass. No
    // full-size framebuffer is needed, even for interlaced PNGs.
    constexpr unsigned sx[]={0,4,0,2,0,1,0},sy[]={0,0,4,0,2,0,1};
    constexpr unsigned dx[]={8,8,4,4,2,2,1},dy[]={8,8,8,4,4,2,2};
    for(int pass=0;pass<passes;pass++)for(unsigned y=0;y<sh;y++){
        if(cancel&&*cancel){release();return false;}
        png_read_row(png,state->row,nullptr);
        if(passes>1&&(y<sy[pass]||(y-sy[pass])%dy[pass]))continue;
        auto* output=state->sums+size_t(((y+1)*dh-1)/sh)*dw;
        for(unsigned x=passes==1?0:sx[pass];x<sw;x+=passes==1?1:dx[pass]){
            auto& bin=output[((x+1)*dw-1)/sw];
            const auto* px=state->row+4*x;
            bin.alpha+=px[3];++bin.count;
            for(int j=0;j<3;j++)bin.rgb[j]+=unsigned(px[j])*px[3];
        }
    }
    png_read_end(png,info);
    try{out.rgba.resize(size_t(dw)*dh*4);}catch(...){release();throw;}
    out.w=dw;out.h=dh;
    for(size_t i=0;i<size_t(dw)*dh;i++){
        const auto& bin=state->sums[i];
        if(!bin.count){release();out={};return false;}
        auto* px=out.rgba.data()+4*i;
        px[3]=(bin.alpha+bin.count/2)/bin.count;
        for(int j=0;j<3;j++)px[j]=bin.alpha?(bin.rgb[j]+bin.alpha/2)/bin.alpha:0;
    }
    release();return true;
}
static std::string join(const std::string& a,const std::string& b) { return a.empty()?b:a+"/"+b; }
static std::string percent(const std::string& s) {
    std::string out;
    for(unsigned char c:s) {
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~'||c=='/')out+=char(c);
        else {const char* hex="0123456789ABCDEF";out+='%';out+=hex[c>>4];out+=hex[c&15];}
    }
    return out;
}
static bool disk_read(const std::string& path,Bytes& bytes,time_t* mtime=nullptr) {
    bytes.clear();
    struct stat st{};
    if(lstat(path.c_str(),&st)!=0||!S_ISREG(st.st_mode)||st.st_size<33||st.st_size>static_cast<off_t>(MaxPng))return false;
    auto* f=fopen(path.c_str(),"rb");if(!f)return false;
    try { bytes.resize(st.st_size); }
    catch (...) { fclose(f);throw; }
    bool ok=fread(bytes.data(),1,bytes.size(),f)==bytes.size()&&fgetc(f)==EOF&&!ferror(f);
    fclose(f);if(ok&&mtime)*mtime=st.st_mtime;
    if(!ok)bytes.clear();
    return ok;
}
static std::string cache_name(const Sources& s,const Query& q){
    uint64_t hash=14695981039346656037ull;
    for(const std::string* x:{&s.cache_scope,&s.config.host,&s.config.share,&s.config.directory,&s.config.http_base,&s.config.http_root,&s.config.http_platform,&q.platform,&q.rom,&q.platform_folder}){
        for(unsigned char c:*x){hash^=c;hash*=1099511628211ull;}
        hash^=0;hash*=1099511628211ull;
    }
    hash^=s.config.flat?1:0;hash*=1099511628211ull;
    char name[32];snprintf(name,sizeof name,"a-%016llx.png",(unsigned long long)hash);
    return name;
}
static void prune(const std::string& dir,const std::string& keep){
    struct Record{std::string path;time_t mtime;size_t bytes;};
    std::vector<Record> files;size_t size=0;
    auto* d=opendir(dir.c_str());if(!d)return;
    for(unsigned scanned=0;scanned<8192;scanned++){
        const auto* e=readdir(d);if(!e)break;
        const std::string name=e->d_name;
        if((name.size()!=22&&name.size()!=26)||name.rfind("a-",0)!=0||name.compare(18,4,".png")!=0||
           (name.size()==26&&name.substr(22)!=".old")||
           name.substr(2,16).find_first_not_of("0123456789abcdef")!=std::string::npos)continue;
        auto p=join(dir,name);
        struct stat st{};
        if(lstat(p.c_str(),&st)!=0||!S_ISREG(st.st_mode)||st.st_size<0)continue;
        size+=size_t(st.st_size);files.push_back({std::move(p),st.st_mtime,size_t(st.st_size)});
    }
    closedir(d);
    std::sort(files.begin(),files.end(),[](auto& a,auto& b){return a.mtime<b.mtime;});
    size_t count=files.size();
    for(const auto& item:files){
        if(size<=128u*1024*1024&&count<=2048)break;
        if(item.path!=keep&&unlink(item.path.c_str())==0){size-=item.bytes;--count;}
    }
}
static bool disk_write(const std::string& dir,const std::string& path,const Bytes& bytes,bool replace=true,bool* full=nullptr){
    if(full)*full=false;
    const auto write_failed=[&](){if(full&&errno==ENOSPC)*full=true;return false;};
    if(dir.empty())return false;
    if(mkdir(dir.c_str(),0777)!=0&&errno!=EEXIST)return write_failed();
    struct stat st{};if(lstat(dir.c_str(),&st)!=0||!S_ISDIR(st.st_mode))return false;
    auto tmp=join(dir,".artwork-part-XXXXXX");
    const auto fd=mkstemp(tmp.data());if(fd<0)return write_failed();
    size_t pos=0;
    while(pos<bytes.size()){
        const auto n=write(fd,bytes.data()+pos,bytes.size()-pos);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){if(n<0)write_failed();break;}
        pos+=size_t(n);
    }
    const bool ready=pos==bytes.size()&&(fsync(fd)==0||write_failed());
    const bool closed=close(fd)==0||write_failed();
    const auto backup=path+".old";
    bool installed=false;
    if(ready&&closed){
      if(!replace){
#ifdef __SWITCH__
        char src[FS_MAX_PATH]{},dst[FS_MAX_PATH]{};
        FsFileSystem *a=nullptr,*b=nullptr;
        if(fsdevTranslatePath(tmp.c_str(),&a,src)==0&&fsdevTranslatePath(path.c_str(),&b,dst)==0&&a&&a==b)
            installed=R_SUCCEEDED(fsFsRenameFile(a,src,dst));
#else
        installed=link(tmp.c_str(),path.c_str())==0||write_failed();
#endif
      }else if(rename(tmp.c_str(),path.c_str())==0){installed=true;unlink(backup.c_str());}
      else if(lstat(path.c_str(),&st)==0&&S_ISREG(st.st_mode)){
        // Keep a valid copy if the SD filesystem refuses replacement.
        unlink(backup.c_str());
        if(rename(path.c_str(),backup.c_str())==0){
            if(rename(tmp.c_str(),path.c_str())!=0)rename(backup.c_str(),path.c_str());
            else{installed=true;unlink(backup.c_str());}
        }
      }
    }
    unlink(tmp.c_str());
    return installed;
}
Query library_query(std::string platform,std::string rom,std::string folder,bool nas){
    if(nas){
        const auto at=rom.find('/');
        if(at!=std::string::npos){
            const auto part=rom.substr(0,at);
            if(part==platform||part==folder)rom.erase(0,at+1);
        }
    }
    return {std::move(platform),std::move(rom),std::move(folder)};
}
static std::vector<std::string> stems(const Query& q,const Config& c) {
    if(!safe_path(q.rom)||!safe_path(q.platform)||q.platform.find('/')!=std::string::npos)return {};
    auto stem=q.rom;
    const auto dot=stem.rfind('.');
    if(dot==std::string::npos||dot<=stem.size()-leaf(stem).size())return {};
    stem.resize(dot);stem+=".png";
    if(!safe_path(stem))return {};
    if(c.flat&&stem!=leaf(stem))return {stem,leaf(stem)};
    return {stem};
}
static std::vector<std::string> smb_candidates(const Config& c,const Query& q,const std::string& p){
    std::vector<std::string> paths{join(c.directory,join(q.platform,p))};
    const auto& folder=q.platform_folder;
    if(!folder.empty()&&folder!=q.platform&&safe_path(folder)&&folder.find('/')==std::string::npos)
        paths.push_back(join(c.directory,join(folder,p)));
    paths.push_back(join(c.directory,p));
    return paths;
}
static bool ensure_folder(const std::string& path){
    if(mkdir(path.c_str(),0777)!=0&&errno!=EEXIST)return false;
    struct stat st{};
    return lstat(path.c_str(),&st)==0&&S_ISDIR(st.st_mode);
}
static std::string output_dir(const std::string& root,const std::string& relative){
    if(!ensure_folder(root))return {};
    std::string current=root;
    for(size_t off=0;;){
        const auto at=relative.find('/',off);
        if(at==std::string::npos)return current;
        current+="/"+relative.substr(off,at-off);
        if(!ensure_folder(current))return {};
        off=at+1;
    }
}
static Bytes cover_stamp(const Bytes& data){
    uint64_t hash=14695981039346656037ull;
    for(const auto byte:data){hash^=byte;hash*=1099511628211ull;}
    char id[64];
    const int size=snprintf(id,sizeof id,"NS2Cover:%016llx:%016llx",
                            (unsigned long long)data.size(),(unsigned long long)hash);
    return Bytes(id,id+size);
}
static std::optional<uint64_t> sd_space(const std::string& path){
#ifdef __SWITCH__
    char normalized[FS_MAX_PATH]{};
    FsFileSystem* fs=nullptr;
    s64 free=0;
    if(fsdevTranslatePath(path.c_str(),&fs,normalized)!=0||!fs)return std::nullopt;
    if(R_FAILED(fsFsGetFreeSpace(fs,normalized,&free))&&R_FAILED(fsFsGetFreeSpace(fs,"/",&free)))
        return std::nullopt;
    return free<0?std::nullopt:std::optional<uint64_t>(free);
#else
    struct statvfs space{};
    if(statvfs(path.c_str(),&space)!=0)return std::nullopt;
    return uint64_t(space.f_frsize)*space.f_bavail;
#endif
}
BatchReport download_smb(const Sources& s,const std::vector<Query>& queries,BatchMode mode,const Cancel& stop,
                         std::atomic<uint64_t>* completed,std::atomic<uint64_t>* total) {
    BatchReport out;
    if(completed)*completed=0;
    if(total)*total=0;
    if(!s.config.enabled||!s.smb||s.cache_dir.empty()||s.local_dir.empty()){out.unavailable=true;return out;}
    struct Entry {const Query* query;std::vector<std::string> paths;};
    std::vector<Entry> list;
    std::unordered_set<std::string> unique;
    for(const auto& q:queries){
        if(stop||list.size()>=2048)break;
        auto paths=stems(q,s.config);
        if(paths.empty())continue;
        // FAT is case insensitive; de-duplicate destinations as well as ROM aliases.
        std::string folded=paths.front();
        for(char& a:folded)if(a>='A'&&a<='Z')a+=32;
        if(unique.insert(folded).second)list.push_back({&q,std::move(paths)});
    }
    if(total)*total=list.size();
    uint64_t processed=0;
    constexpr uint64_t SaveHeadroom=32ull*1024*1024;
    const auto too_full=[&](const std::string& dir,size_t staged){
        const auto free=s.available_space?s.available_space(dir):sd_space(dir);
        return free&&*free<SaveHeadroom+staged;
    };
    for(const auto& entry:list){
        if(stop)break;
        const auto dir=output_dir(s.local_dir,entry.paths.front());
        if(dir.empty()){++out.failed;if(completed)*completed=++processed;continue;}
        const auto dest=join(s.local_dir,entry.paths.front());
        auto stampQuery=*entry.query;stampQuery.rom=entry.paths.front();
        const auto marks=join(s.cache_dir,"managed");
        const auto marker=join(marks,cache_name(s,stampQuery)+".id");
        struct stat st{};
        const bool exists=lstat(dest.c_str(),&st)==0;
        Bytes bytes,original;
        bool managed=false;
        if(exists&&mode==BatchMode::All&&S_ISREG(st.st_mode)&&disk_read(dest,original)&&disk_read(marker,bytes))
            managed=cover_stamp(original)==bytes;
        if(exists&&!managed){++out.kept;if(completed)*completed=++processed;continue;}
        if(!exists&&errno!=ENOENT){++out.failed;if(completed)*completed=++processed;continue;}
        Bytes previous;if(managed)previous=cover_stamp(original);
        Bytes{}.swap(original);
        Image image;
        bool got=false,bad=false;
        for(const auto& stem:entry.paths){
            for(const auto& remote:smb_candidates(s.config,*entry.query,stem)){
                if(stop)break;
                bytes.clear();
                const auto answer=s.smb(remote,bytes,stop);
                if(stop)break;
                if(answer==Fetch::Unavailable||answer==Fetch::Denied){out.unavailable=true;break;}
                if(answer==Fetch::TooLarge){bad=true;continue;}
                if(answer!=Fetch::Found)continue;
                if(!decode(bytes,image,&stop)){bad=true;continue;}
                got=true;break;
            }
            if(got||out.unavailable||stop)break;
        }
        if(stop)break;
        if(got){
            const auto signature=cover_stamp(bytes);
            if(managed&&previous==signature)++out.kept;
            else if(managed&&(!disk_read(dest,original)||cover_stamp(original)!=previous))++out.kept;
            else if(!stop){
                if(too_full(dir,bytes.size())){out.low_space=true;break;}
                bool full=false;
                if(disk_write(dir,dest,bytes,managed,&full)){
                    ++out.saved;
                    if(ensure_folder(s.cache_dir)&&ensure_folder(marks))disk_write(marks,marker,signature);
                }else if(full||too_full(dir,bytes.size())){out.low_space=true;break;}
                else ++out.failed;
            }
        }else if(bad||out.unavailable)++out.failed;
        else ++out.missing;
        if(completed)*completed=++processed;
        if(out.unavailable)break; // no per-game retries when disconnected
    }
    out.cancelled=stop;
    return out;
}
Loader::Loader(Sources s):sources_(std::move(s)) {
    try{thread_=std::thread([this]{run();});}
    catch(...){stop_=true;} // Artwork never prevents the library from opening.
}
Loader::~Loader(){
    {std::lock_guard<std::mutex> l(mutex_);stop_=true;cancel_=true;job_.reset();}
    cv_.notify_one();if(thread_.joinable())thread_.join();
}
void Loader::configure(Sources s){
    std::lock_guard<std::mutex> l(mutex_);
    cancel_=true;if(job_){job_.reset();busy_=false;}result_.reset();sources_=std::move(s);
}
bool Loader::submit(std::string key,Query q,bool refresh){
    std::lock_guard<std::mutex> l(mutex_);
    if(stop_||!sources_.config.enabled||busy_.load()||job_||result_)return false;
    job_=Job{std::move(key),std::move(q),refresh};busy_=true;cancel_=false;cv_.notify_one();return true;
}
void Loader::suspend(){
    std::lock_guard<std::mutex> l(mutex_);
    cancel_=true;result_.reset();
    if(job_){job_.reset();busy_=false;}
}
std::optional<Result> Loader::take(){
    std::lock_guard<std::mutex> l(mutex_);
    auto r=std::move(result_);result_.reset();return r;
}
void Loader::run(){
    for(;;){
        std::unique_lock<std::mutex> l(mutex_);
        cv_.wait(l,[&]{return stop_||job_.has_value();});
        if(stop_)return;
        auto work=std::move(*job_);job_.reset();
        try {
            auto config=sources_;l.unlock();
            auto r=resolve(work,config);
            l.lock();if(!cancel_)result_=std::move(r);
        }catch(...){
            if(!l.owns_lock())l.lock();
            if(!cancel_)result_=Result{std::move(work.key),{},false};
        }
        busy_=false;
    }
}
Result Loader::resolve(const Job& job,const Sources& s) {
    Result r{job.key,{},false};
    const auto& c=s.config;
    const auto paths=stems(job.query,c);
    if(paths.empty())return r;
    const auto& platform=c.http_platform.empty()?job.query.platform:c.http_platform;
    const auto cache=s.cache_dir.empty()?std::string():join(s.cache_dir,cache_name(s,job.query));
    Bytes bytes;
    const auto now=std::chrono::steady_clock::now();
    if(job.refresh)smb_retry_=http_retry_={};
    // Locally supplied PNGs override downloads, without creating or changing files.
    for(const auto* local:{&s.local_dir,&s.legacy_local_dir})
        for(const auto& p:paths)if(!local->empty()&&disk_read(join(*local,p),bytes)&&decode(bytes,r.image,&cancel_,&r.problem))return r;
    time_t updated=0;
    const auto wall=time(nullptr);
    if(!cache.empty()&&!job.refresh&&disk_read(cache,bytes,&updated)&&wall>=updated&&wall-updated<24*3600&&decode(bytes,r.image,&cancel_,&r.problem))return r;
    auto try_reader=[&](const Reader& read,const std::vector<std::string>& names,auto& retry){
        if(!read)return false;
        if(now<retry){if(r.problem==Problem::Missing)r.problem=Problem::Unavailable;return false;}
        for(const auto& name:names){
            if(cancel_)return false;
            bytes.clear();
            const auto answer=read(name,bytes,cancel_);
            if(cancel_)return false;
            if(answer==Fetch::Unavailable){
                if(r.problem==Problem::Missing)r.problem=Problem::Unavailable;
                retry=std::chrono::steady_clock::now()+std::chrono::seconds(20);break;
            }
            if(answer==Fetch::TooLarge){r.problem=Problem::TooLarge;continue;}
            if(answer==Fetch::Denied){if(r.problem==Problem::Missing)r.problem=Problem::Denied;continue;}
            if(answer==Fetch::Found&&decode(bytes,r.image,&cancel_,&r.problem)){
                if(!cache.empty()&&!cancel_){Bytes thumb;if(write_thumbnail(r.image,thumb)&&!cancel_&&disk_write(s.cache_dir,cache,thumb))prune(s.cache_dir,cache);}
                return true;
            }
        }
        return false;
    };
    for(const auto& p:paths){
        const std::vector<std::string> http={
            c.http_base+"/"+percent(join(c.http_root,join(platform,p))),
            c.http_base+"/"+percent(join(c.http_root,p))
        };
        if(!c.http_base.empty()&&try_reader(s.http,http,http_retry_))return r;
        if(try_reader(s.smb,smb_candidates(c,job.query,p),smb_retry_))return r;
    }
    if(!cache.empty()&&!cancel_&&
       ((disk_read(cache,bytes)&&decode(bytes,r.image,&cancel_,&r.problem))||
        (disk_read(cache+".old",bytes)&&decode(bytes,r.image,&cancel_,&r.problem))))r.stale=true;
    return r;
}
}
