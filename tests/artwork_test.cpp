// SPDX-License-Identifier: GPL-2.0-or-later
#include "artwork/artwork.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <curl/curl.h>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <utime.h>

using namespace ns2art;
namespace fs=std::filesystem;
using namespace std::chrono_literals;
static Bytes from(const fs::path& path) {
    std::ifstream f(path,std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(f),{});
}
static Result await(Loader& loader) {
    for(unsigned i=0;i<500;i++){
        if(auto r=loader.take())return std::move(*r);
        std::this_thread::sleep_for(5ms);
    }
    assert(!"artwork worker stalled");
    return {};
}
static void check(const Result& r,int red) {
    assert(r.image.w==204&&r.image.h==256&&r.image.rgba.size()==204*256*4);
    assert(r.image.rgba[0]==red&&r.image.rgba[3]==255);
}
int main(int argc,char** argv){
    assert(argc==3&&curl_global_init(CURL_GLOBAL_DEFAULT)==0);
    const fs::path root=argv[1];
    const std::string base=argv[2];
    const auto png=from(root/"reference.png"),alternate=from(root/"alternate.png");
    Config config;
    assert(parse("smb_directory=Artwork/NS2x\r\nhttp_platform=n64\n",config));
    assert(!parse("http_base=http://host:8095/a\n",config));
    assert(!parse("http_base=http://example:99999\n",config));
    assert(!parse("http_base=http://a@b\n",config));
    assert(!parse("http_base=file:///tmp/x\n",config));
    assert(!parse("smb_directory=../private\n",config));
    assert(!parse("enabled=1\nenabled=0",config));
    assert(safe_path("Region & Rev/Sample (USA).z64")&&!safe_path("a/../rom")&&!safe_path("a//rom")&&!safe_path("a\\rom"));
    Image img;
    assert(decode(png,img)&&img.rgba[0]==224);
    Problem issue=Problem::Missing;
    assert(!decode(from(root/"oversize.png"),img,nullptr,&issue)&&issue==Problem::TooLarge);
    Image adam7;
    assert(decode(from(root/"plain.png"),img)&&decode(from(root/"adam7.png"),adam7)&&img.rgba==adam7.rgba);
    assert(!decode(Bytes(png.begin(),png.begin()+40),img));
    Cancel stop{false};
    Bytes payload;
    const auto get=[&](const std::string& p){return http_get(base+p,payload,stop);};
    assert(get("/bad.png")==Fetch::Found&&!decode(payload,img));
    assert(get("/redirect.png")==Fetch::Missing&&payload.empty());
    assert(get("/missing.png")==Fetch::Missing&&payload.empty());
    assert(get("/huge.png")==Fetch::TooLarge&&payload.empty());
    assert(get("/denied.png")==Fetch::Denied&&payload.empty());
    assert(get("/large.png")==Fetch::Found&&payload.size()>9*1024*1024);
    assert(decode(payload,img)&&img.w==263&&img.h==256);
    stop=true;assert(get("/bad.png")==Fetch::Unavailable);stop=false;
    const auto make=[&]{
        Sources sources;
        sources.config.http_base=base;sources.cache_dir=(root/"cache").string();
        sources.local_dir=(root/"covers").string();sources.http=http_get;
        return sources;
    };
    const Query query{"n64","Region & Rev/Sample (USA).z64","Nintendo 64"};
    const Query other{"n64","Other/Sample (USA).v64","Nintendo 64"};
    std::atomic<int> httpCalls{0},smbCalls{0};
    {
        auto sources=make();
        sources.http=[&](auto& p,auto& out,auto& c){++httpCalls;return http_get(p,out,c);};
        sources.smb=[&](auto& path,auto& out,auto&){
            ++smbCalls;
            if(path!="Artwork/Nintendo 64/Other/Sample (USA).png")return Fetch::Missing;
            out=alternate;return Fetch::Found;
        };
        Loader loader(sources);
        assert(loader.submit("sd",query));
        check(await(loader),224);
        assert(httpCalls==1&&smbCalls==0);
        const auto count=std::distance(fs::directory_iterator(root/"cache"),fs::directory_iterator{});
        assert(count==1);
        assert(loader.submit("nas",other));
        check(await(loader),21);assert(smbCalls==2);
        assert(loader.submit("negative",{"n64","Missing.n64","Nintendo 64"}));
        assert(await(loader).image.rgba.empty());
    }
    {
        auto sources=make();
        sources.http=[&](const auto&,auto&,const auto&){++httpCalls;return Fetch::Unavailable;};
        const auto initial=httpCalls.load();
        Loader loader(sources);
        assert(loader.submit("after-restart",query));
        auto r=await(loader);check(r,224);assert(httpCalls==initial&&!r.stale);
        for(const auto& item:fs::directory_iterator(root/"cache")){
            struct utimbuf t{1,1};assert(utime(item.path().c_str(),&t)==0);
        }
        assert(loader.submit("auto-refresh",query));
        r=await(loader);check(r,224);assert(r.stale&&httpCalls==initial+1);
        sources.http=[&](const auto&,auto& data,const auto&){data=alternate;return Fetch::Found;};
        loader.configure(sources);
        assert(loader.submit("forced",query,true));
        r=await(loader);check(r,21);assert(!r.stale);
        fs::create_directories(root/"covers"/"Region & Rev");
        fs::copy_file(root/"reference.png",root/"covers"/"Region & Rev"/"Sample (USA).png");
        assert(loader.submit("local-override",query));
        check(await(loader),224);
    }
    {
        auto sources=make();sources.cache_scope="other-scope";
        std::atomic<bool> inReader{false};
        sources.http=[&](const auto&,auto&,const auto& cancel){
            inReader=true;while(!cancel)std::this_thread::sleep_for(1ms);
            return Fetch::Unavailable;
        };
        Loader loader(sources);
        assert(loader.submit("slow",other));
        for(unsigned i=0;i<1000&&!inReader;i++)std::this_thread::sleep_for(1ms);
        assert(inReader&&!loader.submit("too-many",query));
        loader.suspend();
        for(unsigned i=0;i<1000&&!loader.idle();i++)std::this_thread::sleep_for(1ms);
        assert(loader.idle()&&!loader.take());
        for(unsigned i=0;i<250;i++){
            assert(loader.submit("scrolled-away",query));
            loader.configure(sources);
            for(unsigned k=0;k<200&&!loader.idle();k++)std::this_thread::sleep_for(1ms);
            assert(loader.idle()&&!loader.take());
        }
    }
    {
        auto sources=make();
        sources.cache_dir=(root/"large-cache").string();
        Loader loader(sources);
        assert(loader.submit("large",{"n64","Large.z64","Nintendo 64"}));
        const auto deep=await(loader);
        assert(deep.image.w==263&&deep.image.h==256);
        const auto cached=*fs::directory_iterator(root/"large-cache");
        assert(cached.file_size()<512*1024);
        Image reduced;
        assert(decode(from(cached.path()),reduced)&&reduced.rgba==deep.image.rgba);
    }
    {
        auto sources=make();
        sources.local_dir=(root/"roms"/"n64"/"covers").string();
        sources.cache_dir=(root/"managed-cache").string();
        fs::create_directories(root/"roms"/"n64"/"covers");
        fs::create_directories(root/"roms"/"n64"/"outside");
        fs::create_directory_symlink(root/"roms"/"n64"/"outside",root/"roms"/"n64"/"covers"/"Link");
        const auto dest=root/"roms"/"n64"/"covers";
        fs::copy_file(root/"reference.png",dest/"Manual.png");
        Cancel stopNow{false};
        std::atomic<uint64_t> done{0},total{0};
        unsigned reads=0;
        bool revision=false;
        sources.smb=[&](const auto& path,auto& out,const auto&) {
            ++reads;
            if(path=="Artwork/n64/Region/Shared.png"){out=revision?alternate:png;return Fetch::Found;}
            if(path=="Artwork/n64/Broken.png"){out={1,2,3};return Fetch::Found;}
            return Fetch::Missing;
        };
        sources.http=[](const auto&,auto&,const auto&){assert(!"bulk must use SMB only");return Fetch::Unavailable;};
        const auto task=[](auto file,bool nas=false){return library_query("n64",file,"Nintendo 64",nas);};
        const std::vector<Query> batch={task("Region/Shared.z64"),task("Nintendo 64/Region/Shared.v64",true),
            task("Manual.z64"),task("NoCover.z64"),task("Broken.z64"),task("Link/Unsafe.z64")};
        auto report=download_smb(sources,batch,BatchMode::Missing,stopNow,&done,&total);
        assert(report.saved==1&&report.kept==1&&report.missing==1&&report.failed==2&&done==5&&total==5);
        assert(from(dest/"Region"/"Shared.png")==png&&from(dest/"Manual.png")==png);
        assert(fs::is_empty(root/"roms"/"n64"/"outside"));
        assert(!fs::exists(dest/"Broken.png")&&!fs::exists(dest/"NoCover.png"));
        const unsigned prior=reads;revision=true;
        const std::vector<Query> one={batch.front()};
        report=download_smb(sources,one,BatchMode::Missing,stopNow);
        assert(report.kept==1&&report.saved==0&&reads==prior&&from(dest/"Region"/"Shared.png")==png);
        report=download_smb(sources,one,BatchMode::All,stopNow);
        assert(report.saved==1&&from(dest/"Region"/"Shared.png")==alternate);
        fs::copy_file(root/"reference.png",dest/"Region"/"Shared.png",fs::copy_options::overwrite_existing);
        report=download_smb(sources,one,BatchMode::All,stopNow);
        assert(report.kept==1&&from(dest/"Region"/"Shared.png")==png); // manually edited PNG
        sources.smb=[&](auto&,auto&,const auto&){stopNow=true;return Fetch::Unavailable;};
        report=download_smb(sources,{task("Cancelled.z64")},BatchMode::Missing,stopNow);
        assert(report.cancelled&&!fs::exists(dest/"Cancelled.png"));
        stopNow=false;
        sources.smb=[](auto&,auto&,const auto&){return Fetch::Unavailable;};
        report=download_smb(sources,{task("Unavailable.z64"),task("Untried.z64")},BatchMode::Missing,stopNow,&done,&total);
        assert(report.unavailable&&report.failed==1&&done==1&&total==2);
        // The downloaded file is found by normal on-demand loading even
        // without any active artwork transport or pre-existing app cache.
        sources.smb={};sources.http={};
        Loader loader(sources);
        assert(loader.submit("offline",one.front()));
        check(await(loader),224);
    }
    puts("PASS: SMB-only batch to user SD, exact originals, offline reuse, deduplication, protected edits, refresh and cancellation");
    {
        auto sources=make();
        sources.local_dir=(root/"limited-space").string();
        sources.cache_dir=(root/"limited-marks").string();
        sources.smb=[&](auto&,auto& out,const auto&){out=png;return Fetch::Found;};
        constexpr uint64_t headroom=32ull*1024*1024;
        unsigned probes=0;
        sources.available_space=[&](const std::string&) -> std::optional<uint64_t> {
            // Enough for the first cover, one byte too little for the next staging file.
            return headroom+png.size()-(probes++!=0);
        };
        std::atomic<uint64_t> done{0},total{0};
        const std::vector<Query> batch={{"n64","First.z64","Nintendo 64"},{"n64","Second.z64","Nintendo 64"}};
        auto report=download_smb(sources,batch,BatchMode::Missing,stop,&done,&total);
        assert(report.saved==1&&report.low_space&&report.failed==0&&done==1&&total==2);
        assert(from(root/"limited-space"/"First.png")==png&&!fs::exists(root/"limited-space"/"Second.png"));
        assert(std::distance(fs::directory_iterator(root/"limited-space"),fs::directory_iterator{})==1);
        sources.available_space=[](const std::string&) -> std::optional<uint64_t> {return 1024ull*1024*1024;};
        report=download_smb(sources,batch,BatchMode::Missing,stop,&done,&total);
        assert(!report.low_space&&report.saved==1&&report.kept==1&&done==2&&total==2);
        assert(from(root/"limited-space"/"Second.png")==png);
        puts("PASS: staged-size and save-space guard stops safely and Missing resumes without rewriting");
    }
    if(std::getenv("ARTWORK_LARGE_BATCH")){
        assert(get("/large.png")==Fetch::Found);
        const uint64_t bytes=payload.size(), oldLimit=512ull*1024*1024;
        const unsigned count=oldLimit/bytes+2;
        auto sources=make();
        sources.local_dir=(root/"large-batch").string();
        sources.cache_dir=(root/"large-batch-marks").string();
        sources.smb=[&](auto&,auto& out,const auto&){out=payload;return Fetch::Found;};
        std::vector<Query> batch;
        for(unsigned i=0;i<count;i++)batch.push_back({"n64","Cover"+std::to_string(i)+".z64","Nintendo 64"});
        const auto report=download_smb(sources,batch,BatchMode::Missing,stop);
        assert(report.saved==count&&!report.low_space&&!report.failed);
        uint64_t actual=0;
        for(const auto& item:fs::directory_iterator(root/"large-batch"))actual+=item.file_size();
        assert(actual==bytes*count&&actual>oldLimit);
        fs::remove_all(root/"large-batch");
        printf("PASS: single batch saved %u original PNGs (%llu bytes), over the former 512 MiB cap\n",count,(unsigned long long)actual);
    }
    curl_global_cleanup();
    puts("PASS: large 9+ MiB HTTP PNG, Adam7 equivalence, compact thumbnail and errors; PNG limits, encoded HTTP, blocked redirects, nested SMB fallback, cache restart/TTL/offline refresh, local priority, and worker cancellation");
}
