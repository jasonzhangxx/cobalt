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

// Generated from runtime.widl. The host API of the interface `runtime`: its
// constants and types, and the functions that host code implements (imports)
// and calls (exports). Do not edit.
//
// What every interface shares, and the functions that carry callback
// arguments between host and guest.
//
// To change this file, change the IDL file and run
// cobalt/wasm/tools/regen.py.

#ifndef COBALT_WASM_HOST_GEN_RUNTIME_HOST_H_
#define COBALT_WASM_HOST_GEN_RUNTIME_HOST_H_

#include <stddef.h>
#include <stdint.h>

namespace cobalt::wasm {

inline constexpr uint32_t COBALT_RUNTIME_ABI_VERSION_MAJOR = 1;
inline constexpr uint32_t COBALT_RUNTIME_ABI_VERSION_MINOR = 0;

// The most parameters that a callback passes as Wasm values.
inline constexpr uint32_t COBALT_RUNTIME_MAX_CALLBACK_PARAMS = 5;

struct CobaltRuntimeSize {
  uint32_t width;
  uint32_t height;
};
static_assert(sizeof(CobaltRuntimeSize) == 8 &&
              alignof(CobaltRuntimeSize) == 4);
static_assert(offsetof(CobaltRuntimeSize, width) == 0);
static_assert(offsetof(CobaltRuntimeSize, height) == 4);

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_HOST_GEN_RUNTIME_HOST_H_
