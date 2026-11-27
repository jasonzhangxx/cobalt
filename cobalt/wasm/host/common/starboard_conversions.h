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

#ifndef COBALT_WASM_HOST_COMMON_STARBOARD_CONVERSIONS_H_
#define COBALT_WASM_HOST_COMMON_STARBOARD_CONVERSIONS_H_

#include <stdint.h>

#include <string>
#include <string_view>
#include <vector>

#include "cobalt/wasm/gen/host/drm_host.h"
#include "cobalt/wasm/gen/host/media_host.h"
#include "starboard/drm.h"
#include "starboard/media.h"

// Conversions between the types of the Cobalt Wasm IDL (gen/host/*_host.h)
// and the types of Starboard, for the host code of media, drm and player.
//
// An enum of the IDL follows the enum of Starboard that it is named after,
// value for value, so a cast converts one to the other. The guest can send
// any number as an enum: a conversion to Starboard gives the "none" value of
// the enum for a number that the enum does not have.

namespace cobalt::wasm {

// A string for Starboard, which takes strings that end with a 0: a copy of
// `text`, whose c_str() is given to Starboard. If `text` has a 0 inside,
// Starboard sees the part before it.
std::string ToCString(std::string_view text);

// A string of Starboard, for the guest: a copy of `text`. Empty if `text` is
// null, or is not valid UTF-8, which a string for the guest has to be.
std::string FromSbString(const char* text);

// `size` bytes of Starboard at `data`: a copy of them. Empty if `data` is
// null or `size` is not positive.
std::vector<uint8_t> FromSbBytes(const void* data, int size);

// IDL to Starboard.

SbMediaVideoCodec ToSbMediaVideoCodec(CobaltMediaVideoCodec codec);

// Starboard to IDL.

void FromSbMediaAudioConfiguration(const SbMediaAudioConfiguration& from,
                                   CobaltMediaAudioConfiguration* to);

CobaltDrmStatus FromSbDrmStatus(SbDrmStatus status);
CobaltDrmSessionRequestType FromSbDrmSessionRequestType(
    SbDrmSessionRequestType type);
CobaltDrmKeyStatus FromSbDrmKeyStatus(SbDrmKeyStatus status);

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_HOST_COMMON_STARBOARD_CONVERSIONS_H_
