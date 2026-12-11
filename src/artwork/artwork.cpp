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
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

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
        if(size<=64u*1024*1024&&count<=512)break;
        if(item.path!=keep&&unlink(item.path.c_str())==0){size-=item.bytes;--count;}
    }
}
static void disk_write(const std::string& dir,const std::string& path,const Bytes& bytes){
    if(dir.empty())return;
    if(mkdir(dir.c_str(),0777)!=0&&errno!=EEXIST)return;
    struct stat st{};if(lstat(dir.c_str(),&st)!=0||!S_ISDIR(st.st_mode))return;
    auto tmp=join(dir,".artwork-part-XXXXXX");
    const auto fd=mkstemp(tmp.data());if(fd<0)return;
    size_t pos=0;
    while(pos<bytes.size()){
        const auto n=write(fd,bytes.data()+pos,bytes.size()-pos);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)break;
        pos+=size_t(n);
    }
    const bool ready=pos==bytes.size()&&fsync(fd)==0;
    const bool closed=close(fd)==0;
    const auto backup=path+".old";
    if(ready&&closed){
      if(rename(tmp.c_str(),path.c_str())==0)unlink(backup.c_str());
      else if(lstat(path.c_str(),&st)==0&&S_ISREG(st.st_mode)){
        // libnx/FAT can refuse replacement. Cache is disposable, but a failed
        // refresh must not replace an older valid image with a partial write.
        unlink(backup.c_str());
        if(rename(path.c_str(),backup.c_str())==0){
            if(rename(tmp.c_str(),path.c_str())!=0)rename(backup.c_str(),path.c_str());
            else unlink(backup.c_str());
        }
      }
    }
    unlink(tmp.c_str());prune(dir,path);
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
    if(!safe_path(job.query.rom)||!safe_path(job.query.platform)||job.query.platform.find('/')!=std::string::npos)return r;
    auto stem=job.query.rom;
    const auto dot=stem.rfind('.');
    if(dot==std::string::npos||leaf(stem).front()=='.'||dot<stem.size()-leaf(stem).size())return r;
    stem.resize(dot);stem+=".png";
    if(!safe_path(stem))return r;
    const auto& c=s.config;
    const auto& platform=c.http_platform.empty()?job.query.platform:c.http_platform;
    const auto cache=s.cache_dir.empty()?std::string():join(s.cache_dir,cache_name(s,job.query));
    Bytes bytes;
    const auto now=std::chrono::steady_clock::now();
    if(job.refresh)smb_retry_=http_retry_={};
    std::vector<std::string> paths={stem};
    if(c.flat&&stem!=leaf(stem))paths.push_back(leaf(stem));
    // Locally supplied PNGs override downloads, without creating or changing files.
    for(const auto& p:paths)if(!s.local_dir.empty()&&disk_read(join(s.local_dir,p),bytes)&&decode(bytes,r.image,&cancel_,&r.problem))return r;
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
                if(!cache.empty()&&!cancel_){Bytes thumb;if(write_thumbnail(r.image,thumb))disk_write(s.cache_dir,cache,thumb);}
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
        std::vector<std::string> smb{join(c.directory,join(job.query.platform,p))};
        const auto& folder=job.query.platform_folder;
        if(!folder.empty()&&folder!=job.query.platform&&safe_path(folder)&&folder.find('/')==std::string::npos)
            smb.push_back(join(c.directory,join(folder,p)));
        smb.push_back(join(c.directory,p));
        if(try_reader(s.smb,smb,smb_retry_))return r;
    }
    if(!cache.empty()&&!cancel_&&
       ((disk_read(cache,bytes)&&decode(bytes,r.image,&cancel_,&r.problem))||
        (disk_read(cache+".old",bytes)&&decode(bytes,r.image,&cancel_,&r.problem))))r.stale=true;
    return r;
}
}
