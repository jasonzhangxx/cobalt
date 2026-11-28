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

// Generated from sample_store.widl. The raw ABI of the interface
// `sample_store` (Part III): the raw function of each import and export, and
// the wire struct of each indirect struct. Do not edit.
//
// To change this file, change the IDL file and run
// cobalt/wasm/tools/regen.py.

#ifndef COBALT_WASM_GEN_HOST_SAMPLE_STORE_RAW_H_
#define COBALT_WASM_GEN_HOST_SAMPLE_STORE_RAW_H_

#include <stddef.h>
#include <stdint.h>

#include "cobalt/wasm/gen/host/sample_store_host.h"
#include "cobalt/wasm/host/core/wasm_env.h"
#include "cobalt/wasm/host/core/wire.h"

namespace cobalt::wasm {

namespace wire {

struct CobaltSampleStoreSampleSideData {
  CobaltSampleStoreSampleSideDataType side_data_type;
  Pair data;
};
static_assert(sizeof(CobaltSampleStoreSampleSideData) == 12 &&
              alignof(CobaltSampleStoreSampleSideData) == 4);
static_assert(offsetof(CobaltSampleStoreSampleSideData, side_data_type) == 0);
static_assert(offsetof(CobaltSampleStoreSampleSideData, data) == 4);

struct CobaltSampleStoreAudioSample {
  Pair buffer;
  alignas(8) int64_t timestamp;
  alignas(8) int64_t discarded_duration_from_front;
  alignas(8) int64_t discarded_duration_from_back;
  Pair drm_info;
};
static_assert(sizeof(CobaltSampleStoreAudioSample) == 40 &&
              alignof(CobaltSampleStoreAudioSample) == 8);
static_assert(offsetof(CobaltSampleStoreAudioSample, buffer) == 0);
static_assert(offsetof(CobaltSampleStoreAudioSample, timestamp) == 8);
static_assert(offsetof(CobaltSampleStoreAudioSample,
                       discarded_duration_from_front) == 16);
static_assert(offsetof(CobaltSampleStoreAudioSample,
                       discarded_duration_from_back) == 24);
static_assert(offsetof(CobaltSampleStoreAudioSample, drm_info) == 32);

struct CobaltSampleStoreVideoSample {
  Pair buffer;
  alignas(8) int64_t timestamp;
  bool is_key_frame;
  Pair side_data;
  Pair drm_info;
};
static_assert(sizeof(CobaltSampleStoreVideoSample) == 40 &&
              alignof(CobaltSampleStoreVideoSample) == 8);
static_assert(offsetof(CobaltSampleStoreVideoSample, buffer) == 0);
static_assert(offsetof(CobaltSampleStoreVideoSample, timestamp) == 8);
static_assert(offsetof(CobaltSampleStoreVideoSample, is_key_frame) == 16);
static_assert(offsetof(CobaltSampleStoreVideoSample, side_data) == 20);
static_assert(offsetof(CobaltSampleStoreVideoSample, drm_info) == 28);

}  // namespace wire

namespace raw {

// Imports: the glue defines these.
uint32_t cobalt_sample_store_create(WasmEnv& env, uint32_t max_size);
void cobalt_sample_store_destroy(WasmEnv& env, uint32_t sample_store);
uint32_t cobalt_sample_store_add_audio_samples(WasmEnv& env,
                                               uint32_t sample_store,
                                               uint32_t samples,
                                               uint32_t samples_count,
                                               uint32_t ids,
                                               uint32_t ids_count);
uint32_t cobalt_sample_store_add_video_samples(WasmEnv& env,
                                               uint32_t sample_store,
                                               uint32_t samples,
                                               uint32_t samples_count,
                                               uint32_t ids,
                                               uint32_t ids_count);
void cobalt_sample_store_remove_samples(WasmEnv& env,
                                        uint32_t sample_store,
                                        uint32_t samples,
                                        uint32_t samples_count);
uint32_t cobalt_sample_store_get_bytes_in_use(WasmEnv& env,
                                              uint32_t sample_store);

}  // namespace raw
}  // namespace cobalt::wasm

#endif  // COBALT_WASM_GEN_HOST_SAMPLE_STORE_RAW_H_
