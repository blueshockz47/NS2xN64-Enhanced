#!/usr/bin/env python3
"""Exercise the actual patched decisions with small host GPU/API stand-ins."""
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(sys.argv[1])
drawer = (root / "GLideN64/src/Graphics/OpenGLContext/opengl_UnbufferedDrawer.cpp").read_text()
start = drawer.index("const bool usesTexCoord0")
r = drawer[start:drawer.index(" {", drawer.index("if (_params.texrect && usesTexCoord0)", start))]
glsm = (root / "libretro-common/glsm/glsm.c").read_text()
gstart = glsm.index("static inline bool glsm_uniform_cacheable")
end = glsm.index("#define GLSM_UNIFORM_CACHE", gstart)
jit = (root / "mupen64plus-core/src/device/r4300/new_dynarec/new_dynarec.c").read_text()
start = jit.index("static bool sw2_n64_reserved")
endj = jit.index("\n#endif", start)
text = r"""
#include <cassert>
#include <cstring>
#include <cstdio>
struct Combiner {bool a,b; bool usesTile(int i){return i?b:a;}};
bool bind_texcoord(bool a,bool b,bool inaccurate,bool texrect){
 struct {struct {unsigned enableInaccurateTextureCoordinates;} generalEmulation;} config{{unsigned(inaccurate)}};
 Combiner c{a,b};
 struct {bool texrect; Combiner* combiner;} _params{texrect,&c};
""" + r + r""" return true;
 return false;
}
using GLint=int;
#define MAX_UNIFORMS 1024
struct {unsigned program;} gl_state;
""" + glsm[gstart:end] + r"""
struct Jit {};
struct KaihenJitRange{size_t offset,size;};
Jit sw2_n64_jit;
bool sw2_n64_jit_ready;
unsigned sw2_lazy_n;
unsigned allocations, closes, publishes;
int createResult,publishResult;
bool sameView;
char rw[64],rx[64];
int jitCreate(Jit*, size_t size){assert(size==32*1024*1024);allocations++;return createResult;}
void* jitGetRwAddr(Jit*){return rw;}
void* jitGetRxAddr(Jit*){return sameView?rw:rx;}
int kaihenJitPublishRanges(Jit*,KaihenJitRange* range,size_t n){
 assert(n==1&&range->offset==0&&range->size==64&&rw[0]==0);publishes++;return publishResult;
}
void jitClose(Jit*){closes++;}
#define TARGET_SIZE_2 25
#define R_FAILED(x) ((x)!=0)
""" + jit[start:endj] + r"""
int main(){
 assert(bind_texcoord(false,true,false,true)); // Tile 1-only accurate texrect.
 assert(!bind_texcoord(false,true,true,true));
 assert(bind_texcoord(true,false,true,true));
 assert(!bind_texcoord(true,true,false,false));
 assert(!bind_texcoord(false,false,false,true));
 gl_state.program=MAX_UNIFORMS-1;
 assert(glsm_uniform_cacheable(0)&&glsm_uniform_cacheable(MAX_UNIFORMS-1));
 assert(!glsm_uniform_cacheable(-1)&&!glsm_uniform_cacheable(MAX_UNIFORMS));
 gl_state.program=MAX_UNIFORMS;assert(!glsm_uniform_cacheable(0));
 createResult=1;assert(!ns64_prepare_jit()&&closes==0&&publishes==0);
 createResult=0;sameView=true;assert(!ns64_prepare_jit()&&closes==1&&publishes==0);
 sameView=false;publishResult=1;assert(!ns64_prepare_jit()&&closes==2&&publishes==1);
 publishResult=0;assert(ns64_prepare_jit()&&ns64_prepare_jit()&&allocations==4&&publishes==2);
 sw2_lazy_n=4;sw2_n64_jit_ready=true;ns64_release_jit();ns64_release_jit();
 assert(closes==3&&!sw2_lazy_n&&!sw2_n64_jit_ready);
 puts("GLideN64 textured rectangles, safe uniform bounds, and JIT reserve/fallback/cleanup PASS");
}
"""
with tempfile.TemporaryDirectory() as d:
    p = Path(d)
    (p / "policy.cpp").write_text(text)
    subprocess.run(["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", str(p / "policy.cpp"), "-o", str(p / "policy")], check=True)
    subprocess.run([str(p / "policy")], check=True)
