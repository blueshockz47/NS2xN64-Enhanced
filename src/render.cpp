// SPDX-License-Identifier: GPL-2.0-or-later
#include "render.h"
#include "theme.h"
#include <EGL/egl.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <chrono>
#include <algorithm>
#include <array>
#include <vector>
#include <map>
#include <cstdio>
#ifdef __SWITCH__
#include <switch.h>
#endif
namespace gfx {
static EGLDisplay d=EGL_NO_DISPLAY;
static EGLSurface surface=EGL_NO_SURFACE;
static EGLContext ctx=EGL_NO_CONTEXT;
static GLuint prog=0,vao=0,color=0,fbo=0,depth=0,fontTex=0;
static FT_Library ft=nullptr;static FT_Face face=nullptr,strong=nullptr;
static GLint locRect,locUv,locTint,locRad,locMode;
static int fbw=1280,fbh=720;static unsigned gw=0,gh=0;static bool invert=false;
struct Glyph {int x,y,w,h,top,left,advance;};
static std::map<unsigned,Glyph> glyphs;
static int gx=1,gy=1,row=0;
static constexpr int ATLAS=2048;
static ns64::Display displayMode=ns64::Display::Original;
static bool fullViewport=false,wavesMove=true;
static GLint locWave=-1,locTheme=-1;
static unsigned themeIndex=0;
void theme(unsigned index){themeIndex=index<ns64::themes.size()?index:0;}
static const auto waveStart=std::chrono::steady_clock::now();
#ifdef NS64_HOST
static float previewPhase=-1.f;
void preview_phase(float phase){previewPhase=phase;}
#endif
void motion(bool enabled){wavesMove=enabled;}
static ns64::Surface gameSize{0,0};
static GLuint shader(GLenum type,const char* code){
 GLuint s=glCreateShader(type);glShaderSource(s,1,&code,nullptr);glCompileShader(s);
 GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
 if(!ok){char log[512];glGetShaderInfoLog(s,sizeof log,nullptr,log);fprintf(stderr,"%s\n",log);glDeleteShader(s);return 0;}
 return s;
}
static void tex(GLuint id,GLenum filter){
 glBindTexture(GL_TEXTURE_2D,id);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filter);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filter);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}
bool init(const char* file,int testWidth,int testHeight){
 const EGLint attr[]={EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,
#ifndef __SWITCH__
 EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,
#endif
 EGL_NONE};
 const EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
 EGLConfig cfg;EGLint n=0;
 d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
 if(d==EGL_NO_DISPLAY||!eglInitialize(d,nullptr,nullptr)||!eglBindAPI(EGL_OPENGL_ES_API)||!eglChooseConfig(d,attr,&cfg,1,&n)||!n)return false;
#ifdef __SWITCH__
 (void)testWidth;(void)testHeight;surface=eglCreateWindowSurface(d,cfg,nwindowGetDefault(),nullptr);
#else
 const EGLint ps[]={EGL_WIDTH,testWidth,EGL_HEIGHT,testHeight,EGL_NONE};surface=eglCreatePbufferSurface(d,cfg,ps);
#endif
 ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,ca);
 if(surface==EGL_NO_SURFACE||ctx==EGL_NO_CONTEXT||!eglMakeCurrent(d,surface,surface,ctx))return false;
 eglSwapInterval(d,0);
 const char* vs=R"(#version 300 es
 uniform vec4 rect, uvrect;
 out vec2 uv;out vec2 local;
 void main(){vec2 v=vec2(float(gl_VertexID&1),float((gl_VertexID>>1)&1));
 vec2 p=rect.xy+v*rect.zw;
 gl_Position=vec4(p.x/640.-1.,1.-p.y/360.,0.,1.);uv=uvrect.xy+v*uvrect.zw;local=v;})";
 const char* fs=R"(#version 300 es
 precision highp float;in vec2 uv;in vec2 local;out vec4 outColor;
 uniform sampler2D tex0;uniform vec4 rect, tint;
 uniform float rad, wavePhase;uniform int mode, themeIndex;
 void main(){
 if(mode==1){outColor=vec4(tint.rgb,tint.a*texture(tex0,uv).r);return;}
 if(mode==2){outColor=vec4(texture(tex0,uv).rgb,1.);return;}
 if(mode==3){
    float violet=exp(-3.3*length((local-vec2(.78,.12))*vec2(1.05,1.6)));
    float teal=exp(-4.3*length((local-vec2(.13,.25))*vec2(.9,1.3)));
    float x=local.x,waves=0.;
    for(int i=0;i<3;i++){
      float t=float(i);
      float y=.708+.063*sin(5.2*x+t*.38+wavePhase)+.009*sin(2.0*x+wavePhase*2.+t)+.019*t;
      waves+=exp(-abs(local.y-y)*340.)*smoothstep(.0,.30,x)*(1.-.6*x);
    }
    vec3 classic=vec3(.029,.025,.073)+vec3(.18,.086,.30)*violet+vec3(.013,.062,.088)*teal+vec3(.050,.039,.096)*waves;
    vec3 accent=themeIndex==1?vec3(.08,.51,.91):themeIndex==2?vec3(.06,.68,.38):vec3(.90,.47,.06);
    outColor=vec4(themeIndex==0?classic:vec3(.020,.025,.033)+accent*(.30*violet+.105*teal+.101*waves),1.);
    return;
 }
 if(rad==0.&&rect.z>1200.&&rect.w>700.){outColor=tint;return;}
 vec2 halfSize=rect.zw*.5;vec2 q=abs((local-.5)*rect.zw)-(halfSize-vec2(rad));
 float dist=length(max(q,0.))+min(max(q.x,q.y),0.)-rad;
 if(mode==4){vec4 px=texture(tex0,uv);outColor=vec4(px.rgb,px.a*(1.-smoothstep(-.5,.65,dist)));return;}
 float edge=1.-smoothstep(-2.,-.3,dist);
 outColor=vec4(tint.rgb+vec3(.073,.065,.114)*(1.-local.y)+vec3(.13,.12,.19)*edge,tint.a*(1.-smoothstep(-.5,.65,dist)));})";
 GLuint v=shader(GL_VERTEX_SHADER,vs),f=shader(GL_FRAGMENT_SHADER,fs);
 if(!v||!f)return false;prog=glCreateProgram();glAttachShader(prog,v);glAttachShader(prog,f);glLinkProgram(prog);
 glDeleteShader(v);glDeleteShader(f);GLint ok=0;glGetProgramiv(prog,GL_LINK_STATUS,&ok);if(!ok)return false;
 locRect=glGetUniformLocation(prog,"rect");locUv=glGetUniformLocation(prog,"uvrect");
 locTint=glGetUniformLocation(prog,"tint");locRad=glGetUniformLocation(prog,"rad");locMode=glGetUniformLocation(prog,"mode");locWave=glGetUniformLocation(prog,"wavePhase");locTheme=glGetUniformLocation(prog,"themeIndex");
 glGenVertexArrays(1,&vao);glGenTextures(1,&fontTex);tex(fontTex,GL_LINEAR);
 const std::vector<uint8_t> blank(ATLAS*ATLAS);
 glTexImage2D(GL_TEXTURE_2D,0,GL_R8,ATLAS,ATLAS,0,GL_RED,GL_UNSIGNED_BYTE,blank.data());
 glGenTextures(1,&color);glGenRenderbuffers(1,&depth);glGenFramebuffers(1,&fbo);
 if(FT_Init_FreeType(&ft)||FT_New_Face(ft,file,0,&face))return false;
 std::string heavier(file);
 const auto tail=heavier.rfind("Regular.ttf");
 if(tail!=std::string::npos){
   heavier.replace(tail,11,"Semibold.ttf");
   if(FT_New_Face(ft,heavier.c_str(),0,&strong))strong=nullptr;
 }
 return configure_game(ns64::Display::Original);
}
bool configure_game(ns64::Display mode,bool forceFullscreen){
 fullViewport=forceFullscreen;
 const auto dim=ns64::game_surface(mode);
 if(gameSize.w==dim.w&&gameSize.h==dim.h){displayMode=mode;return true;}
 // Drain pre-existing GL errors so we can detect a failure to allocate
 // the new bounded game surface instead of silently using the old one.
 for(int i=0;i<16&&glGetError()!=GL_NO_ERROR;i++){}
 glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);tex(color,GL_LINEAR);
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,dim.w,dim.h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
 glBindRenderbuffer(GL_RENDERBUFFER,depth);
 glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8,dim.w,dim.h);
 glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_RENDERBUFFER,depth);
 const bool ok=glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE&&glGetError()==GL_NO_ERROR;
 if(ok){gameSize=dim;displayMode=mode;gw=gh=0;glViewport(0,0,dim.w,dim.h);glDisable(GL_SCISSOR_TEST);
     glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);}
 else gameSize={0,0};
 glBindFramebuffer(GL_FRAMEBUFFER,0);return ok;
}

static void rect(float x,float y,float w,float h,float r,unsigned c,int mode,GLuint texture=0,float u=0,float v=0,float du=1,float dv=1){
 glUniform4f(locRect,x,y,w,h);glUniform4f(locUv,u,v,du,dv);
 if(mode<2){
   c=ns64::tint(c,themeIndex);
   glUniform4f(locTint,(c>>24)/255.f,((c>>16)&255)/255.f,((c>>8)&255)/255.f,(c&255)/255.f);

 }
 if(mode==0||mode==4)glUniform1f(locRad,r);
 glUniform1i(locMode,mode);
 if(texture)glBindTexture(GL_TEXTURE_2D,texture);
 glDrawArrays(GL_TRIANGLE_STRIP,0,4);
}
void begin(bool backdrop,bool blendUi){
 eglQuerySurface(d,surface,EGL_WIDTH,&fbw);eglQuerySurface(d,surface,EGL_HEIGHT,&fbh);
 glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,fbw,fbh);
 glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glDisable(GL_STENCIL_TEST);
 glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
 glActiveTexture(GL_TEXTURE0);glBindSampler(0,0);
 if(blendUi){
   glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
   glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
   glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
 }else glDisable(GL_BLEND);
 glUseProgram(prog);glBindVertexArray(vao);if(backdrop){
   float phase=wavesMove?std::fmod(std::chrono::duration<float>(std::chrono::steady_clock::now()-waveStart).count()*.63f,6.2831853f):0.f;
#ifdef NS64_HOST
   if(previewPhase>=0.f&&wavesMove)phase=previewPhase;
#endif
   glUniform1f(locWave,phase);glUniform1i(locTheme,int(themeIndex));
   rect(0,0,1280,720,0,0,3);
 }
}
void present(){eglSwapBuffers(d,surface);}
void panel(float x,float y,float w,float h,float r,unsigned c,bool active){
 if(active)rect(x-2,y-2,w+4,h+4,r+2,0x8963e9f8,0);
 rect(x,y,w,h,r,c,0);
}
static Glyph glyph(unsigned cp,int size,bool heavy){
 const unsigned key=(static_cast<unsigned>(size)<<21)|cp|(heavy?1u<<30:0);
 FT_Face font=heavy&&strong?strong:face;
 auto i=glyphs.find(key);if(i!=glyphs.end())return i->second;
 FT_Set_Pixel_Sizes(font,0,size);
 if(FT_Load_Char(font,cp,FT_LOAD_RENDER|FT_LOAD_TARGET_NORMAL))return {};
 auto g=font->glyph;const int w=g->bitmap.width,h=g->bitmap.rows;
 if(gx+w+1>=ATLAS){gx=1;gy+=row+1;row=0;}
 if(gy+h+1>=ATLAS){gx=gy=1;row=0;glyphs.clear();}
 if(w&&h){
   std::vector<uint8_t> linear(size_t(w)*h);
   for(int y=0;y<h;y++)std::copy_n(g->bitmap.buffer+y*g->bitmap.pitch,w,linear.data()+size_t(y)*w);
   glBindTexture(GL_TEXTURE_2D,fontTex);glTexSubImage2D(GL_TEXTURE_2D,0,gx,gy,w,h,GL_RED,GL_UNSIGNED_BYTE,linear.data());
 }
 Glyph value{gx,gy,w,h,g->bitmap_top,g->bitmap_left,int(g->advance.x>>6)};
 gx+=w+1;row=std::max(row,h);glyphs.emplace(key,value);return value;
}
float key_width(int size,const std::string& ascii){
 const float sy=std::max(1,fbh)/720.f;
 const auto ppem=ns64::pixel_size(size,fbh);
 float width=0;
 for(unsigned char c:ascii)width+=glyph(c,ppem,size>=20).advance/sy;
 return width;
}
void text(float x,float y,int size,unsigned c,const std::string& str,float max){
 const float sx=std::max(1,fbw)/1280.f,sy=std::max(1,fbh)/720.f;
 const auto ppem=ns64::pixel_size(size,fbh);
 const float end=x+max,baseline=ns64::snap(y,sy)+ppem/sy;
 x=ns64::snap(x,sx);
 // Decode UTF-8 but reject invalid continuation bytes and surrogate codepoints.
 for(size_t i=0;i<str.size();){
   unsigned cp=uint8_t(str[i++]);int n=0;unsigned low=0;
   if(cp>=0xf0&&cp<=0xf4){cp&=7;n=3;low=0x10000;}
   else if(cp>=0xe0&&cp<=0xef){cp&=15;n=2;low=0x800;}
   else if(cp>=0xc2&&cp<=0xdf){cp&=31;n=1;low=0x80;}
   else if(cp>127)cp='?';
   while(n--){if(i>=str.size()||(uint8_t(str[i])&192)!=128){cp='?';break;}cp=(cp<<6)|(uint8_t(str[i++])&63);}
   if(cp<low||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))cp='?';
   const Glyph g=glyph(cp,ppem,size>=20);
   if(x+std::max(g.advance,g.left+g.w)/sy>end)break;
   if(g.w&&g.h)rect(ns64::snap(x+g.left/sy,sx),baseline-g.top/sy,
       g.w/sy,g.h/sy,0,c,1,fontTex,float(g.x)/ATLAS,float(g.y)/ATLAS,float(g.w)/ATLAS,float(g.h)/ATLAS);
   x+=g.advance/sy;
 }
}
GLuint target(){return fbo;}
void game(unsigned w,unsigned h,bool flip){gw=std::min(w,gameSize.w);gh=std::min(h,gameSize.h);invert=flip;}
void image(GLuint id,float x,float y,float w,float h,float r){
 if(id&&w>0.f&&h>0.f)rect(x,y,w,h,r,0xffffffff,4,id);
}
void draw_game(){
 const auto v=ns64::viewport(fullViewport?ns64::Display::Full2x:displayMode,gw,gh);
 if(v.w<1280||v.h<720){glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);}
 if(!gw||!gh)return;
 rect(v.x,v.y,v.w,v.h,0,0xffffffff,2,color,0,invert?float(gh)/gameSize.h:0,
      float(gw)/gameSize.w,(invert?-float(gh):float(gh))/gameSize.h);
}
void end(){
 if(strong)FT_Done_Face(strong);if(face)FT_Done_Face(face);if(ft)FT_Done_FreeType(ft);
 if(d!=EGL_NO_DISPLAY){eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
 if(ctx!=EGL_NO_CONTEXT)eglDestroyContext(d,ctx);if(surface!=EGL_NO_SURFACE)eglDestroySurface(d,surface);eglTerminate(d);}
}
#ifdef NS64_HOST
bool capture(const char* path){
 std::vector<uint8_t> rgba(size_t(fbw)*fbh*4);
 glReadPixels(0,0,fbw,fbh,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
 FILE* f=fopen(path,"wb");if(!f)return false;
 fprintf(f,"P6\n%d %d\n255\n",fbw,fbh);
 for(int y=fbh-1;y>=0;y--)for(int x=0;x<fbw;x++)fwrite(rgba.data()+(y*fbw+x)*4,1,3,f);
 return fclose(f)==0;
}
#endif
}
