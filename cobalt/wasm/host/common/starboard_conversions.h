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

#include <string>
#include <string_view>

#include "cobalt/wasm/gen/host/media_host.h"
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

// IDL to Starboard.

SbMediaVideoCodec ToSbMediaVideoCodec(CobaltMediaVideoCodec codec);

// Starboard to IDL.

void FromSbMediaAudioConfiguration(const SbMediaAudioConfiguration& from,
                                   CobaltMediaAudioConfiguration* to);

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_HOST_COMMON_STARBOARD_CONVERSIONS_H_
