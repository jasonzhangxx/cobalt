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

// Shared declarations of the Cobalt Wasm ABI: the import modules Cobalt
// provides to a WebAssembly module instantiated with
// CobaltWebAssembly.instantiate().
//
// The headers in this directory are the single source of truth for the ABI.
// cobalt/wasm/tools/gen_wasm_abi.py reads them and generates the host's C++
// declarations and import table, and the Rust bindings for Wasm guests.
//
// Each header <abi>.h declares the import module "cobalt_<abi>". Its grammar
// (the generator rejects anything else):
//
//   // Optional comment lines, copied into the generated code.
//   <type> cobalt_<abi>_<name>(<type> <param>, ...);
//
//   * The import is "cobalt_<abi>"."<name>". Cobalt reserves the "cobalt_"
//     prefix: CobaltWebAssembly.instantiate() rejects an import object that
//     defines a module with it.
//   * <type> is one of void (return only), int32_t, uint32_t, int64_t,
//     uint64_t, float, double. Guest pointers are uint32_t offsets into the
//     guest's memory. An empty parameter list is written (void).
//   * Imports are plain functions; none takes a receiver. On the host, every
//     implementation also takes the instance's WasmInstanceEnv first.
//   * Besides declarations, only comments, preprocessor lines and the
//     extern "C" block are allowed.

#ifndef COBALT_WASM_ABI_COMMON_H_
#define COBALT_WASM_ABI_COMMON_H_

// Bumped on an incompatible change: removing or renaming an import, or
// changing a signature. Resets the minor version.
#define COBALT_WASM_ABI_VERSION_MAJOR 1
// Bumped on a compatible change: adding an import or a module.
#define COBALT_WASM_ABI_VERSION_MINOR 0

#endif  // COBALT_WASM_ABI_COMMON_H_
