// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "artwork.h"
#include <GLES3/gl3.h>
#include <array>
namespace ns2art {
// All GPU ownership is confined to the UI thread and its current GL context.
class Gallery {
    using Clock=std::chrono::steady_clock;
    struct Slot {
        std::string key;
        GLuint tex=0;
        unsigned w=0,h=0;
        Clock::time_point expires{};
        uint64_t use=0;
        Problem problem=Problem::Missing;
    };
    Loader loader_;
    std::array<Slot,12> slots_{};
    uint64_t serial_=0;
    std::string selection_, current_;
    Clock::time_point settled_{},force_until_{};
    bool enabled_;
    const std::string platform_,platform_folder_;
public:
    Gallery(Sources sources,std::string platform,std::string platformFolder={});
    ~Gallery();
    void refresh(Sources,bool force);
    void suspend();
    void release_textures();
    bool idle() const { return loader_.idle(); }
    void frame(const std::vector<std::string>&,int selected,int first,int count,bool nas);
    const char* hint(const std::string&,bool nas) const;
    bool draw(const std::string& path,bool nas,float x,float y,float w,float h,float radius);
};
}
