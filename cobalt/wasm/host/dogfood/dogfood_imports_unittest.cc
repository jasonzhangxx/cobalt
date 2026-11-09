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

#include "base/test/task_environment.h"
#include "cobalt/wasm/abi/dogfood.h"
#include "cobalt/wasm/host_imports.h"
#include "cobalt/wasm/test/fake_wasm_env.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace cobalt {
namespace wasm {
namespace {

TEST(DogfoodImportsTest, WooReturnsTheAbiValue) {
  base::test::TaskEnvironment task_environment;
  test::FakeWasmEnv env;
  EXPECT_EQ(COBALT_DOGFOOD_WOO_VALUE, host::cobalt_dogfood_woo(env));
  EXPECT_EQ(42, host::cobalt_dogfood_woo(env));
}

}  // namespace
}  // namespace wasm
}  // namespace cobalt
