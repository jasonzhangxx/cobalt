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

#include <stdint.h>
#include <string.h>

#include <memory>
#include <vector>

#include "base/containers/span.h"
#include "cobalt/wasm/wasm_env.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_testing.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/testing/wasm_binding_test_helpers.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/testing/wasm_test_helpers.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/wasm_bind.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/wasm_import_registry.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-wasm.h"

namespace blink {
namespace {

using wasm_test::ModuleOptions;
using wasm_test::ScopedV8Flags;
using wasm_test::ValType;

constexpr uint32_t kPageSize = 64 * 1024;

// A test import that reads guest memory: the sum of the bytes at [ptr, ptr +
// len), or -1 if the range isn't in guest memory.
int32_t TestSum(cobalt::wasm::WasmEnv& env, uint32_t ptr, uint32_t len) {
  base::span<uint8_t> bytes = env.GetMemory(ptr, len);
  if (bytes.empty() && len) {
    return -1;
  }
  int32_t sum = 0;
  for (uint8_t byte : bytes) {
    sum += byte;
  }
  return sum;
}

base::span<const WasmImport> TestImports() {
  static const WasmImport kImports[] = {
      COBALT_WASM_BIND("cobalt_test", "sum", TestSum),
  };
  return kImports;
}

class CobaltWasmEnvTest : public wasm_test::WasmBindingTest {
 protected:
  void TearDown() override {
    env_.reset();
    wasm_test::WasmBindingTest::TearDown();
  }

  CobaltWasmEnv& env() {
    if (!env_) {
      env_ = CreateEnv();
    }
    return *env_;
  }

  // Instantiates a module that imports cobalt_test.sum and exports a memory,
  // and attaches the memory to the env, as CobaltWasmContext does.
  v8::Local<v8::Object> InstantiateWithMemory(const ModuleOptions& options,
                                              bool fixed = false) {
    v8::Local<v8::Object> exports = Instantiate(
        BuildWasmImportObject(context(), env().data(), TestImports())
            .ToLocalChecked(),
        {{"cobalt_test",
          "sum",
          {ValType::kI32, ValType::kI32},
          {ValType::kI32}}},
        options);
    memory_ = GetObject(exports, "memory").As<v8::WasmMemoryObject>();
    env().AttachMemory(memory_, fixed);
    return exports;
  }

  // Writes `bytes` at `offset` of the current memory, as the guest would.
  void Write(uint32_t offset, std::vector<uint8_t> bytes) {
    v8::Local<v8::ArrayBuffer> buffer = memory_->Buffer();
    ASSERT_LE(offset + bytes.size(), buffer->ByteLength());
    memcpy(static_cast<uint8_t*>(buffer->Data()) + offset, bytes.data(),
           bytes.size());
  }

  void Grow(uint32_t pages) {
    Call(memory_, "grow", {I32(static_cast<int32_t>(pages))});
  }

  int32_t Sum(v8::Local<v8::Object> exports, uint32_t ptr, uint32_t len) {
    return ToInt32(
        Call(exports, "call_sum",
             {I32(static_cast<int32_t>(ptr)), I32(static_cast<int32_t>(len))}));
  }

  std::unique_ptr<CobaltWasmEnv> env_;
  v8::Local<v8::WasmMemoryObject> memory_;
};

TEST_F(CobaltWasmEnvTest, FromDataFindsTheEnv) {
  V8TestingScope scope;
  EXPECT_EQ(&env(), CobaltWasmEnv::FromData(env().data()));
  // data() returns the same object every time.
  EXPECT_TRUE(env().data()->StrictEquals(env().data()));
  EXPECT_EQ(nullptr, CobaltWasmEnv::FromData(v8::Local<v8::Value>()));
  EXPECT_EQ(nullptr, CobaltWasmEnv::FromData(v8::Undefined(isolate())));
  EXPECT_EQ(nullptr, CobaltWasmEnv::FromData(I32(1)));
}

TEST_F(CobaltWasmEnvTest, HasNoMemoryUntilAttached) {
  V8TestingScope scope;
  EXPECT_FALSE(env().has_memory());
  EXPECT_TRUE(env().GetMemory(0, 1).empty());
}

TEST_F(CobaltWasmEnvTest, FixedSizeMemoryIsBoundsChecked) {
  V8TestingScope scope;
  v8::Local<v8::Object> exports = InstantiateWithMemory(
      ModuleOptions{.tag = "fixed", .memory_pages = 1, .memory_max_pages = 1});
  EXPECT_TRUE(env().has_memory());

  Write(100, {1, 2, 3, 4});
  EXPECT_EQ(10, Sum(exports, 100, 4));
  EXPECT_EQ(0, Sum(exports, kPageSize, 0));       // Empty, at the end.
  EXPECT_EQ(-1, Sum(exports, kPageSize - 1, 2));  // Past the end.
  EXPECT_EQ(-1, Sum(exports, 0xffffffff, 2));     // Would overflow 32 bits.
}

TEST_F(CobaltWasmEnvTest, GrowableMemorySeesGrowth) {
  V8TestingScope scope;
  v8::Local<v8::Object> exports = InstantiateWithMemory(ModuleOptions{
      .tag = "growable", .memory_pages = 1, .memory_max_pages = 4});

  EXPECT_EQ(-1, Sum(exports, kPageSize, 4));
  Grow(1);
  Write(kPageSize, {5, 6});
  EXPECT_EQ(11, Sum(exports, kPageSize, 2));
}

TEST_F(CobaltWasmEnvTest, MemoryWithoutMaximumIsGrowable) {
  V8TestingScope scope;
  v8::Local<v8::Object> exports =
      InstantiateWithMemory(ModuleOptions{.tag = "no-max", .memory_pages = 1});
  Grow(2);
  Write(2 * kPageSize, {7});
  EXPECT_EQ(7, Sum(exports, 2 * kPageSize, 1));
}

TEST_F(CobaltWasmEnvTest, MovedMemoryIsReadFromItsNewLocation) {
  // Makes every memory.grow allocate a new backing store and copy into it.
  ScopedV8Flags flags("--stress-wasm-memory-moving",
                      "--no-stress-wasm-memory-moving");
  V8TestingScope scope;
  v8::Local<v8::Object> exports = InstantiateWithMemory(
      ModuleOptions{.tag = "moving", .memory_pages = 1, .memory_max_pages = 4});
  Write(0, {9});
  base::span<uint8_t> before = env().GetMemory(0, 1);
  ASSERT_EQ(1u, before.size());
  const uint8_t* old_base = before.data();

  Grow(1);
  base::span<uint8_t> after = env().GetMemory(0, 1);
  ASSERT_EQ(1u, after.size());
  // The contents were copied, so reading through the env sees them, and
  // writes to the new location.
  EXPECT_EQ(9, Sum(exports, 0, 1));
  Write(0, {3});
  EXPECT_EQ(3, Sum(exports, 0, 1));
  // If V8 did move it, the env reads the new location.
  if (after.data() != old_base) {
    EXPECT_EQ(memory_->Buffer()->Data(), after.data());
  }
}

TEST_F(CobaltWasmEnvTest, ShutdownReleasesTheMemory) {
  V8TestingScope scope;
  InstantiateWithMemory(ModuleOptions{
      .tag = "shutdown", .memory_pages = 1, .memory_max_pages = 1});
  env().Shutdown();
  EXPECT_FALSE(env().has_memory());
  EXPECT_TRUE(env().GetMemory(0, 1).empty());
  // Attaching after shutdown does nothing.
  env().AttachMemory(memory_);
  EXPECT_FALSE(env().has_memory());
}

TEST_F(CobaltWasmEnvTest, FixedMemoryIsCached) {
  V8TestingScope scope;
  v8::Local<v8::Object> exports = InstantiateWithMemory(
      ModuleOptions{.tag = "cached", .memory_pages = 1, .memory_max_pages = 1},
      /*fixed=*/true);
  EXPECT_TRUE(env().is_memory_cached());

  Write(100, {1, 2, 3, 4});
  EXPECT_EQ(10, Sum(exports, 100, 4));
  EXPECT_EQ(0, Sum(exports, kPageSize, 0));       // Empty, at the end.
  EXPECT_EQ(-1, Sum(exports, kPageSize - 1, 2));  // Past the end.
  EXPECT_EQ(-1, Sum(exports, 0xffffffff, 2));     // Would overflow 32 bits.
  // Host writes reach the guest's memory.
  base::span<uint8_t> bytes = env().GetMemory(200, 1);
  ASSERT_EQ(1u, bytes.size());
  bytes[0] = 9;
  EXPECT_EQ(9, Sum(exports, 200, 1));

  env().Shutdown();
  EXPECT_FALSE(env().is_memory_cached());
  EXPECT_TRUE(env().GetMemory(100, 4).empty());
}

TEST_F(CobaltWasmEnvTest, MemoryThatMayGrowIsNotCached) {
  V8TestingScope scope;
  v8::Local<v8::Object> exports = InstantiateWithMemory(ModuleOptions{
      .tag = "not-cached", .memory_pages = 1, .memory_max_pages = 4});
  EXPECT_FALSE(env().is_memory_cached());
  Grow(1);
  Write(kPageSize, {5, 6});
  EXPECT_EQ(11, Sum(exports, kPageSize, 2));
}

}  // namespace
}  // namespace blink
