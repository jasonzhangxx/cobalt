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

// Stubs of the imports of the interface `media_store`
// (idl/media_store.widl), for a build that has no Starboard media:
// `use_starboard_media` is false. With Starboard media,
// host/media/media_store_host.cc has the host code of the interface, and
// this file is not built. Each stub logs once that it is not implemented. No
// media store is made: create() gives the handle 0, and no sample is added.

#include <stdint.h>

#include "base/containers/span.h"
#include "base/notimplemented.h"
#include "cobalt/wasm/gen/host/media_store_host.h"
#include "cobalt/wasm/gen/host/runtime_host.h"
#include "cobalt/wasm/host/core/wasm_env.h"

namespace cobalt::wasm {

// COBALT_RUNTIME_INVALID_HANDLE is not the handle of a media store: the
// platform does not allow this one.
CobaltRuntimeHandle cobalt_media_store_create(const WasmEnvPtr& env,
                                              int32_t max_size) {
  NOTIMPLEMENTED_LOG_ONCE();
  return COBALT_RUNTIME_INVALID_HANDLE;
}

void cobalt_media_store_destroy(const WasmEnvPtr& env,
                                CobaltRuntimeHandle media_store) {
  NOTIMPLEMENTED_LOG_ONCE();
}

// 0: no sample is added, and `ids` is left as it is.
uint32_t cobalt_media_store_add_audio_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle media_store,
    base::span<const CobaltMediaStoreAudioSample> samples,
    base::span<CobaltMediaStoreSampleId> ids) {
  NOTIMPLEMENTED_LOG_ONCE();
  return 0;
}

// 0: no sample is added, and `ids` is left as it is.
uint32_t cobalt_media_store_add_video_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle media_store,
    base::span<const CobaltMediaStoreVideoSample> samples,
    base::span<CobaltMediaStoreSampleId> ids) {
  NOTIMPLEMENTED_LOG_ONCE();
  return 0;
}

void cobalt_media_store_remove_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle media_store,
    base::span<const CobaltMediaStoreSampleId> samples) {
  NOTIMPLEMENTED_LOG_ONCE();
}

// 0: no sample is in a store.
int32_t cobalt_media_store_get_bytes_in_use(const WasmEnvPtr& env,
                                            CobaltRuntimeHandle media_store) {
  NOTIMPLEMENTED_LOG_ONCE();
  return 0;
}

}  // namespace cobalt::wasm
