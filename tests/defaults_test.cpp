#include "defaults.h"
#include <cassert>
#include <string_view>
using namespace std::literals;
int main(){
 assert(ns64::coreOption("mupen64plus-cpucore")=="cached_interpreter"sv);
 assert(ns64::coreOption("mupen64plus-EnableNativeResFactor")=="1"sv);
 assert(ns64::coreOption("mupen64plus-43screensize")=="640x480"sv);
 assert(ns64::coreOption("mupen64plus-EnableFBEmulation")=="True"sv);
 assert(ns64::coreOption("mupen64plus-MultiSampling")=="0"sv);
 assert(ns64::coreOption("mupen64plus-FXAA")=="0"sv);
 assert(ns64::coreOption("mupen64plus-cpucore",ns64::Display::Original,true)=="dynamic_recompiler"sv);
 assert(ns64::coreOption("mupen64plus-EnableNativeResTexrects",ns64::Display::Full2x,false,true)=="Optimized"sv);
 assert(ns64::coreOption("mupen64plus-EnableTexCoordBounds",ns64::Display::Performance,false,true)=="True"sv);
 assert(ns64::coreOption("mupen64plus-EnableCopyColorToRDRAM",ns64::Display::Original,false,true)=="Async"sv);
 assert(ns64::coreOption("mupen64plus-EnableNativeResTexrects")=="Disabled"sv);
 assert(ns64::coreOption("mupen64plus-EnableCopyColorToRDRAM")=="Off"sv);
 assert(!ns64::coreOption("unrelated-43screensize"));
 static_assert(ns64::audioPrime*ns64::audioBlock==3072);
 static_assert(ns64::audioBuffers*ns64::audioBlock==4096);
}
