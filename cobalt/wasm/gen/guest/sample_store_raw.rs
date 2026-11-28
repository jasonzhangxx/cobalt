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

//! Generated from sample_store.widl. The raw ABI of the interface
//! `sample_store` (Part III): Wasm values and layouts only.
//!
//! To change this file, change the IDL file and run
//! cobalt/wasm/tools/regen.py.

use core::mem::offset_of;

use crate::sample_store::{
    CobaltSampleStoreAudioSample, CobaltSampleStoreSampleSideData,
    CobaltSampleStoreSampleSideDataType, CobaltSampleStoreVideoSample,
};
use crate::wire::assert_slice_layout;

// Layouts of the structs: the size, the alignment, where each field is, and
// that an array of the struct is passed as an address and a count
// (`wire.rs`).
const _: () = {
    assert!(
        size_of::<CobaltSampleStoreSampleSideData>() == 12
            && align_of::<CobaltSampleStoreSampleSideData>() == 4
    );
    assert!(offset_of!(CobaltSampleStoreSampleSideData, side_data_type) == 0);
    assert!(offset_of!(CobaltSampleStoreSampleSideData, data) == 4);
    assert_slice_layout::<CobaltSampleStoreSampleSideData>(&[]);
};
const _: () = {
    assert!(
        size_of::<CobaltSampleStoreAudioSample>() == 40
            && align_of::<CobaltSampleStoreAudioSample>() == 8
    );
    assert!(offset_of!(CobaltSampleStoreAudioSample, buffer) == 0);
    assert!(offset_of!(CobaltSampleStoreAudioSample, timestamp) == 8);
    assert!(offset_of!(CobaltSampleStoreAudioSample, discarded_duration_from_front) == 16);
    assert!(offset_of!(CobaltSampleStoreAudioSample, discarded_duration_from_back) == 24);
    assert!(offset_of!(CobaltSampleStoreAudioSample, drm_info) == 32);
    assert_slice_layout::<CobaltSampleStoreAudioSample>(&[]);
};
const _: () = {
    assert!(
        size_of::<CobaltSampleStoreVideoSample>() == 40
            && align_of::<CobaltSampleStoreVideoSample>() == 8
    );
    assert!(offset_of!(CobaltSampleStoreVideoSample, buffer) == 0);
    assert!(offset_of!(CobaltSampleStoreVideoSample, timestamp) == 8);
    assert!(offset_of!(CobaltSampleStoreVideoSample, is_key_frame) == 16);
    assert!(offset_of!(CobaltSampleStoreVideoSample, side_data) == 20);
    assert!(offset_of!(CobaltSampleStoreVideoSample, drm_info) == 28);
    assert_slice_layout::<CobaltSampleStoreVideoSample>(&[]);
};

// The enums: an array of the enum is passed as an address and a count too.
const _: () = assert_slice_layout::<CobaltSampleStoreSampleSideDataType>(&[]);

// Imports: the Wasm imports of the guest module.
#[link(wasm_import_module = "cobalt_sample_store")]
unsafe extern "C" {
    #[link_name = "create"]
    pub(crate) fn cobalt_sample_store_create(max_size: u32) -> u32;
    #[link_name = "destroy"]
    pub(crate) fn cobalt_sample_store_destroy(sample_store: u32);
    #[link_name = "add_audio_samples"]
    pub(crate) fn cobalt_sample_store_add_audio_samples(
        sample_store: u32,
        samples: u32,
        samples_count: u32,
        ids: u32,
        ids_count: u32,
    ) -> u32;
    #[link_name = "add_video_samples"]
    pub(crate) fn cobalt_sample_store_add_video_samples(
        sample_store: u32,
        samples: u32,
        samples_count: u32,
        ids: u32,
        ids_count: u32,
    ) -> u32;
    #[link_name = "remove_samples"]
    pub(crate) fn cobalt_sample_store_remove_samples(
        sample_store: u32,
        samples: u32,
        samples_count: u32,
    );
    #[link_name = "get_bytes_in_use"]
    pub(crate) fn cobalt_sample_store_get_bytes_in_use(sample_store: u32) -> u32;
}
