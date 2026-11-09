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

#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_web_assembly.h"

#include <stdint.h>
#include <string.h>

#include <optional>
#include <string>
#include <vector>

#include "cobalt/wasm/abi/common.h"
#include "cobalt/wasm/abi/dogfood.h"
#include "cobalt/wasm/wasm_env.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "third_party/blink/renderer/bindings/core/v8/script_promise_tester.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_binding_for_testing.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_context.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_env.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/testing/wasm_binding_test_helpers.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/testing/wasm_test_helpers.h"
#include "third_party/blink/renderer/platform/bindings/exception_state.h"
#include "third_party/blink/renderer/platform/bindings/v8_binding.h"
#include "third_party/blink/renderer/platform/heap/thread_state.h"
#include "third_party/blink/renderer/platform/testing/task_environment.h"
#include "third_party/blink/renderer/platform/testing/unit_test_helpers.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-script.h"

namespace blink {
namespace {

using wasm_test::BuildForwardingModule;
using wasm_test::CallFunctionProperty;
using wasm_test::ImportDecl;
using wasm_test::ModuleOptions;
using wasm_test::ValType;

constexpr char kFoo[] = "cobalt_foo";
constexpr char kDogfood[] = "cobalt_dogfood";

// A module that imports from both Cobalt modules and from the page's "env".
std::vector<ImportDecl> MixedImportDecls() {
  return {
      {kFoo, "boo", {ValType::kI32, ValType::kI32}, {ValType::kI32}},
      {kDogfood, "woo", {}, {ValType::kI32}},
      {"env", "add_one", {ValType::kI32}, {ValType::kI32}},
  };
}

std::vector<ImportDecl> CobaltOnlyImportDecls() {
  return {
      {kFoo, "foo", {}, {}},
      {kDogfood, "woo", {}, {ValType::kI32}},
  };
}

class CobaltWebAssemblyTest : public testing::Test {
 protected:
  static v8::Local<v8::Value> Eval(V8TestingScope& scope, const char* source) {
    v8::Local<v8::Context> context = scope.GetContext();
    v8::Local<v8::Script> script =
        v8::Script::Compile(context, V8String(scope.GetIsolate(), source))
            .ToLocalChecked();
    return script->Run(context).ToLocalChecked();
  }

  static ScriptObject EvalObject(V8TestingScope& scope, const char* source) {
    return ScriptObject(scope.GetIsolate(), Eval(scope, source));
  }

  static ScriptValue Bytes(V8TestingScope& scope,
                           const std::vector<uint8_t>& bytes) {
    v8::Local<v8::ArrayBuffer> buffer =
        v8::ArrayBuffer::New(scope.GetIsolate(), bytes.size());
    memcpy(buffer->Data(), bytes.data(), bytes.size());
    return ScriptValue(scope.GetIsolate(), buffer);
  }

  static v8::Local<v8::Object> Get(V8TestingScope& scope,
                                   v8::Local<v8::Value> object,
                                   const char* name) {
    EXPECT_TRUE(object->IsObject()) << name;
    v8::Local<v8::Value> value =
        object.As<v8::Object>()
            ->Get(scope.GetContext(), V8String(scope.GetIsolate(), name))
            .ToLocalChecked();
    EXPECT_TRUE(value->IsObject()) << name;
    return value.As<v8::Object>();
  }

  static int32_t CallInt32(V8TestingScope& scope,
                           v8::Local<v8::Object> exports,
                           const std::string& name,
                           std::vector<int32_t> args = {}) {
    std::vector<v8::Local<v8::Value>> values;
    for (int32_t arg : args) {
      values.push_back(v8::Integer::New(scope.GetIsolate(), arg));
    }
    v8::Local<v8::Value> result;
    if (!CallFunctionProperty(scope.GetContext(), exports, name, values)
             .ToLocal(&result) ||
        !result->IsInt32()) {
      ADD_FAILURE() << "Calling " << name << " failed";
      return -1;
    }
    return result.As<v8::Int32>()->Value();
  }

  // Returns the message of the TypeError `try_catch` caught, or "" if it
  // caught something else.
  static std::string TypeErrorMessage(V8TestingScope& scope,
                                      v8::TryCatch& try_catch) {
    if (!try_catch.HasCaught() || !try_catch.Exception()->IsNativeError()) {
      return std::string();
    }
    v8::Local<v8::Object> error = try_catch.Exception().As<v8::Object>();
    v8::Local<v8::Value> name =
        error->Get(scope.GetContext(), V8String(scope.GetIsolate(), "name"))
            .ToLocalChecked();
    if (ToCoreString(scope.GetIsolate(), name.As<v8::String>()) !=
        "TypeError") {
      return std::string();
    }
    return ToCoreString(scope.GetIsolate(), try_catch.Message()->Get()).Utf8();
  }

  static CobaltWasmContext& WasmContext(V8TestingScope& scope) {
    return CobaltWasmContext::From(*scope.GetExecutionContext());
  }

  // Instantiates `bytes` and waits for the result. Fails the test if it
  // doesn't fulfill.
  static v8::Local<v8::Value> InstantiateAndWait(
      V8TestingScope& scope,
      const std::vector<uint8_t>& bytes) {
    ScriptPromiseTester tester(scope.GetScriptState(),
                               CobaltWebAssembly::instantiate(
                                   scope.GetScriptState(), Bytes(scope, bytes),
                                   scope.GetExceptionState()));
    tester.WaitUntilSettled();
    EXPECT_TRUE(tester.IsFulfilled());
    return tester.Value().V8Value();
  }

  // Expects CobaltWebAssembly.instantiate() to throw "one instance per
  // thread" (which the bindings turn into a rejection).
  static void ExpectOneInstancePerThreadError(V8TestingScope& scope) {
    v8::TryCatch try_catch(scope.GetIsolate());
    ExceptionState exception_state(scope.GetIsolate());
    ScriptPromise<IDLAny> promise = CobaltWebAssembly::instantiate(
        scope.GetScriptState(),
        Bytes(scope, BuildForwardingModule(CobaltOnlyImportDecls())),
        exception_state);
    EXPECT_TRUE(promise.IsEmpty());
    EXPECT_TRUE(exception_state.HadException());
    ASSERT_TRUE(try_catch.HasCaught());
    v8::Local<v8::Value> error = try_catch.Exception();
    ASSERT_TRUE(error->IsObject());
    auto get = [&](const char* name) {
      return ToCoreString(scope.GetIsolate(),
                          error.As<v8::Object>()
                              ->Get(scope.GetContext(),
                                    V8String(scope.GetIsolate(), name))
                              .ToLocalChecked()
                              ->ToString(scope.GetContext())
                              .ToLocalChecked())
          .Utf8();
    };
    EXPECT_EQ("InvalidStateError", get("name"));
    EXPECT_EQ("one instance per thread", get("message"));
  }

  // Collects garbage, then runs the tasks that free what was collected.
  static void CollectGarbage() {
    ThreadState::Current()->CollectAllGarbageForTesting(
        ThreadState::StackState::kNoHeapPointers);
    test::RunPendingTasks();
  }

  test::TaskEnvironment task_environment_;
};

class ShutdownObserver : public cobalt::wasm::WasmEnv::Observer {
 public:
  void OnWasmEnvShutdown(cobalt::wasm::WasmEnv& env) override { shutdowns++; }
  int shutdowns = 0;
};

TEST_F(CobaltWebAssemblyTest, BindsCobaltAndPageImports) {
  V8TestingScope scope;
  ScriptPromiseTester tester(
      scope.GetScriptState(),
      CobaltWebAssembly::instantiate(
          scope.GetScriptState(),
          Bytes(scope, BuildForwardingModule(MixedImportDecls())),
          EvalObject(scope, "({env: {add_one: (x) => x + 1}})"),
          scope.GetExceptionState()));
  tester.WaitUntilSettled();
  ASSERT_TRUE(tester.IsFulfilled());

  v8::Local<v8::Value> result = tester.Value().V8Value();
  Get(scope, result, "module");
  v8::Local<v8::Object> exports =
      Get(scope, Get(scope, result, "instance"), "exports");
  EXPECT_EQ(5, CallInt32(scope, exports, "call_boo", {2, 3}));
  EXPECT_EQ(COBALT_DOGFOOD_WOO_VALUE, CallInt32(scope, exports, "call_woo"));
  EXPECT_EQ(42, CallInt32(scope, exports, "call_add_one", {41}));
}

TEST_F(CobaltWebAssemblyTest, WorksWithoutAnImportObject) {
  V8TestingScope scope;
  ScriptPromiseTester tester(
      scope.GetScriptState(),
      CobaltWebAssembly::instantiate(
          scope.GetScriptState(),
          Bytes(scope, BuildForwardingModule(CobaltOnlyImportDecls())),
          scope.GetExceptionState()));
  tester.WaitUntilSettled();
  ASSERT_TRUE(tester.IsFulfilled());
  v8::Local<v8::Object> exports =
      Get(scope, Get(scope, tester.Value().V8Value(), "instance"), "exports");
  EXPECT_EQ(COBALT_DOGFOOD_WOO_VALUE, CallInt32(scope, exports, "call_woo"));
}

TEST_F(CobaltWebAssemblyTest, InstantiatesACompiledModule) {
  V8TestingScope scope;
  ScriptValue bytes =
      Bytes(scope, BuildForwardingModule(CobaltOnlyImportDecls()));
  v8::Local<v8::Object> global = scope.GetContext()->Global();
  ASSERT_TRUE(global
                  ->Set(scope.GetContext(),
                        V8String(scope.GetIsolate(), "moduleBytes"),
                        bytes.V8Value())
                  .FromJust());
  ScriptValue module(scope.GetIsolate(),
                     Eval(scope, "new WebAssembly.Module(moduleBytes)"));

  ScriptPromiseTester tester(
      scope.GetScriptState(),
      CobaltWebAssembly::instantiate(scope.GetScriptState(), module,
                                     scope.GetExceptionState()));
  tester.WaitUntilSettled();
  ASSERT_TRUE(tester.IsFulfilled());
  // Like WebAssembly.instantiate(module), the result is the Instance.
  v8::Local<v8::Object> exports =
      Get(scope, tester.Value().V8Value(), "exports");
  EXPECT_EQ(COBALT_DOGFOOD_WOO_VALUE, CallInt32(scope, exports, "call_woo"));
}

TEST_F(CobaltWebAssemblyTest, LooksPageImportsUpThroughTheImportObject) {
  V8TestingScope scope;
  ScriptPromiseTester tester(
      scope.GetScriptState(),
      CobaltWebAssembly::instantiate(
          scope.GetScriptState(),
          Bytes(scope, BuildForwardingModule(MixedImportDecls())),
          EvalObject(scope,
                     "Object.create({get env() {"
                     "  return {add_one: (x) => x + 2};"
                     "}})"),
          scope.GetExceptionState()));
  tester.WaitUntilSettled();
  ASSERT_TRUE(tester.IsFulfilled());
  v8::Local<v8::Object> exports =
      Get(scope, Get(scope, tester.Value().V8Value(), "instance"), "exports");
  EXPECT_EQ(3, CallInt32(scope, exports, "call_add_one", {1}));
}

// The object holding Cobalt's import functions must not reach page script,
// e.g. as the receiver of a getter or Proxy trap on the page's import object.
TEST_F(CobaltWebAssemblyTest, PageCodeNeverSeesTheCobaltImports) {
  const char* const kImportObjects[] = {
      "globalThis.importObject = Object.create({get env() {"
      "  globalThis.receivers.push(this);"
      "  return {add_one: (x) => x + 2};"
      "}})",
      "globalThis.importObject = Object.create(new Proxy("
      "  {env: {add_one: (x) => x + 2}},"
      "  {get(target, key, receiver) {"
      "    globalThis.receivers.push(receiver);"
      "    return Reflect.get(target, key, receiver);"
      "  }}))",
  };
  for (const char* import_object : kImportObjects) {
    SCOPED_TRACE(import_object);
    V8TestingScope scope;
    Eval(scope, "globalThis.receivers = []");
    ScriptPromiseTester tester(
        scope.GetScriptState(),
        CobaltWebAssembly::instantiate(
            scope.GetScriptState(),
            Bytes(scope, BuildForwardingModule(MixedImportDecls())),
            EvalObject(scope, import_object), scope.GetExceptionState()));
    tester.WaitUntilSettled();
    ASSERT_TRUE(tester.IsFulfilled());
    v8::Local<v8::Object> exports =
        Get(scope, Get(scope, tester.Value().V8Value(), "instance"), "exports");
    EXPECT_EQ(3, CallInt32(scope, exports, "call_add_one", {1}));
    EXPECT_TRUE(Eval(scope,
                     "receivers.length > 0 &&"
                     "receivers.every((r) => r === importObject)")
                    ->IsTrue());
  }
}

TEST_F(CobaltWebAssemblyTest, RejectsReservedModuleNames) {
  const char* const kImportObjects[] = {
      "({cobalt_foo: {boo: (a, b) => a - b}})",
      "({cobalt_not_provided_yet: {}})",
      "Object.create({cobalt_dogfood: {}})",
      "Object.defineProperty({}, 'cobalt_x', {value: {}, enumerable: false})",
  };
  for (const char* import_object : kImportObjects) {
    SCOPED_TRACE(import_object);
    V8TestingScope scope;
    v8::TryCatch try_catch(scope.GetIsolate());
    // Unlike scope.GetExceptionState(), this rethrows the exception to V8,
    // where `try_catch` catches it.
    ExceptionState exception_state(scope.GetIsolate());
    ScriptPromise<IDLAny> promise = CobaltWebAssembly::instantiate(
        scope.GetScriptState(),
        Bytes(scope, BuildForwardingModule(MixedImportDecls())),
        EvalObject(scope, import_object), exception_state);
    EXPECT_TRUE(promise.IsEmpty());
    EXPECT_TRUE(exception_state.HadException());
    EXPECT_NE(std::string::npos,
              TypeErrorMessage(scope, try_catch).find("reserved for Cobalt"));
  }
}

TEST_F(CobaltWebAssemblyTest, RejectsMissingPageImports) {
  V8TestingScope scope;
  ScriptPromiseTester tester(
      scope.GetScriptState(),
      CobaltWebAssembly::instantiate(
          scope.GetScriptState(),
          Bytes(scope, BuildForwardingModule(MixedImportDecls())),
          scope.GetExceptionState()));
  tester.WaitUntilSettled();
  EXPECT_TRUE(tester.IsRejected());
}

TEST_F(CobaltWebAssemblyTest, RejectsInvalidBytes) {
  V8TestingScope scope;
  ScriptPromiseTester tester(
      scope.GetScriptState(),
      CobaltWebAssembly::instantiate(scope.GetScriptState(),
                                     Bytes(scope, {0x00, 0x61, 0x73}),
                                     scope.GetExceptionState()));
  tester.WaitUntilSettled();
  EXPECT_TRUE(tester.IsRejected());
}

TEST_F(CobaltWebAssemblyTest, AbiVersionIsTheHeadersVersion) {
  V8TestingScope scope;
  v8::Local<v8::Object> version =
      CobaltWebAssembly::abiVersion(scope.GetScriptState()).V8Object();
  auto get = [&](const char* name) {
    return version->Get(scope.GetContext(), V8String(scope.GetIsolate(), name))
        .ToLocalChecked()
        ->Int32Value(scope.GetContext())
        .FromJust();
  };
  EXPECT_EQ(COBALT_WASM_ABI_VERSION_MAJOR, get("major"));
  EXPECT_EQ(COBALT_WASM_ABI_VERSION_MINOR, get("minor"));
}

TEST_F(CobaltWebAssemblyTest, AllowsOneInstancePerThread) {
  V8TestingScope scope;
  InstantiateAndWait(scope, BuildForwardingModule(CobaltOnlyImportDecls()));
  CobaltWasmEnv* env = WasmContext(scope).env_for_testing();
  ASSERT_TRUE(env);

  ExpectOneInstancePerThreadError(scope);
  // The instance and its env are unaffected.
  EXPECT_EQ(env, WasmContext(scope).env_for_testing());
  EXPECT_FALSE(env->has_shut_down());
}

TEST_F(CobaltWebAssemblyTest, AllowsOneInstantiationInProgressPerThread) {
  V8TestingScope scope;
  ScriptPromiseTester first(
      scope.GetScriptState(),
      CobaltWebAssembly::instantiate(
          scope.GetScriptState(),
          Bytes(scope, BuildForwardingModule(CobaltOnlyImportDecls())),
          scope.GetExceptionState()));
  ExpectOneInstancePerThreadError(scope);
  first.WaitUntilSettled();
  EXPECT_TRUE(first.IsFulfilled());
}

TEST_F(CobaltWebAssemblyTest, AllowsANewInstanceOnceTheLastIsCollected) {
  V8TestingScope scope;
  {
    v8::HandleScope handle_scope(scope.GetIsolate());
    InstantiateAndWait(scope, BuildForwardingModule(CobaltOnlyImportDecls()));
  }
  CollectGarbage();
  EXPECT_EQ(nullptr, WasmContext(scope).env_for_testing());
  InstantiateAndWait(scope, BuildForwardingModule(CobaltOnlyImportDecls()));
  EXPECT_TRUE(WasmContext(scope).env_for_testing());
}

TEST_F(CobaltWebAssemblyTest, FailedInstantiationFreesTheEnv) {
  V8TestingScope scope;
  ScriptPromiseTester tester(
      scope.GetScriptState(),
      CobaltWebAssembly::instantiate(scope.GetScriptState(),
                                     Bytes(scope, {0x00, 0x61, 0x73}),
                                     scope.GetExceptionState()));
  tester.WaitUntilSettled();
  EXPECT_TRUE(tester.IsRejected());
  EXPECT_EQ(nullptr, WasmContext(scope).env_for_testing());
  // So the thread can instantiate again.
  InstantiateAndWait(scope, BuildForwardingModule(CobaltOnlyImportDecls()));
}

TEST_F(CobaltWebAssemblyTest, ThrowingImportObjectFreesTheEnv) {
  V8TestingScope scope;
  v8::TryCatch try_catch(scope.GetIsolate());
  ExceptionState exception_state(scope.GetIsolate());
  ScriptPromise<IDLAny> promise = CobaltWebAssembly::instantiate(
      scope.GetScriptState(),
      Bytes(scope, BuildForwardingModule(MixedImportDecls())),
      EvalObject(scope, "({get env() { throw new Error('getter'); }})"),
      exception_state);
  EXPECT_TRUE(promise.IsEmpty());
  EXPECT_TRUE(exception_state.HadException());
  EXPECT_EQ(nullptr, WasmContext(scope).env_for_testing());
}

TEST_F(CobaltWebAssemblyTest, AttachesTheExportedMemory) {
  V8TestingScope scope;
  ModuleOptions options;
  options.memory_pages = 1;
  options.memory_max_pages = 1;
  v8::Local<v8::Value> result = InstantiateAndWait(
      scope, BuildForwardingModule(CobaltOnlyImportDecls(), options));
  CobaltWasmEnv* env = WasmContext(scope).env_for_testing();
  ASSERT_TRUE(env);
  EXPECT_TRUE(env->has_memory());

  // The env sees what the page writes to the instance's memory.
  v8::Local<v8::Object> exports =
      Get(scope, Get(scope, result, "instance"), "exports");
  v8::Local<v8::ArrayBuffer> buffer =
      Get(scope, exports, "memory").As<v8::WasmMemoryObject>()->Buffer();
  static_cast<uint8_t*>(buffer->Data())[10] = 42;
  base::span<uint8_t> bytes = env->GetMemory(10, 1);
  ASSERT_EQ(1u, bytes.size());
  EXPECT_EQ(42, bytes[0]);
}

TEST_F(CobaltWebAssemblyTest, ModuleWithoutMemoryHasNoneAttached) {
  V8TestingScope scope;
  InstantiateAndWait(scope, BuildForwardingModule(CobaltOnlyImportDecls()));
  CobaltWasmEnv* env = WasmContext(scope).env_for_testing();
  ASSERT_TRUE(env);
  EXPECT_FALSE(env->has_memory());
}

TEST_F(CobaltWebAssemblyTest, ContextDestroyedFreesTheEnv) {
  V8TestingScope scope;
  InstantiateAndWait(scope, BuildForwardingModule(CobaltOnlyImportDecls()));
  CobaltWasmContext& wasm_context = WasmContext(scope);
  ShutdownObserver observer;
  wasm_context.env_for_testing()->AddObserver(&observer);

  wasm_context.ContextDestroyed();
  EXPECT_EQ(1, observer.shutdowns);
  EXPECT_EQ(nullptr, wasm_context.env_for_testing());

  // No new instance in a destroyed context.
  v8::TryCatch try_catch(scope.GetIsolate());
  EXPECT_EQ(nullptr, wasm_context.CreateEnv(scope.GetIsolate()));
  EXPECT_TRUE(try_catch.HasCaught());
}

TEST_F(CobaltWebAssemblyTest, CollectedInstanceFreesItsEnv) {
  V8TestingScope scope;
  ModuleOptions options;
  options.memory_pages = 1;
  {
    v8::HandleScope handle_scope(scope.GetIsolate());
    InstantiateAndWait(scope,
                       BuildForwardingModule(CobaltOnlyImportDecls(), options));
  }
  CobaltWasmContext& wasm_context = WasmContext(scope);
  ASSERT_TRUE(wasm_context.env_for_testing());
  EXPECT_TRUE(wasm_context.env_for_testing()->has_memory());
  ShutdownObserver observer;
  wasm_context.env_for_testing()->AddObserver(&observer);

  // Nothing references the instance anymore: once V8 collects it, its env is
  // shut down and freed.
  CollectGarbage();
  EXPECT_EQ(1, observer.shutdowns);
  EXPECT_EQ(nullptr, wasm_context.env_for_testing());
}

TEST_F(CobaltWebAssemblyTest, LiveInstanceKeepsItsEnv) {
  V8TestingScope scope;
  v8::Local<v8::Value> result =
      InstantiateAndWait(scope, BuildForwardingModule(CobaltOnlyImportDecls()));
  v8::Local<v8::Object> exports =
      Get(scope, Get(scope, result, "instance"), "exports");
  CobaltWasmEnv* env = WasmContext(scope).env_for_testing();
  ASSERT_TRUE(env);

  CollectGarbage();
  EXPECT_EQ(env, WasmContext(scope).env_for_testing());
  EXPECT_EQ(COBALT_DOGFOOD_WOO_VALUE, CallInt32(scope, exports, "call_woo"));
}

// Cobalt's import modules have no prototype: V8 looks imports up with
// [[Get]], so an inherited getter would get the module as its receiver, and
// Object.prototype's members would link as imports.
TEST_F(CobaltWebAssemblyTest, ImportLookupsDontReachObjectPrototype) {
  const char* const kMissingImports[] = {"leak", "toString"};
  for (const char* name : kMissingImports) {
    SCOPED_TRACE(name);
    V8TestingScope scope;
    Eval(scope,
         "Object.defineProperty(Object.prototype, 'leak', {"
         "  get() { globalThis.leaked = this; }, configurable: true})");
    ScriptPromiseTester tester(
        scope.GetScriptState(),
        CobaltWebAssembly::instantiate(
            scope.GetScriptState(),
            Bytes(scope, BuildForwardingModule({{kFoo, name, {}, {}}})),
            scope.GetExceptionState()));
    tester.WaitUntilSettled();
    EXPECT_TRUE(tester.IsRejected());
    EXPECT_TRUE(Eval(scope, "globalThis.leaked")->IsUndefined());
    EXPECT_EQ(nullptr, WasmContext(scope).env_for_testing());
    Eval(scope, "delete Object.prototype.leak");
  }
}

// WebAssembly.instantiate(module) resolves with the Instance itself, which
// has no "instance" property; one inherited from Object.prototype mustn't be
// tracked instead of it.
TEST_F(CobaltWebAssemblyTest, TracksTheInstanceDespiteAnInheritedInstance) {
  V8TestingScope scope;
  v8::Local<v8::Object> exports;
  {
    // Blink handles that the stack-less garbage collection below mustn't see.
    ModuleOptions options;
    options.memory_pages = 1;
    ScriptValue bytes =
        Bytes(scope, BuildForwardingModule(CobaltOnlyImportDecls(), options));
    ASSERT_TRUE(scope.GetContext()
                    ->Global()
                    ->Set(scope.GetContext(),
                          V8String(scope.GetIsolate(), "moduleBytes"),
                          bytes.V8Value())
                    .FromJust());
    ScriptValue module(scope.GetIsolate(),
                       Eval(scope, "new WebAssembly.Module(moduleBytes)"));
    Eval(scope,
         "Object.defineProperty(Object.prototype, 'instance', {"
         "  get() { return {}; }, configurable: true})");
    ScriptPromiseTester tester(
        scope.GetScriptState(),
        CobaltWebAssembly::instantiate(scope.GetScriptState(), module,
                                       scope.GetExceptionState()));
    tester.WaitUntilSettled();
    ASSERT_TRUE(tester.IsFulfilled());
    exports = Get(scope, tester.Value().V8Value(), "exports");
  }
  CobaltWasmEnv* env = WasmContext(scope).env_for_testing();
  ASSERT_TRUE(env);
  EXPECT_TRUE(env->has_memory());

  // The env lives as long as the instance, not the temporary object.
  CollectGarbage();
  EXPECT_EQ(env, WasmContext(scope).env_for_testing());
  EXPECT_EQ(COBALT_DOGFOOD_WOO_VALUE, CallInt32(scope, exports, "call_woo"));
  Eval(scope, "delete Object.prototype.instance");
}

// If then() throws before attaching the reactions, nothing else would free
// the env, and the thread could never instantiate again.
TEST_F(CobaltWebAssemblyTest, ThrowingThenFreesTheEnv) {
  V8TestingScope scope;
  Eval(scope,
       "Object.defineProperty(Promise.prototype, 'constructor', {"
       "  get() { throw new Error('constructor'); }, configurable: true})");
  {
    v8::TryCatch try_catch(scope.GetIsolate());
    ExceptionState exception_state(scope.GetIsolate());
    ScriptPromise<IDLAny> promise = CobaltWebAssembly::instantiate(
        scope.GetScriptState(),
        Bytes(scope, BuildForwardingModule(CobaltOnlyImportDecls())),
        exception_state);
    EXPECT_TRUE(promise.IsEmpty());
    EXPECT_TRUE(exception_state.HadException());
  }
  EXPECT_EQ(nullptr, WasmContext(scope).env_for_testing());
  Eval(scope, "delete Promise.prototype.constructor");
  InstantiateAndWait(scope, BuildForwardingModule(CobaltOnlyImportDecls()));
}

// The page's module names are checked again as they're copied: a Proxy may
// report different names each time.
TEST_F(CobaltWebAssemblyTest, RejectsReservedNamesAddedAfterTheCheck) {
  V8TestingScope scope;
  v8::TryCatch try_catch(scope.GetIsolate());
  ExceptionState exception_state(scope.GetIsolate());
  ScriptPromise<IDLAny> promise = CobaltWebAssembly::instantiate(
      scope.GetScriptState(),
      Bytes(scope, BuildForwardingModule(CobaltOnlyImportDecls())),
      EvalObject(scope,
                 "(() => {"
                 "  let calls = 0;"
                 "  const target = {env: {}, cobalt_late: {}};"
                 "  return new Proxy(target, {"
                 "    ownKeys() {"
                 "      return ++calls == 1 ? ['env'] : ['env', 'cobalt_late'];"
                 "    },"
                 "    getOwnPropertyDescriptor(t, key) {"
                 "      return Reflect.getOwnPropertyDescriptor(t, key);"
                 "    },"
                 "  });"
                 "})()"),
      exception_state);
  EXPECT_TRUE(promise.IsEmpty());
  EXPECT_TRUE(exception_state.HadException());
  EXPECT_NE(std::string::npos,
            TypeErrorMessage(scope, try_catch).find("cobalt_late"));
  EXPECT_EQ(nullptr, WasmContext(scope).env_for_testing());
}

// With V8's type reflection, which Cobalt enables, a memory at its declared
// maximum is cached. type() is installed when a context is created, so the
// flag is set before the V8TestingScope.
class CobaltWebAssemblyTypeReflectionTest : public CobaltWebAssemblyTest {
 protected:
  wasm_test::ScopedV8Flags type_reflection_{
      "--experimental-wasm-type-reflection",
      "--no-experimental-wasm-type-reflection"};
};

TEST_F(CobaltWebAssemblyTypeReflectionTest, ReportsTheDeclaredLimits) {
  // Pins the experimental API the cache relies on: {minimum: current pages,
  // maximum: declared maximum}.
  V8TestingScope scope;
  EXPECT_TRUE(Eval(scope,
                   "(() => {"
                   "  const fixed = new WebAssembly.Memory("
                   "      {initial: 2, maximum: 2}).type();"
                   "  const growable = new WebAssembly.Memory("
                   "      {initial: 1, maximum: 3}).type();"
                   "  const unbounded = new WebAssembly.Memory("
                   "      {initial: 1}).type();"
                   "  return fixed.minimum === 2 && fixed.maximum === 2 &&"
                   "      growable.minimum === 1 && growable.maximum === 3 &&"
                   "      !('maximum' in unbounded);"
                   "})()")
                  ->IsTrue());
}

TEST_F(CobaltWebAssemblyTypeReflectionTest, MemoryAtMaximumIsCached) {
  V8TestingScope scope;
  ModuleOptions options;
  options.memory_pages = 1;
  options.memory_max_pages = 1;
  v8::Local<v8::Value> result = InstantiateAndWait(
      scope, BuildForwardingModule(CobaltOnlyImportDecls(), options));
  CobaltWasmEnv* env = WasmContext(scope).env_for_testing();
  ASSERT_TRUE(env);
  EXPECT_TRUE(env->is_memory_cached());

  // The cached memory is the instance's.
  v8::Local<v8::Object> exports =
      Get(scope, Get(scope, result, "instance"), "exports");
  v8::Local<v8::ArrayBuffer> buffer =
      Get(scope, exports, "memory").As<v8::WasmMemoryObject>()->Buffer();
  static_cast<uint8_t*>(buffer->Data())[10] = 42;
  base::span<uint8_t> bytes = env->GetMemory(10, 1);
  ASSERT_EQ(1u, bytes.size());
  EXPECT_EQ(42, bytes[0]);
}

TEST_F(CobaltWebAssemblyTypeReflectionTest, CompiledModuleAtMaximumIsCached) {
  V8TestingScope scope;
  ModuleOptions options;
  options.memory_pages = 1;
  options.memory_max_pages = 1;
  ASSERT_TRUE(
      scope.GetContext()
          ->Global()
          ->Set(scope.GetContext(), V8String(scope.GetIsolate(), "moduleBytes"),
                Bytes(scope,
                      BuildForwardingModule(CobaltOnlyImportDecls(), options))
                    .V8Value())
          .FromJust());
  ScriptValue module(scope.GetIsolate(),
                     Eval(scope, "new WebAssembly.Module(moduleBytes)"));
  ScriptPromiseTester tester(
      scope.GetScriptState(),
      CobaltWebAssembly::instantiate(scope.GetScriptState(), module,
                                     scope.GetExceptionState()));
  tester.WaitUntilSettled();
  ASSERT_TRUE(tester.IsFulfilled());
  CobaltWasmEnv* env = WasmContext(scope).env_for_testing();
  ASSERT_TRUE(env);
  EXPECT_TRUE(env->is_memory_cached());
}

TEST_F(CobaltWebAssemblyTypeReflectionTest, MemoryThatMayGrowIsNotCached) {
  const struct {
    const char* name;
    std::optional<uint32_t> max_pages;
  } kCases[] = {{"below maximum", 4}, {"no maximum", std::nullopt}};
  for (const auto& test_case : kCases) {
    SCOPED_TRACE(test_case.name);
    V8TestingScope scope;
    ModuleOptions options;
    options.memory_pages = 1;
    options.memory_max_pages = test_case.max_pages;
    InstantiateAndWait(scope,
                       BuildForwardingModule(CobaltOnlyImportDecls(), options));
    CobaltWasmEnv* env = WasmContext(scope).env_for_testing();
    ASSERT_TRUE(env);
    EXPECT_TRUE(env->has_memory());
    EXPECT_FALSE(env->is_memory_cached());
  }
}

TEST_F(CobaltWebAssemblyTypeReflectionTest, BrokenTypeIsIgnored) {
  const char* const kReplacements[] = {
      "WebAssembly.Memory.prototype.type = () => { throw new Error('x'); }",
      "WebAssembly.Memory.prototype.type = () => ({})",
      "WebAssembly.Memory.prototype.type = 42",
      "delete WebAssembly.Memory.prototype.type",
  };
  for (const char* replacement : kReplacements) {
    SCOPED_TRACE(replacement);
    V8TestingScope scope;
    Eval(scope, replacement);
    ModuleOptions options;
    options.memory_pages = 1;
    options.memory_max_pages = 1;
    InstantiateAndWait(scope,
                       BuildForwardingModule(CobaltOnlyImportDecls(), options));
    CobaltWasmEnv* env = WasmContext(scope).env_for_testing();
    ASSERT_TRUE(env);
    EXPECT_TRUE(env->has_memory());
    EXPECT_FALSE(env->is_memory_cached());
  }
}

// Without the flag (e.g. a build that doesn't pass Cobalt's --js-flags),
// type() doesn't exist and the memory is looked up on every call.
TEST_F(CobaltWebAssemblyTest, WithoutTypeReflectionMemoryIsNotCached) {
  V8TestingScope scope;
  ASSERT_TRUE(Eval(scope, "typeof WebAssembly.Memory.prototype.type")
                  ->StrictEquals(V8String(scope.GetIsolate(), "undefined")));
  ModuleOptions options;
  options.memory_pages = 1;
  options.memory_max_pages = 1;
  InstantiateAndWait(scope,
                     BuildForwardingModule(CobaltOnlyImportDecls(), options));
  CobaltWasmEnv* env = WasmContext(scope).env_for_testing();
  ASSERT_TRUE(env);
  EXPECT_TRUE(env->has_memory());
  EXPECT_FALSE(env->is_memory_cached());
}

}  // namespace
}  // namespace blink
