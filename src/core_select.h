// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <libretro.h>
#define NS64_CORE_APIS(X) \
 X(retro_set_environment) X(retro_set_video_refresh) X(retro_set_audio_sample) \
 X(retro_set_audio_sample_batch) X(retro_set_input_poll) X(retro_set_input_state) \
 X(retro_init) X(retro_deinit) X(retro_load_game) X(retro_unload_game) \
 X(retro_get_system_av_info) X(retro_get_memory_data) X(retro_get_memory_size) X(retro_run) \
 X(retro_cheat_set) X(retro_cheat_reset) X(retro_set_controller_port_device) \
 X(retro_serialize_size) X(retro_serialize) X(retro_unserialize)
#define NS64_FIELD(api) decltype(&::api) api;
struct CoreApi { NS64_CORE_APIS(NS64_FIELD) };
#undef NS64_FIELD
#define NS64_ALT(api) extern "C" decltype(::api) alt_##api;
NS64_CORE_APIS(NS64_ALT)
extern "C" unsigned int alt_r4300_emumode;
#undef NS64_ALT
#define NS64_PTR(api) &::api,
inline constexpr CoreApi primaryCore{NS64_CORE_APIS(NS64_PTR)};
#undef NS64_PTR
#define NS64_PTR(api) &alt_##api,
inline constexpr CoreApi parallelCore{NS64_CORE_APIS(NS64_PTR)};
#undef NS64_PTR
#undef NS64_CORE_APIS
