// SPDX-License-Identifier: GPL-2.0-or-later
#include "gallery.h"
#include "../render.h"
#include <algorithm>

namespace ns2art {
namespace {
std::string identity(const std::string& path,bool nas) {return (nas?"N:":"S:")+path;}
}
Gallery::Gallery(Sources s,std::string platform,std::string platformFolder)
    :loader_(s),enabled_(s.config.enabled),platform_(std::move(platform)),platform_folder_(std::move(platformFolder)) {}
Gallery::~Gallery(){
    loader_.suspend();
    for(auto& slot:slots_)if(slot.tex)glDeleteTextures(1,&slot.tex);
}
void Gallery::refresh(Sources s,bool force) {
    enabled_=s.config.enabled;
    loader_.configure(std::move(s));
    current_.clear();selection_.clear();
    force_until_=force?Clock::now()+std::chrono::seconds(15):Clock::time_point{};
    for(auto& slot:slots_){if(slot.tex)glDeleteTextures(1,&slot.tex);slot={};}
}
void Gallery::suspend(){
    loader_.suspend();current_.clear();selection_.clear();
}
void Gallery::frame(const std::vector<std::string>& list,int selected,int first,int count,bool nas){
    if(!enabled_||list.empty()||selected<0||selected>=int(list.size())){suspend();return;}
    const auto now=Clock::now();
    const auto key=identity(list[selected],nas);
    if(selection_!=key){
        settled_=now+std::chrono::milliseconds(125);selection_=key;
        if(!current_.empty()&&current_!=key){loader_.suspend();current_.clear();}
    }
    if(auto r=loader_.take()){
        current_.clear();
        // Keep a small, bounded LRU. A miss occupies metadata only.
        auto slot=std::find_if(slots_.begin(),slots_.end(),[&](const auto& item){return item.key==r->key;});
        if(slot==slots_.end())slot=std::min_element(slots_.begin(),slots_.end(),[](const auto& a,const auto& b){return a.use<b.use;});
        if(slot->tex)glDeleteTextures(1,&slot->tex);
        *slot={};slot->problem=r->problem;slot->key=std::move(r->key);slot->use=++serial_;
        const auto& image=r->image;
        slot->expires=now+(image.rgba.empty()||r->stale?std::chrono::minutes(1):std::chrono::minutes(30));
        if(!image.rgba.empty()){
            glGenTextures(1,&slot->tex);slot->w=image.w;slot->h=image.h;
            glBindTexture(GL_TEXTURE_2D,slot->tex);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.w,image.h,0,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());
        }
    }
    if(now<settled_||!loader_.idle())return;
    const auto submit=[&](int i){
        const auto item=identity(list[i],nas);
        for(auto& slot:slots_)if(slot.key==item&&now<slot.expires)return false;
        std::string relative=list[i];
        if(nas){
            const auto at=relative.find('/');
            if(at!=std::string::npos){
                const auto folder=relative.substr(0,at);
                if(folder==platform_||folder==platform_folder_)relative.erase(0,at+1);
            }
        }
        if(!loader_.submit(item,{platform_,std::move(relative),platform_folder_},now<force_until_))return false;
        current_=item;return true;
    };
    if(submit(selected))return;
    for(int i=first;i<first+count&&i<int(list.size());i++)if(i>=0&&i!=selected&&submit(i))return;
}
const char* Gallery::hint(const std::string& path,bool nas) const {
    if(!enabled_)return "Artwork disabled";
    const auto key=identity(path,nas);
    if(key==current_)return "Loading cover...";
    for(const auto& slot:slots_)if(slot.key==key){
        if(slot.tex)return "";
        switch(slot.problem){
          case Problem::TooLarge:return "Cover exceeds size limit";
          case Problem::Invalid:return "Cover could not be decoded";
          case Problem::Denied:return "Artwork access rejected";
          case Problem::Unavailable:return "Artwork source unavailable";
          case Problem::Missing:return "No matching cover";
        }
    }
    return "Looking for cover...";
}
bool Gallery::draw(const std::string& path,bool nas,float x,float y,float w,float h,float radius) {
    if(!enabled_)return false;
    const auto key=identity(path,nas);
    for(auto& slot:slots_)if(slot.key==key&&slot.tex){
        slot.use=++serial_;
        const auto factor=std::min(w/slot.w,h/slot.h);
        const auto iw=slot.w*factor,ih=slot.h*factor;
        gfx::image(slot.tex,x+(w-iw)*.5f,y+(h-ih)*.5f,iw,ih,std::min(radius,std::min(iw,ih)*.25f));
        return true;
    }
    return false;
}
}
