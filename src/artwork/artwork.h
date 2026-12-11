// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace ns2art {
using Bytes = std::vector<uint8_t>;
using Cancel = std::atomic<bool>;
constexpr size_t MaxPng = 24 * 1024 * 1024;
constexpr unsigned ThumbW = 352, ThumbH = 256;
struct Image { unsigned w=0,h=0; Bytes rgba; };
struct Query { std::string platform, rom, platform_folder; };
struct Config {
    bool enabled=true, flat=false;
    std::string host, share, directory="Artwork", http_base, http_root="covers", http_platform;
};
enum class Fetch { Found, Missing, Unavailable, TooLarge, Denied };
enum class Problem { Missing, Unavailable, TooLarge, Invalid, Denied };
using Reader = std::function<Fetch(const std::string&,Bytes&,const Cancel&)>;
struct Sources {
    Config config;
    std::string cache_dir, local_dir, legacy_local_dir, cache_scope;
    Reader smb;
    Reader http;
    std::function<std::optional<uint64_t>(const std::string&)> available_space;
};
enum class BatchMode { All, Missing };
struct BatchReport {
    uint64_t saved=0, kept=0, missing=0, failed=0;
    bool cancelled=false, unavailable=false, low_space=false;
};
Query library_query(std::string platform,std::string rom,std::string platformFolder,bool nas);
BatchReport download_smb(const Sources&,const std::vector<Query>&,BatchMode,const Cancel&,
                         std::atomic<uint64_t>* completed=nullptr,std::atomic<uint64_t>* total=nullptr);
bool safe_path(const std::string&);
std::string leaf(const std::string&);
bool parse(const std::string&,Config&);
bool decode(const Bytes&, Image&, const Cancel* = nullptr, Problem* = nullptr);
Fetch http_get(const std::string&,Bytes&,const Cancel&);
struct Result {
    std::string key;
    Image image;
    bool stale=false;
    Problem problem=Problem::Missing;
};
class Loader {
public:
    explicit Loader(Sources);
    ~Loader();
    Loader(const Loader&)=delete;
    Loader& operator=(const Loader&)=delete;
    void configure(Sources);
    bool submit(std::string key, Query, bool refresh=false);
    std::optional<Result> take();
    void suspend();
    bool idle() const { return !busy_.load(); }
private:
    struct Job { std::string key; Query query; bool refresh; };
    void run();
    Result resolve(const Job&,const Sources&);
    std::mutex mutex_;
    std::condition_variable cv_;
    Sources sources_;
    std::optional<Job> job_;
    std::optional<Result> result_;
    bool stop_=false;
    Cancel cancel_{false};
    std::atomic<bool> busy_{false};
    std::chrono::steady_clock::time_point smb_retry_{},http_retry_{};
    std::thread thread_;
};
}
