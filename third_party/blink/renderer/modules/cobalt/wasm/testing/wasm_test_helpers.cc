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

#include "third_party/blink/renderer/modules/cobalt/wasm/testing/wasm_test_helpers.h"

#include <string.h>

#include <iterator>

#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace blink {
namespace wasm_test {

namespace {

// Binary format constants (https://webassembly.github.io/spec/core/binary/).
constexpr uint8_t kSectionCustom = 0;
constexpr uint8_t kSectionType = 1;
constexpr uint8_t kSectionImport = 2;
constexpr uint8_t kSectionFunction = 3;
constexpr uint8_t kSectionMemory = 5;
constexpr uint8_t kSectionExport = 7;
constexpr uint8_t kSectionCode = 10;
constexpr uint8_t kFuncType = 0x60;
constexpr uint8_t kExternalFunction = 0x00;
constexpr uint8_t kExternalMemory = 0x02;
constexpr uint8_t kOpLocalGet = 0x20;
constexpr uint8_t kOpCall = 0x10;
constexpr uint8_t kOpEnd = 0x0b;

void WriteU32(std::vector<uint8_t>& out, uint32_t value) {
  do {
    uint8_t byte = value & 0x7f;
    value >>= 7;
    if (value) {
      byte |= 0x80;
    }
    out.push_back(byte);
  } while (value);
}

void WriteName(std::vector<uint8_t>& out, const std::string& name) {
  WriteU32(out, name.size());
  out.insert(out.end(), name.begin(), name.end());
}

void WriteSection(std::vector<uint8_t>& out,
                  uint8_t id,
                  const std::vector<uint8_t>& payload) {
  out.push_back(id);
  WriteU32(out, payload.size());
  out.insert(out.end(), payload.begin(), payload.end());
}

void WriteValTypes(std::vector<uint8_t>& out,
                   const std::vector<ValType>& types) {
  WriteU32(out, types.size());
  for (ValType type : types) {
    out.push_back(static_cast<uint8_t>(type));
  }
}

v8::Local<v8::String> ToV8String(v8::Isolate* isolate,
                                 const std::string& value) {
  return v8::String::NewFromUtf8(isolate, value.data(),
                                 v8::NewStringType::kNormal, value.size())
      .ToLocalChecked();
}

v8::MaybeLocal<v8::Object> GetWebAssemblyConstructor(
    v8::Local<v8::Context> context,
    const char* name) {
  v8::Isolate* isolate = context->GetIsolate();
  v8::Local<v8::Value> web_assembly;
  v8::Local<v8::Value> constructor;
  if (!context->Global()
           ->Get(context, ToV8String(isolate, "WebAssembly"))
           .ToLocal(&web_assembly) ||
      !web_assembly->IsObject() ||
      !web_assembly.As<v8::Object>()
           ->Get(context, ToV8String(isolate, name))
           .ToLocal(&constructor) ||
      !constructor->IsFunction()) {
    return {};
  }
  return constructor.As<v8::Object>();
}

}  // namespace

std::vector<uint8_t> BuildForwardingModule(
    const std::vector<ImportDecl>& imports,
    const std::string& tag) {
  ModuleOptions options;
  options.tag = tag;
  return BuildForwardingModule(imports, options);
}

std::vector<uint8_t> BuildForwardingModule(
    const std::vector<ImportDecl>& imports,
    const ModuleOptions& options) {
  const std::string& tag = options.tag;
  const uint32_t count = imports.size();
  std::vector<uint8_t> module = {0x00, 0x61, 0x73, 0x6d,   // "\0asm"
                                 0x01, 0x00, 0x00, 0x00};  // Version 1.

  // Type i is import i's type, shared by its forwarding function.
  std::vector<uint8_t> types;
  WriteU32(types, count);
  for (const ImportDecl& import : imports) {
    types.push_back(kFuncType);
    WriteValTypes(types, import.params);
    WriteValTypes(types, import.results);
  }
  WriteSection(module, kSectionType, types);

  // Function i is import i.
  std::vector<uint8_t> import_section;
  WriteU32(import_section, count);
  for (uint32_t i = 0; i < count; ++i) {
    WriteName(import_section, imports[i].module);
    WriteName(import_section, imports[i].name);
    import_section.push_back(kExternalFunction);
    WriteU32(import_section, i);
  }
  WriteSection(module, kSectionImport, import_section);

  // Function count + i forwards to import i.
  std::vector<uint8_t> functions;
  WriteU32(functions, count);
  for (uint32_t i = 0; i < count; ++i) {
    WriteU32(functions, i);
  }
  WriteSection(module, kSectionFunction, functions);

  if (options.memory_pages) {
    std::vector<uint8_t> memory;
    WriteU32(memory, 1);
    memory.push_back(options.memory_max_pages ? 0x01 : 0x00);
    WriteU32(memory, *options.memory_pages);
    if (options.memory_max_pages) {
      WriteU32(memory, *options.memory_max_pages);
    }
    WriteSection(module, kSectionMemory, memory);
  }

  std::vector<uint8_t> exports;
  WriteU32(exports, count + (options.memory_pages ? 1 : 0));
  for (uint32_t i = 0; i < count; ++i) {
    WriteName(exports, "call_" + imports[i].name);
    exports.push_back(kExternalFunction);
    WriteU32(exports, count + i);
  }
  if (options.memory_pages) {
    WriteName(exports, "memory");
    exports.push_back(kExternalMemory);
    WriteU32(exports, 0);
  }
  WriteSection(module, kSectionExport, exports);

  std::vector<uint8_t> code;
  WriteU32(code, count);
  for (uint32_t i = 0; i < count; ++i) {
    std::vector<uint8_t> body;
    WriteU32(body, 0);  // No locals.
    for (uint32_t param = 0; param < imports[i].params.size(); ++param) {
      body.push_back(kOpLocalGet);
      WriteU32(body, param);
    }
    body.push_back(kOpCall);
    WriteU32(body, i);
    body.push_back(kOpEnd);
    WriteU32(code, body.size());
    code.insert(code.end(), body.begin(), body.end());
  }
  WriteSection(module, kSectionCode, code);

  if (!tag.empty()) {
    std::vector<uint8_t> custom;
    WriteName(custom, "test_tag");
    custom.insert(custom.end(), tag.begin(), tag.end());
    WriteSection(module, kSectionCustom, custom);
  }
  return module;
}

v8::MaybeLocal<v8::Object> InstantiateForTesting(
    v8::Local<v8::Context> context,
    base::span<const uint8_t> bytes,
    v8::Local<v8::Object> import_object) {
  v8::Isolate* isolate = context->GetIsolate();
  v8::Local<v8::Object> module_constructor;
  v8::Local<v8::Object> instance_constructor;
  if (!GetWebAssemblyConstructor(context, "Module")
           .ToLocal(&module_constructor) ||
      !GetWebAssemblyConstructor(context, "Instance")
           .ToLocal(&instance_constructor)) {
    return {};
  }

  v8::Local<v8::ArrayBuffer> buffer =
      v8::ArrayBuffer::New(isolate, bytes.size());
  memcpy(buffer->Data(), bytes.data(), bytes.size());

  v8::Local<v8::Value> module_args[] = {buffer};
  v8::Local<v8::Object> module;
  if (!module_constructor.As<v8::Function>()
           ->NewInstance(context, std::size(module_args), module_args)
           .ToLocal(&module)) {
    return {};
  }
  v8::Local<v8::Value> instance_args[] = {module, import_object};
  v8::Local<v8::Object> instance;
  if (!instance_constructor.As<v8::Function>()
           ->NewInstance(context, std::size(instance_args), instance_args)
           .ToLocal(&instance)) {
    return {};
  }
  v8::Local<v8::Value> exports;
  if (!instance->Get(context, ToV8String(isolate, "exports"))
           .ToLocal(&exports) ||
      !exports->IsObject()) {
    return {};
  }
  return exports.As<v8::Object>();
}

v8::MaybeLocal<v8::Value> CallFunctionProperty(
    v8::Local<v8::Context> context,
    v8::Local<v8::Object> object,
    const std::string& name,
    std::vector<v8::Local<v8::Value>> args) {
  v8::Local<v8::Value> function;
  if (!object->Get(context, ToV8String(context->GetIsolate(), name))
           .ToLocal(&function) ||
      !function->IsFunction()) {
    return {};
  }
  return function.As<v8::Function>()->Call(context, object, args.size(),
                                           args.data());
}

}  // namespace wasm_test
}  // namespace blink
