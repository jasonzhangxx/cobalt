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

// The host side of the "cobalt_dogfood" import module
// (cobalt/wasm/abi/dogfood.h).

#include <stdint.h>

#include "cobalt/wasm/abi/dogfood.h"
#include "cobalt/wasm/host_imports.h"

namespace cobalt {
namespace wasm {
namespace host {

int32_t cobalt_dogfood_woo(WasmEnv& /*env*/) {
  return COBALT_DOGFOOD_WOO_VALUE;
}

}  // namespace host
}  // namespace wasm
}  // namespace cobalt
