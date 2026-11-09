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

#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_context.h"

#include <utility>

#include "base/check.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/memory/weak_ptr.h"
#include "third_party/blink/public/platform/task_type.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_throw_dom_exception.h"
#include "third_party/blink/renderer/core/dom/dom_exception.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_env.h"
#include "third_party/blink/renderer/platform/bindings/v8_binding.h"
#include "third_party/blink/renderer/platform/bindings/v8_throw_exception.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"
#include "third_party/blink/renderer/platform/wtf/functional.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"
#include "v8/include/v8-wasm.h"

namespace blink {

namespace {

// Returns the object's property `name`, or an empty handle if it has none or
// reading it throws (the exception is dropped).
v8::Local<v8::Value> GetProperty(v8::Isolate* isolate,
                                 v8::Local<v8::Value> object,
                                 const char* name) {
  if (object.IsEmpty() || !object->IsObject()) {
    return v8::Local<v8::Value>();
  }
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Value> value;
  if (!object.As<v8::Object>()
           ->Get(isolate->GetCurrentContext(), V8AtomicString(isolate, name))
           .ToLocal(&value)) {
    return v8::Local<v8::Value>();
  }
  return value;
}

// Whether `memory` is at its declared maximum, so it can never grow, as
// WebAssembly.Memory.prototype.type() reports it: {minimum: its current size,
// maximum: its declared maximum}. That needs V8's type reflection, which
// Cobalt enables (--experimental-wasm-type-reflection). False if type() is
// unavailable or reports anything else; then the env looks the memory up on
// every call.
bool IsMemoryAtMaximum(v8::Isolate* isolate,
                       v8::Local<v8::WasmMemoryObject> memory) {
  // Page script could make any step throw.
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  // WebAssembly.Memory.prototype.type rather than memory.type, which is
  // easier for page script to replace. (Both can be; a wrong answer only
  // makes the env's cache stale, never unsafe.)
  v8::Local<v8::Value> type_function = GetProperty(
      isolate,
      GetProperty(
          isolate,
          GetProperty(isolate,
                      GetProperty(isolate, context->Global(), "WebAssembly"),
                      "Memory"),
          "prototype"),
      "type");
  v8::Local<v8::Value> type;
  if (type_function.IsEmpty() || !type_function->IsFunction() ||
      !type_function.As<v8::Function>()
           ->Call(context, memory, 0, nullptr)
           .ToLocal(&type)) {
    return false;
  }
  // Numbers for a 32-bit memory; a 64-bit memory's are BigInts, not cached.
  v8::Local<v8::Value> minimum = GetProperty(isolate, type, "minimum");
  v8::Local<v8::Value> maximum = GetProperty(isolate, type, "maximum");
  return !minimum.IsEmpty() && minimum->IsNumber() && !maximum.IsEmpty() &&
         maximum->IsNumber() &&
         minimum.As<v8::Number>()->Value() == maximum.As<v8::Number>()->Value();
}

}  // namespace

// The context's instance: its env and, once instantiated, a weak handle to
// it. Not garbage collected, so that V8's weak callback, and the task it
// posts, can refer to it.
class CobaltWasmContext::Slot {
  USING_FAST_MALLOC(Slot);

 public:
  Slot(std::unique_ptr<CobaltWasmEnv> env,
       base::OnceClosure on_instance_collected)
      : env_(std::move(env)),
        on_instance_collected_(std::move(on_instance_collected)) {
    weak_this_ = weak_factory_.GetWeakPtr();
  }
  Slot(const Slot&) = delete;
  Slot& operator=(const Slot&) = delete;
  ~Slot() = default;

  CobaltWasmEnv& env() { return *env_; }
  bool has_instance() const { return tracking_; }

  // Tracks `instance` without keeping it alive. Once V8 has collected it,
  // runs the instance-collected callback from a task, unless this slot is
  // freed first.
  void TrackInstance(v8::Isolate* isolate, v8::Local<v8::Object> instance) {
    tracking_ = true;
    instance_.Reset(isolate, instance);
    instance_.SetWeak(this, &Slot::OnCollected,
                      v8::WeakCallbackType::kParameter);
  }

 private:
  static void OnCollected(const v8::WeakCallbackInfo<Slot>& info) {
    // The slot is alive: freeing it resets `instance_`, which cancels this.
    Slot* slot = info.GetParameter();
    slot->instance_.Reset();
    // Frees the env from a task: shutting it down runs observers' code, which
    // mustn't run inside a GC callback. Posting touches neither V8 nor
    // Oilpan, and the weak pointer drops the task if the slot is freed first.
    slot->env_->PostTask(FROM_HERE, WTF::BindOnce(&Slot::RunInstanceCollected,
                                                  slot->weak_this_));
  }

  void RunInstanceCollected(cobalt::wasm::WasmEnv& /*env*/) {
    std::move(on_instance_collected_).Run();
  }

  const std::unique_ptr<CobaltWasmEnv> env_;
  base::OnceClosure on_instance_collected_;
  bool tracking_ = false;
  // Weak, once tracking.
  v8::Global<v8::Object> instance_;
  // Set once in the constructor, so the weak callback copies it instead of
  // creating a weak pointer during garbage collection.
  base::WeakPtr<Slot> weak_this_;

  base::WeakPtrFactory<Slot> weak_factory_{this};
};

// static
const char CobaltWasmContext::kSupplementName[] = "CobaltWasmContext";

// static
CobaltWasmContext& CobaltWasmContext::From(ExecutionContext& context) {
  CobaltWasmContext* supplement =
      Supplement<ExecutionContext>::From<CobaltWasmContext>(context);
  if (!supplement) {
    supplement = MakeGarbageCollected<CobaltWasmContext>(context);
    Supplement<ExecutionContext>::ProvideTo(context, supplement);
  }
  return *supplement;
}

CobaltWasmContext::CobaltWasmContext(ExecutionContext& context)
    : Supplement<ExecutionContext>(context),
      ExecutionContextLifecycleObserver(&context) {}

CobaltWasmContext::~CobaltWasmContext() {
  // ContextDestroyed() freed the slot before the context, which owns this,
  // could be collected. Freeing it here instead would touch V8 and run
  // observers during garbage collection.
  DCHECK(!slot_);
}

CobaltWasmEnv* CobaltWasmContext::CreateEnv(v8::Isolate* isolate) {
  ExecutionContext* context = GetExecutionContext();
  if (destroyed_ || !context) {
    V8ThrowException::ThrowTypeError(isolate,
                                     "The execution context is destroyed.");
    return nullptr;
  }
  if (slot_) {
    V8ThrowDOMException::Throw(isolate, DOMExceptionCode::kInvalidStateError,
                               "one instance per thread");
    return nullptr;
  }
  slot_ = std::make_unique<Slot>(
      std::make_unique<CobaltWasmEnv>(
          isolate, context->GetTaskRunner(TaskType::kInternalDefault)),
      WTF::BindOnce(&CobaltWasmContext::OnInstanceCollected,
                    WrapWeakPersistent(this)));
  return &slot_->env();
}

void CobaltWasmContext::OnInstantiated(v8::Isolate* isolate,
                                       v8::Local<v8::Value> result) {
  if (!slot_ || slot_->has_instance()) {
    return;
  }
  // {module, instance} for bytes; the Instance itself for a Module. Only an
  // own property counts: an Instance has none, and page script could define
  // one on a prototype.
  v8::Local<v8::Value> instance = result;
  v8::Local<v8::String> instance_name = V8AtomicString(isolate, "instance");
  if (result->IsObject() &&
      result.As<v8::Object>()
          ->HasOwnProperty(isolate->GetCurrentContext(), instance_name)
          .FromMaybe(false)) {
    instance = GetProperty(isolate, result, "instance");
  }
  if (instance.IsEmpty()) {
    return;
  }
  if (!instance->IsObject()) {
    // Only a replaced WebAssembly.instantiate resolves with something else.
    // With nothing to track, the env stays until the context is destroyed.
    return;
  }
  slot_->TrackInstance(isolate, instance.As<v8::Object>());
  v8::Local<v8::Value> memory =
      GetProperty(isolate, GetProperty(isolate, instance, "exports"), "memory");
  if (!memory.IsEmpty() && memory->IsWasmMemoryObject()) {
    v8::Local<v8::WasmMemoryObject> wasm_memory =
        memory.As<v8::WasmMemoryObject>();
    // Before touching the slot again: this may run page script (a replaced
    // type() or getters), which could, e.g., destroy the context.
    const bool fixed = IsMemoryAtMaximum(isolate, wasm_memory);
    if (slot_) {
      slot_->env().AttachMemory(wasm_memory, fixed);
    }
  }
}

void CobaltWasmContext::OnInstantiateFailed() {
  if (slot_ && !slot_->has_instance()) {
    // Moved out first: freeing the env runs observers' code.
    std::unique_ptr<Slot> slot = std::move(slot_);
  }
}

void CobaltWasmContext::OnInstanceCollected() {
  // Runs only while the slot that tracked the instance is alive, and there's
  // one slot at a time.
  std::unique_ptr<Slot> slot = std::move(slot_);
}

CobaltWasmEnv* CobaltWasmContext::env_for_testing() const {
  return slot_ ? &slot_->env() : nullptr;
}

void CobaltWasmContext::ContextDestroyed() {
  destroyed_ = true;
  std::unique_ptr<Slot> slot = std::move(slot_);
}

void CobaltWasmContext::Trace(Visitor* visitor) const {
  Supplement<ExecutionContext>::Trace(visitor);
  ExecutionContextLifecycleObserver::Trace(visitor);
}

}  // namespace blink
