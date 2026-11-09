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

#ifndef COBALT_WASM_TEST_FAKE_WASM_ENV_H_
#define COBALT_WASM_TEST_FAKE_WASM_ENV_H_

#include <stdint.h>

#include <vector>

#include "base/containers/span.h"
#include "cobalt/wasm/wasm_env.h"

namespace cobalt {
namespace wasm {
namespace test {

// A WasmEnv for testing host implementations without V8: its guest memory is
// a byte vector, and it runs tasks on the current thread's default task
// runner.
class FakeWasmEnv : public WasmEnv {
 public:
  // `memory_size` bytes of zeroed guest memory.
  explicit FakeWasmEnv(size_t memory_size = 0);
  ~FakeWasmEnv() override;

  std::vector<uint8_t>& memory() { return memory_; }
  // How many times Shutdown() released the memory: at most once.
  int memory_releases() const { return memory_releases_; }

  // WasmEnv:
  base::span<uint8_t> GetMemory(uint32_t ptr, uint32_t len) override;
  void Shutdown() override;

 private:
  std::vector<uint8_t> memory_;
  int memory_releases_ = 0;
};

}  // namespace test
}  // namespace wasm
}  // namespace cobalt

#endif  // COBALT_WASM_TEST_FAKE_WASM_ENV_H_
