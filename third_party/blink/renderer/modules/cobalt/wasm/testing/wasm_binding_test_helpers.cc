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

#include "third_party/blink/renderer/modules/cobalt/wasm/testing/wasm_binding_test_helpers.h"

#include <utility>

#include "base/task/single_thread_task_runner.h"
#include "third_party/blink/renderer/platform/bindings/v8_binding.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-initialization.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-script.h"

namespace blink {
namespace wasm_test {

namespace {

v8::Local<v8::String> ToV8(v8::Isolate* isolate, const std::string& value) {
  return V8String(isolate, String::FromUTF8(value));
}

}  // namespace

ScopedV8Flags::ScopedV8Flags(const char* flags, const char* reset_flags)
    : reset_flags_(reset_flags) {
  v8::V8::SetFlagsFromString(flags);
}

ScopedV8Flags::~ScopedV8Flags() {
  v8::V8::SetFlagsFromString(reset_flags_);
}

WasmBindingTest::WasmBindingTest() = default;

WasmBindingTest::~WasmBindingTest() = default;

v8::Isolate* WasmBindingTest::isolate() {
  return v8::Isolate::GetCurrent();
}

v8::Local<v8::Context> WasmBindingTest::context() {
  return isolate()->GetCurrentContext();
}

std::unique_ptr<CobaltWasmEnv> WasmBindingTest::CreateEnv() {
  return std::make_unique<CobaltWasmEnv>(
      isolate(), base::SingleThreadTaskRunner::GetCurrentDefault());
}

v8::Local<v8::Object> WasmBindingTest::Instantiate(
    v8::Local<v8::Object> import_object,
    const std::vector<ImportDecl>& imports,
    const ModuleOptions& options) {
  v8::TryCatch try_catch(isolate());
  v8::Local<v8::Object> exports;
  if (!InstantiateForTesting(context(), BuildForwardingModule(imports, options),
                             import_object)
           .ToLocal(&exports)) {
    ADD_FAILURE() << "Instantiation failed: "
                  << ToStdString(try_catch.Exception());
    return v8::Object::New(isolate());
  }
  return exports;
}

v8::Local<v8::Object> WasmBindingTest::GetObject(v8::Local<v8::Object> object,
                                                 const std::string& name) {
  v8::Local<v8::Value> value =
      object->Get(context(), ToV8(isolate(), name)).ToLocalChecked();
  EXPECT_TRUE(value->IsObject()) << name;
  return value->IsObject() ? value.As<v8::Object>()
                           : v8::Object::New(isolate());
}

std::vector<std::string> WasmBindingTest::OwnPropertyNames(
    v8::Local<v8::Object> object) {
  v8::Local<v8::Array> names =
      object->GetOwnPropertyNames(context()).ToLocalChecked();
  std::vector<std::string> result;
  for (uint32_t i = 0; i < names->Length(); ++i) {
    result.push_back(ToStdString(names->Get(context(), i).ToLocalChecked()));
  }
  return result;
}

v8::Local<v8::Value> WasmBindingTest::Call(
    v8::Local<v8::Object> object,
    const std::string& name,
    std::vector<v8::Local<v8::Value>> args) {
  v8::TryCatch try_catch(isolate());
  v8::Local<v8::Value> result;
  if (!CallFunctionProperty(context(), object, name, std::move(args))
           .ToLocal(&result)) {
    ADD_FAILURE() << "Calling " << name
                  << " failed: " << ToStdString(try_catch.Exception());
    return v8::Undefined(isolate());
  }
  return result;
}

std::string WasmBindingTest::CallExpectingTypeError(
    v8::Local<v8::Object> object,
    const std::string& name,
    std::vector<v8::Local<v8::Value>> args) {
  v8::TryCatch try_catch(isolate());
  EXPECT_TRUE(
      CallFunctionProperty(context(), object, name, std::move(args)).IsEmpty());
  if (!try_catch.HasCaught() || !try_catch.Exception()->IsNativeError()) {
    ADD_FAILURE() << "Calling " << name << " didn't throw an Error";
    return std::string();
  }
  std::string message = ToStdString(try_catch.Exception());
  EXPECT_EQ(0u, message.rfind("TypeError", 0)) << message;
  return message;
}

v8::Local<v8::Value> WasmBindingTest::Eval(const std::string& source) {
  return v8::Script::Compile(context(), ToV8(isolate(), source))
      .ToLocalChecked()
      ->Run(context())
      .ToLocalChecked();
}

std::string WasmBindingTest::ToStdString(v8::Local<v8::Value> value) {
  v8::Local<v8::String> string;
  if (value.IsEmpty() || !value->ToString(context()).ToLocal(&string)) {
    return std::string();
  }
  return ToCoreString(isolate(), string).Utf8();
}

v8::Local<v8::Value> WasmBindingTest::I32(int32_t value) {
  return v8::Integer::New(isolate(), value);
}

v8::Local<v8::Value> WasmBindingTest::BigInt(int64_t value) {
  return v8::BigInt::New(isolate(), value);
}

int32_t WasmBindingTest::ToInt32(v8::Local<v8::Value> value) {
  EXPECT_TRUE(value->IsInt32());
  return value->Int32Value(context()).FromMaybe(-1);
}

}  // namespace wasm_test
}  // namespace blink
