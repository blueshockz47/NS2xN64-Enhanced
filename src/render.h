// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <GLES3/gl3.h>
#include <string>
#include "display.h"
namespace gfx {
bool init(const char* font,int testWidth=1280,int testHeight=720); void end();
void begin(bool backdrop=true,bool blendUi=true); void present();
void panel(float x,float y,float w,float h,float radius,unsigned color,bool selected=false);
void image(GLuint,float x,float y,float w,float h,float radius);
void text(float x,float y,int size,unsigned color,const std::string&,float maxWidth=1000);
float key_width(int size,const std::string& ascii);
bool configure_game(ns64::Display mode,bool forceFullscreen=false);
void motion(bool enabled);
void theme(unsigned index);
#ifdef NS64_HOST
void preview_phase(float phase);
#endif
GLuint target(); void game(unsigned w,unsigned h,bool flip);
void draw_game();
#ifdef NS64_HOST
bool capture(const char*);
#endif
}
