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

// Tests the import registry and the generated import table
// (cobalt_wasm_import_table): every Cobalt ABI, bound end to end.

#include "third_party/blink/renderer/modules/cobalt/wasm/wasm_import_registry.h"

#include <stdint.h>

#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "cobalt/wasm/abi/dogfood.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_testing.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_env.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/testing/wasm_binding_test_helpers.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/testing/wasm_test_helpers.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/wasm_bind.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace blink {
namespace {

using wasm_test::ModuleOptions;
using wasm_test::ValType;

class WasmImportRegistryTest : public wasm_test::WasmBindingTest {
 protected:
  void TearDown() override {
    env_.reset();
    wasm_test::WasmBindingTest::TearDown();
  }

  // A new import object with every Cobalt import, bound to the test's env.
  v8::Local<v8::Object> NewImportObject() {
    if (!env_) {
      env_ = CreateEnv();
    }
    return BuildWasmImportObject(context(), env_->data()).ToLocalChecked();
  }

  std::unique_ptr<CobaltWasmEnv> env_;
};

TEST(WasmImportRegistryPrefixTest, ReservesTheCobaltPrefix) {
  EXPECT_TRUE(IsReservedWasmImportModule("cobalt_foo"));
  EXPECT_TRUE(IsReservedWasmImportModule("cobalt_not_provided_yet"));
  EXPECT_TRUE(IsReservedWasmImportModule("cobalt_"));
  EXPECT_FALSE(IsReservedWasmImportModule("cobalt"));
  EXPECT_FALSE(IsReservedWasmImportModule("Cobalt_foo"));
  EXPECT_FALSE(IsReservedWasmImportModule("env"));
  EXPECT_FALSE(IsReservedWasmImportModule(""));
}

TEST_F(WasmImportRegistryTest, EveryImportIsReservedAndBound) {
  base::span<const WasmImport> imports = GetCobaltWasmImports();
  ASSERT_FALSE(imports.empty());
  for (const WasmImport& import : imports) {
    EXPECT_TRUE(IsReservedWasmImportModule(import.module)) << import.module;
    EXPECT_TRUE(import.slow) << import.name;
    EXPECT_TRUE(import.fast) << import.name;
  }
}

TEST_F(WasmImportRegistryTest, ImportObjectHasEveryAbi) {
  V8TestingScope scope;
  v8::Local<v8::Object> import_object = NewImportObject();
  EXPECT_EQ((std::vector<std::string>{"cobalt_dogfood", "cobalt_foo"}),
            OwnPropertyNames(import_object));
  EXPECT_EQ((std::vector<std::string>{"foo", "boo"}),
            OwnPropertyNames(GetObject(import_object, "cobalt_foo")));
  EXPECT_EQ((std::vector<std::string>{"woo"}),
            OwnPropertyNames(GetObject(import_object, "cobalt_dogfood")));
}

TEST_F(WasmImportRegistryTest, WasmCallsReachTheHost) {
  V8TestingScope scope;
  v8::Local<v8::Object> exports =
      Instantiate(NewImportObject(),
                  {
                      {"cobalt_foo", "foo", {}, {}},
                      {"cobalt_foo",
                       "boo",
                       {ValType::kI32, ValType::kI32},
                       {ValType::kI32}},
                      {"cobalt_dogfood", "woo", {}, {ValType::kI32}},
                  },
                  ModuleOptions{.tag = "generated"});
  EXPECT_TRUE(Call(exports, "call_foo")->IsUndefined());
  EXPECT_EQ(5, ToInt32(Call(exports, "call_boo", {I32(2), I32(3)})));
  EXPECT_EQ(std::numeric_limits<int32_t>::min(),
            ToInt32(Call(exports, "call_boo",
                         {I32(std::numeric_limits<int32_t>::max()), I32(1)})));
  EXPECT_EQ(COBALT_DOGFOOD_WOO_VALUE, ToInt32(Call(exports, "call_woo")));
}

TEST_F(WasmImportRegistryTest, ModulesMayImportASubset) {
  V8TestingScope scope;
  v8::Local<v8::Object> exports = Instantiate(
      NewImportObject(), {{"cobalt_dogfood", "woo", {}, {ValType::kI32}}},
      ModuleOptions{.tag = "subset"});
  EXPECT_EQ(COBALT_DOGFOOD_WOO_VALUE, ToInt32(Call(exports, "call_woo")));
}

TEST_F(WasmImportRegistryTest, ImportObjectAndModulesHaveNoPrototype) {
  V8TestingScope scope;
  v8::Local<v8::Object> import_object = NewImportObject();
  EXPECT_TRUE(import_object->GetPrototypeV2()->IsNull());
  EXPECT_TRUE(
      GetObject(import_object, "cobalt_foo")->GetPrototypeV2()->IsNull());
}

}  // namespace
}  // namespace blink
