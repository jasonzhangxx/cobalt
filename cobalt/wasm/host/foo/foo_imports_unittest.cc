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

#include <stdint.h>

#include <limits>

#include "base/test/task_environment.h"
#include "cobalt/wasm/host_imports.h"
#include "cobalt/wasm/test/fake_wasm_env.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace cobalt {
namespace wasm {
namespace {

constexpr int32_t kMin = std::numeric_limits<int32_t>::min();
constexpr int32_t kMax = std::numeric_limits<int32_t>::max();

class FooImportsTest : public testing::Test {
 protected:
  base::test::TaskEnvironment task_environment_;
  test::FakeWasmEnv env_;
};

TEST_F(FooImportsTest, BooAddsAndWraps) {
  EXPECT_EQ(5, host::cobalt_foo_boo(env_, 2, 3));
  EXPECT_EQ(0, host::cobalt_foo_boo(env_, 0, 0));
  EXPECT_EQ(-2, host::cobalt_foo_boo(env_, -1, -1));
  EXPECT_EQ(kMin, host::cobalt_foo_boo(env_, kMax, 1));
  EXPECT_EQ(kMax, host::cobalt_foo_boo(env_, kMin, -1));
  EXPECT_EQ(-2, host::cobalt_foo_boo(env_, kMax, kMax));
  EXPECT_EQ(0, host::cobalt_foo_boo(env_, kMin, kMin));
}

TEST_F(FooImportsTest, FooReturns) {
  host::cobalt_foo_foo(env_);
}

}  // namespace
}  // namespace wasm
}  // namespace cobalt
