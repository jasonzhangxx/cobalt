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

// Generated from sample_store.widl. The glue of the interface `sample_store`:
// the code between the raw functions (`sample_store_raw.h`) and the functions
// of host code (`sample_store_host.h`). Do not edit.
//
// To change this file, change the IDL file and run
// cobalt/wasm/tools/regen.py.

#include "cobalt/wasm/gen/host/drm_raw.h"
#include "cobalt/wasm/gen/host/sample_store_host.h"
#include "cobalt/wasm/gen/host/sample_store_raw.h"
#include "cobalt/wasm/host/core/guest_memory.h"
#include "cobalt/wasm/host/core/wasm_env.h"

namespace cobalt::wasm {

namespace {

bool GuestValue(WasmEnv& env, uint32_t address, CobaltDrmSampleInfo* out) {
  const wire::CobaltDrmSampleInfo* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  out->encryption_scheme = in_->encryption_scheme;
  out->encryption_pattern = in_->encryption_pattern;
  if (!GuestArray(env, in_->initialization_vector.address,
                  in_->initialization_vector.count,
                  &out->initialization_vector)) {
    return false;
  }
  if (!GuestArray(env, in_->key_id.address, in_->key_id.count, &out->key_id)) {
    return false;
  }
  if (!GuestArray(env, in_->subsample_mapping.address,
                  in_->subsample_mapping.count, &out->subsample_mapping)) {
    return false;
  }
  return true;
}

bool GuestValue(WasmEnv& env,
                uint32_t address,
                CobaltSampleStoreSampleSideData* out) {
  const wire::CobaltSampleStoreSampleSideData* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  out->side_data_type = in_->side_data_type;
  if (!GuestArray(env, in_->data.address, in_->data.count, &out->data)) {
    return false;
  }
  return true;
}

bool GuestValue(WasmEnv& env,
                uint32_t address,
                CobaltSampleStoreAudioSample* out) {
  const wire::CobaltSampleStoreAudioSample* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  if (!GuestArray(env, in_->buffer.address, in_->buffer.count, &out->buffer)) {
    return false;
  }
  out->timestamp = in_->timestamp;
  out->discarded_duration_from_front = in_->discarded_duration_from_front;
  out->discarded_duration_from_back = in_->discarded_duration_from_back;
  base::span<const wire::CobaltDrmSampleInfo> drm_info_wire_;
  if (!GuestArray(env, in_->drm_info.address, in_->drm_info.count,
                  &drm_info_wire_)) {
    return false;
  }
  auto* drm_info_data_ =
      static_cast<CobaltDrmSampleInfo*>(env.import_arena().Allocate(
          drm_info_wire_.size() * sizeof(CobaltDrmSampleInfo)));
  base::span<CobaltDrmSampleInfo> drm_info_ = UNSAFE_BUFFERS(
      base::span<CobaltDrmSampleInfo>(drm_info_data_, drm_info_wire_.size()));
  for (uint32_t i0_ = 0; i0_ < drm_info_wire_.size(); ++i0_) {
    if (!GuestValue(
            env,
            in_->drm_info.address + i0_ * sizeof(wire::CobaltDrmSampleInfo),
            &drm_info_[i0_])) {
      return false;
    }
  }
  out->drm_info = drm_info_;
  return true;
}

bool GuestValue(WasmEnv& env,
                uint32_t address,
                CobaltSampleStoreVideoSample* out) {
  const wire::CobaltSampleStoreVideoSample* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  if (!GuestArray(env, in_->buffer.address, in_->buffer.count, &out->buffer)) {
    return false;
  }
  out->timestamp = in_->timestamp;
  out->is_key_frame = in_->is_key_frame;
  base::span<const wire::CobaltSampleStoreSampleSideData> side_data_wire_;
  if (!GuestArray(env, in_->side_data.address, in_->side_data.count,
                  &side_data_wire_)) {
    return false;
  }
  auto* side_data_data_ =
      static_cast<CobaltSampleStoreSampleSideData*>(env.import_arena().Allocate(
          side_data_wire_.size() * sizeof(CobaltSampleStoreSampleSideData)));
  base::span<CobaltSampleStoreSampleSideData> side_data_ =
      UNSAFE_BUFFERS(base::span<CobaltSampleStoreSampleSideData>(
          side_data_data_, side_data_wire_.size()));
  for (uint32_t i0_ = 0; i0_ < side_data_wire_.size(); ++i0_) {
    if (!GuestValue(env,
                    in_->side_data.address +
                        i0_ * sizeof(wire::CobaltSampleStoreSampleSideData),
                    &side_data_[i0_])) {
      return false;
    }
  }
  out->side_data = side_data_;
  base::span<const wire::CobaltDrmSampleInfo> drm_info_wire_;
  if (!GuestArray(env, in_->drm_info.address, in_->drm_info.count,
                  &drm_info_wire_)) {
    return false;
  }
  auto* drm_info_data_ =
      static_cast<CobaltDrmSampleInfo*>(env.import_arena().Allocate(
          drm_info_wire_.size() * sizeof(CobaltDrmSampleInfo)));
  base::span<CobaltDrmSampleInfo> drm_info_ = UNSAFE_BUFFERS(
      base::span<CobaltDrmSampleInfo>(drm_info_data_, drm_info_wire_.size()));
  for (uint32_t i0_ = 0; i0_ < drm_info_wire_.size(); ++i0_) {
    if (!GuestValue(
            env,
            in_->drm_info.address + i0_ * sizeof(wire::CobaltDrmSampleInfo),
            &drm_info_[i0_])) {
      return false;
    }
  }
  out->drm_info = drm_info_;
  return true;
}

}  // namespace

namespace raw {

// MODULE_IMPORT Handle create(int32_t max_size);
uint32_t cobalt_sample_store_create(WasmEnv& env, uint32_t max_size) {
  auto import_scope_ = env.BeginImport();
  return cobalt::wasm::cobalt_sample_store_create(env.GetWeakPtr(), max_size);
}

// MODULE_IMPORT void destroy(Handle sample_store);
void cobalt_sample_store_destroy(WasmEnv& env, uint32_t sample_store) {
  auto import_scope_ = env.BeginImport();
  cobalt::wasm::cobalt_sample_store_destroy(env.GetWeakPtr(), sample_store);
}

// MODULE_IMPORT uint32_t add_audio_samples(Handle sample_store,
//                                          ARRAY(AudioSample) samples,
//                                          ARRAY(SampleId)* ids);
uint32_t cobalt_sample_store_add_audio_samples(WasmEnv& env,
                                               uint32_t sample_store,
                                               uint32_t samples,
                                               uint32_t samples_count,
                                               uint32_t ids,
                                               uint32_t ids_count) {
  auto import_scope_ = env.BeginImport();
  base::span<const wire::CobaltSampleStoreAudioSample> samples_wire_;
  if (!GuestArray(env, samples, samples_count, &samples_wire_)) {
    return 0;
  }
  auto* samples_data_ =
      static_cast<CobaltSampleStoreAudioSample*>(env.import_arena().Allocate(
          samples_wire_.size() * sizeof(CobaltSampleStoreAudioSample)));
  base::span<CobaltSampleStoreAudioSample> samples_ =
      UNSAFE_BUFFERS(base::span<CobaltSampleStoreAudioSample>(
          samples_data_, samples_wire_.size()));
  for (uint32_t i0_ = 0; i0_ < samples_wire_.size(); ++i0_) {
    if (!GuestValue(env,
                    samples + i0_ * sizeof(wire::CobaltSampleStoreAudioSample),
                    &samples_[i0_])) {
      return 0;
    }
  }
  base::span<CobaltSampleStoreSampleId> ids_;
  if (!GuestArray(env, ids, ids_count, &ids_)) {
    return 0;
  }
  return cobalt::wasm::cobalt_sample_store_add_audio_samples(
      env.GetWeakPtr(), sample_store, samples_, ids_);
}

// MODULE_IMPORT uint32_t add_video_samples(Handle sample_store,
//                                          ARRAY(VideoSample) samples,
//                                          ARRAY(SampleId)* ids);
uint32_t cobalt_sample_store_add_video_samples(WasmEnv& env,
                                               uint32_t sample_store,
                                               uint32_t samples,
                                               uint32_t samples_count,
                                               uint32_t ids,
                                               uint32_t ids_count) {
  auto import_scope_ = env.BeginImport();
  base::span<const wire::CobaltSampleStoreVideoSample> samples_wire_;
  if (!GuestArray(env, samples, samples_count, &samples_wire_)) {
    return 0;
  }
  auto* samples_data_ =
      static_cast<CobaltSampleStoreVideoSample*>(env.import_arena().Allocate(
          samples_wire_.size() * sizeof(CobaltSampleStoreVideoSample)));
  base::span<CobaltSampleStoreVideoSample> samples_ =
      UNSAFE_BUFFERS(base::span<CobaltSampleStoreVideoSample>(
          samples_data_, samples_wire_.size()));
  for (uint32_t i0_ = 0; i0_ < samples_wire_.size(); ++i0_) {
    if (!GuestValue(env,
                    samples + i0_ * sizeof(wire::CobaltSampleStoreVideoSample),
                    &samples_[i0_])) {
      return 0;
    }
  }
  base::span<CobaltSampleStoreSampleId> ids_;
  if (!GuestArray(env, ids, ids_count, &ids_)) {
    return 0;
  }
  return cobalt::wasm::cobalt_sample_store_add_video_samples(
      env.GetWeakPtr(), sample_store, samples_, ids_);
}

// MODULE_IMPORT void remove_samples(Handle sample_store,
//                                   ARRAY(SampleId) samples);
void cobalt_sample_store_remove_samples(WasmEnv& env,
                                        uint32_t sample_store,
                                        uint32_t samples,
                                        uint32_t samples_count) {
  auto import_scope_ = env.BeginImport();
  base::span<const CobaltSampleStoreSampleId> samples_;
  if (!GuestArray(env, samples, samples_count, &samples_)) {
    return;
  }
  cobalt::wasm::cobalt_sample_store_remove_samples(env.GetWeakPtr(),
                                                   sample_store, samples_);
}

// MODULE_IMPORT int32_t get_bytes_in_use(Handle sample_store);
uint32_t cobalt_sample_store_get_bytes_in_use(WasmEnv& env,
                                              uint32_t sample_store) {
  auto import_scope_ = env.BeginImport();
  return cobalt::wasm::cobalt_sample_store_get_bytes_in_use(env.GetWeakPtr(),
                                                            sample_store);
}

}  // namespace raw

}  // namespace cobalt::wasm
