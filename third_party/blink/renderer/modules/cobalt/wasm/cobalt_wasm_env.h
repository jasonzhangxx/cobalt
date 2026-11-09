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

#ifndef THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WASM_ENV_H_
#define THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WASM_ENV_H_

#include <stdint.h>

#include <memory>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/single_thread_task_runner.h"
#include "cobalt/wasm/wasm_env.h"
#include "third_party/blink/renderer/modules/modules_export.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-persistent-handle.h"

namespace v8 {
class BackingStore;
}  // namespace v8

namespace blink {

// The env (cobalt::wasm::WasmEnv) of a Wasm instance that
// CobaltWebAssembly.instantiate() creates. Its CobaltWasmContext owns it and
// frees it once the instance is gone. Used on the instance's thread only.
//
// Every Cobalt import function of the instance carries data() as its data;
// the entry points (wasm_bind.h) find the env with FromData(). The data is a
// raw pointer: anything that can call an import keeps the instance alive, so
// the env outlives every call.
//
// The guest memory is the instance's exported WebAssembly.Memory, once the
// context attaches it. memory.grow can move it: without guard regions (e.g. on
// 32-bit), V8 allocates a new backing store and copies into it. So GetMemory()
// looks the current backing store up on every call, unless the memory is fixed
// (at its declared maximum, so it can't grow): then its location is cached
// when it's attached.
class MODULES_EXPORT CobaltWasmEnv final : public cobalt::wasm::WasmEnv {
  USING_FAST_MALLOC(CobaltWasmEnv);

 public:
  // `task_runner` runs tasks on the current thread, the instance's.
  CobaltWasmEnv(v8::Isolate* isolate,
                scoped_refptr<base::SingleThreadTaskRunner> task_runner);
  ~CobaltWasmEnv() override;

  // Returns the data of the instance's import functions: a v8::External,
  // created with the env, that FromData() maps back to this env. Every call
  // returns the same object. It doesn't keep the env alive.
  v8::Local<v8::Value> data() const;

  // Returns the env that `data` (from data()) refers to, or null if `data`
  // isn't an env's.
  static CobaltWasmEnv* FromData(v8::Local<v8::Value> data);

  // Makes `memory` the guest memory. If `fixed`, it can't grow, so its
  // location is cached instead of looked up on every GetMemory() call.
  void AttachMemory(v8::Local<v8::WasmMemoryObject> memory, bool fixed = false);
  bool has_memory() const { return !memory_.IsEmpty(); }
  // Whether the attached memory's location is cached.
  bool is_memory_cached() const { return fixed_store_ != nullptr; }

  // cobalt::wasm::WasmEnv:
  base::span<uint8_t> GetMemory(uint32_t ptr, uint32_t len) override;
  // Also releases the guest memory.
  void Shutdown() override;

 private:
  v8::Isolate* const isolate_;
  v8::Global<v8::External> data_;
  v8::Global<v8::WasmMemoryObject> memory_;
  // For a fixed memory: its backing store, kept alive, and its bytes.
  std::shared_ptr<v8::BackingStore> fixed_store_;
  base::span<uint8_t> fixed_bytes_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WASM_ENV_H_
