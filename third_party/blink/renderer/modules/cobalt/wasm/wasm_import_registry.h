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

#ifndef THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_WASM_IMPORT_REGISTRY_H_
#define THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_WASM_IMPORT_REGISTRY_H_

#include <string_view>

#include "base/containers/span.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/wasm_bind.h"
#include "third_party/blink/renderer/modules/modules_export.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-maybe.h"

namespace blink {

// The prefix of every Cobalt import module name.
inline constexpr char kCobaltWasmImportModulePrefix[] = "cobalt_";

// Whether `module` is an import module name Cobalt reserves: any name that
// starts with "cobalt_", including names of modules Cobalt doesn't provide
// yet.
MODULES_EXPORT bool IsReservedWasmImportModule(std::string_view module);

// Returns a new import object for one Wasm instance: {module: {name:
// function}} for every import in `imports`, created in `context`. Each
// function carries `data` (CobaltWasmEnv::data()), which its entry points
// pass to the host implementation. `imports` lists each module's imports
// consecutively, as the generated table does (one ABI header at a time).
MODULES_EXPORT v8::MaybeLocal<v8::Object> BuildWasmImportObject(
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> data,
    base::span<const WasmImport> imports);

// Same, for every Cobalt Wasm import (GetCobaltWasmImports()).
MODULES_EXPORT v8::MaybeLocal<v8::Object> BuildWasmImportObject(
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> data);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_WASM_IMPORT_REGISTRY_H_
