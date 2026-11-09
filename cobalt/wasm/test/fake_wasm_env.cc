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

#include "cobalt/wasm/test/fake_wasm_env.h"

#include "base/task/single_thread_task_runner.h"

namespace cobalt {
namespace wasm {
namespace test {

FakeWasmEnv::FakeWasmEnv(size_t memory_size)
    : WasmEnv(base::SingleThreadTaskRunner::GetCurrentDefault()),
      memory_(memory_size) {}

FakeWasmEnv::~FakeWasmEnv() {
  Shutdown();
}

base::span<uint8_t> FakeWasmEnv::GetMemory(uint32_t ptr, uint32_t len) {
  if (static_cast<uint64_t>(ptr) + len > memory_.size()) {
    return {};
  }
  return base::span(memory_).subspan(ptr, len);
}

void FakeWasmEnv::Shutdown() {
  if (has_shut_down()) {
    return;
  }
  WasmEnv::Shutdown();
  memory_.clear();
  ++memory_releases_;
}

}  // namespace test
}  // namespace wasm
}  // namespace cobalt
