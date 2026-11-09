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

#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_env.h"

#include <utility>

#include "base/compiler_specific.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-external.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"
#include "v8/include/v8-wasm.h"

namespace blink {

CobaltWasmEnv::CobaltWasmEnv(
    v8::Isolate* isolate,
    scoped_refptr<base::SingleThreadTaskRunner> task_runner)
    : cobalt::wasm::WasmEnv(std::move(task_runner)), isolate_(isolate) {
  v8::HandleScope handle_scope(isolate_);
  data_.Reset(isolate_, v8::External::New(isolate_, this));
}

CobaltWasmEnv::~CobaltWasmEnv() {
  Shutdown();
}

v8::Local<v8::Value> CobaltWasmEnv::data() const {
  return data_.Get(isolate_);
}

// static
CobaltWasmEnv* CobaltWasmEnv::FromData(v8::Local<v8::Value> data) {
  if (data.IsEmpty() || !data->IsExternal()) {
    return nullptr;
  }
  return static_cast<CobaltWasmEnv*>(data.As<v8::External>()->Value());
}

void CobaltWasmEnv::AttachMemory(v8::Local<v8::WasmMemoryObject> memory,
                                 bool fixed) {
  if (has_shut_down()) {
    return;
  }
  memory_.Reset(isolate_, memory);
  fixed_store_.reset();
  fixed_bytes_ = {};
  if (fixed) {
    // It can't grow, so it never moves. Holding the backing store keeps the
    // cached bytes valid even if it did (e.g. page script made the caller
    // think it was fixed): they'd be stale, never freed.
    fixed_store_ = memory->Buffer()->GetBackingStore();
    // SAFETY: the backing store holds ByteLength() bytes at Data(), and
    // `fixed_store_` keeps them alive.
    fixed_bytes_ =
        UNSAFE_BUFFERS(base::span(static_cast<uint8_t*>(fixed_store_->Data()),
                                  fixed_store_->ByteLength()));
  }
}

base::span<uint8_t> CobaltWasmEnv::GetMemory(uint32_t ptr, uint32_t len) {
  if (fixed_store_) {
    if (static_cast<uint64_t>(ptr) + len > fixed_bytes_.size()) {
      return {};
    }
    return fixed_bytes_.subspan(ptr, len);
  }
  if (memory_.IsEmpty()) {
    return {};
  }
  // The memory may have grown, or moved, since the last call. Reading the
  // current buffer creates handles but doesn't allocate on the JS heap or run
  // JS, so it's allowed in a fast API call.
  v8::HandleScope handle_scope(isolate_);
  v8::Local<v8::ArrayBuffer> buffer = memory_.Get(isolate_)->Buffer();
  uint8_t* base = static_cast<uint8_t*>(buffer->Data());
  size_t size = buffer->ByteLength();
  if (static_cast<uint64_t>(ptr) + len > size || !base) {
    return {};
  }
  // SAFETY: [ptr, ptr + len) is within the guest memory of `size` bytes at
  // `base`, checked above.
  return UNSAFE_BUFFERS(base::span<uint8_t>(base + ptr, len));
}

void CobaltWasmEnv::Shutdown() {
  if (has_shut_down()) {
    return;
  }
  cobalt::wasm::WasmEnv::Shutdown();
  memory_.Reset();
  fixed_store_.reset();
  fixed_bytes_ = {};
}

}  // namespace blink
