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

// The host code of the interface `media_store` (idl/media_store.widl): the
// functions of its imports, which gen/host/media_store_host.h declares. Each
// finds the MediaStore of the guest's handle, and calls the function of the
// same name on it: the samples are in media_store.cc.

#include "cobalt/wasm/gen/host/media_store_host.h"

#include <stdint.h>

#include <memory>
#include <utility>

#include "base/containers/span.h"
#include "base/logging.h"
#include "cobalt/wasm/gen/host/runtime_host.h"
#include "cobalt/wasm/host/core/wasm_env.h"
#include "cobalt/wasm/host/media/media_store.h"

namespace cobalt::wasm {

namespace {

// The media store with `handle`, or null: the guest can give any number. An
// import with a handle that is not one of a media store does nothing.
MediaStore* GetMediaStore(const WasmEnvPtr& env, CobaltRuntimeHandle handle) {
  auto* store =
      static_cast<MediaStore*>(env->GetResource(handle, MediaStore::kType));
  LOG_IF(ERROR, !store) << "media_store: " << handle
                        << " is not the handle of a media store.";
  return store;
}

}  // namespace

// The env owns the media store. 0 if the platform does not allow a store of
// `max_size` bytes: the object is destroyed here.
CobaltRuntimeHandle cobalt_media_store_create(const WasmEnvPtr& env,
                                              int32_t max_size) {
  auto store = std::make_unique<MediaStore>(max_size);
  if (!store->is_valid()) {
    return COBALT_RUNTIME_INVALID_HANDLE;
  }
  return env->AddResource(std::move(store));
}

// Does nothing if `media_store` is not the handle of a media store.
void cobalt_media_store_destroy(const WasmEnvPtr& env,
                                CobaltRuntimeHandle media_store) {
  env->RemoveResource(media_store, MediaStore::kType);
}

uint32_t cobalt_media_store_add_audio_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle media_store,
    base::span<const CobaltMediaStoreAudioSample> samples,
    base::span<CobaltMediaStoreSampleId> ids) {
  MediaStore* store = GetMediaStore(env, media_store);
  return store ? store->AddAudioSamples(samples, ids) : 0;
}

uint32_t cobalt_media_store_add_video_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle media_store,
    base::span<const CobaltMediaStoreVideoSample> samples,
    base::span<CobaltMediaStoreSampleId> ids) {
  MediaStore* store = GetMediaStore(env, media_store);
  return store ? store->AddVideoSamples(samples, ids) : 0;
}

void cobalt_media_store_remove_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle media_store,
    base::span<const CobaltMediaStoreSampleId> samples) {
  MediaStore* store = GetMediaStore(env, media_store);
  if (store) {
    store->RemoveSamples(samples);
  }
}

int32_t cobalt_media_store_get_bytes_in_use(const WasmEnvPtr& env,
                                            CobaltRuntimeHandle media_store) {
  MediaStore* store = GetMediaStore(env, media_store);
  return store ? store->GetBytesInUse() : 0;
}

}  // namespace cobalt::wasm
