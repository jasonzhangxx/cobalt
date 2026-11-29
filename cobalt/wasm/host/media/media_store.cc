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

#include "cobalt/wasm/host/media/media_store.h"

#include <atomic>
#include <utility>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/logging.h"
#include "base/numerics/clamped_math.h"
#include "cobalt/wasm/host/common/starboard_conversions.h"
#include "media/base/demuxer_stream.h"
#include "media/base/starboard/sbmedia_interface.h"

namespace cobalt::wasm {

namespace {

// The maximum sizes of the stores of the process, together. A store can be
// made on the thread of any instance.
std::atomic<int64_t> g_reserved_size{0};

// The id of a sample: the index of its slot in the low bits, and the
// generation of the slot in the high bits.
constexpr uint32_t kSlotIndexBits = 20;
constexpr uint32_t kMaxSlotCount = 1u << kSlotIndexBits;
constexpr uint32_t kMaxSlotGeneration = (1u << (32 - kSlotIndexBits)) - 1;

// The type of a sample, for the media allocator.
::media::DemuxerStream::Type ToDemuxerStreamType(SbMediaType type) {
  return type == kSbMediaTypeAudio ? ::media::DemuxerStream::AUDIO
                                   : ::media::DemuxerStream::VIDEO;
}

// A video that a device may play, and what SbMediaGetVideoBufferBudget() is
// asked if the device plays it.
struct VideoProbe {
  const char* mime;
  SbMediaVideoCodec codec;
  int width;
  int height;
  int bits_per_pixel;
};

// From the largest video buffer budget to the smallest. The codec strings are
// those of starboard/nplb/media_can_play_mime_and_key_system_test.cc.
constexpr VideoProbe kVideoProbes[] = {
    // 8K.
    {"video/mp4; codecs=\"av01.0.17M.10.0.110.09.16.09.0\"; width=7680; "
     "height=4320",
     kSbMediaVideoCodecAv1, 7680, 4320, 10},
    {"video/mp4; codecs=\"av01.0.16M.08\"; width=7680; height=4320",
     kSbMediaVideoCodecAv1, 7680, 4320, 8},
    // 4K with 10 bits, as HDR.
    {"video/mp4; codecs=\"av01.0.13M.10.0.110.09.16.09.0\"; width=3840; "
     "height=2160",
     kSbMediaVideoCodecAv1, 3840, 2160, 10},
    {"video/webm; codecs=\"vp09.02.51.10.01.09.16.09.00\"; width=3840; "
     "height=2160",
     kSbMediaVideoCodecVp9, 3840, 2160, 10},
    // 4K with 8 bits.
    {"video/mp4; codecs=\"av01.0.12M.08\"; width=3840; height=2160",
     kSbMediaVideoCodecAv1, 3840, 2160, 8},
    {"video/webm; codecs=\"vp9\"; width=3840; height=2160",
     kSbMediaVideoCodecVp9, 3840, 2160, 8},
};

// Gives the audio buffer budget of Starboard, and its video buffer budget for
// the first of `kVideoProbes` that the device plays.
int64_t FindPlatformMaxSize() {
  ::media::SbMediaInterface* sb_media = ::media::GetSbMediaInterface();
  const int64_t audio_budget = sb_media->GetAudioBufferBudget();
  for (const VideoProbe& probe : kVideoProbes) {
    if (sb_media->CanPlayMimeAndKeySystem(probe.mime, "") ==
        kSbMediaSupportTypeProbably) {
      return audio_budget +
             sb_media->GetVideoBufferBudget(probe.codec, probe.width,
                                            probe.height, probe.bits_per_pixel);
    }
  }
  // The device plays none of them: the budget of 1080p.
  return audio_budget +
         sb_media->GetVideoBufferBudget(kSbMediaVideoCodecH264, 1920, 1080, 8);
}

// The most bytes that the stores of the process can have together.
int64_t GetPlatformMaxSize() {
  // Found once, by the first call: that is the first time that a guest makes
  // a store. Another thread that calls meanwhile waits for it.
  static const int64_t platform_max_size = FindPlatformMaxSize();
  return platform_max_size;
}

// An audio sample: a Sample, and the durations that are discarded. The store
// has checked the sample of the guest: its buffer is not empty, and it has
// at most one DRM info.
class AudioSample final : public MediaStore::Sample {
 public:
  AudioSample(const CobaltMediaStoreAudioSample& sample, size_t size)
      : Sample(kSbMediaTypeAudio,
               size,
               sample.buffer,
               sample.timestamp,
               sample.drm_info.empty() ? nullptr : &sample.drm_info[0]),
        discarded_duration_from_front_(sample.discarded_duration_from_front),
        discarded_duration_from_back_(sample.discarded_duration_from_back) {}

  void FillSbSampleInfo(SbPlayerSampleInfo* info) override {
    Sample::FillSbSampleInfo(info);
    info->audio_sample_info.discarded_duration_from_front =
        discarded_duration_from_front_;
    info->audio_sample_info.discarded_duration_from_back =
        discarded_duration_from_back_;
  }

 private:
  ~AudioSample() override = default;

  const int64_t discarded_duration_from_front_;
  const int64_t discarded_duration_from_back_;
};

// A video sample: a Sample, whether it is a key frame, and its side data.
// The store has checked the sample of the guest, as for an audio sample, and
// its side data: at most one, of the one type that there is.
class VideoSample final : public MediaStore::Sample {
 public:
  VideoSample(const CobaltMediaStoreVideoSample& sample, size_t size)
      : Sample(kSbMediaTypeVideo,
               size,
               sample.buffer,
               sample.timestamp,
               sample.drm_info.empty() ? nullptr : &sample.drm_info[0]),
        is_key_frame_(sample.is_key_frame) {
    if (!sample.side_data.empty()) {
      side_data_.assign(sample.side_data[0].data.begin(),
                        sample.side_data[0].data.end());
      sb_side_data_ = {kMatroskaBlockAdditional, side_data_.data(),
                       side_data_.size()};
    }
  }

  void FillSbSampleInfo(SbPlayerSampleInfo* info) override {
    Sample::FillSbSampleInfo(info);
    info->video_sample_info.is_key_frame = is_key_frame_;
    // Starboard is given no side data that is empty.
    if (!side_data_.empty()) {
      info->side_data = &sb_side_data_;
      info->side_data_count = 1;
    }
  }

 private:
  ~VideoSample() override = default;

  const bool is_key_frame_;
  std::vector<uint8_t> side_data_;
  // Points to `side_data_`.
  SbPlayerSampleSideData sb_side_data_ = {};
};

}  // namespace

MediaStore::Sample::Sample(SbMediaType type,
                           size_t size,
                           base::span<const uint8_t> buffer,
                           int64_t timestamp,
                           const CobaltDrmSampleInfo* drm_info)
    : type_(type),
      size_(size),
      timestamp_(timestamp),
      buffer_size_(buffer.size()) {
  DCHECK(!buffer.empty());
  if (drm_info) {
    if (!ToSbDrmSampleInfo(*drm_info, buffer.size(), &sb_drm_info_,
                           &subsample_mapping_)) {
      return;
    }
    is_encrypted_ = true;
  }
  // The one copy of the bytes.
  ::media::DecoderBuffer::Allocator* allocator =
      ::media::DecoderBuffer::Allocator::Get();
  if (!allocator) {
    // The process has no media allocator: the feature
    // kCobaltDisableDecoderBufferAllocator is on. The bytes are on the heap,
    // as those of the MSE path are then.
    heap_memory_ = base::HeapArray<uint8_t>::CopiedFrom(buffer);
    return;
  }
  // Into memory of the media allocator, as the samples of the MSE path. The
  // handle that the allocator gives is the address of the memory.
  media_memory_ = allocator->Allocate(ToDemuxerStreamType(type), buffer.size());
  if (media_memory_ != ::media::DecoderBuffer::Allocator::kInvalidHandle) {
    // SAFETY: the allocator gave `buffer.size()` bytes at that address.
    UNSAFE_BUFFERS(
        base::span(reinterpret_cast<uint8_t*>(media_memory_), buffer.size()))
        .copy_from(buffer);
  }
}

MediaStore::Sample::~Sample() {
  if (media_memory_ != ::media::DecoderBuffer::Allocator::kInvalidHandle) {
    // The media allocator of the process is there for as long as the process
    // is: ~DecoderBuffer() gives its memory back in the same way.
    ::media::DecoderBuffer::Allocator* allocator =
        ::media::DecoderBuffer::Allocator::Get();
    CHECK(allocator);
    allocator->Free(ToDemuxerStreamType(type_), media_memory_, buffer_size_);
  }
}

void MediaStore::Sample::FillSbSampleInfo(SbPlayerSampleInfo* info) {
  *info = {};
  info->type = type_;
  // Starboard gives this address back when it has done with the sample.
  info->buffer =
      media_memory_ != ::media::DecoderBuffer::Allocator::kInvalidHandle
          ? reinterpret_cast<const void*>(media_memory_)
          : heap_memory_.data();
  info->buffer_size = static_cast<int>(buffer_size_);
  info->timestamp = timestamp_;
  info->drm_info = is_encrypted_ ? &sb_drm_info_ : nullptr;
}

// static
base::WeakPtr<MediaStore> MediaStore::GetMediaStore(
    WasmEnv& env,
    CobaltRuntimeHandle store_handle) {
  auto* store = static_cast<MediaStore*>(env.GetResource(store_handle, kType));
  if (!store) {
    LOG(ERROR) << "media_store: " << store_handle
               << " is not the handle of a media store.";
    return nullptr;
  }
  return store->weak_factory_.GetWeakPtr();
}

MediaStore::MediaStore(int32_t max_size) : WasmResource(kType) {
  if (max_size <= 0) {
    LOG(ERROR) << "media_store: the size of a store is more than 0, and not "
               << max_size << ".";
    return;
  }
  // Takes `max_size` of what the platform allows for all the stores, and
  // gives it back if the stores have more than that now.
  const int64_t platform_max_size = GetPlatformMaxSize();
  const int64_t reserved = g_reserved_size.fetch_add(max_size);
  if (reserved + max_size > platform_max_size) {
    g_reserved_size.fetch_sub(max_size);
    LOG(ERROR) << "media_store: no room for a store of " << max_size
               << " bytes: the platform allows " << platform_max_size
               << " bytes for all the stores together, and " << reserved
               << " are taken.";
    return;
  }
  max_size_ = static_cast<size_t>(max_size);
}

MediaStore::~MediaStore() {
  // 0 if the store is not valid.
  g_reserved_size.fetch_sub(static_cast<int64_t>(max_size_));
}

uint32_t MediaStore::AddAudioSamples(
    base::span<const CobaltMediaStoreAudioSample> samples,
    base::span<CobaltMediaStoreSampleId> ids) {
  uint32_t added = 0;
  for (const CobaltMediaStoreAudioSample& sample : samples) {
    if (added == ids.size()) {
      break;  // No place for the id.
    }
    // Starboard takes a buffer that is not empty, and at most one DRM info.
    if (sample.buffer.empty() || sample.drm_info.size() > 1) {
      break;
    }
    const size_t size = sample.buffer.size();
    // Before the bytes are copied.
    if (!HasRoomFor(size)) {
      break;
    }
    scoped_refptr<Sample> stored =
        base::MakeRefCounted<AudioSample>(sample, size);
    if (!stored->is_valid()) {
      break;
    }
    ids[added++] = Insert(std::move(stored));
  }
  return added;
}

uint32_t MediaStore::AddVideoSamples(
    base::span<const CobaltMediaStoreVideoSample> samples,
    base::span<CobaltMediaStoreSampleId> ids) {
  uint32_t added = 0;
  for (const CobaltMediaStoreVideoSample& sample : samples) {
    if (added == ids.size()) {
      break;  // No place for the id.
    }
    // Starboard takes a buffer that is not empty, and at most one DRM info.
    if (sample.buffer.empty() || sample.drm_info.size() > 1) {
      break;
    }
    // It takes at most one side data, of the one type that there is.
    if (sample.side_data.size() > 1 ||
        (!sample.side_data.empty() &&
         sample.side_data[0].side_data_type !=
             COBALT_MEDIA_STORE_SAMPLE_SIDE_DATA_TYPE_MATROSKA_BLOCK_ADDITIONAL)) {
      break;
    }
    // The bytes of the buffer and of the side data. The sum stays at the
    // largest number if it is too large for a size_t.
    size_t size = sample.buffer.size();
    if (!sample.side_data.empty()) {
      size = base::ClampAdd(size, sample.side_data[0].data.size());
    }
    // Before the bytes are copied.
    if (!HasRoomFor(size)) {
      break;
    }
    scoped_refptr<Sample> stored =
        base::MakeRefCounted<VideoSample>(sample, size);
    if (!stored->is_valid()) {
      break;
    }
    ids[added++] = Insert(std::move(stored));
  }
  return added;
}

void MediaStore::RemoveSamples(
    base::span<const CobaltMediaStoreSampleId> samples) {
  for (CobaltMediaStoreSampleId id : samples) {
    if (!GetSample(id)) {
      continue;
    }
    const uint32_t index = id & (kMaxSlotCount - 1);
    Slot& slot = slots_[index];
    // The sample counts no more. Its memory is free when no player has it
    // either.
    bytes_in_use_ -= slot.sample->size();
    slot.sample.reset();
    // The id is not the id of a sample any more.
    slot.generation =
        slot.generation == kMaxSlotGeneration ? 1 : slot.generation + 1;
    free_slots_.push_back(index);
  }
}

int32_t MediaStore::GetBytesInUse() const {
  // At most the maximum size of the store, which is an int32_t.
  return static_cast<int32_t>(bytes_in_use_);
}

scoped_refptr<MediaStore::Sample> MediaStore::GetSample(
    CobaltMediaStoreSampleId id) const {
  const size_t index = id & (kMaxSlotCount - 1);
  if (index >= slots_.size()) {
    return nullptr;  // The id was never given.
  }
  const Slot& slot = slots_[index];
  if (slot.generation != id >> kSlotIndexBits) {
    return nullptr;  // The id of a sample that was removed.
  }
  // Null if the slot is free.
  return slot.sample;
}

bool MediaStore::HasRoomFor(size_t size) const {
  return size <= max_size_ - bytes_in_use_ &&
         (!free_slots_.empty() || slots_.size() < kMaxSlotCount);
}

CobaltMediaStoreSampleId MediaStore::Insert(scoped_refptr<Sample> sample) {
  uint32_t index;
  if (!free_slots_.empty()) {
    index = free_slots_.back();
    free_slots_.pop_back();
  } else {
    index = static_cast<uint32_t>(slots_.size());
    slots_.emplace_back();
  }
  Slot& slot = slots_[index];
  bytes_in_use_ += sample->size();
  slot.sample = std::move(sample);
  return uint32_t{slot.generation} << kSlotIndexBits | index;
}

}  // namespace cobalt::wasm
