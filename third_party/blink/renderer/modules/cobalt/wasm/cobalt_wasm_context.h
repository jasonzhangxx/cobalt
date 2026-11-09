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

#ifndef THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WASM_CONTEXT_H_
#define THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WASM_CONTEXT_H_

#include <memory>

#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/execution_context/execution_context_lifecycle_observer.h"
#include "third_party/blink/renderer/modules/modules_export.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/supplementable.h"
#include "v8/include/v8-forward.h"

namespace blink {

class CobaltWasmEnv;

// The Cobalt Wasm instance of one execution context (a window or a dedicated
// worker): one instance per thread. It owns the instance's env (from
// CreateEnv() until the instance is gone) and is the bridge between the
// two: it tracks the instance, without keeping it alive, and attaches the
// instance's memory to the env. Used on the context's thread only.
//
// The env is freed, after it shuts down, when:
//   * V8 has collected the instance;
//   * instantiation fails;
//   * the context is destroyed (navigation, frame detach, worker
//     termination).
class MODULES_EXPORT CobaltWasmContext final
    : public GarbageCollected<CobaltWasmContext>,
      public Supplement<ExecutionContext>,
      public ExecutionContextLifecycleObserver {
 public:
  static const char kSupplementName[];

  static CobaltWasmContext& From(ExecutionContext& context);

  explicit CobaltWasmContext(ExecutionContext& context);
  CobaltWasmContext(const CobaltWasmContext&) = delete;
  CobaltWasmContext& operator=(const CobaltWasmContext&) = delete;
  ~CobaltWasmContext();

  // Returns a new env for the instance about to be created in this context.
  // Throws into `isolate` and returns null if the context is destroyed or
  // already has an instance (or an instantiation in progress).
  CobaltWasmEnv* CreateEnv(v8::Isolate* isolate);

  // Instantiation of the env's instance succeeded with `result`, as
  // WebAssembly.instantiate() resolves: {module, instance}, or the instance.
  void OnInstantiated(v8::Isolate* isolate, v8::Local<v8::Value> result);
  // Instantiation of the env's instance failed: frees the env.
  void OnInstantiateFailed();

  CobaltWasmEnv* env_for_testing() const;

  // ExecutionContextLifecycleObserver:
  void ContextDestroyed() override;

  void Trace(Visitor* visitor) const override;

 private:
  class Slot;

  void OnInstanceCollected();

  bool destroyed_ = false;
  // Not garbage collected, so V8's weak callback can refer to it.
  std::unique_ptr<Slot> slot_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WASM_CONTEXT_H_
