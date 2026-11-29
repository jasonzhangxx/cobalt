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

#ifndef COBALT_WASM_HOST_MEDIA_MEDIA_STORE_H_
#define COBALT_WASM_HOST_MEDIA_MEDIA_STORE_H_

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "base/containers/heap_array.h"
#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "cobalt/wasm/gen/host/drm_host.h"
#include "cobalt/wasm/gen/host/media_store_host.h"
#include "cobalt/wasm/gen/host/runtime_host.h"
#include "cobalt/wasm/host/core/wasm_env.h"
#include "cobalt/wasm/host/core/wasm_resource.h"
#include "media/base/decoder_buffer.h"
#include "starboard/drm.h"
#include "starboard/media.h"
#include "starboard/player.h"

namespace cobalt::wasm {

// A media store of media_store.widl: samples that the guest has added, for
// its players. The env of the instance owns it, as a resource: create()
// gives it to the env, and destroy() removes it.
class MediaStore final : public WasmResource {
 public:
  static constexpr WasmResourceType kType = WasmResourceType::kMediaStore;

  // A sample: its bytes, in memory of the media allocator, and what Starboard
  // needs to know of it, but for its stream info, which is the player's. It
  // does not change once it is made. The store has a reference, and so has
  // each player that was given the sample: a reference is taken and let go
  // on the instance's thread only. The classes for an audio and for a video
  // sample derive from it, in media_store.cc.
  class Sample : public base::RefCounted<Sample> {
   public:
    // False if Starboard can't be given the sample of the guest: its DRM
    // info is not valid, or the media allocator gave no memory for it.
    bool is_valid() const {
      return media_memory_ !=
                 ::media::DecoderBuffer::Allocator::kInvalidHandle ||
             !heap_memory_.empty();
    }
    SbMediaType type() const { return type_; }
    int64_t timestamp() const { return timestamp_; }
    // The bytes that the sample counts for in its store.
    size_t size() const { return size_; }

    // Fills `info` for SbPlayerWriteSamples(), but for the stream info. The
    // pointers of `info` are to this sample. The sample is valid.
    virtual void FillSbSampleInfo(SbPlayerSampleInfo* info);

   protected:
    friend class base::RefCounted<Sample>;

    // Copies `buffer`, which is not empty, into memory of the media
    // allocator, or of the heap if the process has no media allocator.
    // `size` is what the sample counts for: the store has checked that it
    // has room for it. `drm_info` is null if the sample is not encrypted.
    Sample(SbMediaType type,
           size_t size,
           base::span<const uint8_t> buffer,
           int64_t timestamp,
           const CobaltDrmSampleInfo* drm_info);
    // Gives the memory of the media allocator back.
    virtual ~Sample();

   private:
    const SbMediaType type_;
    const size_t size_;
    const int64_t timestamp_;
    // The bytes of the sample are `buffer_size_` bytes at `media_memory_`,
    // which is their address in memory of the media allocator, or they are
    // `heap_memory_`. A sample that is not valid has neither.
    const size_t buffer_size_;
    ::media::DecoderBuffer::Allocator::Handle media_memory_ =
        ::media::DecoderBuffer::Allocator::kInvalidHandle;
    base::HeapArray<uint8_t> heap_memory_;
    // What decrypts the sample, if it is encrypted. `sb_drm_info_` points to
    // `subsample_mapping_`.
    bool is_encrypted_ = false;
    SbDrmSampleInfo sb_drm_info_ = {};
    std::vector<SbDrmSubSampleMapping> subsample_mapping_;
  };

  // The media store with `store_handle`. Null, with a line in the log, if it
  // is not the handle of a media store: the guest can give any number. A
  // player keeps the result: it is null from when the store is destroyed.
  static base::WeakPtr<MediaStore> GetMediaStore(
      WasmEnv& env,
      CobaltRuntimeHandle store_handle);

  // Reserves `max_size` bytes of what the platform allows for all the stores
  // of the process together: the audio buffer budget of Starboard, and its
  // video buffer budget for the largest video that the device plays. If
  // is_valid() is true, the caller gives the object to an env, with
  // AddResource().
  explicit MediaStore(int32_t max_size);
  // Gives the reserved bytes back.
  ~MediaStore() override;

  // False if `max_size` was not more than 0, or more than the platform has
  // left.
  bool is_valid() const { return max_size_ > 0; }

  // The imports of media_store.widl, one for one. An add stops at the first
  // sample that the store has no room or no slot for, or that is not valid.
  uint32_t AddAudioSamples(
      base::span<const CobaltMediaStoreAudioSample> samples,
      base::span<CobaltMediaStoreSampleId> ids);
  uint32_t AddVideoSamples(
      base::span<const CobaltMediaStoreVideoSample> samples,
      base::span<CobaltMediaStoreSampleId> ids);
  void RemoveSamples(base::span<const CobaltMediaStoreSampleId> samples);
  int32_t GetBytesInUse() const;

  // For a player: the sample with `id`, or null.
  scoped_refptr<Sample> GetSample(CobaltMediaStoreSampleId id) const;

 private:
  // The place of a sample in the store. The id of a sample has the index of
  // its slot in its low 20 bits, and the generation of the slot in its high
  // 12 bits, as a handle of the env has. So a store has at most 2^20
  // samples, and to add, to find and to remove a sample each takes the same
  // time, whatever the store has.
  struct Slot {
    // Null if the slot is free.
    scoped_refptr<Sample> sample;
    // Goes up when the sample is removed: the id of an earlier sample of the
    // slot has another generation, and finds nothing, until the generation
    // has been round all its 4,095 values. It is not 0, so an id is not 0.
    uint16_t generation = 1;
  };

  // Whether the store can take one more sample, of `size` bytes.
  bool HasRoomFor(size_t size) const;
  // Puts `sample` in a slot, and gives its id. The store has room for it.
  CobaltMediaStoreSampleId Insert(scoped_refptr<Sample> sample);

  // The most bytes of samples that the store takes. 0 if it is not valid.
  size_t max_size_ = 0;
  // The bytes of the samples that are in the store.
  size_t bytes_in_use_ = 0;
  std::vector<Slot> slots_;
  // The indexes of the slots that are free.
  std::vector<uint32_t> free_slots_;
  base::WeakPtrFactory<MediaStore> weak_factory_{this};
};

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_HOST_MEDIA_MEDIA_STORE_H_
