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

#include "third_party/blink/renderer/modules/cobalt/wasm/wasm_bind.h"

#include <stdint.h>

#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "cobalt/wasm/wasm_env.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_testing.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_env.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/testing/wasm_binding_test_helpers.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/testing/wasm_test_helpers.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/wasm_import_registry.h"
#include "third_party/blink/renderer/platform/bindings/v8_binding.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace blink {
namespace {

using cobalt::wasm::WasmEnv;
using wasm_test::ImportDecl;
using wasm_test::ModuleOptions;
using wasm_test::ValType;

// Test-only host functions, one per ABI type.

WasmEnv* g_last_env = nullptr;

void TestNoop(WasmEnv& env) {
  g_last_env = &env;
}

int32_t TestAdd(WasmEnv& env, int32_t a, int32_t b) {
  g_last_env = &env;
  return static_cast<int32_t>(static_cast<uint32_t>(a) +
                              static_cast<uint32_t>(b));
}

uint32_t TestU32(WasmEnv& env, uint32_t x) {
  g_last_env = &env;
  return x + 1;
}

int64_t TestI64(WasmEnv& env, int64_t a, int64_t b) {
  g_last_env = &env;
  return static_cast<int64_t>(static_cast<uint64_t>(a) +
                              static_cast<uint64_t>(b));
}

uint64_t TestU64(WasmEnv& env, uint64_t x) {
  g_last_env = &env;
  return x + 1;
}

float TestF32(WasmEnv& env, float x) {
  g_last_env = &env;
  return x * 2;
}

double TestF64(WasmEnv& env, double x, double y) {
  g_last_env = &env;
  return x * y;
}

base::span<const WasmImport> TestImports() {
  static const WasmImport kTestImports[] = {
      COBALT_WASM_BIND("cobalt_test", "noop", TestNoop),
      COBALT_WASM_BIND("cobalt_test", "add", TestAdd),
      COBALT_WASM_BIND("cobalt_test", "u32", TestU32),
      COBALT_WASM_BIND("cobalt_test", "i64", TestI64),
      COBALT_WASM_BIND("cobalt_test", "u64", TestU64),
      COBALT_WASM_BIND("cobalt_test", "f32", TestF32),
      COBALT_WASM_BIND("cobalt_test", "f64", TestF64),
      COBALT_WASM_BIND("cobalt_other", "add", TestAdd),
  };
  return kTestImports;
}

// Every test import, declared with the Wasm type its fast path expects.
std::vector<ImportDecl> MatchingDecls() {
  return {
      {"cobalt_test", "noop", {}, {}},
      {"cobalt_test", "add", {ValType::kI32, ValType::kI32}, {ValType::kI32}},
      {"cobalt_test", "u32", {ValType::kI32}, {ValType::kI32}},
      {"cobalt_test", "i64", {ValType::kI64, ValType::kI64}, {ValType::kI64}},
      {"cobalt_test", "u64", {ValType::kI64}, {ValType::kI64}},
      {"cobalt_test", "f32", {ValType::kF32}, {ValType::kF32}},
      {"cobalt_test", "f64", {ValType::kF64, ValType::kF64}, {ValType::kF64}},
  };
}

class WasmBindTest : public wasm_test::WasmBindingTest {
 protected:
  void SetUp() override {
    wasm_test::WasmBindingTest::SetUp();
    g_last_env = nullptr;
  }

  void TearDown() override {
    env_.reset();
    wasm_test::WasmBindingTest::TearDown();
  }

  // The test's env, created on first use, in the test's V8TestingScope.
  CobaltWasmEnv& env() {
    if (!env_) {
      env_ = CreateEnv();
    }
    return *env_;
  }

  v8::Local<v8::Object> NewImportObject(CobaltWasmEnv& env) {
    return BuildWasmImportObject(context(), env.data(), TestImports())
        .ToLocalChecked();
  }

  v8::Local<v8::Object> InstantiateMatching(const std::string& tag) {
    ModuleOptions options;
    options.tag = tag;
    return Instantiate(NewImportObject(env()), MatchingDecls(), options);
  }

  double ToNumber(v8::Local<v8::Value> value) {
    EXPECT_TRUE(value->IsNumber());
    return value->NumberValue(context()).FromMaybe(-1);
  }

  int64_t ToInt64(v8::Local<v8::Value> value) {
    EXPECT_TRUE(value->IsBigInt());
    return value->IsBigInt() ? value.As<v8::BigInt>()->Int64Value() : -1;
  }

  // Calls each export of a MatchingDecls() module and checks the results.
  // Makes 8 import calls.
  void CallAllAndCheckResults(v8::Local<v8::Object> exports) {
    EXPECT_TRUE(Call(exports, "call_noop")->IsUndefined());
    EXPECT_EQ(5, ToInt32(Call(exports, "call_add", {I32(2), I32(3)})));
    EXPECT_EQ(
        std::numeric_limits<int32_t>::min(),
        ToInt32(Call(exports, "call_add",
                     {I32(std::numeric_limits<int32_t>::max()), I32(1)})));
    // uint32_t 0xfffffffe + 1 = 0xffffffff, which is -1 as a Wasm i32.
    EXPECT_EQ(-1, ToInt32(Call(exports, "call_u32", {I32(-2)})));
    EXPECT_EQ(
        int64_t{1} << 40,
        ToInt64(Call(exports, "call_i64",
                     {BigInt(int64_t{1} << 39), BigInt(int64_t{1} << 39)})));
    // uint64_t max + 1 wraps to 0.
    EXPECT_EQ(0, ToInt64(Call(exports, "call_u64", {BigInt(-1)})));
    EXPECT_EQ(3.0, ToNumber(Call(exports, "call_f32",
                                 {v8::Number::New(isolate(), 1.5)})));
    EXPECT_EQ(7.5, ToNumber(Call(exports, "call_f64",
                                 {v8::Number::New(isolate(), 2.5),
                                  v8::Number::New(isolate(), 3)})));
    EXPECT_EQ(&env(), g_last_env);
  }

  std::unique_ptr<CobaltWasmEnv> env_;
};

TEST_F(WasmBindTest, CFunctionsMatchTheWasmTypes) {
  base::span<const WasmImport> imports = TestImports();
  for (const WasmImport& import : imports) {
    ASSERT_TRUE(import.fast) << import.name;
    ASSERT_TRUE(import.slow) << import.name;
  }
  const WasmImport& add = imports[1];
  // The receiver, two int32 arguments; the options aren't counted.
  ASSERT_EQ(3u, add.fast->ArgumentCount());
  EXPECT_EQ(v8::CTypeInfo::Type::kInt32, add.fast->ArgumentInfo(1).GetType());
  EXPECT_EQ(v8::CTypeInfo::Type::kInt32, add.fast->ReturnInfo().GetType());
  EXPECT_EQ(v8::CFunctionInfo::Int64Representation::kBigInt,
            add.fast->GetInt64Representation());
  // 64-bit integers need the BigInt representation to match Wasm i64.
  const WasmImport& i64 = imports[3];
  EXPECT_EQ(v8::CTypeInfo::Type::kInt64, i64.fast->ArgumentInfo(1).GetType());
  EXPECT_EQ(v8::CFunctionInfo::Int64Representation::kBigInt,
            i64.fast->GetInt64Representation());
  const WasmImport& u64 = imports[4];
  EXPECT_EQ(v8::CTypeInfo::Type::kUint64, u64.fast->ReturnInfo().GetType());
  EXPECT_EQ(v8::CFunctionInfo::Int64Representation::kBigInt,
            u64.fast->GetInt64Representation());
}

TEST_F(WasmBindTest, WasmCallsReachTheHostWithTheEnv) {
  V8TestingScope scope;
  CallAllAndCheckResults(InstantiateMatching("matching"));
}

TEST_F(WasmBindTest, MismatchedImportTypesLinkAndConvert) {
  V8TestingScope scope;
  ModuleOptions options;
  options.tag = "mismatched";
  v8::Local<v8::Object> exports =
      Instantiate(NewImportObject(env()),
                  {
                      {"cobalt_test", "noop", {ValType::kI32}, {}},
                      {"cobalt_test", "add", {ValType::kI32}, {ValType::kI32}},
                      {"cobalt_test",
                       "f64",
                       {ValType::kF64, ValType::kF64},
                       {ValType::kI32}},
                  },
                  options);
  EXPECT_TRUE(Call(exports, "call_noop", {I32(1)})->IsUndefined());
  // The missing second argument is undefined, which converts to 0.
  EXPECT_EQ(7, ToInt32(Call(exports, "call_add", {I32(7)})));
  // The f64 result 7.5 converts to the declared i32: 7.
  EXPECT_EQ(7, ToInt32(Call(exports, "call_f64",
                            {v8::Number::New(isolate(), 2.5),
                             v8::Number::New(isolate(), 3)})));
  EXPECT_EQ(&env(), g_last_env);
}

TEST_F(WasmBindTest, JavaScriptCallsReachTheHostWithTheEnv) {
  V8TestingScope scope;
  v8::Local<v8::Object> test = GetObject(NewImportObject(env()), "cobalt_test");
  EXPECT_EQ(5, ToInt32(Call(test, "add", {I32(2), I32(3)})));
  // Arguments convert as ToInt32 would.
  EXPECT_EQ(5, ToInt32(Call(test, "add", {Eval("'2'"), Eval("3.9")})));
  EXPECT_EQ(10, ToInt64(Call(test, "i64", {BigInt(4), BigInt(6)})));
  EXPECT_EQ(&env(), g_last_env);
}

TEST_F(WasmBindTest, ArgumentConversionStopsAtTheFirstThrow) {
  V8TestingScope scope;
  v8::Local<v8::Object> test = GetObject(NewImportObject(env()), "cobalt_test");
  v8::Local<v8::Value> second =
      Eval("({valueOf() { globalThis.secondConverted = true; return 1; }})");

  // A BigInt doesn't convert to int32.
  CallExpectingTypeError(test, "add", {BigInt(1), second});
  EXPECT_TRUE(Eval("globalThis.secondConverted")->IsUndefined());

  std::string message = CallExpectingTypeError(
      test, "add",
      {Eval("({valueOf() { throw new TypeError('first'); }})"), second});
  EXPECT_NE(std::string::npos, message.find("first")) << message;
  EXPECT_TRUE(Eval("globalThis.secondConverted")->IsUndefined());

  // A Number doesn't convert to a BigInt (i64).
  CallExpectingTypeError(test, "i64", {I32(1), BigInt(2)});

  // Conversions that don't throw still run, in order.
  EXPECT_EQ(3, ToInt32(Call(test, "add", {Eval("'2'"), second})));
  EXPECT_TRUE(Eval("globalThis.secondConverted")->IsTrue());
}

TEST_F(WasmBindTest, UnconvertibleWasmArgumentsThrow) {
  // A module may declare `add` with i64 parameters: V8 then passes BigInts,
  // which don't convert to int32.
  V8TestingScope scope;
  ModuleOptions options;
  options.tag = "i64-params";
  v8::Local<v8::Object> exports = Instantiate(
      NewImportObject(env()),
      {{"cobalt_test", "add", {ValType::kI64, ValType::kI64}, {ValType::kI32}}},
      options);
  CallExpectingTypeError(exports, "call_add", {BigInt(1), BigInt(2)});
  EXPECT_EQ(nullptr, g_last_env);
}

TEST_F(WasmBindTest, ImportsWithoutAnEnvReturnZeroWithoutCalling) {
  V8TestingScope scope;
  // Data that isn't an env's, e.g. undefined.
  v8::Local<v8::Object> import_object =
      BuildWasmImportObject(context(), v8::Undefined(isolate()), TestImports())
          .ToLocalChecked();
  v8::Local<v8::Object> exports = Instantiate(import_object, MatchingDecls(),
                                              ModuleOptions{.tag = "no-env"});

  // From Wasm (the fast entry point).
  EXPECT_TRUE(Call(exports, "call_noop")->IsUndefined());
  EXPECT_EQ(0, ToInt32(Call(exports, "call_add", {I32(2), I32(3)})));
  EXPECT_EQ(0, ToInt64(Call(exports, "call_i64", {BigInt(4), BigInt(6)})));
  EXPECT_EQ(0.0, ToNumber(Call(exports, "call_f64",
                               {v8::Number::New(isolate(), 2.5),
                                v8::Number::New(isolate(), 3)})));
  // From JavaScript (the slow entry point).
  v8::Local<v8::Object> test = GetObject(import_object, "cobalt_test");
  EXPECT_TRUE(Call(test, "noop")->IsUndefined());
  EXPECT_EQ(0, ToInt32(Call(test, "add", {I32(2), I32(3)})));
  EXPECT_EQ(0, ToInt64(Call(test, "i64", {BigInt(4), BigInt(6)})));

  EXPECT_EQ(nullptr, g_last_env);
}

TEST_F(WasmBindTest, EachInstanceGetsItsOwnEnv) {
  V8TestingScope scope;
  std::unique_ptr<CobaltWasmEnv> other_env = CreateEnv();
  v8::Local<v8::Object> first = InstantiateMatching("first");
  v8::Local<v8::Object> second =
      Instantiate(NewImportObject(*other_env), MatchingDecls(),
                  ModuleOptions{.tag = "2nd"});

  Call(first, "call_noop");
  EXPECT_EQ(&env(), g_last_env);
  Call(second, "call_noop");
  EXPECT_EQ(other_env.get(), g_last_env);
  Call(first, "call_noop");
  EXPECT_EQ(&env(), g_last_env);
}

TEST_F(WasmBindTest, ImportObjectHasEveryModuleAndFunction) {
  V8TestingScope scope;
  v8::Local<v8::Object> import_object = NewImportObject(env());
  EXPECT_EQ((std::vector<std::string>{"cobalt_test", "cobalt_other"}),
            OwnPropertyNames(import_object));
  EXPECT_EQ((std::vector<std::string>{"noop", "add", "u32", "i64", "u64", "f32",
                                      "f64"}),
            OwnPropertyNames(GetObject(import_object, "cobalt_test")));
  EXPECT_EQ((std::vector<std::string>{"add"}),
            OwnPropertyNames(GetObject(import_object, "cobalt_other")));
}

TEST_F(WasmBindTest, ImportFunctionsHaveNameAndLengthAndArentConstructors) {
  V8TestingScope scope;
  v8::Local<v8::Object> test = GetObject(NewImportObject(env()), "cobalt_test");
  v8::Local<v8::Object> add = GetObject(test, "add");
  ASSERT_TRUE(add->IsFunction());
  EXPECT_EQ("add", ToStdString(add.As<v8::Function>()->GetName()));
  EXPECT_EQ(
      2,
      ToInt32(
          add->Get(context(), V8String(isolate(), "length")).ToLocalChecked()));
  EXPECT_EQ(0, ToInt32(GetObject(test, "noop")
                           ->Get(context(), V8String(isolate(), "length"))
                           .ToLocalChecked()));
  v8::TryCatch try_catch(isolate());
  EXPECT_TRUE(add.As<v8::Function>()->NewInstance(context()).IsEmpty());
  EXPECT_TRUE(try_catch.HasCaught());
}

TEST_F(WasmBindTest, ImportObjectsAreNewPerInstance) {
  V8TestingScope scope;
  v8::Local<v8::Object> first = NewImportObject(env());
  v8::Local<v8::Object> second = NewImportObject(env());
  EXPECT_FALSE(first->StrictEquals(second));
  // The functions carry the instance's env, so they're per instance too.
  EXPECT_FALSE(
      GetObject(GetObject(first, "cobalt_test"), "add")
          ->StrictEquals(GetObject(GetObject(second, "cobalt_test"), "add")));
}

}  // namespace
}  // namespace blink
