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

#include "third_party/blink/renderer/modules/cobalt/wasm/wasm_import_registry.h"

#include <string_view>
#include <utility>

#include "third_party/blink/renderer/platform/bindings/v8_binding.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-template.h"

namespace blink {

namespace {

// Creates the function for one import. It has no v8::Signature and accepts
// any receiver: V8 binds an import to `fast` (kWasmToJSFastApi) only then.
// The template is per instance, because `data` is; V8 caches the function in
// `context`, which frees it with the context.
v8::MaybeLocal<v8::Function> CreateFunction(v8::Local<v8::Context> context,
                                            v8::Local<v8::Value> data,
                                            const WasmImport& import) {
  v8::Isolate* isolate = context->GetIsolate();
  // Like a native function, `length` is the number of parameters.
  const int length =
      import.fast ? static_cast<int>(import.fast->ArgumentCount()) - 1 : 0;
  v8::Local<v8::FunctionTemplate> function_template = v8::FunctionTemplate::New(
      isolate, import.slow, data, v8::Local<v8::Signature>(), length,
      v8::ConstructorBehavior::kThrow, v8::SideEffectType::kHasSideEffect,
      import.fast);
  function_template->SetAcceptAnyReceiver(true);
  function_template->SetClassName(V8AtomicString(isolate, import.name));
  return function_template->GetFunction(context);
}

}  // namespace

bool IsReservedWasmImportModule(std::string_view module) {
  return module.starts_with(kCobaltWasmImportModulePrefix);
}

v8::MaybeLocal<v8::Object> BuildWasmImportObject(
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> data,
    base::span<const WasmImport> imports) {
  v8::Isolate* isolate = context->GetIsolate();
  v8::Local<v8::Object> import_object =
      v8::Object::New(isolate, v8::Null(isolate), nullptr, nullptr, 0);
  Vector<std::pair<std::string_view, v8::Local<v8::Object>>> modules;
  for (const WasmImport& import : imports) {
    v8::Local<v8::Object> module;
    for (const auto& [name, module_object] : modules) {
      if (name == import.module) {
        module = module_object;
        break;
      }
    }
    if (module.IsEmpty()) {
      module = v8::Object::New(isolate, v8::Null(isolate), nullptr, nullptr, 0);
      modules.emplace_back(import.module, module);
      if (import_object
              ->CreateDataProperty(
                  context, V8AtomicString(isolate, import.module), module)
              .IsNothing()) {
        return {};
      }
    }
    v8::Local<v8::Function> function;
    if (!CreateFunction(context, data, import).ToLocal(&function) ||
        module
            ->CreateDataProperty(context, V8AtomicString(isolate, import.name),
                                 function)
            .IsNothing()) {
      return {};
    }
  }
  return import_object;
}

v8::MaybeLocal<v8::Object> BuildWasmImportObject(v8::Local<v8::Context> context,
                                                 v8::Local<v8::Value> data) {
  return BuildWasmImportObject(context, data, GetCobaltWasmImports());
}

}  // namespace blink
