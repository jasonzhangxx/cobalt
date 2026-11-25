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

#include "cobalt/wasm/host/core/wasm_env.h"

#include <utility>

#include "base/check.h"

namespace cobalt::wasm {

WasmEnv::WasmEnv(scoped_refptr<base::SingleThreadTaskRunner> task_runner)
    : task_runner_(std::move(task_runner)) {
  weak_this_ = weak_factory_.GetWeakPtr();
}

WasmEnv::~WasmEnv() = default;

void WasmEnv::Fault() {
  // Every WasmEnvPtr is null from now on (R16.6), and `weak_this_` too.
  weak_factory_.InvalidateWeakPtrs();
  // If a call from host to guest is in progress, its payload is not taken
  // any more.
  export_payload_.Clear();
}

WasmEnv::ImportScope::ImportScope(WasmEnv& env) : env_(env.GetWeakPtr()) {
  // Imports of one instance do not nest: the arena holds one import's arrays.
  CHECK(!env.is_import_running_);
  env.is_import_running_ = true;
}

WasmEnv::ImportScope::~ImportScope() {
  if (WasmEnv* env = env_.get()) {
    env->is_import_running_ = false;
    env->import_arena_.Clear();
  }
}

WasmEnv::ExportScope::ExportScope(WasmEnv& env) : env_(env.GetWeakPtr()) {
  CHECK(env.IsOnInstanceThread());
  CHECK(!env.is_import_running_);
  // One call from host to guest at a time (R7.15): the env has one payload.
  CHECK(!env.is_export_running_);
  env.is_export_running_ = true;
}

WasmEnv::ExportScope::~ExportScope() {
  // The WasmEnv can be gone by now: the guest's code has run.
  if (WasmEnv* env = env_.get()) {
    env->is_export_running_ = false;
    env->export_payload_.Clear();
  }
}

WasmEnv::ImportScope WasmEnv::EnterImport() {
  return ImportScope(*this);
}

WasmEnv::ExportScope WasmEnv::EnterExport() {
  return ExportScope(*this);
}

}  // namespace cobalt::wasm
