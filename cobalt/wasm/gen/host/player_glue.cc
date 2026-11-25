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

// Generated from player.widl. The glue of the interface `player`: the code
// between the raw functions (`player_raw.h`) and the functions of host code
// (`player_host.h`). Do not edit.
//
// To change this file, change the IDL file and run
// cobalt/wasm/tools/regen.py.

#include <stddef.h>

#include "base/functional/bind.h"
#include "cobalt/wasm/gen/host/drm_raw.h"
#include "cobalt/wasm/gen/host/media_raw.h"
#include "cobalt/wasm/gen/host/player_host.h"
#include "cobalt/wasm/gen/host/player_raw.h"
#include "cobalt/wasm/gen/host/runtime_raw.h"
#include "cobalt/wasm/host/core/guest_memory.h"
#include "cobalt/wasm/host/core/payload.h"
#include "cobalt/wasm/host/core/wasm_env.h"
#include "cobalt/wasm/host/core/wire.h"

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
                CobaltMediaVideoStreamInfo* out) {
  const wire::CobaltMediaVideoStreamInfo* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  out->codec = in_->codec;
  if (!GuestString(env, in_->mime.address, in_->mime.count, &out->mime)) {
    return false;
  }
  if (!GuestString(env, in_->max_video_capabilities.address,
                   in_->max_video_capabilities.count,
                   &out->max_video_capabilities)) {
    return false;
  }
  out->frame_width = in_->frame_width;
  out->frame_height = in_->frame_height;
  out->color_metadata = in_->color_metadata;
  return true;
}

bool GuestValue(WasmEnv& env,
                uint32_t address,
                CobaltMediaVideoSampleInfo* out) {
  const wire::CobaltMediaVideoSampleInfo* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  if (!GuestValue(
          env,
          address + offsetof(wire::CobaltMediaVideoSampleInfo, stream_info),
          &out->stream_info)) {
    return false;
  }
  out->is_key_frame = in_->is_key_frame;
  return true;
}

bool GuestValue(WasmEnv& env,
                uint32_t address,
                CobaltMediaAudioStreamInfo* out) {
  const wire::CobaltMediaAudioStreamInfo* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  out->codec = in_->codec;
  if (!GuestString(env, in_->mime.address, in_->mime.count, &out->mime)) {
    return false;
  }
  out->number_of_channels = in_->number_of_channels;
  out->samples_per_second = in_->samples_per_second;
  out->bits_per_sample = in_->bits_per_sample;
  if (!GuestArray(env, in_->audio_specific_config.address,
                  in_->audio_specific_config.count,
                  &out->audio_specific_config)) {
    return false;
  }
  return true;
}

bool GuestValue(WasmEnv& env,
                uint32_t address,
                CobaltMediaAudioSampleInfo* out) {
  const wire::CobaltMediaAudioSampleInfo* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  if (!GuestValue(
          env,
          address + offsetof(wire::CobaltMediaAudioSampleInfo, stream_info),
          &out->stream_info)) {
    return false;
  }
  out->discarded_duration_from_front = in_->discarded_duration_from_front;
  out->discarded_duration_from_back = in_->discarded_duration_from_back;
  return true;
}

bool GuestValue(WasmEnv& env,
                uint32_t address,
                CobaltPlayerCreationParam* out) {
  const wire::CobaltPlayerCreationParam* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  out->drm_system = in_->drm_system;
  if (!GuestValue(env,
                  address + offsetof(wire::CobaltPlayerCreationParam,
                                     audio_stream_info),
                  &out->audio_stream_info)) {
    return false;
  }
  if (!GuestValue(env,
                  address + offsetof(wire::CobaltPlayerCreationParam,
                                     video_stream_info),
                  &out->video_stream_info)) {
    return false;
  }
  out->output_mode = in_->output_mode;
  return true;
}

bool GuestValue(WasmEnv& env,
                uint32_t address,
                CobaltPlayerSampleSideData* out) {
  const wire::CobaltPlayerSampleSideData* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  out->side_data_type = in_->side_data_type;
  if (!GuestArray(env, in_->data.address, in_->data.count, &out->data)) {
    return false;
  }
  return true;
}

bool GuestValue(WasmEnv& env, uint32_t address, CobaltPlayerAudioSample* out) {
  const wire::CobaltPlayerAudioSample* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  if (!GuestArray(env, in_->buffer.address, in_->buffer.count, &out->buffer)) {
    return false;
  }
  out->timestamp = in_->timestamp;
  if (!GuestValue(env, address + offsetof(wire::CobaltPlayerAudioSample, info),
                  &out->info)) {
    return false;
  }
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

bool GuestValue(WasmEnv& env, uint32_t address, CobaltPlayerVideoSample* out) {
  const wire::CobaltPlayerVideoSample* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  if (!GuestArray(env, in_->buffer.address, in_->buffer.count, &out->buffer)) {
    return false;
  }
  out->timestamp = in_->timestamp;
  base::span<const wire::CobaltPlayerSampleSideData> side_data_wire_;
  if (!GuestArray(env, in_->side_data.address, in_->side_data.count,
                  &side_data_wire_)) {
    return false;
  }
  auto* side_data_data_ =
      static_cast<CobaltPlayerSampleSideData*>(env.import_arena().Allocate(
          side_data_wire_.size() * sizeof(CobaltPlayerSampleSideData)));
  base::span<CobaltPlayerSampleSideData> side_data_ =
      UNSAFE_BUFFERS(base::span<CobaltPlayerSampleSideData>(
          side_data_data_, side_data_wire_.size()));
  for (uint32_t i0_ = 0; i0_ < side_data_wire_.size(); ++i0_) {
    if (!GuestValue(env,
                    in_->side_data.address +
                        i0_ * sizeof(wire::CobaltPlayerSampleSideData),
                    &side_data_[i0_])) {
      return false;
    }
  }
  out->side_data = side_data_;
  if (!GuestValue(env, address + offsetof(wire::CobaltPlayerVideoSample, info),
                  &out->info)) {
    return false;
  }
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

// typedef void DecoderStatusCallback(Handle player, media::Type media_type,
//                                    DecoderState state, int32_t ticket);
void RunCobaltPlayerDecoderStatusCallback(const WasmEnvPtr& env_,
                                          uint32_t id_,
                                          CobaltRuntimeHandle player,
                                          CobaltMediaType media_type,
                                          CobaltPlayerDecoderState state,
                                          int32_t ticket) {
  WasmEnv* instance_ = env_.get();
  if (!instance_) {
    return;
  }
  auto export_scope_ = instance_->BeginExport();
  raw::cobalt_runtime_run_viiii(*instance_, id_, player,
                                static_cast<uint32_t>(media_type),
                                static_cast<uint32_t>(state), ticket);
}

// typedef void StatusCallback(Handle player, State state, int32_t ticket);
void RunCobaltPlayerStatusCallback(const WasmEnvPtr& env_,
                                   uint32_t id_,
                                   CobaltRuntimeHandle player,
                                   CobaltPlayerState state,
                                   int32_t ticket) {
  WasmEnv* instance_ = env_.get();
  if (!instance_) {
    return;
  }
  auto export_scope_ = instance_->BeginExport();
  raw::cobalt_runtime_run_viii(*instance_, id_, player,
                               static_cast<uint32_t>(state), ticket);
}

// typedef void ErrorCallback(Handle player, Error error, string message);
void RunCobaltPlayerErrorCallback(const WasmEnvPtr& env_,
                                  uint32_t id_,
                                  CobaltRuntimeHandle player,
                                  CobaltPlayerError error,
                                  std::string_view message) {
  WasmEnv* instance_ = env_.get();
  if (!instance_) {
    return;
  }
  auto export_scope_ = instance_->BeginExport();
  struct Header_ {
    CobaltRuntimeHandle player;
    CobaltPlayerError error;
    wire::Pair message;
  };
  static_assert(sizeof(Header_) == 16 && alignof(Header_) == 4);
  Payload& payload_ = instance_->export_payload();
  auto* header_ =
      static_cast<Header_*>(payload_.AllocateHeader(sizeof(Header_)));
  header_->player = player;
  header_->error = error;
  header_->message = payload_.AppendString(message);
  raw::cobalt_runtime_run_vi(*instance_, id_, payload_.size());
}

}  // namespace

namespace raw {

// MODULE_IMPORT Handle create(Handle window, CreationParam creation_param,
//                             DecoderStatusCallback decoder_status_callback,
//                             StatusCallback status_callback,
//                             ErrorCallback error_callback);
uint32_t cobalt_player_create(WasmEnv& env,
                              uint32_t window,
                              uint32_t creation_param,
                              uint32_t decoder_status_callback,
                              uint32_t status_callback,
                              uint32_t error_callback) {
  auto import_scope_ = env.BeginImport();
  CobaltPlayerCreationParam creation_param_;
  if (!GuestValue(env, creation_param, &creation_param_)) {
    return 0;
  }
  return cobalt::wasm::cobalt_player_create(
      env.GetWeakPtr(), window, creation_param_,
      base::BindRepeating(&RunCobaltPlayerDecoderStatusCallback,
                          env.GetWeakPtr(), decoder_status_callback),
      base::BindRepeating(&RunCobaltPlayerStatusCallback, env.GetWeakPtr(),
                          status_callback),
      base::BindRepeating(&RunCobaltPlayerErrorCallback, env.GetWeakPtr(),
                          error_callback));
}

// MODULE_IMPORT OutputMode get_preferred_output_mode(
//     CreationParam creation_param);
uint32_t cobalt_player_get_preferred_output_mode(WasmEnv& env,
                                                 uint32_t creation_param) {
  auto import_scope_ = env.BeginImport();
  CobaltPlayerCreationParam creation_param_;
  if (!GuestValue(env, creation_param, &creation_param_)) {
    return 0;
  }
  return static_cast<uint32_t>(
      cobalt::wasm::cobalt_player_get_preferred_output_mode(env.GetWeakPtr(),
                                                            creation_param_));
}

// MODULE_IMPORT void destroy(Handle player);
void cobalt_player_destroy(WasmEnv& env, uint32_t player) {
  auto import_scope_ = env.BeginImport();
  cobalt::wasm::cobalt_player_destroy(env.GetWeakPtr(), player);
}

// MODULE_IMPORT void seek(Handle player, int64_t seek_to_timestamp,
//                         int32_t ticket);
void cobalt_player_seek(WasmEnv& env,
                        uint32_t player,
                        uint64_t seek_to_timestamp,
                        uint32_t ticket) {
  auto import_scope_ = env.BeginImport();
  cobalt::wasm::cobalt_player_seek(env.GetWeakPtr(), player, seek_to_timestamp,
                                   ticket);
}

// MODULE_IMPORT void write_audio_samples(Handle player,
//                                        ARRAY(AudioSample) samples);
void cobalt_player_write_audio_samples(WasmEnv& env,
                                       uint32_t player,
                                       uint32_t samples,
                                       uint32_t samples_count) {
  auto import_scope_ = env.BeginImport();
  base::span<const wire::CobaltPlayerAudioSample> samples_wire_;
  if (!GuestArray(env, samples, samples_count, &samples_wire_)) {
    return;
  }
  auto* samples_data_ =
      static_cast<CobaltPlayerAudioSample*>(env.import_arena().Allocate(
          samples_wire_.size() * sizeof(CobaltPlayerAudioSample)));
  base::span<CobaltPlayerAudioSample> samples_ = UNSAFE_BUFFERS(
      base::span<CobaltPlayerAudioSample>(samples_data_, samples_wire_.size()));
  for (uint32_t i0_ = 0; i0_ < samples_wire_.size(); ++i0_) {
    if (!GuestValue(env, samples + i0_ * sizeof(wire::CobaltPlayerAudioSample),
                    &samples_[i0_])) {
      return;
    }
  }
  cobalt::wasm::cobalt_player_write_audio_samples(env.GetWeakPtr(), player,
                                                  samples_);
}

// MODULE_IMPORT void write_video_samples(Handle player,
//                                        ARRAY(VideoSample) samples);
void cobalt_player_write_video_samples(WasmEnv& env,
                                       uint32_t player,
                                       uint32_t samples,
                                       uint32_t samples_count) {
  auto import_scope_ = env.BeginImport();
  base::span<const wire::CobaltPlayerVideoSample> samples_wire_;
  if (!GuestArray(env, samples, samples_count, &samples_wire_)) {
    return;
  }
  auto* samples_data_ =
      static_cast<CobaltPlayerVideoSample*>(env.import_arena().Allocate(
          samples_wire_.size() * sizeof(CobaltPlayerVideoSample)));
  base::span<CobaltPlayerVideoSample> samples_ = UNSAFE_BUFFERS(
      base::span<CobaltPlayerVideoSample>(samples_data_, samples_wire_.size()));
  for (uint32_t i0_ = 0; i0_ < samples_wire_.size(); ++i0_) {
    if (!GuestValue(env, samples + i0_ * sizeof(wire::CobaltPlayerVideoSample),
                    &samples_[i0_])) {
      return;
    }
  }
  cobalt::wasm::cobalt_player_write_video_samples(env.GetWeakPtr(), player,
                                                  samples_);
}

// MODULE_IMPORT int32_t get_maximum_number_of_samples_per_write(
//     Handle player, media::Type media_type);
uint32_t cobalt_player_get_maximum_number_of_samples_per_write(
    WasmEnv& env,
    uint32_t player,
    uint32_t media_type) {
  auto import_scope_ = env.BeginImport();
  return cobalt::wasm::cobalt_player_get_maximum_number_of_samples_per_write(
      env.GetWeakPtr(), player, static_cast<CobaltMediaType>(media_type));
}

// MODULE_IMPORT void write_end_of_stream(Handle player,
//                                        media::Type media_type);
void cobalt_player_write_end_of_stream(WasmEnv& env,
                                       uint32_t player,
                                       uint32_t media_type) {
  auto import_scope_ = env.BeginImport();
  cobalt::wasm::cobalt_player_write_end_of_stream(
      env.GetWeakPtr(), player, static_cast<CobaltMediaType>(media_type));
}

// MODULE_IMPORT void set_bounds(Handle player, int32_t z_index, int32_t x,
//                               int32_t y, int32_t width, int32_t height);
void cobalt_player_set_bounds(WasmEnv& env,
                              uint32_t player,
                              uint32_t z_index,
                              uint32_t x,
                              uint32_t y,
                              uint32_t width,
                              uint32_t height) {
  auto import_scope_ = env.BeginImport();
  cobalt::wasm::cobalt_player_set_bounds(env.GetWeakPtr(), player, z_index, x,
                                         y, width, height);
}

// MODULE_IMPORT bool set_playback_rate(Handle player, double playback_rate);
uint32_t cobalt_player_set_playback_rate(WasmEnv& env,
                                         uint32_t player,
                                         double playback_rate) {
  auto import_scope_ = env.BeginImport();
  return cobalt::wasm::cobalt_player_set_playback_rate(env.GetWeakPtr(), player,
                                                       playback_rate)
             ? 1
             : 0;
}

// MODULE_IMPORT void set_volume(Handle player, double volume);
void cobalt_player_set_volume(WasmEnv& env, uint32_t player, double volume) {
  auto import_scope_ = env.BeginImport();
  cobalt::wasm::cobalt_player_set_volume(env.GetWeakPtr(), player, volume);
}

// MODULE_IMPORT void get_info(Handle player, Info* info);
void cobalt_player_get_info(WasmEnv& env, uint32_t player, uint32_t info) {
  auto import_scope_ = env.BeginImport();
  CobaltPlayerInfo* info_;
  if (!GuestValue(env, info, &info_)) {
    return;
  }
  cobalt::wasm::cobalt_player_get_info(env.GetWeakPtr(), player, info_);
}

// MODULE_IMPORT bool get_audio_configuration(
//     Handle player, int32_t index, media::AudioConfiguration* configuration);
uint32_t cobalt_player_get_audio_configuration(WasmEnv& env,
                                               uint32_t player,
                                               uint32_t index,
                                               uint32_t configuration) {
  auto import_scope_ = env.BeginImport();
  CobaltMediaAudioConfiguration* configuration_;
  if (!GuestValue(env, configuration, &configuration_)) {
    return 0;
  }
  return cobalt::wasm::cobalt_player_get_audio_configuration(
             env.GetWeakPtr(), player, index, configuration_)
             ? 1
             : 0;
}

}  // namespace raw

}  // namespace cobalt::wasm
