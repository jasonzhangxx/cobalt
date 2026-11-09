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

#ifndef THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_TESTING_WASM_BINDING_TEST_HELPERS_H_
#define THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_TESTING_WASM_BINDING_TEST_HELPERS_H_

#include <stdint.h>

#include <memory>
#include <string>
#include <vector>

#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_env.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/testing/wasm_test_helpers.h"
#include "third_party/blink/renderer/platform/testing/task_environment.h"
#include "v8/include/v8-forward.h"

namespace blink {
namespace wasm_test {

// Sets V8 flags for the scope. blink_unittests lets flags change after
// initialization.
class ScopedV8Flags {
 public:
  ScopedV8Flags(const char* flags, const char* reset_flags);
  ScopedV8Flags(const ScopedV8Flags&) = delete;
  ScopedV8Flags& operator=(const ScopedV8Flags&) = delete;
  ~ScopedV8Flags();

 private:
  const char* const reset_flags_;
};

// A test that instantiates Wasm modules against imports bound with
// COBALT_WASM_BIND. Each test creates a V8TestingScope first; the helpers use
// its isolate and context.
class WasmBindingTest : public testing::Test {
 protected:
  WasmBindingTest();
  ~WasmBindingTest() override;

  v8::Isolate* isolate();
  v8::Local<v8::Context> context();

  // A new env on the test's thread.
  std::unique_ptr<CobaltWasmEnv> CreateEnv();

  // Instantiates a module built by BuildForwardingModule() with
  // `import_object`, and returns its exports. Fails the test if instantiation
  // throws.
  v8::Local<v8::Object> Instantiate(v8::Local<v8::Object> import_object,
                                    const std::vector<ImportDecl>& imports,
                                    const ModuleOptions& options);

  v8::Local<v8::Object> GetObject(v8::Local<v8::Object> object,
                                  const std::string& name);
  std::vector<std::string> OwnPropertyNames(v8::Local<v8::Object> object);

  // Calls `object`.`name` and returns its result. Fails the test if it
  // throws.
  v8::Local<v8::Value> Call(v8::Local<v8::Object> object,
                            const std::string& name,
                            std::vector<v8::Local<v8::Value>> args = {});
  // Calls `object`.`name`, expects a TypeError, and returns its message
  // ("TypeError: ...").
  std::string CallExpectingTypeError(
      v8::Local<v8::Object> object,
      const std::string& name,
      std::vector<v8::Local<v8::Value>> args = {});

  v8::Local<v8::Value> Eval(const std::string& source);
  std::string ToStdString(v8::Local<v8::Value> value);

  v8::Local<v8::Value> I32(int32_t value);
  v8::Local<v8::Value> BigInt(int64_t value);
  int32_t ToInt32(v8::Local<v8::Value> value);

 private:
  test::TaskEnvironment task_environment_;
};

}  // namespace wasm_test
}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_TESTING_WASM_BINDING_TEST_HELPERS_H_
