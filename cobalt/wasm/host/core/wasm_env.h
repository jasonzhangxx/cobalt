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

#ifndef COBALT_WASM_HOST_CORE_WASM_ENV_H_
#define COBALT_WASM_HOST_CORE_WASM_ENV_H_

#include <stdint.h>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/single_thread_task_runner.h"
#include "cobalt/wasm/host/core/arena.h"
#include "cobalt/wasm/host/core/payload.h"

namespace cobalt::wasm {

class WasmEnv;

// A weak pointer to the WasmEnv of an instance. It is null once the instance
// is dead (chapter 15) or gone. It may be copied, kept and destroyed on any
// thread, and is dereferenced only on the instance's thread.
using WasmEnvPtr = base::WeakPtr<WasmEnv>;

// One instance of a guest module. Only the members that the glue and its
// support code use are shown.
class WasmEnv {
 public:
  // Marks an import of the instance as running, for as long as it exists
  // (R7.15). When it is destroyed, the arena of the env is cleared.
  // EnterImport() makes one.
  class [[nodiscard]] ImportScope {
   public:
    ImportScope(const ImportScope&) = delete;
    ImportScope& operator=(const ImportScope&) = delete;
    ~ImportScope();

   private:
    friend class WasmEnv;
    explicit ImportScope(WasmEnv& env);

    const WasmEnvPtr env_;
  };

  // Marks a call from host to guest as in progress, for as long as it exists:
  // an export or a callback. When it is destroyed, the payload of the env is
  // cleared. EnterExport() makes one.
  class [[nodiscard]] ExportScope {
   public:
    ExportScope(const ExportScope&) = delete;
    ExportScope& operator=(const ExportScope&) = delete;
    ~ExportScope();

   private:
    friend class WasmEnv;
    explicit ExportScope(WasmEnv& env);

    const WasmEnvPtr env_;
  };

  virtual ~WasmEnv();

  // The guest's bytes [address, address + size). If they are not all inside
  // the guest's memory, a span of another size.
  virtual base::span<uint8_t> GetMemory(uint32_t address, uint32_t size) = 0;

  // Reports a fault (chapter 15). The instance is dead from then on: every
  // WasmEnvPtr to it is null.
  void Fault();

  // The task runner of the instance's thread.
  const scoped_refptr<base::SingleThreadTaskRunner>& task_runner() const {
    return task_runner_;
  }

  // Whether the caller is on the instance's thread.
  bool IsOnInstanceThread() const {
    return task_runner_->RunsTasksInCurrentSequence();
  }

  // The WasmEnvPtr of this env. It is the same object each time, so a caller
  // that passes it on copies nothing.
  const WasmEnvPtr& GetWeakPtr() const { return weak_this_; }

  // For the glue of an import: the arena of the import that is running. It is
  // cleared when the import ends. Imports of one instance never nest (R7.15),
  // so one arena is enough.
  Arena& import_arena() { return import_arena_; }

  // For the glue of an export or a callback, and for the raw function of
  // take (13.4): the payload of the call from host to guest that is in
  // progress. It is empty if the call has no payload, once the guest has
  // taken it, and when the call ends. At most one such call is in progress
  // (R7.15), so one payload is enough.
  Payload& export_payload() { return export_payload_; }

  // For the glue of an import: the import is running for as long as the
  // result exists. This is a fatal error of the host if an import of the
  // instance is running already: imports do not nest.
  [[nodiscard]] ImportScope EnterImport();

  // For the glue of an export or a callback: the call from host to guest is
  // in progress for as long as the result exists. This is a fatal error of
  // the host, unless the caller is on the instance's thread, no import of
  // the instance is running (16.6, 16.7), and no other call from host to
  // guest is in progress.
  [[nodiscard]] ExportScope EnterExport();

 protected:
  // `task_runner` runs tasks on the instance's thread.
  explicit WasmEnv(scoped_refptr<base::SingleThreadTaskRunner> task_runner);

 private:
  const scoped_refptr<base::SingleThreadTaskRunner> task_runner_;
  bool is_import_running_ = false;
  bool is_export_running_ = false;
  Arena import_arena_;
  Payload export_payload_;
  WasmEnvPtr weak_this_;
  base::WeakPtrFactory<WasmEnv> weak_factory_{this};
};

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_HOST_CORE_WASM_ENV_H_
