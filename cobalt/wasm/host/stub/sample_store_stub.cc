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

// Stubs of the imports of the interface `sample_store`
// (idl/sample_store.widl), so that the generated code links while the host
// code of the interface is not written. Each logs once that it is not
// implemented. No sample store is made: create() gives the handle 0, and no
// sample is added. The host code of `sample_store` replaces this file.

#include <stdint.h>

#include "base/containers/span.h"
#include "base/notimplemented.h"
#include "cobalt/wasm/gen/host/runtime_host.h"
#include "cobalt/wasm/gen/host/sample_store_host.h"
#include "cobalt/wasm/host/core/wasm_env.h"

namespace cobalt::wasm {

// COBALT_RUNTIME_INVALID_HANDLE is not the handle of a sample store: the
// platform does not allow this one.
CobaltRuntimeHandle cobalt_sample_store_create(const WasmEnvPtr& env,
                                               int32_t max_size) {
  NOTIMPLEMENTED_LOG_ONCE();
  return COBALT_RUNTIME_INVALID_HANDLE;
}

void cobalt_sample_store_destroy(const WasmEnvPtr& env,
                                 CobaltRuntimeHandle sample_store) {
  NOTIMPLEMENTED_LOG_ONCE();
}

// 0: no sample is added, and `ids` is left as it is.
uint32_t cobalt_sample_store_add_audio_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle sample_store,
    base::span<const CobaltSampleStoreAudioSample> samples,
    base::span<CobaltSampleStoreSampleId> ids) {
  NOTIMPLEMENTED_LOG_ONCE();
  return 0;
}

// 0: no sample is added, and `ids` is left as it is.
uint32_t cobalt_sample_store_add_video_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle sample_store,
    base::span<const CobaltSampleStoreVideoSample> samples,
    base::span<CobaltSampleStoreSampleId> ids) {
  NOTIMPLEMENTED_LOG_ONCE();
  return 0;
}

void cobalt_sample_store_remove_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle sample_store,
    base::span<const CobaltSampleStoreSampleId> samples) {
  NOTIMPLEMENTED_LOG_ONCE();
}

// 0: no sample is in a store.
int32_t cobalt_sample_store_get_bytes_in_use(const WasmEnvPtr& env,
                                             CobaltRuntimeHandle sample_store) {
  NOTIMPLEMENTED_LOG_ONCE();
  return 0;
}

}  // namespace cobalt::wasm
