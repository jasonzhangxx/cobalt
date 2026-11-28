// Copyright 2026 The Cobalt Authors. All Rights Reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

// Generated from media_store.widl. The raw ABI of the interface `media_store`
// (Part III): the raw function of each import and export, and the wire struct
// of each indirect struct. Do not edit.
//
// To change this file, change the IDL file and run
// cobalt/wasm/tools/regen.py.

#ifndef COBALT_WASM_GEN_HOST_MEDIA_STORE_RAW_H_
#define COBALT_WASM_GEN_HOST_MEDIA_STORE_RAW_H_

#include <stddef.h>
#include <stdint.h>

#include "cobalt/wasm/gen/host/media_store_host.h"
#include "cobalt/wasm/host/core/wasm_env.h"
#include "cobalt/wasm/host/core/wire.h"

namespace cobalt::wasm {

namespace wire {

struct CobaltMediaStoreSampleSideData {
  CobaltMediaStoreSampleSideDataType side_data_type;
  Pair data;
};
static_assert(sizeof(CobaltMediaStoreSampleSideData) == 12 &&
              alignof(CobaltMediaStoreSampleSideData) == 4);
static_assert(offsetof(CobaltMediaStoreSampleSideData, side_data_type) == 0);
static_assert(offsetof(CobaltMediaStoreSampleSideData, data) == 4);

struct CobaltMediaStoreAudioSample {
  Pair buffer;
  alignas(8) int64_t timestamp;
  alignas(8) int64_t discarded_duration_from_front;
  alignas(8) int64_t discarded_duration_from_back;
  Pair drm_info;
};
static_assert(sizeof(CobaltMediaStoreAudioSample) == 40 &&
              alignof(CobaltMediaStoreAudioSample) == 8);
static_assert(offsetof(CobaltMediaStoreAudioSample, buffer) == 0);
static_assert(offsetof(CobaltMediaStoreAudioSample, timestamp) == 8);
static_assert(offsetof(CobaltMediaStoreAudioSample,
                       discarded_duration_from_front) == 16);
static_assert(offsetof(CobaltMediaStoreAudioSample,
                       discarded_duration_from_back) == 24);
static_assert(offsetof(CobaltMediaStoreAudioSample, drm_info) == 32);

struct CobaltMediaStoreVideoSample {
  Pair buffer;
  alignas(8) int64_t timestamp;
  bool is_key_frame;
  Pair side_data;
  Pair drm_info;
};
static_assert(sizeof(CobaltMediaStoreVideoSample) == 40 &&
              alignof(CobaltMediaStoreVideoSample) == 8);
static_assert(offsetof(CobaltMediaStoreVideoSample, buffer) == 0);
static_assert(offsetof(CobaltMediaStoreVideoSample, timestamp) == 8);
static_assert(offsetof(CobaltMediaStoreVideoSample, is_key_frame) == 16);
static_assert(offsetof(CobaltMediaStoreVideoSample, side_data) == 20);
static_assert(offsetof(CobaltMediaStoreVideoSample, drm_info) == 28);

}  // namespace wire

namespace raw {

// Imports: the glue defines these.
uint32_t cobalt_media_store_create(WasmEnv& env, uint32_t max_size);
void cobalt_media_store_destroy(WasmEnv& env, uint32_t media_store);
uint32_t cobalt_media_store_add_audio_samples(WasmEnv& env,
                                              uint32_t media_store,
                                              uint32_t samples,
                                              uint32_t samples_count,
                                              uint32_t ids,
                                              uint32_t ids_count);
uint32_t cobalt_media_store_add_video_samples(WasmEnv& env,
                                              uint32_t media_store,
                                              uint32_t samples,
                                              uint32_t samples_count,
                                              uint32_t ids,
                                              uint32_t ids_count);
void cobalt_media_store_remove_samples(WasmEnv& env,
                                       uint32_t media_store,
                                       uint32_t samples,
                                       uint32_t samples_count);
uint32_t cobalt_media_store_get_bytes_in_use(WasmEnv& env,
                                             uint32_t media_store);

}  // namespace raw
}  // namespace cobalt::wasm

#endif  // COBALT_WASM_GEN_HOST_MEDIA_STORE_RAW_H_
