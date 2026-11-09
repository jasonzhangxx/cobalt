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

#include "cobalt/wasm/wasm_env.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"

namespace cobalt {
namespace wasm {

WasmEnv::WasmEnv(scoped_refptr<base::SingleThreadTaskRunner> task_runner)
    : task_runner_(std::move(task_runner)) {
  weak_this_ = weak_factory_.GetWeakPtr();
}

WasmEnv::~WasmEnv() {
  // A subclass's destructor shuts it down, while its Shutdown() override can
  // still run.
  DCHECK(has_shut_down_);
}

void WasmEnv::PostTask(const base::Location& from_here,
                       base::OnceCallback<void(WasmEnv&)> task) {
  // Shutdown() invalidates `weak_this_`, which cancels the task.
  task_runner_->PostTask(
      from_here,
      base::BindOnce(&WasmEnv::RunTask, weak_this_, std::move(task)));
}

void WasmEnv::RunTask(base::OnceCallback<void(WasmEnv&)> task) {
  std::move(task).Run(*this);
}

void WasmEnv::AddObserver(Observer* observer) {
  if (has_shut_down_) {
    observer->OnWasmEnvShutdown(*this);
    return;
  }
  if (std::find(observers_.begin(), observers_.end(), observer) ==
      observers_.end()) {
    observers_.push_back(observer);
  }
}

void WasmEnv::Shutdown() {
  if (has_shut_down_) {
    return;
  }
  has_shut_down_ = true;
  weak_factory_.InvalidateWeakPtrs();
  std::vector<raw_ptr<Observer>> observers = std::move(observers_);
  observers_.clear();
  for (Observer* observer : observers) {
    observer->OnWasmEnvShutdown(*this);
  }
}

}  // namespace wasm
}  // namespace cobalt
