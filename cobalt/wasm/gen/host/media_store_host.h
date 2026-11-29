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

// Generated from media_store.widl. The host API of the interface
// `media_store`: its constants and types, and the functions that host code
// implements (imports) and calls (exports). Do not edit.
//
// Media stores: where the app keeps the samples of media that its players
// play. The app adds samples to a store, and tells a player which of them to
// play, with write_samples() of the interface player. A sample can be
// written to a player more than once, and to more than one player.
//
// A media store is named by a handle, which create() gives. Its samples are
// in memory of the host, and not in the memory of the app.
//
// A sample has no stream info, such as its codec. The player has it:
// create(), update_audio_stream_info() and update_video_stream_info() of the
// interface player.
//
// An import does nothing if its `media_store` is not the handle of a media
// store. Its result is then 0.
//
// To change this file, change the IDL file and run
// cobalt/wasm/tools/regen.py.

#ifndef COBALT_WASM_GEN_HOST_MEDIA_STORE_HOST_H_
#define COBALT_WASM_GEN_HOST_MEDIA_STORE_HOST_H_

#include <stdint.h>

#include "base/containers/span.h"
#include "cobalt/wasm/gen/host/drm_host.h"
#include "cobalt/wasm/gen/host/runtime_host.h"
#include "cobalt/wasm/host/core/wasm_env.h"

namespace cobalt::wasm {

// Names a sample of a media store. The store gives it when the sample is
// added, and it means nothing to another store. It is not a Handle. The id
// of a sample that was removed can be the id of a sample that is added
// later: at the soonest, the 4,095th sample that takes its place.
using CobaltMediaStoreSampleId = uint32_t;

// Not the id of a sample.
inline constexpr uint32_t COBALT_MEDIA_STORE_INVALID_SAMPLE_ID = 0;

// Where the side data of a sample comes from.
enum CobaltMediaStoreSampleSideDataType : uint32_t {
  // The BlockAdditional data of a Matroska or WebM container. Its first 8
  // bytes are the BlockAddID, in big-endian order, and the content of the
  // BlockAdditional follows.
  COBALT_MEDIA_STORE_SAMPLE_SIDE_DATA_TYPE_MATROSKA_BLOCK_ADDITIONAL = 0,
};

// Side data of a video sample: binary data that comes with it.
struct CobaltMediaStoreSampleSideData {
  CobaltMediaStoreSampleSideDataType side_data_type;
  base::span<const uint8_t> data;
};

// An audio sample: a whole audio frame.
struct CobaltMediaStoreAudioSample {
  // The data of the sample. The store copies it in add_audio_samples(): the
  // app can free its data when the call returns.
  base::span<const uint8_t> buffer;
  // The timestamp of the sample, in microseconds.
  int64_t timestamp;
  // How much of the sample is not played, at its start and at its end, in
  // microseconds.
  int64_t discarded_duration_from_front;
  int64_t discarded_duration_from_back;
  // What decrypts the sample: one element if the sample is encrypted, and
  // none if it is not.
  base::span<const CobaltDrmSampleInfo> drm_info;
};

// A video sample: a sequence of whole NAL units.
struct CobaltMediaStoreVideoSample {
  // The data of the sample. The store copies it in add_video_samples(): the
  // app can free its data when the call returns.
  base::span<const uint8_t> buffer;
  // The timestamp of the sample, in microseconds.
  int64_t timestamp;
  // Whether the sample is a key frame. An AVC key frame starts with the SPS
  // and PPS NAL units.
  bool is_key_frame;
  // The side data of the sample: one element if the sample has side data,
  // and none if it has not.
  base::span<const CobaltMediaStoreSampleSideData> side_data;
  // What decrypts the sample: one element if the sample is encrypted, and
  // none if it is not.
  base::span<const CobaltDrmSampleInfo> drm_info;
};

// Imports: the host implements these.

// Makes a media store that holds at most `max_size` bytes of samples, and at
// most 1,048,576 samples. The result is 0 if `max_size` is not more than 0,
// or if the platform does not allow a store of that size: the maximum sizes
// of the stores that exist are, together, at most what the platform has for
// the buffers of the audio and of the largest video that it can play.
// MODULE_IMPORT Handle create(int32_t max_size);
CobaltRuntimeHandle cobalt_media_store_create(const WasmEnvPtr& env,
                                              int32_t max_size);

// Destroys a media store, with its samples: the handle is not one of a
// media store any more. A player that was made with the store plays the
// samples that were written to it, and no more samples can be written to it.
// MODULE_IMPORT void destroy(Handle media_store);
void cobalt_media_store_destroy(const WasmEnvPtr& env,
                                CobaltRuntimeHandle media_store);

// Adds audio samples to the store, which copies them. `ids` gets the id of
// each sample that is added, in the order of `samples`. The result is how
// many samples were added, from the first one. It is less than the count of
// `samples` if `ids` has no room for one more id, if the store has no room
// for the next sample or has 1,048,576 samples, or if the next sample is not
// valid: its buffer is empty, or its `drm_info` has more than one element,
// or one that is not valid.
// MODULE_IMPORT uint32_t add_audio_samples(Handle media_store,
//                                          ARRAY(AudioSample) samples,
//                                          ARRAY(SampleId)* ids);
uint32_t cobalt_media_store_add_audio_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle media_store,
    base::span<const CobaltMediaStoreAudioSample> samples,
    base::span<CobaltMediaStoreSampleId> ids);

// Adds video samples to the store, as add_audio_samples() does for audio. A
// video sample is also not valid if its `side_data` has more than one
// element, or one whose type is not of the enum.
// MODULE_IMPORT uint32_t add_video_samples(Handle media_store,
//                                          ARRAY(VideoSample) samples,
//                                          ARRAY(SampleId)* ids);
uint32_t cobalt_media_store_add_video_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle media_store,
    base::span<const CobaltMediaStoreVideoSample> samples,
    base::span<CobaltMediaStoreSampleId> ids);

// Takes samples out of the store: the app has no more use for them. Their
// ids are not the ids of samples any more, and their bytes do not count for
// the store any more. A player that a sample was written to still plays it.
// An id that is not the id of a sample of the store is passed over.
// MODULE_IMPORT void remove_samples(Handle media_store,
//                                   ARRAY(SampleId) samples);
void cobalt_media_store_remove_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle media_store,
    base::span<const CobaltMediaStoreSampleId> samples);

// Gives the bytes of the samples that are in the store: those of their
// buffers and of their side data. The store has room for a sample that has
// at most `max_size` less this, if it has fewer than 1,048,576 samples.
// MODULE_IMPORT int32_t get_bytes_in_use(Handle media_store);
int32_t cobalt_media_store_get_bytes_in_use(const WasmEnvPtr& env,
                                            CobaltRuntimeHandle media_store);

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_GEN_HOST_MEDIA_STORE_HOST_H_
