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

// Stubs of the imports of the interface `system` (idl/system.widl), so that
// the generated code links while the host code of the interface is not
// written. Each logs once that it is not implemented, and gives a value that
// does no harm. The host code of `system` replaces this file.

#include <stdint.h>

#include "base/notimplemented.h"
#include "cobalt/wasm/gen/host/runtime_host.h"
#include "cobalt/wasm/gen/host/system_host.h"
#include "cobalt/wasm/host/core/wasm_env.h"

namespace cobalt::wasm {

void cobalt_system_monotonic_time(const WasmEnvPtr& env,
                                  CobaltSystemTimestamp* time) {
  NOTIMPLEMENTED_LOG_ONCE();
  *time = 0;
}

void cobalt_system_wall_time(const WasmEnvPtr& env,
                             CobaltSystemTimestamp* time) {
  NOTIMPLEMENTED_LOG_ONCE();
  *time = 0;
}

// No timer is set: `callback` is dropped and never runs. 0 is not the handle
// of a timer.
CobaltRuntimeHandle cobalt_system_set_timer(
    const WasmEnvPtr& env,
    uint32_t delay_ms,
    bool repeat,
    CobaltSystemTimerCallback callback) {
  NOTIMPLEMENTED_LOG_ONCE();
  return 0;
}

void cobalt_system_cancel_timer(const WasmEnvPtr& env,
                                CobaltRuntimeHandle timer) {
  NOTIMPLEMENTED_LOG_ONCE();
}

}  // namespace cobalt::wasm
