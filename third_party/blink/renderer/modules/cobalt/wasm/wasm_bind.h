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

// The V8 bind header of the Cobalt Wasm ABI (see
// cobalt/wasm/import_table.gni): generates a host implementation's fast and
// slow V8 entry points (WasmImport) from its one implementation.
//
//   int32_t cobalt_foo_boo(cobalt::wasm::WasmEnv& env, int32_t a, int32_t b);
//   const WasmImport kImport =
//       COBALT_WASM_BIND("cobalt_foo", "boo", cobalt_foo_boo);
//
// Both entry points find the instance's CobaltWasmEnv in the function's data
// and call the implementation with it. Without an env (a bug in the binding:
// page script can't change a function's data), they return the result type's
// zero value without calling it.

#ifndef THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_WASM_BIND_H_
#define THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_WASM_BIND_H_

#include <stdint.h>

#include <tuple>
#include <type_traits>
#include <utility>

#include "base/containers/span.h"
#include "cobalt/wasm/wasm_env.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_env.h"
#include "third_party/blink/renderer/modules/modules_export.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-fast-api-calls.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"

namespace blink {

// One host function that Cobalt provides to WebAssembly modules as the import
// `module`.`name`, bound like a wee8 (V8 Wasm C API) host function: a plain
// C++ function with no JavaScript binding layer.
//
// V8 calls `fast` directly from Wasm (V8's kWasmToJSFastApi import path) when
// the module declares the import with the Wasm type that matches `fast`'s C
// signature (after its leading receiver parameter, which is ignored). In
// every other case, including calls from JavaScript, V8 calls `slow`. Both
// behave the same: COBALT_WASM_BIND generates both from one implementation.
//
// The functions get no receiver to depend on: V8 uses the fast path for an
// import only if its function accepts any receiver. They get the instance's
// CobaltWasmEnv through the function's data instead.
struct WasmImport {
  const char* module;
  const char* name;
  v8::FunctionCallback slow;
  const v8::CFunction* fast;
};

// Every Cobalt Wasm import, bound, one ABI header (module) at a time.
// Generated from cobalt/wasm/abi/*.h by cobalt_wasm_import_table()
// (cobalt/wasm/import_table.gni).
MODULES_EXPORT base::span<const WasmImport> GetCobaltWasmImports();

namespace internal {

// How each ABI type crosses into the slow entry point (from a JS value, as
// V8 passes Wasm values to JS) and back. Wasm has no unsigned types: uint32_t
// and uint64_t are i32 and i64 with the same bits.
template <typename T>
struct WasmBindType {
  static_assert(sizeof(T) == 0,
                "Not an ABI type: use int32_t, uint32_t, int64_t, uint64_t, "
                "float or double");
};

template <>
struct WasmBindType<int32_t> {
  static bool FromV8(v8::Local<v8::Context> context,
                     v8::Local<v8::Value> value,
                     int32_t* out) {
    if (value->IsInt32()) {
      *out = value.As<v8::Int32>()->Value();
      return true;
    }
    return value->Int32Value(context).To(out);
  }
  static void SetReturn(const v8::FunctionCallbackInfo<v8::Value>& info,
                        int32_t value) {
    info.GetReturnValue().Set(value);
  }
};

template <>
struct WasmBindType<uint32_t> {
  static bool FromV8(v8::Local<v8::Context> context,
                     v8::Local<v8::Value> value,
                     uint32_t* out) {
    return value->Uint32Value(context).To(out);
  }
  static void SetReturn(const v8::FunctionCallbackInfo<v8::Value>& info,
                        uint32_t value) {
    info.GetReturnValue().Set(value);
  }
};

template <>
struct WasmBindType<int64_t> {
  static bool FromV8(v8::Local<v8::Context> context,
                     v8::Local<v8::Value> value,
                     int64_t* out) {
    v8::Local<v8::BigInt> big_int;
    if (!value->ToBigInt(context).ToLocal(&big_int)) {
      return false;
    }
    *out = big_int->Int64Value();
    return true;
  }
  static void SetReturn(const v8::FunctionCallbackInfo<v8::Value>& info,
                        int64_t value) {
    info.GetReturnValue().Set(v8::BigInt::New(info.GetIsolate(), value));
  }
};

template <>
struct WasmBindType<uint64_t> {
  static bool FromV8(v8::Local<v8::Context> context,
                     v8::Local<v8::Value> value,
                     uint64_t* out) {
    v8::Local<v8::BigInt> big_int;
    if (!value->ToBigInt(context).ToLocal(&big_int)) {
      return false;
    }
    *out = big_int->Uint64Value();
    return true;
  }
  static void SetReturn(const v8::FunctionCallbackInfo<v8::Value>& info,
                        uint64_t value) {
    info.GetReturnValue().Set(
        v8::BigInt::NewFromUnsigned(info.GetIsolate(), value));
  }
};

template <>
struct WasmBindType<float> {
  static bool FromV8(v8::Local<v8::Context> context,
                     v8::Local<v8::Value> value,
                     float* out) {
    double number;
    if (!value->NumberValue(context).To(&number)) {
      return false;
    }
    *out = static_cast<float>(number);
    return true;
  }
  static void SetReturn(const v8::FunctionCallbackInfo<v8::Value>& info,
                        float value) {
    info.GetReturnValue().Set(static_cast<double>(value));
  }
};

template <>
struct WasmBindType<double> {
  static bool FromV8(v8::Local<v8::Context> context,
                     v8::Local<v8::Value> value,
                     double* out) {
    return value->NumberValue(context).To(out);
  }
  static void SetReturn(const v8::FunctionCallbackInfo<v8::Value>& info,
                        double value) {
    info.GetReturnValue().Set(value);
  }
};

template <typename Signature, Signature F>
struct WasmBindImpl;

template <typename R, typename... Args, R (*F)(cobalt::wasm::WasmEnv&, Args...)>
struct WasmBindImpl<R (*)(cobalt::wasm::WasmEnv&, Args...), F> {
  static R Fast(v8::Local<v8::Object> /*receiver*/,
                Args... args,
                v8::FastApiCallbackOptions& options) {
    CobaltWasmEnv* env = CobaltWasmEnv::FromData(options.data);
    // `env` should never be null: BuildWasmImportObject() gives every import
    // function its instance's env, and page script can't change it. If it is
    // (a bug), this returns the result type's zero value without calling the
    // host function, so a zero result can mean that something went wrong:
    // the Wasm app should check return values.
    if (!env) {
      return R();
    }
    return F(*env, args...);
  }

  static void Slow(const v8::FunctionCallbackInfo<v8::Value>& info) {
    CobaltWasmEnv* env = CobaltWasmEnv::FromData(info.Data());
    // As in Fast(): `env` should never be null. If it is (a bug), this
    // returns the result type's zero value without calling the host
    // function; the Wasm app should check return values.
    if (!env) {
      if constexpr (!std::is_void_v<R>) {
        WasmBindType<R>::SetReturn(info, R());
      }
      return;
    }
    std::tuple<Args...> args;
    // Converts in order and stops at the first conversion that throws; the
    // exception propagates to the caller.
    if (!ConvertArgs(info, args, std::index_sequence_for<Args...>())) {
      return;
    }
    if constexpr (std::is_void_v<R>) {
      std::apply([&](Args... a) { F(*env, a...); }, args);
    } else {
      WasmBindType<R>::SetReturn(
          info, std::apply([&](Args... a) { return F(*env, a...); }, args));
    }
  }

  static const v8::CFunction* GetCFunction() {
    // V8 matches a C int64_t or uint64_t to Wasm i64 only with the BigInt
    // representation, which also matches the slow entry point's BigInts. It
    // doesn't affect other types.
    static const v8::CFunction kCFunction = v8::CFunction::Make(
        &Fast, v8::CFunctionInfo::Int64Representation::kBigInt);
    return &kCFunction;
  }

 private:
  template <size_t... I>
  static bool ConvertArgs(const v8::FunctionCallbackInfo<v8::Value>& info,
                          std::tuple<Args...>& args,
                          std::index_sequence<I...>) {
    v8::Local<v8::Context> context = info.GetIsolate()->GetCurrentContext();
    return (WasmBindType<Args>::FromV8(context, info[static_cast<int>(I)],
                                       &std::get<I>(args)) &&
            ...);
  }
};

}  // namespace internal

// The entry points of host function `F`, which takes the instance's
// cobalt::wasm::WasmEnv& first and then the import's parameters.
template <auto F>
using WasmBind = internal::WasmBindImpl<decltype(F), F>;

}  // namespace blink

#define COBALT_WASM_BIND(module, name, function)       \
  ::blink::WasmImport {                                \
    module, name, &::blink::WasmBind<&function>::Slow, \
        ::blink::WasmBind<&function>::GetCFunction()   \
  }

#endif  // THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_WASM_BIND_H_
