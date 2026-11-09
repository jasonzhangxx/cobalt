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

#ifndef THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_TESTING_WASM_TEST_HELPERS_H_
#define THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_TESTING_WASM_TEST_HELPERS_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-maybe.h"

namespace blink {
namespace wasm_test {

// Wasm value types, by their binary encoding.
enum class ValType : uint8_t {
  kI32 = 0x7f,
  kI64 = 0x7e,
  kF32 = 0x7d,
  kF64 = 0x7c,
};

// A function import as a Wasm module declares it.
struct ImportDecl {
  std::string module;
  std::string name;
  std::vector<ValType> params;
  std::vector<ValType> results;
};

struct ModuleOptions {
  // Stored in a custom section, so that modules built for different test
  // cases have different bytes and V8 doesn't reuse one's compiled code for
  // another (e.g. after a V8 flag change).
  std::string tag;
  // If set, the module defines a memory of this many 64 KiB pages and exports
  // it as "memory".
  std::optional<uint32_t> memory_pages;
  // The memory's maximum, if any.
  std::optional<uint32_t> memory_max_pages;
};

// Builds a Wasm module that imports every function in `imports` and, for
// each, exports "call_<name>": a function of the same type that passes its
// parameters to the import and returns the import's result.
std::vector<uint8_t> BuildForwardingModule(
    const std::vector<ImportDecl>& imports,
    const ModuleOptions& options);
std::vector<uint8_t> BuildForwardingModule(
    const std::vector<ImportDecl>& imports,
    const std::string& tag = std::string());

// Compiles and instantiates `bytes` with `import_object` synchronously in
// `context`, as `new WebAssembly.Instance(new WebAssembly.Module(bytes),
// import_object)` would, and returns the instance's exports. Returns an empty
// handle if either step throws.
v8::MaybeLocal<v8::Object> InstantiateForTesting(
    v8::Local<v8::Context> context,
    base::span<const uint8_t> bytes,
    v8::Local<v8::Object> import_object);

// Calls the function `object`.`name` with `args` (and `object` as receiver).
v8::MaybeLocal<v8::Value> CallFunctionProperty(
    v8::Local<v8::Context> context,
    v8::Local<v8::Object> object,
    const std::string& name,
    std::vector<v8::Local<v8::Value>> args = {});

}  // namespace wasm_test
}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_TESTING_WASM_TEST_HELPERS_H_
