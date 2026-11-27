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

#include "base/check_op.h"

namespace cobalt::wasm {

std::string ToCString(std::string_view text) {
  return std::string(text);
}

SbMediaVideoCodec ToSbMediaVideoCodec(CobaltMediaVideoCodec codec) {
  // AV2 is the last codec of the enum.
  return codec <= COBALT_MEDIA_VIDEO_CODEC_AV2
             ? static_cast<SbMediaVideoCodec>(codec)
             : kSbMediaVideoCodecNone;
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

}  // namespace cobalt::wasm
