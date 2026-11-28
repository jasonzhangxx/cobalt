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

//! Generated from media_store.widl. The raw ABI of the interface
//! `media_store` (Part III): Wasm values and layouts only.
//!
//! To change this file, change the IDL file and run
//! cobalt/wasm/tools/regen.py.

use core::mem::offset_of;

use crate::media_store::{
    CobaltMediaStoreAudioSample, CobaltMediaStoreSampleSideData,
    CobaltMediaStoreSampleSideDataType, CobaltMediaStoreVideoSample,
};
use crate::wire::assert_slice_layout;

// Layouts of the structs: the size, the alignment, where each field is, and
// that an array of the struct is passed as an address and a count
// (`wire.rs`).
const _: () = {
    assert!(
        size_of::<CobaltMediaStoreSampleSideData>() == 12
            && align_of::<CobaltMediaStoreSampleSideData>() == 4
    );
    assert!(offset_of!(CobaltMediaStoreSampleSideData, side_data_type) == 0);
    assert!(offset_of!(CobaltMediaStoreSampleSideData, data) == 4);
    assert_slice_layout::<CobaltMediaStoreSampleSideData>(&[]);
};
const _: () = {
    assert!(
        size_of::<CobaltMediaStoreAudioSample>() == 40
            && align_of::<CobaltMediaStoreAudioSample>() == 8
    );
    assert!(offset_of!(CobaltMediaStoreAudioSample, buffer) == 0);
    assert!(offset_of!(CobaltMediaStoreAudioSample, timestamp) == 8);
    assert!(offset_of!(CobaltMediaStoreAudioSample, discarded_duration_from_front) == 16);
    assert!(offset_of!(CobaltMediaStoreAudioSample, discarded_duration_from_back) == 24);
    assert!(offset_of!(CobaltMediaStoreAudioSample, drm_info) == 32);
    assert_slice_layout::<CobaltMediaStoreAudioSample>(&[]);
};
const _: () = {
    assert!(
        size_of::<CobaltMediaStoreVideoSample>() == 40
            && align_of::<CobaltMediaStoreVideoSample>() == 8
    );
    assert!(offset_of!(CobaltMediaStoreVideoSample, buffer) == 0);
    assert!(offset_of!(CobaltMediaStoreVideoSample, timestamp) == 8);
    assert!(offset_of!(CobaltMediaStoreVideoSample, is_key_frame) == 16);
    assert!(offset_of!(CobaltMediaStoreVideoSample, side_data) == 20);
    assert!(offset_of!(CobaltMediaStoreVideoSample, drm_info) == 28);
    assert_slice_layout::<CobaltMediaStoreVideoSample>(&[]);
};

// The enums: an array of the enum is passed as an address and a count too.
const _: () = assert_slice_layout::<CobaltMediaStoreSampleSideDataType>(&[]);

// Imports: the Wasm imports of the guest module.
#[link(wasm_import_module = "cobalt_media_store")]
unsafe extern "C" {
    #[link_name = "create"]
    pub(crate) fn cobalt_media_store_create(max_size: u32) -> u32;
    #[link_name = "destroy"]
    pub(crate) fn cobalt_media_store_destroy(media_store: u32);
    #[link_name = "add_audio_samples"]
    pub(crate) fn cobalt_media_store_add_audio_samples(
        media_store: u32,
        samples: u32,
        samples_count: u32,
        ids: u32,
        ids_count: u32,
    ) -> u32;
    #[link_name = "add_video_samples"]
    pub(crate) fn cobalt_media_store_add_video_samples(
        media_store: u32,
        samples: u32,
        samples_count: u32,
        ids: u32,
        ids_count: u32,
    ) -> u32;
    #[link_name = "remove_samples"]
    pub(crate) fn cobalt_media_store_remove_samples(
        media_store: u32,
        samples: u32,
        samples_count: u32,
    );
    #[link_name = "get_bytes_in_use"]
    pub(crate) fn cobalt_media_store_get_bytes_in_use(media_store: u32) -> u32;
}
