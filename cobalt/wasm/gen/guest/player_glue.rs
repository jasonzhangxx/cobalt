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

//! Generated from player.widl. The glue of the interface `player`: the code
//! between the API (`player.rs`) and the raw ABI (`player_raw.rs`).
//!
//! To change this file, change the IDL file and run
//! cobalt/wasm/tools/regen.py.

use crate::drm::CobaltDrmSampleInfo;
use crate::media::{
    CobaltMediaAudioConfiguration, CobaltMediaAudioSampleInfo, CobaltMediaAudioStreamInfo,
    CobaltMediaType, CobaltMediaVideoSampleInfo, CobaltMediaVideoStreamInfo,
};
use crate::panics::undeclared_enum_value;
use crate::payload::Payload;
use crate::player::{
    CobaltPlayerAudioSample, CobaltPlayerCreationParam, CobaltPlayerDecoderState,
    CobaltPlayerDecoderStatusCallback, CobaltPlayerError, CobaltPlayerErrorCallback,
    CobaltPlayerInfo, CobaltPlayerOutputMode, CobaltPlayerSampleSideData,
    CobaltPlayerSampleSideDataType, CobaltPlayerState, CobaltPlayerStatusCallback,
    CobaltPlayerVideoSample,
};
use crate::player_raw;
use crate::runtime::CobaltRuntimeHandle;
use crate::runtime_glue;

// ---- Enums: a value that the host sent (R17.12) ----

impl CobaltPlayerDecoderState {
    pub(crate) fn from_raw(value_: u32) -> CobaltPlayerDecoderState {
        match value_ {
            0 => CobaltPlayerDecoderState::NeedsData,
            _ => undeclared_enum_value("CobaltPlayerDecoderState", value_),
        }
    }
}

impl CobaltPlayerState {
    pub(crate) fn from_raw(value_: u32) -> CobaltPlayerState {
        match value_ {
            0 => CobaltPlayerState::Initialized,
            1 => CobaltPlayerState::Prerolling,
            2 => CobaltPlayerState::Presenting,
            3 => CobaltPlayerState::EndOfStream,
            4 => CobaltPlayerState::Destroyed,
            _ => undeclared_enum_value("CobaltPlayerState", value_),
        }
    }
}

impl CobaltPlayerError {
    pub(crate) fn from_raw(value_: u32) -> CobaltPlayerError {
        match value_ {
            0 => CobaltPlayerError::Decode,
            1 => CobaltPlayerError::CapabilityChanged,
            _ => undeclared_enum_value("CobaltPlayerError", value_),
        }
    }
}

impl CobaltPlayerOutputMode {
    pub(crate) fn from_raw(value_: u32) -> CobaltPlayerOutputMode {
        match value_ {
            0 => CobaltPlayerOutputMode::DecodeToTexture,
            1 => CobaltPlayerOutputMode::PunchOut,
            2 => CobaltPlayerOutputMode::Invalid,
            _ => undeclared_enum_value("CobaltPlayerOutputMode", value_),
        }
    }
}

impl CobaltPlayerSampleSideDataType {
    #[allow(dead_code)]
    pub(crate) fn from_raw(value_: u32) -> CobaltPlayerSampleSideDataType {
        match value_ {
            0 => CobaltPlayerSampleSideDataType::MatroskaBlockAdditional,
            _ => undeclared_enum_value("CobaltPlayerSampleSideDataType", value_),
        }
    }
}

// ---- Indirect structs: resolved in a payload ----

impl CobaltPlayerCreationParam<'_> {
    /// Resolves the struct at `at_`, in place.
    ///
    /// # Safety
    /// `at_` is in `payload_`, and holds the struct as the host wrote it
    /// (R13.11): it is not resolved yet.
    #[allow(dead_code)]
    pub(crate) unsafe fn resolve(at_: *mut Self, payload_: &mut Payload) {
        // SAFETY: the caller's condition: each field is in the payload.
        unsafe {
            CobaltMediaAudioStreamInfo::resolve(&raw mut (*at_).audio_stream_info, payload_);
            CobaltMediaVideoStreamInfo::resolve(&raw mut (*at_).video_stream_info, payload_);
        }
    }
}

impl CobaltPlayerSampleSideData<'_> {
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

impl CobaltPlayerAudioSample<'_> {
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
            CobaltMediaAudioSampleInfo::resolve(&raw mut (*at_).info, payload_);
            payload_.resolve_slice_with(&raw mut (*at_).drm_info, |payload_, element_| {
                CobaltDrmSampleInfo::resolve(element_, payload_)
            });
        }
    }
}

impl CobaltPlayerVideoSample<'_> {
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
                CobaltPlayerSampleSideData::resolve(element_, payload_)
            });
            CobaltMediaVideoSampleInfo::resolve(&raw mut (*at_).info, payload_);
            payload_.resolve_slice_with(&raw mut (*at_).drm_info, |payload_, element_| {
                CobaltDrmSampleInfo::resolve(element_, payload_)
            });
        }
    }
}

// ---- Callback types ----

// typedef void DecoderStatusCallback(Handle player, media::Type media_type,
//                                    DecoderState state, int32_t ticket);
pub(crate) fn new_cobalt_player_decoder_status_callback(
    mut f_: impl FnMut(CobaltRuntimeHandle, CobaltMediaType, CobaltPlayerDecoderState, i32) + 'static,
) -> CobaltPlayerDecoderStatusCallback {
    let run_ = move |(player, media_type, state, ticket): (u32, u32, u32, u32)| {
        f_(
            player,
            CobaltMediaType::from_raw(media_type),
            CobaltPlayerDecoderState::from_raw(state),
            ticket as i32,
        )
    };
    CobaltPlayerDecoderStatusCallback { id: runtime_glue::CALLBACKS_VIIII.register(run_) }
}

impl Drop for CobaltPlayerDecoderStatusCallback {
    fn drop(&mut self) {
        runtime_glue::CALLBACKS_VIIII.unregister(self.id);
    }
}

// typedef void StatusCallback(Handle player, State state, int32_t ticket);
pub(crate) fn new_cobalt_player_status_callback(
    mut f_: impl FnMut(CobaltRuntimeHandle, CobaltPlayerState, i32) + 'static,
) -> CobaltPlayerStatusCallback {
    let run_ = move |(player, state, ticket): (u32, u32, u32)| {
        f_(player, CobaltPlayerState::from_raw(state), ticket as i32)
    };
    CobaltPlayerStatusCallback { id: runtime_glue::CALLBACKS_VIII.register(run_) }
}

impl Drop for CobaltPlayerStatusCallback {
    fn drop(&mut self) {
        runtime_glue::CALLBACKS_VIII.unregister(self.id);
    }
}

// typedef void ErrorCallback(Handle player, Error error, string message);
pub(crate) fn new_cobalt_player_error_callback(
    mut f_: impl FnMut(CobaltRuntimeHandle, CobaltPlayerError, &str) + 'static,
) -> CobaltPlayerErrorCallback {
    let run_ = move |(payload_size,): (u32,)| {
        #[repr(C)]
        struct Header_<'a> {
            player: CobaltRuntimeHandle,
            error: u32,
            message: &'a str,
        }
        const _: () = assert!(size_of::<Header_<'_>>() == 16 && align_of::<Header_<'_>>() == 4);
        let mut payload_ = Payload::take(payload_size);
        // SAFETY: `Header_` is the header of this callback type (R13.11). Each string
        // and array of it is resolved, once, before it is used.
        let header_ = unsafe {
            let at_ = payload_.header_ptr::<Header_<'_>>();
            payload_.resolve_str(&raw mut (*at_).message);
            payload_.header::<Header_<'_>>()
        };
        f_(header_.player, CobaltPlayerError::from_raw(header_.error), header_.message)
    };
    CobaltPlayerErrorCallback { id: runtime_glue::CALLBACKS_VI.register(run_) }
}

impl Drop for CobaltPlayerErrorCallback {
    fn drop(&mut self) {
        runtime_glue::CALLBACKS_VI.unregister(self.id);
    }
}

// ---- Imports ----

// MODULE_IMPORT Handle create(Handle window, CreationParam creation_param,
//                             DecoderStatusCallback decoder_status_callback,
//                             StatusCallback status_callback,
//                             ErrorCallback error_callback);
pub(crate) fn cobalt_player_create(
    window: CobaltRuntimeHandle,
    creation_param: &CobaltPlayerCreationParam<'_>,
    decoder_status_callback: &CobaltPlayerDecoderStatusCallback,
    status_callback: &CobaltPlayerStatusCallback,
    error_callback: &CobaltPlayerErrorCallback,
) -> CobaltRuntimeHandle {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5).
    unsafe {
        player_raw::cobalt_player_create(
            window,
            creation_param as *const CobaltPlayerCreationParam<'_> as u32,
            decoder_status_callback.id,
            status_callback.id,
            error_callback.id,
        )
    }
}

// MODULE_IMPORT OutputMode get_preferred_output_mode(
//     CreationParam creation_param);
pub(crate) fn cobalt_player_get_preferred_output_mode(
    creation_param: &CobaltPlayerCreationParam<'_>,
) -> CobaltPlayerOutputMode {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5).
    let result_ = unsafe {
        player_raw::cobalt_player_get_preferred_output_mode(
            creation_param as *const CobaltPlayerCreationParam<'_> as u32,
        )
    };
    CobaltPlayerOutputMode::from_raw(result_)
}

// MODULE_IMPORT void destroy(Handle player);
pub(crate) fn cobalt_player_destroy(player: CobaltRuntimeHandle) {
    unsafe { player_raw::cobalt_player_destroy(player) }
}

// MODULE_IMPORT void seek(Handle player, int64_t seek_to_timestamp,
//                         int32_t ticket);
pub(crate) fn cobalt_player_seek(player: CobaltRuntimeHandle, seek_to_timestamp: i64, ticket: i32) {
    unsafe { player_raw::cobalt_player_seek(player, seek_to_timestamp as u64, ticket as u32) }
}

// MODULE_IMPORT void write_audio_samples(Handle player,
//                                        ARRAY(AudioSample) samples);
pub(crate) fn cobalt_player_write_audio_samples(
    player: CobaltRuntimeHandle,
    samples: &[CobaltPlayerAudioSample<'_>],
) {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5).
    unsafe {
        player_raw::cobalt_player_write_audio_samples(
            player,
            samples.as_ptr() as u32,
            samples.len() as u32,
        )
    }
}

// MODULE_IMPORT void write_video_samples(Handle player,
//                                        ARRAY(VideoSample) samples);
pub(crate) fn cobalt_player_write_video_samples(
    player: CobaltRuntimeHandle,
    samples: &[CobaltPlayerVideoSample<'_>],
) {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5).
    unsafe {
        player_raw::cobalt_player_write_video_samples(
            player,
            samples.as_ptr() as u32,
            samples.len() as u32,
        )
    }
}

// MODULE_IMPORT int32_t get_maximum_number_of_samples_per_write(
//     Handle player, media::Type media_type);
pub(crate) fn cobalt_player_get_maximum_number_of_samples_per_write(
    player: CobaltRuntimeHandle,
    media_type: CobaltMediaType,
) -> i32 {
    let result_ = unsafe {
        player_raw::cobalt_player_get_maximum_number_of_samples_per_write(player, media_type as u32)
    };
    result_ as i32
}

// MODULE_IMPORT void write_end_of_stream(Handle player,
//                                        media::Type media_type);
pub(crate) fn cobalt_player_write_end_of_stream(
    player: CobaltRuntimeHandle,
    media_type: CobaltMediaType,
) {
    unsafe { player_raw::cobalt_player_write_end_of_stream(player, media_type as u32) }
}

// MODULE_IMPORT void set_bounds(Handle player, int32_t z_index, int32_t x,
//                               int32_t y, int32_t width, int32_t height);
pub(crate) fn cobalt_player_set_bounds(
    player: CobaltRuntimeHandle,
    z_index: i32,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
) {
    unsafe {
        player_raw::cobalt_player_set_bounds(
            player,
            z_index as u32,
            x as u32,
            y as u32,
            width as u32,
            height as u32,
        )
    }
}

// MODULE_IMPORT bool set_playback_rate(Handle player, double playback_rate);
pub(crate) fn cobalt_player_set_playback_rate(
    player: CobaltRuntimeHandle,
    playback_rate: f64,
) -> bool {
    let result_ = unsafe { player_raw::cobalt_player_set_playback_rate(player, playback_rate) };
    result_ != 0
}

// MODULE_IMPORT void set_volume(Handle player, double volume);
pub(crate) fn cobalt_player_set_volume(player: CobaltRuntimeHandle, volume: f64) {
    unsafe { player_raw::cobalt_player_set_volume(player, volume) }
}

// MODULE_IMPORT void get_info(Handle player, Info* info);
pub(crate) fn cobalt_player_get_info(player: CobaltRuntimeHandle, info: &mut CobaltPlayerInfo) {
    // SAFETY: the addresses are valid for the call (R12.5, R12.6).
    unsafe { player_raw::cobalt_player_get_info(player, info as *mut CobaltPlayerInfo as u32) }
}

// MODULE_IMPORT bool get_audio_configuration(
//     Handle player, int32_t index, media::AudioConfiguration* configuration);
pub(crate) fn cobalt_player_get_audio_configuration(
    player: CobaltRuntimeHandle,
    index: i32,
    configuration: &mut CobaltMediaAudioConfiguration,
) -> bool {
    // SAFETY: the addresses are valid for the call (R12.5, R12.6).
    let result_ = unsafe {
        player_raw::cobalt_player_get_audio_configuration(
            player,
            index as u32,
            configuration as *mut CobaltMediaAudioConfiguration as u32,
        )
    };
    result_ != 0
}
