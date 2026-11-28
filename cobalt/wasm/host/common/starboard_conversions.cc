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

#include "cobalt/wasm/host/common/starboard_conversions.h"

#include <stddef.h>

#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"

namespace cobalt::wasm {

std::string ToCString(std::string_view text) {
  return std::string(text);
}

std::string FromSbString(const char* text) {
  if (!text || !base::IsStringUTF8AllowingNoncharacters(text)) {
    return std::string();
  }
  return text;
}

std::vector<uint8_t> FromSbBytes(const void* data, int size) {
  if (!data || size <= 0) {
    return {};
  }
  // SAFETY: Starboard gives `size` bytes at `data`.
  const base::span<const uint8_t> bytes = UNSAFE_BUFFERS(
      base::span(static_cast<const uint8_t*>(data), static_cast<size_t>(size)));
  return std::vector<uint8_t>(bytes.begin(), bytes.end());
}

SbMediaVideoCodec ToSbMediaVideoCodec(CobaltMediaVideoCodec codec) {
  // AV2 is the last codec of the enum.
  return codec <= COBALT_MEDIA_VIDEO_CODEC_AV2
             ? static_cast<SbMediaVideoCodec>(codec)
             : kSbMediaVideoCodecNone;
}

bool ToSbDrmSampleInfo(const CobaltDrmSampleInfo& from,
                       size_t sample_size,
                       SbDrmSampleInfo* to,
                       std::vector<SbDrmSubSampleMapping>* subsample_mapping) {
  // AES_CBC is the last encryption scheme of the enum. The Android code of
  // Starboard has the two numbers of the pattern as ints.
  if (from.encryption_scheme > COBALT_DRM_ENCRYPTION_SCHEME_AES_CBC ||
      !base::IsValueInRangeForNumericType<int32_t>(
          from.encryption_pattern.crypt_byte_block) ||
      !base::IsValueInRangeForNumericType<int32_t>(
          from.encryption_pattern.skip_byte_block) ||
      from.initialization_vector.empty() ||
      from.initialization_vector.size() > sizeof(to->initialization_vector) ||
      from.key_id.empty() || from.key_id.size() > sizeof(to->identifier)) {
    return false;
  }
  // Starboard reads the bytes of the sample as the subsamples say, with no
  // check of its own: together they have to be the bytes of the sample.
  subsample_mapping->clear();
  size_t bytes_left = sample_size;
  for (const CobaltDrmSubSampleMapping& mapping : from.subsample_mapping) {
    if (mapping.clear_byte_count < 0 || mapping.encrypted_byte_count < 0) {
      return false;
    }
    // The sum is not too large for a size_t: each count is less than 2^31.
    const size_t subsample_size =
        static_cast<size_t>(mapping.clear_byte_count) +
        static_cast<size_t>(mapping.encrypted_byte_count);
    if (subsample_size > bytes_left) {
      return false;
    }
    bytes_left -= subsample_size;
    // A subsample with no bytes says nothing, and Starboard is not given it.
    if (subsample_size > 0) {
      subsample_mapping->push_back(
          {mapping.clear_byte_count, mapping.encrypted_byte_count});
    }
  }
  if (bytes_left != 0 || subsample_mapping->empty()) {
    return false;
  }

  *to = {};
  to->encryption_scheme =
      static_cast<SbDrmEncryptionScheme>(from.encryption_scheme);
  to->encryption_pattern.crypt_byte_block =
      from.encryption_pattern.crypt_byte_block;
  to->encryption_pattern.skip_byte_block =
      from.encryption_pattern.skip_byte_block;
  // Starboard takes an initialization vector of 16 bytes, as the MSE path
  // gives it. A shorter one, as of 8 bytes, is filled with zeros: the rest of
  // the array is 0 already.
  base::span(to->initialization_vector)
      .copy_prefix_from(from.initialization_vector);
  to->initialization_vector_size =
      static_cast<int>(sizeof(to->initialization_vector));
  base::span(to->identifier).copy_prefix_from(from.key_id);
  to->identifier_size = static_cast<int>(from.key_id.size());
  to->subsample_count = static_cast<int32_t>(subsample_mapping->size());
  to->subsample_mapping = subsample_mapping->data();
  return true;
}

void FromSbMediaAudioConfiguration(const SbMediaAudioConfiguration& from,
                                   CobaltMediaAudioConfiguration* to) {
  // The guest has these two as enums: Starboard has to give values that the
  // enums of the IDL have, which are those from 0 to the last one.
  DCHECK_GE(static_cast<int>(from.connector), 0);
  DCHECK_LE(static_cast<int>(from.connector),
            static_cast<int>(COBALT_MEDIA_AUDIO_CONNECTOR_USB));
  DCHECK_GE(static_cast<int>(from.coding_type), 0);
  DCHECK_LE(static_cast<int>(from.coding_type),
            static_cast<int>(COBALT_MEDIA_AUDIO_CODING_TYPE_PCM));
  to->connector = static_cast<CobaltMediaAudioConnector>(from.connector);
  to->latency = from.latency;
  to->coding_type = static_cast<CobaltMediaAudioCodingType>(from.coding_type);
  to->number_of_channels = from.number_of_channels;
}

// The guest has the results of the three functions below as enums: Starboard
// has to give values that the enums of the IDL have, which are those from 0
// to the last one.

CobaltDrmStatus FromSbDrmStatus(SbDrmStatus status) {
  DCHECK_GE(static_cast<int>(status), 0);
  DCHECK_LE(static_cast<int>(status),
            static_cast<int>(COBALT_DRM_STATUS_UNKNOWN_ERROR));
  return static_cast<CobaltDrmStatus>(status);
}

CobaltDrmSessionRequestType FromSbDrmSessionRequestType(
    SbDrmSessionRequestType type) {
  DCHECK_GE(static_cast<int>(type), 0);
  DCHECK_LE(static_cast<int>(type),
            static_cast<int>(
                COBALT_DRM_SESSION_REQUEST_TYPE_INDIVIDUALIZATION_REQUEST));
  return static_cast<CobaltDrmSessionRequestType>(type);
}

CobaltDrmKeyStatus FromSbDrmKeyStatus(SbDrmKeyStatus status) {
  DCHECK_GE(static_cast<int>(status), 0);
  DCHECK_LE(static_cast<int>(status),
            static_cast<int>(COBALT_DRM_KEY_STATUS_ERROR));
  return static_cast<CobaltDrmKeyStatus>(status);
}

}  // namespace cobalt::wasm
