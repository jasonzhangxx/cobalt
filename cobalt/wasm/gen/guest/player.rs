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

//! Generated from player.widl. The API of the interface `player`, for app
//! code.
//!
//! To change this file, change the IDL file and run
//! cobalt/wasm/tools/regen.py.

// Players: the playback of the elementary streams of media. It follows
// starboard/player.h.
//
// A player is named by a handle, which create() gives. The app makes a
// player for each playback, and destroys it afterwards. The callbacks of a
// player run on the instance's thread, after the import that caused them has
// returned.

use crate::drm::CobaltDrmSampleInfo;
use crate::media::{
    CobaltMediaAudioConfiguration, CobaltMediaAudioSampleInfo, CobaltMediaAudioStreamInfo,
    CobaltMediaType, CobaltMediaVideoSampleInfo, CobaltMediaVideoStreamInfo,
};
use crate::player_glue;
use crate::runtime::CobaltRuntimeHandle;

// The duration of media whose duration is not known, such as a live stream.
pub const COBALT_PLAYER_NO_DURATION: i64 = -1;

// The ticket that a player has before the first call of seek(). The player
// uses it for its first StatusCallback, with INITIALIZED.
pub const COBALT_PLAYER_INITIAL_TICKET: i32 = 0;

// How far past the playback position the app writes audio samples, in
// microseconds: 0.5 seconds when every audio connector is local, and 10
// seconds when one is remote (get_audio_configuration()).
pub const COBALT_PLAYER_WRITE_DURATION_LOCAL: i64 = 500000;
pub const COBALT_PLAYER_WRITE_DURATION_REMOTE: i64 = 10000000;

// Whether a decoder can take more samples.
#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum CobaltPlayerDecoderState {
    // The decoder asks for more samples.
    NeedsData = 0,
}

// The state of the playback.
#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum CobaltPlayerState {
    // The player has just been made. It expects a call of seek(), to start
    // prerolling.
    Initialized = 0,
    // The player collects enough data to fill its pipeline, before it starts
    // to present. After the first preroll there is always a video frame to
    // show, also when a seek makes the player preroll again.
    Prerolling = 1,
    // The player presents media: it plays, or it is paused. This state says
    // that the preroll has ended.
    Presenting = 2,
    // The player presents media, and is paused at the end of the stream.
    EndOfStream = 3,
    // The player is destroyed, and no more callbacks follow.
    Destroyed = 4,
}

#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum CobaltPlayerError {
    Decode = 0,
    // What the player can play has changed, likely because the system has
    // changed: an external GPU that decodes VP9 has been taken away, for
    // example. The app can try the playback again, maybe with another codec.
    CapabilityChanged = 1,
}

// How the decoded video frames are output.
#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum CobaltPlayerOutputMode {
    // The player makes a texture that the client draws each frame.
    DecodeToTexture = 0,
    // The platform shows the video on a layer far in the background, and puts
    // the graphics plane on top of it. The client punches a hole of alpha out
    // of the graphics plane, for the video to show through.
    PunchOut = 1,
    // Not an output mode.
    Invalid = 2,
}

// What create() and get_preferred_output_mode() need to know of a playback.
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CobaltPlayerCreationParam<'a> {
    // The DRM system, if the stream has encrypted parts: a handle of the
    // interface drm. 0 if it has none.
    pub drm_system: CobaltRuntimeHandle,
    // The audio stream. If its codec is NONE, the media has no audio track.
    pub audio_stream_info: CobaltMediaAudioStreamInfo<'a>,
    // The video stream. If its codec is NONE, the media is audio only.
    pub video_stream_info: CobaltMediaVideoStreamInfo<'a>,
    pub output_mode: CobaltPlayerOutputMode,
}

// Where the side data of a sample comes from.
#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum CobaltPlayerSampleSideDataType {
    // The BlockAdditional data of a Matroska or WebM container. Its first 8
    // bytes are the BlockAddID, in big-endian order, and the content of the
    // BlockAdditional follows.
    MatroskaBlockAdditional = 0,
}

// Side data of a video sample: binary data that comes with it.
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CobaltPlayerSampleSideData<'a> {
    pub side_data_type: CobaltPlayerSampleSideDataType,
    pub data: &'a [u8],
}

// An audio sample to write: a whole audio frame.
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CobaltPlayerAudioSample<'a> {
    // The data of the sample. The player copies it in write_audio_samples(),
    // and owns the copy: the app can free its data when the call returns.
    pub buffer: &'a [u8],
    // The timestamp of the sample, in microseconds.
    pub timestamp: i64,
    pub info: CobaltMediaAudioSampleInfo<'a>,
    // What decrypts the sample: one element if the sample is encrypted, and
    // none if it is not.
    pub drm_info: &'a [CobaltDrmSampleInfo<'a>],
}

// A video sample to write: a sequence of whole NAL units.
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CobaltPlayerVideoSample<'a> {
    // The data of the sample. The player copies it in write_video_samples(),
    // and owns the copy: the app can free its data when the call returns.
    pub buffer: &'a [u8],
    // The timestamp of the sample, in microseconds.
    pub timestamp: i64,
    // The side data of the sample, if it has any.
    pub side_data: &'a [CobaltPlayerSampleSideData<'a>],
    pub info: CobaltMediaVideoSampleInfo<'a>,
    // What decrypts the sample: one element if the sample is encrypted, and
    // none if it is not.
    pub drm_info: &'a [CobaltDrmSampleInfo<'a>],
}

// The state of a playback at one moment.
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CobaltPlayerInfo {
    // The position of the playback, as exact as it can be, in microseconds.
    pub current_media_timestamp: i64,
    // The duration of the media, as far as it is known, in microseconds.
    pub duration: i64,
    // The start date of the media, in microseconds since 1601-01-01 UTC.
    pub start_date: i64,
    // The size of the frame that is shown, in pixels. 0 if the player does not
    // give it.
    pub frame_width: i32,
    pub frame_height: i32,
    // Whether the playback is paused.
    pub is_paused: bool,
    // The volume of the player, from 0 to 1.
    pub volume: f64,
    // The video frames that the player has got since it was made.
    pub total_video_frames: i32,
    // The video frames that were decoded but not shown since then.
    pub dropped_video_frames: i32,
    // The video frames that could not be decoded since then.
    pub corrupted_video_frames: i32,
    // The rate of the playback: 1.0 is the normal speed.
    pub playback_rate: f64,
}

// Says that a decoder of the player has changed its state, after a call of
// seek() or of a write function: never before the first seek(). `ticket` is
// that of the last seek() that the player had got. After NEEDS_DATA the app
// makes at most one call to write samples of `media_type`, or to write the
// end of its stream, and then waits for the next NEEDS_DATA.
// typedef void DecoderStatusCallback(Handle player, media::Type media_type,
//                                    DecoderState state, int32_t ticket);
pub struct CobaltPlayerDecoderStatusCallback {
    pub(crate) id: u32,
}

impl CobaltPlayerDecoderStatusCallback {
    pub fn new(
        f: impl FnMut(CobaltRuntimeHandle, CobaltMediaType, CobaltPlayerDecoderState, i32) + 'static,
    ) -> CobaltPlayerDecoderStatusCallback {
        player_glue::new_cobalt_player_decoder_status_callback(f)
    }
}

// Says that the state of the playback has changed. `ticket` is that of the
// last seek() that the player had got.
// typedef void StatusCallback(Handle player, State state, int32_t ticket);
pub struct CobaltPlayerStatusCallback {
    pub(crate) id: u32,
}

impl CobaltPlayerStatusCallback {
    pub fn new(
        f: impl FnMut(CobaltRuntimeHandle, CobaltPlayerState, i32) + 'static,
    ) -> CobaltPlayerStatusCallback {
        player_glue::new_cobalt_player_status_callback(f)
    }
}

// Says that the player has an error. `message` says more about it, for a
// person to read: it can be empty.
// typedef void ErrorCallback(Handle player, Error error, string message);
pub struct CobaltPlayerErrorCallback {
    pub(crate) id: u32,
}

impl CobaltPlayerErrorCallback {
    pub fn new(
        f: impl FnMut(CobaltRuntimeHandle, CobaltPlayerError, &str) + 'static,
    ) -> CobaltPlayerErrorCallback {
        player_glue::new_cobalt_player_error_callback(f)
    }
}

// Imports: app code calls these.

// Makes a player, with everything that it needs to work. The result is 0 if
// the platform can't have one more player, or can't make this one.
// `window` is where the player shows its video: 0 for the window that the
// platform has. The callbacks are those of the player for as long as it
// exists. No decoder of the player asks for data before the first seek().
// MODULE_IMPORT Handle create(Handle window, CreationParam creation_param,
//                             DecoderStatusCallback decoder_status_callback,
//                             StatusCallback status_callback,
//                             ErrorCallback error_callback);
pub fn cobalt_player_create(
    window: CobaltRuntimeHandle,
    creation_param: &CobaltPlayerCreationParam<'_>,
    decoder_status_callback: &CobaltPlayerDecoderStatusCallback,
    status_callback: &CobaltPlayerStatusCallback,
    error_callback: &CobaltPlayerErrorCallback,
) -> CobaltRuntimeHandle {
    player_glue::cobalt_player_create(
        window,
        creation_param,
        decoder_status_callback,
        status_callback,
        error_callback,
    )
}

// Gives the output mode that the platform prefers for the playback that
// `creation_param` describes. If its `output_mode` is INVALID, the app has no
// wish. If not, the result is that mode if the platform supports it, and
// else as with INVALID. It does not say whether the media can be played.
// MODULE_IMPORT OutputMode get_preferred_output_mode(
//     CreationParam creation_param);
pub fn cobalt_player_get_preferred_output_mode(
    creation_param: &CobaltPlayerCreationParam<'_>,
) -> CobaltPlayerOutputMode {
    player_glue::cobalt_player_get_preferred_output_mode(creation_param)
}

// Destroys a player, with everything that it has. No callback of the player
// runs after it, and the handle is not one of a player any more.
// MODULE_IMPORT void destroy(Handle player);
pub fn cobalt_player_destroy(player: CobaltRuntimeHandle) {
    player_glue::cobalt_player_destroy(player)
}

// Tells the player to stop the playback, if it has started, to empty its
// decoders, and to go back to PREROLLING. The playback starts again when the
// player can show the frame at `seek_to_timestamp`, in microseconds, or the
// nearest that it can. The app calls it before it writes the first sample.
// After it, the app writes no sample until the DecoderStatusCallback has
// said NEEDS_DATA with this `ticket`, for each media type. A seek can come
// before an earlier one has ended: the app then takes no notice of a
// DecoderStatusCallback with another ticket.
// MODULE_IMPORT void seek(Handle player, int64_t seek_to_timestamp,
//                         int32_t ticket);
pub fn cobalt_player_seek(player: CobaltRuntimeHandle, seek_to_timestamp: i64, ticket: i32) {
    player_glue::cobalt_player_seek(player, seek_to_timestamp, ticket)
}

// Writes audio samples to the player: at least one, and at most
// get_maximum_number_of_samples_per_write(). The player copies the samples
// in the call, and keeps nothing of `samples` after it. The samples can have
// another codec or mime than the ones before them, if
// media::can_change_type() allows that change.
// MODULE_IMPORT void write_audio_samples(Handle player,
//                                        ARRAY(AudioSample) samples);
pub fn cobalt_player_write_audio_samples(
    player: CobaltRuntimeHandle,
    samples: &[CobaltPlayerAudioSample<'_>],
) {
    player_glue::cobalt_player_write_audio_samples(player, samples)
}

// Writes video samples to the player, as write_audio_samples() does for
// audio.
// MODULE_IMPORT void write_video_samples(Handle player,
//                                        ARRAY(VideoSample) samples);
pub fn cobalt_player_write_video_samples(
    player: CobaltRuntimeHandle,
    samples: &[CobaltPlayerVideoSample<'_>],
) {
    player_glue::cobalt_player_write_video_samples(player, samples)
}

// Gives the most samples of `media_type` that one call can write.
// MODULE_IMPORT int32_t get_maximum_number_of_samples_per_write(
//     Handle player, media::Type media_type);
pub fn cobalt_player_get_maximum_number_of_samples_per_write(
    player: CobaltRuntimeHandle,
    media_type: CobaltMediaType,
) -> i32 {
    player_glue::cobalt_player_get_maximum_number_of_samples_per_write(player, media_type)
}

// Tells the player that the stream of `media_type` has no more samples. A
// call of seek() undoes it, as it does the samples that were written.
// MODULE_IMPORT void write_end_of_stream(Handle player,
//                                        media::Type media_type);
pub fn cobalt_player_write_end_of_stream(player: CobaltRuntimeHandle, media_type: CobaltMediaType) {
    player_glue::cobalt_player_write_end_of_stream(player, media_type)
}

// Sets where the player shows its video, in the coordinates of the graphics
// plane: the upper left corner, and the size. It takes effect with the next
// frame of the graphics. Of two players that overlap, the one with the
// larger `z_index` is on top. Only a player with the output mode PUNCH_OUT
// uses it. It can be called for every frame of the graphics.
// MODULE_IMPORT void set_bounds(Handle player, int32_t z_index, int32_t x,
//                               int32_t y, int32_t width, int32_t height);
pub fn cobalt_player_set_bounds(
    player: CobaltRuntimeHandle,
    z_index: i32,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
) {
    player_glue::cobalt_player_set_bounds(player, z_index, x, y, width, height)
}

// Sets the rate of the playback: 1.0 is the normal speed, and 0.0 pauses.
// The result is false if the player can't play at that rate: a negative
// rate, or one that is too high.
// MODULE_IMPORT bool set_playback_rate(Handle player, double playback_rate);
pub fn cobalt_player_set_playback_rate(player: CobaltRuntimeHandle, playback_rate: f64) -> bool {
    player_glue::cobalt_player_set_playback_rate(player, playback_rate)
}

// Sets the volume of the player, from 0.0, which is silent, to 1.0.
// MODULE_IMPORT void set_volume(Handle player, double volume);
pub fn cobalt_player_set_volume(player: CobaltRuntimeHandle, volume: f64) {
    player_glue::cobalt_player_set_volume(player, volume)
}

// Gives the state of the playback as it is now. It is cheap, and can be
// called often.
// MODULE_IMPORT void get_info(Handle player, Info* info);
pub fn cobalt_player_get_info(player: CobaltRuntimeHandle, info: &mut CobaltPlayerInfo) {
    player_glue::cobalt_player_get_info(player, info)
}

// Gives the configuration of the audio output `index` that the player uses.
// The result is false if the player has no such output: with `index` 0, it
// has no audio output. The app takes its audio write duration from it:
// WRITE_DURATION_REMOTE if one of the connectors is remote or wireless, and
// WRITE_DURATION_LOCAL if not, or if there is no output.
// MODULE_IMPORT bool get_audio_configuration(
//     Handle player, int32_t index, media::AudioConfiguration* configuration);
pub fn cobalt_player_get_audio_configuration(
    player: CobaltRuntimeHandle,
    index: i32,
    configuration: &mut CobaltMediaAudioConfiguration,
) -> bool {
    player_glue::cobalt_player_get_audio_configuration(player, index, configuration)
}
