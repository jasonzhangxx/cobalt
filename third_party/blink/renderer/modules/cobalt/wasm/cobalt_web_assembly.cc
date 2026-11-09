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

#include <string_view>

#include "cobalt/wasm/abi/common.h"
#include "third_party/blink/renderer/bindings/core/v8/script_promise.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_context.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_env.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/wasm_import_registry.h"
#include "third_party/blink/renderer/platform/bindings/exception_state.h"
#include "third_party/blink/renderer/platform/bindings/script_state.h"
#include "third_party/blink/renderer/platform/bindings/v8_binding.h"
#include "third_party/blink/renderer/platform/bindings/v8_throw_exception.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/heap/member.h"
#include "third_party/blink/renderer/platform/wtf/text/strcat.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"

namespace blink {

namespace {

// Throws a TypeError and returns true if `name` is a module name Cobalt
// reserves.
bool ThrowIfReserved(v8::Isolate* isolate, v8::Local<v8::Value> name) {
  if (!name->IsString()) {
    return false;
  }
  v8::String::Utf8Value utf8(isolate, name);
  if (!*utf8 ||
      !IsReservedWasmImportModule(std::string_view(*utf8, utf8.length()))) {
    return false;
  }
  V8ThrowException::ThrowTypeError(
      isolate,
      WTF::StrCat({"The import object has the module \"",
                   ToCoreString(isolate, name.As<v8::String>()),
                   "\", but import module names that start with \"cobalt_\" "
                   "are reserved for Cobalt."}));
  return true;
}

// Throws a TypeError and returns true if `import_object`, or an object on its
// prototype chain, has a property whose name Cobalt reserves, enumerable or
// not. Also returns true if looking the names up throws.
bool ThrowIfReservedModuleName(v8::Local<v8::Context> context,
                               v8::Local<v8::Object> import_object) {
  v8::Isolate* isolate = context->GetIsolate();
  v8::Local<v8::Array> names;
  if (!import_object
           ->GetPropertyNames(context,
                              v8::KeyCollectionMode::kIncludePrototypes,
                              static_cast<v8::PropertyFilter>(
                                  v8::ALL_PROPERTIES | v8::SKIP_SYMBOLS),
                              v8::IndexFilter::kSkipIndices,
                              v8::KeyConversionMode::kConvertToString)
           .ToLocal(&names)) {
    return true;  // An exception is pending.
  }
  for (uint32_t i = 0; i < names->Length(); ++i) {
    v8::Local<v8::Value> name;
    if (!names->Get(context, i).ToLocal(&name) ||
        ThrowIfReserved(isolate, name)) {
      return true;  // An exception is pending.
    }
  }
  return false;
}

// Appends each of `object`'s properties named in `property_names` to `names`
// and `values`, read with `object` as the receiver. If `reject_reserved`,
// throws a TypeError for a name Cobalt reserves. Returns false if one throws.
bool AppendProperties(v8::Local<v8::Context> context,
                      v8::Local<v8::Object> object,
                      v8::Local<v8::Array> property_names,
                      bool reject_reserved,
                      Vector<v8::Local<v8::Name>>& names,
                      Vector<v8::Local<v8::Value>>& values) {
  for (uint32_t i = 0; i < property_names->Length(); ++i) {
    v8::Local<v8::Value> name;
    v8::Local<v8::Value> value;
    if (!property_names->Get(context, i).ToLocal(&name) || !name->IsName() ||
        (reject_reserved && ThrowIfReserved(context->GetIsolate(), name)) ||
        !object->Get(context, name).ToLocal(&value)) {
      return false;
    }
    names.push_back(name.As<v8::Name>());
    values.push_back(value);
  }
  return true;
}

// Returns a new import object, with no prototype, that has the modules of
// `import_object` (if any) and Cobalt's import modules, bound to the
// instance's env `data`.
//
// The page's modules are copied, not inherited, so that the object holding
// Cobalt's import functions never reaches page script: a getter or Proxy on
// `import_object` runs with `import_object` as its receiver, never this
// object. The copy has the page's enumerable string-keyed properties, its own
// and inherited (the names a for-in loop visits), each read once here.
v8::MaybeLocal<v8::Object> CreateImportObject(
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> data,
    v8::Local<v8::Object> import_object) {
  v8::Isolate* isolate = context->GetIsolate();
  Vector<v8::Local<v8::Name>> names;
  Vector<v8::Local<v8::Value>> values;
  if (!import_object.IsEmpty()) {
    v8::Local<v8::Array> page_modules;
    if (!import_object
             ->GetPropertyNames(context,
                                v8::KeyCollectionMode::kIncludePrototypes,
                                static_cast<v8::PropertyFilter>(
                                    v8::ONLY_ENUMERABLE | v8::SKIP_SYMBOLS),
                                v8::IndexFilter::kIncludeIndices,
                                v8::KeyConversionMode::kConvertToString)
             .ToLocal(&page_modules) ||
        // Checked again: a Proxy or getter may change the names since
        // ThrowIfReservedModuleName().
        !AppendProperties(context, import_object, page_modules,
                          /*reject_reserved=*/true, names, values)) {
      return {};
    }
  }
  // No name clashes: none of the page's names is reserved.
  v8::Local<v8::Object> cobalt_imports;
  v8::Local<v8::Array> cobalt_modules;
  if (!BuildWasmImportObject(context, data).ToLocal(&cobalt_imports) ||
      !cobalt_imports->GetOwnPropertyNames(context).ToLocal(&cobalt_modules) ||
      !AppendProperties(context, cobalt_imports, cobalt_modules,
                        /*reject_reserved=*/false, names, values)) {
    return {};
  }
  return v8::Object::New(isolate, v8::Null(isolate), names.data(),
                         values.data(), names.size());
}

// Passes the instantiation result on, after the context has tracked the
// instance and attached its memory.
class OnInstantiated final
    : public ThenCallable<IDLAny, OnInstantiated, IDLAny> {
 public:
  explicit OnInstantiated(CobaltWasmContext* wasm_context)
      : wasm_context_(wasm_context) {}

  ScriptValue React(ScriptState* script_state, ScriptValue result) {
    wasm_context_->OnInstantiated(script_state->GetIsolate(), result.V8Value());
    return result;
  }

  void Trace(Visitor* visitor) const override {
    visitor->Trace(wasm_context_);
    ThenCallable<IDLAny, OnInstantiated, IDLAny>::Trace(visitor);
  }

 private:
  Member<CobaltWasmContext> wasm_context_;
};

// Passes the instantiation error on, after the context has freed the env.
class OnInstantiateFailed final
    : public ThenCallable<IDLAny, OnInstantiateFailed, IDLAny> {
 public:
  explicit OnInstantiateFailed(CobaltWasmContext* wasm_context)
      : wasm_context_(wasm_context) {}

  ScriptValue React(ScriptState* script_state, ScriptValue reason) {
    wasm_context_->OnInstantiateFailed();
    V8ThrowException::ThrowException(script_state->GetIsolate(),
                                     reason.V8Value());
    return ScriptValue();
  }

  void Trace(Visitor* visitor) const override {
    visitor->Trace(wasm_context_);
    ThenCallable<IDLAny, OnInstantiateFailed, IDLAny>::Trace(visitor);
  }

 private:
  Member<CobaltWasmContext> wasm_context_;
};

// Calls the context's WebAssembly.instantiate(source, imports) and returns
// its promise, or an empty handle if it throws.
v8::MaybeLocal<v8::Promise> CallWebAssemblyInstantiate(
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> source,
    v8::Local<v8::Object> imports) {
  v8::Isolate* isolate = context->GetIsolate();
  // V8 has no public C++ API to instantiate a module, so call the context's
  // WebAssembly.instantiate().
  v8::Local<v8::Value> web_assembly;
  v8::Local<v8::Value> instantiate;
  if (!context->Global()
           ->Get(context, V8AtomicString(isolate, "WebAssembly"))
           .ToLocal(&web_assembly)) {
    return {};
  }
  if (!web_assembly->IsObject()) {
    V8ThrowException::ThrowTypeError(isolate, "WebAssembly is not available.");
    return {};
  }
  if (!web_assembly.As<v8::Object>()
           ->Get(context, V8AtomicString(isolate, "instantiate"))
           .ToLocal(&instantiate)) {
    return {};
  }
  if (!instantiate->IsFunction()) {
    V8ThrowException::ThrowTypeError(
        isolate, "WebAssembly.instantiate is not a function.");
    return {};
  }
  v8::Local<v8::Value> args[] = {source, imports};
  v8::Local<v8::Value> result;
  if (!instantiate.As<v8::Function>()
           ->Call(context, web_assembly, std::size(args), args)
           .ToLocal(&result)) {
    return {};
  }
  if (result->IsPromise()) {
    return result.As<v8::Promise>();
  }
  // Only a replaced WebAssembly.instantiate returns something else.
  v8::Local<v8::Promise::Resolver> resolver;
  if (!v8::Promise::Resolver::New(context).ToLocal(&resolver) ||
      resolver->Resolve(context, result).IsNothing()) {
    return {};
  }
  return resolver->GetPromise();
}

ScriptPromise<IDLAny> Instantiate(ScriptState* script_state,
                                  const ScriptValue& source,
                                  v8::Local<v8::Object> import_object,
                                  ExceptionState& exception_state) {
  v8::Isolate* isolate = script_state->GetIsolate();
  v8::Local<v8::Context> context = script_state->GetContext();
  // Every failure below is a V8 exception, which this rethrows to
  // `exception_state`; the bindings turn it into a rejected promise.
  TryRethrowScope rethrow_scope(isolate, exception_state);

  if (!import_object.IsEmpty() &&
      ThrowIfReservedModuleName(context, import_object)) {
    return EmptyPromise();
  }

  // The env of the instance about to be created: one per thread.
  CobaltWasmContext& wasm_context =
      CobaltWasmContext::From(*ExecutionContext::From(script_state));
  CobaltWasmEnv* env = wasm_context.CreateEnv(isolate);
  if (!env) {
    return EmptyPromise();
  }

  // Its import functions carry it as their data.
  v8::Local<v8::Object> imports;
  v8::Local<v8::Promise> promise;
  if (!CreateImportObject(context, env->data(), import_object)
           .ToLocal(&imports) ||
      !CallWebAssemblyInstantiate(context, source.V8Value(), imports)
           .ToLocal(&promise)) {
    wasm_context.OnInstantiateFailed();
    return EmptyPromise();
  }
  // Reacts before the page does.
  ScriptPromise<IDLAny> result =
      ScriptPromise<IDLAny>::FromV8Promise(isolate, promise)
          .Then(script_state,
                MakeGarbageCollected<OnInstantiated>(&wasm_context),
                MakeGarbageCollected<OnInstantiateFailed>(&wasm_context));
  if (result.IsEmpty()) {
    // then() threw (e.g. a page-defined Promise species) before attaching
    // the reactions, which would have freed the env.
    wasm_context.OnInstantiateFailed();
  }
  return result;
}

}  // namespace

// static
ScriptObject CobaltWebAssembly::abiVersion(ScriptState* script_state) {
  v8::Isolate* isolate = script_state->GetIsolate();
  v8::Local<v8::Name> names[] = {V8AtomicString(isolate, "major"),
                                 V8AtomicString(isolate, "minor")};
  v8::Local<v8::Value> values[] = {
      v8::Integer::New(isolate, COBALT_WASM_ABI_VERSION_MAJOR),
      v8::Integer::New(isolate, COBALT_WASM_ABI_VERSION_MINOR)};
  return ScriptObject(isolate,
                      v8::Object::New(isolate, v8::Null(isolate), names, values,
                                      std::size(names)));
}

// static
ScriptPromise<IDLAny> CobaltWebAssembly::instantiate(
    ScriptState* script_state,
    const ScriptValue& source,
    ExceptionState& exception_state) {
  return Instantiate(script_state, source, v8::Local<v8::Object>(),
                     exception_state);
}

// static
ScriptPromise<IDLAny> CobaltWebAssembly::instantiate(
    ScriptState* script_state,
    const ScriptValue& source,
    const ScriptObject& import_object,
    ExceptionState& exception_state) {
  return Instantiate(script_state, source,
                     import_object.V8ObjectFor(script_state), exception_state);
}

}  // namespace blink
