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

//! Generated from media_store.widl. The glue of the interface `media_store`:
//! the code between the API (`media_store.rs`) and the raw ABI
//! (`media_store_raw.rs`).
//!
//! To change this file, change the IDL file and run
//! cobalt/wasm/tools/regen.py.

use crate::drm::CobaltDrmSampleInfo;
use crate::media_store::{
    CobaltMediaStoreAudioSample, CobaltMediaStoreSampleId, CobaltMediaStoreSampleSideData,
    CobaltMediaStoreSampleSideDataType, CobaltMediaStoreVideoSample,
};
use crate::media_store_raw;
use crate::panics::undeclared_enum_value;
use crate::payload::Payload;
use crate::runtime::CobaltRuntimeHandle;

// ---- Enums: a value that the host sent (R17.12) ----

impl CobaltMediaStoreSampleSideDataType {
    #[allow(dead_code)]
    pub(crate) fn from_raw(value_: u32) -> CobaltMediaStoreSampleSideDataType {
        match value_ {
            0 => CobaltMediaStoreSampleSideDataType::MatroskaBlockAdditional,
            _ => undeclared_enum_value("CobaltMediaStoreSampleSideDataType", value_),
        }
    }
}

// ---- Indirect structs: resolved in a payload ----

impl CobaltMediaStoreSampleSideData<'_> {
    /// Resolves the struct at `at_`, in place.
    ///
    /// # Safety
    /// `at_` is in `payload_`, and holds the struct as the host wrote it
    /// (R13.11): it is not resolved yet.
    #[allow(dead_code)]
    pub(crate) unsafe fn resolve(at_: *mut Self, payload_: &mut Payload) {
        // SAFETY: the caller's condition: each field is in the payload.
        unsafe {
            payload_.resolve_slice(&raw mut (*at_).data);
        }
    }
}

impl CobaltMediaStoreAudioSample<'_> {
    /// Resolves the struct at `at_`, in place.
    ///
    /// # Safety
    /// `at_` is in `payload_`, and holds the struct as the host wrote it
    /// (R13.11): it is not resolved yet.
    #[allow(dead_code)]
    pub(crate) unsafe fn resolve(at_: *mut Self, payload_: &mut Payload) {
        // SAFETY: the caller's condition: each field is in the payload.
        unsafe {
            payload_.resolve_slice(&raw mut (*at_).buffer);
            payload_.resolve_slice_with(&raw mut (*at_).drm_info, |payload_, element_| {
                CobaltDrmSampleInfo::resolve(element_, payload_)
            });
        }
    }
}

impl CobaltMediaStoreVideoSample<'_> {
    /// Resolves the struct at `at_`, in place.
    ///
    /// # Safety
    /// `at_` is in `payload_`, and holds the struct as the host wrote it
    /// (R13.11): it is not resolved yet.
    #[allow(dead_code)]
    pub(crate) unsafe fn resolve(at_: *mut Self, payload_: &mut Payload) {
        // SAFETY: the caller's condition: each field is in the payload.
        unsafe {
            payload_.resolve_slice(&raw mut (*at_).buffer);
            payload_.resolve_slice_with(&raw mut (*at_).side_data, |payload_, element_| {
                CobaltMediaStoreSampleSideData::resolve(element_, payload_)
            });
            payload_.resolve_slice_with(&raw mut (*at_).drm_info, |payload_, element_| {
                CobaltDrmSampleInfo::resolve(element_, payload_)
            });
        }
    }
}

// ---- Imports ----

// MODULE_IMPORT Handle create(int32_t max_size);
pub(crate) fn cobalt_media_store_create(max_size: i32) -> CobaltRuntimeHandle {
    unsafe { media_store_raw::cobalt_media_store_create(max_size as u32) }
}

// MODULE_IMPORT void destroy(Handle media_store);
pub(crate) fn cobalt_media_store_destroy(media_store: CobaltRuntimeHandle) {
    unsafe { media_store_raw::cobalt_media_store_destroy(media_store) }
}

// MODULE_IMPORT uint32_t add_audio_samples(Handle media_store,
//                                          ARRAY(AudioSample) samples,
//                                          ARRAY(SampleId)* ids);
pub(crate) fn cobalt_media_store_add_audio_samples(
    media_store: CobaltRuntimeHandle,
    samples: &[CobaltMediaStoreAudioSample<'_>],
    ids: &mut [CobaltMediaStoreSampleId],
) -> u32 {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5, R12.7).
    unsafe {
        media_store_raw::cobalt_media_store_add_audio_samples(
            media_store,
            samples.as_ptr() as u32,
            samples.len() as u32,
            ids.as_mut_ptr() as u32,
            ids.len() as u32,
        )
    }
}

// MODULE_IMPORT uint32_t add_video_samples(Handle media_store,
//                                          ARRAY(VideoSample) samples,
//                                          ARRAY(SampleId)* ids);
pub(crate) fn cobalt_media_store_add_video_samples(
    media_store: CobaltRuntimeHandle,
    samples: &[CobaltMediaStoreVideoSample<'_>],
    ids: &mut [CobaltMediaStoreSampleId],
) -> u32 {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5, R12.7).
    unsafe {
        media_store_raw::cobalt_media_store_add_video_samples(
            media_store,
            samples.as_ptr() as u32,
            samples.len() as u32,
            ids.as_mut_ptr() as u32,
            ids.len() as u32,
        )
    }
}

// MODULE_IMPORT void remove_samples(Handle media_store,
//                                   ARRAY(SampleId) samples);
pub(crate) fn cobalt_media_store_remove_samples(
    media_store: CobaltRuntimeHandle,
    samples: &[CobaltMediaStoreSampleId],
) {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5).
    unsafe {
        media_store_raw::cobalt_media_store_remove_samples(
            media_store,
            samples.as_ptr() as u32,
            samples.len() as u32,
        )
    }
}

// MODULE_IMPORT int32_t get_bytes_in_use(Handle media_store);
pub(crate) fn cobalt_media_store_get_bytes_in_use(media_store: CobaltRuntimeHandle) -> i32 {
    let result_ = unsafe { media_store_raw::cobalt_media_store_get_bytes_in_use(media_store) };
    result_ as i32
}
