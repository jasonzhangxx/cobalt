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

#ifndef COBALT_WASM_WASM_ENV_H_
#define COBALT_WASM_WASM_ENV_H_

#include <stdint.h>

#include <vector>

#include "base/containers/span.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/single_thread_task_runner.h"

namespace cobalt {
namespace wasm {

// The host-side env of one Wasm instance, like the `env` of a wee8 host
// function: every host implementation (cobalt/wasm/host) gets it as its first
// argument. A binding backend (e.g. Blink's CobaltWasmEnv) subclasses it to
// provide the instance's memory.
//
// It lives on the instance's thread (the thread it's created on). Resources
// that imports create (players, requests, timers, ...) live in per-ABI
// managers, which observe the env to free them when it shuts down.
class WasmEnv {
 public:
  class Observer {
   public:
    // Called once, on the env's thread, when the env shuts down. The observer
    // frees everything the env owns.
    virtual void OnWasmEnvShutdown(WasmEnv& env) = 0;

   protected:
    virtual ~Observer() = default;
  };

  WasmEnv(const WasmEnv&) = delete;
  WasmEnv& operator=(const WasmEnv&) = delete;
  // Subclasses must call Shutdown() in their destructor (it's a no-op if the
  // env has already shut down).
  virtual ~WasmEnv();

  // Returns the guest's bytes [ptr, ptr + len), or an empty span if the
  // instance has no memory or the range is outside it. The span is valid only
  // during the current import call: copy the bytes before keeping them or
  // passing them to another thread.
  virtual base::span<uint8_t> GetMemory(uint32_t ptr, uint32_t len) = 0;

  // Runs `task` on the instance's thread, unless the env has shut down by
  // then. May be called on any thread.
  void PostTask(const base::Location& from_here,
                base::OnceCallback<void(WasmEnv&)> task);

  // Adds `observer` if it isn't already observing. If the env has already
  // shut down, notifies `observer` right away instead.
  void AddObserver(Observer* observer);

  // Shuts the env down once: drops pending PostTask() tasks and notifies the
  // observers. A subclass that overrides it releases the instance after
  // calling this (and returns early if has_shut_down()).
  virtual void Shutdown();

  bool has_shut_down() const { return has_shut_down_; }

 protected:
  // `task_runner` runs tasks on the current thread, the instance's.
  explicit WasmEnv(scoped_refptr<base::SingleThreadTaskRunner> task_runner);

 private:
  // Bound to a weak pointer, so it doesn't run once the env has shut down or
  // is gone.
  void RunTask(base::OnceCallback<void(WasmEnv&)> task);

  const scoped_refptr<base::SingleThreadTaskRunner> task_runner_;
  bool has_shut_down_ = false;
  std::vector<raw_ptr<Observer>> observers_;
  // Set once in the constructor and only read afterwards, so PostTask() may
  // copy it on any thread; it's dereferenced on the instance's thread only.
  base::WeakPtr<WasmEnv> weak_this_;

  base::WeakPtrFactory<WasmEnv> weak_factory_{this};
};

}  // namespace wasm
}  // namespace cobalt

#endif  // COBALT_WASM_WASM_ENV_H_
