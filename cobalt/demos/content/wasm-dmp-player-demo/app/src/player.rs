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

//! Plays the streams of .dmp files with the Cobalt Wasm binding.
//!
//! play() puts the bytes of every sample into a buffer store, makes a player
//! for the store, and starts a timer. The rest happens in callbacks, which
//! the host runs later:
//!
//!   the player is INITIALIZED   the app seeks to 0, writes every sample, and
//!                               writes the end of each stream
//!   the timer, twice a second   the app asks the player where it is, and
//!                               tells the page
//!   the player is END_OF_STREAM, or has an error, or does not move for ten
//!   seconds                     the app destroys what it made, and tells the
//!                               page how it went

use std::cell::{Cell, RefCell};

use cobalt_wasm::buffer_store::*;
use cobalt_wasm::media::*;
use cobalt_wasm::player::*;
use cobalt_wasm::runtime::{CobaltRuntimeHandle, COBALT_RUNTIME_INVALID_HANDLE};
use cobalt_wasm::system::*;

use crate::dmp::{AudioStream, Dmp, VideoInfo, VideoStream};
use crate::{done, log};

// How often the app asks the player where it is.
const TICK_MS: u32 = 500;
// The playback has failed when its position is the same for this many ticks.
const STALLED_TICKS: u32 = 20;
// How many buffers one call gives to the buffer store.
const BUFFERS_PER_CALL: usize = 64;
// How far before its last sample a playback can say that it has ended.
const END_TOLERANCE_US: i64 = 1_000_000;

thread_local! {
    // The playback that is in progress. The callbacks find it here.
    static PLAYBACK: RefCell<Option<Playback>> = const { RefCell::new(None) };
    // The video surface id that a player is made with: 0, which is no
    // surface, until set_video_surface_id() has set another.
    static VIDEO_SURFACE_ID: Cell<u32> = const { Cell::new(0) };
    // The experimental features that a player is made with: the key and the
    // value of each, once set_experimental_features() has set them.
    static EXPERIMENTAL_FEATURES: RefCell<Vec<(String, i64)>> =
        const { RefCell::new(Vec::new()) };
}

// A playback: what the app has made in the host for it, and how far it is.
struct Playback {
    store: CobaltRuntimeHandle,
    player: CobaltRuntimeHandle,
    timer: CobaltRuntimeHandle,
    // The samples, in the order in which they are written. The store has
    // the bytes of each, in a buffer: the app keeps the rest, and gives it
    // to the player with each write.
    audio_samples: Vec<CobaltPlayerAudioSample<'static>>,
    video_samples: Vec<CobaltPlayerVideoSample<'static>>,
    has_audio: bool,
    has_video: bool,
    // The timestamp of the last sample, in microseconds.
    last_timestamp: i64,
    // The position that the last tick saw, and for how many ticks.
    position: i64,
    ticks_at_position: u32,
    ticks: u32,
    // How the playback has ended, once it has.
    result: Option<bool>,
    // The callbacks of the player and of the timer. The host can run them
    // for as long as the player and the timer exist, so they live as long as
    // the playback (R17.19).
    _decoder_status: CobaltPlayerDecoderStatusCallback,
    _status: CobaltPlayerStatusCallback,
    _error: CobaltPlayerErrorCallback,
    _tick: CobaltSystemTimerCallback,
}

// The variant of an enum of the binding that has the number `$value`, which
// is from a .dmp file: a file has the numbers of the Starboard enums, and
// the enums of the Cobalt Wasm IDL have the same ones. `None` if no variant
// of the list has it.
macro_rules! variant_of {
    ($value:expr, [$($variant:expr),+ $(,)?]) => {
        [$($variant),+].into_iter().find(|variant| *variant as u32 == $value)
    };
}

fn audio_codec(codec: u32) -> Result<CobaltMediaAudioCodec, String> {
    use CobaltMediaAudioCodec::*;
    variant_of!(codec, [Aac, Ac3, Eac3, Opus, Vorbis, Mp3, Flac, Pcm, Iamf])
        .ok_or_else(|| format!("its audio codec, {codec}, is not one of the IDL"))
}

fn video_codec(codec: u32) -> Result<CobaltMediaVideoCodec, String> {
    use CobaltMediaVideoCodec::*;
    variant_of!(codec, [H264, H265, Mpeg2, Theora, Vc1, Av1, Vp8, Vp9, Av2])
        .ok_or_else(|| format!("its video codec, {codec}, is not one of the IDL"))
}

fn color_metadata(info: &VideoInfo) -> CobaltMediaColorMetadata {
    use CobaltMediaMatrixId as Matrix;
    use CobaltMediaPrimaryId as Primary;
    use CobaltMediaRangeId as Range;
    use CobaltMediaTransferId as Transfer;
    let mastering = &info.mastering_metadata;
    CobaltMediaColorMetadata {
        bits_per_channel: info.bits_per_channel,
        chroma_subsampling_horizontal: info.chroma_subsampling_horizontal,
        chroma_subsampling_vertical: info.chroma_subsampling_vertical,
        cb_subsampling_horizontal: info.cb_subsampling_horizontal,
        cb_subsampling_vertical: info.cb_subsampling_vertical,
        chroma_siting_horizontal: info.chroma_siting_horizontal,
        chroma_siting_vertical: info.chroma_siting_vertical,
        mastering_metadata: CobaltMediaMasteringMetadata {
            primary_r_chromaticity_x: mastering[0],
            primary_r_chromaticity_y: mastering[1],
            primary_g_chromaticity_x: mastering[2],
            primary_g_chromaticity_y: mastering[3],
            primary_b_chromaticity_x: mastering[4],
            primary_b_chromaticity_y: mastering[5],
            white_point_chromaticity_x: mastering[6],
            white_point_chromaticity_y: mastering[7],
            luminance_max: mastering[8],
            luminance_min: mastering[9],
        },
        max_cll: info.max_cll,
        max_fall: info.max_fall,
        // A number that the enum does not have counts as not given.
        primaries: variant_of!(
            info.primaries,
            [
                Primary::Reserved0,
                Primary::Bt709,
                Primary::Reserved,
                Primary::Bt470m,
                Primary::Bt470bg,
                Primary::Smpte170m,
                Primary::Smpte240m,
                Primary::Film,
                Primary::Bt2020,
                Primary::SmpteSt4281,
                Primary::SmpteSt4312,
                Primary::SmpteSt4321,
                Primary::Unknown,
                Primary::XyzD50,
                Primary::Custom,
            ]
        )
        .unwrap_or(Primary::Unspecified),
        transfer: variant_of!(
            info.transfer,
            [
                Transfer::Reserved0,
                Transfer::Bt709,
                Transfer::Reserved,
                Transfer::Gamma22,
                Transfer::Gamma28,
                Transfer::Smpte170m,
                Transfer::Smpte240m,
                Transfer::Linear,
                Transfer::Log,
                Transfer::LogSqrt,
                Transfer::Iec6196624,
                Transfer::Bt1361Ecg,
                Transfer::Iec6196621,
                Transfer::Bt202010bit,
                Transfer::Bt202012bit,
                Transfer::SmpteSt2084,
                Transfer::SmpteSt4281,
                Transfer::AribStdB67,
                Transfer::Unknown,
                Transfer::Gamma24,
                Transfer::SmpteSt2084NonHdr,
                Transfer::Custom,
            ]
        )
        .unwrap_or(Transfer::Unspecified),
        matrix: variant_of!(
            info.matrix,
            [
                Matrix::Rgb,
                Matrix::Bt709,
                Matrix::Reserved,
                Matrix::Fcc,
                Matrix::Bt470bg,
                Matrix::Smpte170m,
                Matrix::Smpte240m,
                Matrix::Ycgco,
                Matrix::Bt2020NonconstantLuminance,
                Matrix::Bt2020ConstantLuminance,
                Matrix::Ydzdx,
                Matrix::Invalid,
            ]
        )
        .unwrap_or(Matrix::Unspecified),
        range: variant_of!(info.range, [Range::Limited, Range::Full, Range::Derived])
            .unwrap_or(Range::Unspecified),
        custom_primary_matrix: info.custom_primary_matrix,
    }
}

// The stream info of `stream` for the player, or the one that says that the
// media has no audio. A .dmp file has no mime.
fn audio_stream_info<'a>(
    stream: Option<(&'a Dmp, &'a AudioStream)>,
) -> Result<CobaltMediaAudioStreamInfo<'a>, String> {
    let Some((file, stream)) = stream else {
        return Ok(CobaltMediaAudioStreamInfo {
            codec: CobaltMediaAudioCodec::None,
            mime: "",
            number_of_channels: 0,
            samples_per_second: 0,
            bits_per_sample: 0,
            audio_specific_config: &[],
        });
    };
    Ok(CobaltMediaAudioStreamInfo {
        codec: audio_codec(stream.codec)?,
        mime: "",
        number_of_channels: stream.number_of_channels.into(),
        samples_per_second: stream.samples_per_second,
        bits_per_sample: stream.bits_per_sample.into(),
        audio_specific_config: file.bytes(&stream.audio_specific_config),
    })
}

// The stream info of `stream` for the player, or the one that says that the
// media has no video.
fn video_stream_info(
    stream: Option<&VideoStream>,
) -> Result<CobaltMediaVideoStreamInfo<'static>, String> {
    let (codec, info) = match stream {
        Some(stream) => (video_codec(stream.codec)?, stream.info),
        None => (CobaltMediaVideoCodec::None, VideoInfo::default()),
    };
    Ok(CobaltMediaVideoStreamInfo {
        codec,
        mime: "",
        max_video_capabilities: "",
        frame_width: info.frame_width,
        frame_height: info.frame_height,
        color_metadata: color_metadata(&info),
    })
}

fn seconds(microseconds: i64) -> f64 {
    microseconds as f64 / 1_000_000.0
}

/// Says what `file` has, for a person to read. An error if a stream of the
/// file has a codec that the player can't be given.
pub fn describe(file: &Dmp) -> Result<String, String> {
    let mut parts = Vec::new();
    if let Some(stream) = &file.audio {
        parts.push(format!(
            "{:?} audio, {} channels, {} Hz, {} samples",
            audio_codec(stream.codec)?,
            stream.number_of_channels,
            stream.samples_per_second,
            stream.samples.len()
        ));
    }
    if let Some(stream) = &file.video {
        let key_frames = stream.samples.iter().filter(|sample| sample.is_key_frame).count();
        parts.push(format!(
            "{:?} video, {} x {}, {} samples, {} of them key frames",
            video_codec(stream.codec)?,
            stream.info.frame_width,
            stream.info.frame_height,
            stream.samples.len(),
            key_frames
        ));
    }
    if parts.is_empty() {
        return Err("it has no samples".into());
    }
    Ok(parts.join("; "))
}

// Puts each of `data` into `store`, as a buffer, and gives the ids of the
// buffers, in the same order.
fn add_buffers(
    store: CobaltRuntimeHandle,
    data: &[&[u8]],
) -> Result<Vec<CobaltBufferStoreBufferId>, String> {
    let mut ids = Vec::with_capacity(data.len());
    for chunk in data.chunks(BUFFERS_PER_CALL) {
        let buffers: Vec<_> = chunk.iter().map(|data| CobaltBufferStoreBuffer { data }).collect();
        let mut chunk_ids = [COBALT_BUFFER_STORE_INVALID_BUFFER_ID; BUFFERS_PER_CALL];
        let chunk_ids = &mut chunk_ids[..buffers.len()];
        let added = cobalt_buffer_store_add_buffers(store, &buffers, chunk_ids) as usize;
        if added != buffers.len() {
            return Err(format!("the buffer store took {added} of {} buffers", buffers.len()));
        }
        ids.extend_from_slice(chunk_ids);
    }
    Ok(ids)
}

// The samples of `stream`, as the player takes them: the bytes of each are
// put into `store`, and the sample names the buffer that has them.
fn audio_samples(
    store: CobaltRuntimeHandle,
    file: &Dmp,
    stream: &AudioStream,
) -> Result<Vec<CobaltPlayerAudioSample<'static>>, String> {
    let data: Vec<_> = stream.samples.iter().map(|sample| file.bytes(&sample.data)).collect();
    let ids = add_buffers(store, &data)?;
    let samples = stream.samples.iter().zip(ids).map(|(sample, buffer)| CobaltPlayerAudioSample {
        buffer,
        timestamp: sample.timestamp,
        discarded_duration_from_front: 0,
        discarded_duration_from_back: 0,
        drm_info: &[],
    });
    Ok(samples.collect())
}

// As audio_samples(), for video.
fn video_samples(
    store: CobaltRuntimeHandle,
    file: &Dmp,
    stream: &VideoStream,
) -> Result<Vec<CobaltPlayerVideoSample<'static>>, String> {
    let data: Vec<_> = stream.samples.iter().map(|sample| file.bytes(&sample.data)).collect();
    let ids = add_buffers(store, &data)?;
    let samples = stream.samples.iter().zip(ids).map(|(sample, buffer)| CobaltPlayerVideoSample {
        buffer,
        timestamp: sample.timestamp,
        is_key_frame: sample.is_key_frame,
        side_data: &[],
        drm_info: &[],
    });
    Ok(samples.collect())
}

/// Sets the video surface id that a player is made with. The host pairs the
/// player with the <video> element of the page that has the same id, and
/// the player shows its video where the element is. 0 is no surface: the
/// host makes no player with it for media that has video. It is for the
/// playbacks that start later.
pub fn set_video_surface_id(video_surface_id: u32) {
    VIDEO_SURFACE_ID.with(|id| id.set(video_surface_id));
}

/// Sets the experimental features that a player is made with: the key and
/// the value of each. They are for the playbacks that start later: a player
/// has those that it was made with for as long as it exists.
pub fn set_experimental_features(features: Vec<(String, i64)>) {
    EXPERIMENTAL_FEATURES.with(|current| *current.borrow_mut() = features);
}

/// Starts to play the audio stream of the file `audio` and the video stream
/// of the file `video`, together, or the one of them that is given. The
/// files are not needed after the call: the buffer store has a copy of the
/// bytes of their samples, and the app keeps the rest of each sample. The
/// player shows its video where the element of the page with the video surface
/// id of set_video_surface_id() is, and has the experimental features of
/// set_experimental_features(). An error if the playback can't start.
pub fn play(audio: Option<&Dmp>, video: Option<&Dmp>) -> Result<(), String> {
    if PLAYBACK.with(|playback| playback.borrow().is_some()) {
        return Err("a playback is in progress".into());
    }
    // Each stream with its file, which has the bytes of its samples.
    let audio = audio.and_then(|file| file.audio.as_ref().map(|stream| (file, stream)));
    let video = video.and_then(|file| file.video.as_ref().map(|stream| (file, stream)));
    if audio.is_none() && video.is_none() {
        return Err("no audio and no video is set".into());
    }
    let audio_info = audio_stream_info(audio)?;
    let video_info = video_stream_info(video.map(|(_, stream)| stream))?;

    // The store is as large as the samples are.
    let audio_sizes = audio.iter().flat_map(|(_, stream)| &stream.samples).map(|s| s.data.len());
    let video_sizes = video.iter().flat_map(|(_, stream)| &stream.samples).map(|s| s.data.len());
    let size: usize = audio_sizes.chain(video_sizes).sum();
    let store =
        i32::try_from(size).map_or(COBALT_RUNTIME_INVALID_HANDLE, cobalt_buffer_store_create);
    if store == COBALT_RUNTIME_INVALID_HANDLE {
        return Err(format!("the platform has no buffer store of {size} bytes"));
    }
    let added = audio
        .map_or(Ok(Vec::new()), |(file, stream)| audio_samples(store, file, stream))
        .and_then(|audio_samples| {
            video
                .map_or(Ok(Vec::new()), |(file, stream)| video_samples(store, file, stream))
                .map(|video_samples| (audio_samples, video_samples))
        });
    let (audio_samples, video_samples) = match added {
        Ok(samples) => samples,
        Err(error) => {
            cobalt_buffer_store_destroy(store);
            return Err(error);
        }
    };
    log(&format!(
        "the buffer store has {} buffers, {} bytes",
        audio_samples.len() + video_samples.len(),
        cobalt_buffer_store_get_bytes_in_use(store)
    ));

    // Punch-out is the one output mode that create() takes for now.
    let output_mode = CobaltPlayerOutputMode::PunchOut;
    let preferred = cobalt_player_get_preferred_output_mode(
        COBALT_RUNTIME_INVALID_HANDLE,
        &audio_info,
        &video_info,
        output_mode,
    );
    if preferred != output_mode {
        log(&format!("the platform prefers the output mode {preferred:?}"));
    }
    let decoder_status = CobaltPlayerDecoderStatusCallback::new(|_, _, _| {});
    let status = CobaltPlayerStatusCallback::new(on_status);
    let error = CobaltPlayerErrorCallback::new(on_error);
    let features = EXPERIMENTAL_FEATURES.with(|features| features.borrow().clone());
    if !features.is_empty() {
        let text: Vec<String> =
            features.iter().map(|(key, value)| format!("{key}={value}")).collect();
        log(&format!("the player is made with the experimental features {}", text.join(", ")));
    }
    let features: Vec<CobaltPlayerExperimentalFeature<'_>> = features
        .iter()
        .map(|(key, value)| CobaltPlayerExperimentalFeature { key, value: *value })
        .collect();
    let player = cobalt_player_create(
        store,
        COBALT_RUNTIME_INVALID_HANDLE,
        // 0 is no surface: the host takes it only for media with no video.
        VIDEO_SURFACE_ID.with(Cell::get),
        &audio_info,
        &video_info,
        output_mode,
        &features,
        &decoder_status,
        &status,
        &error,
    );
    if player == COBALT_RUNTIME_INVALID_HANDLE {
        cobalt_buffer_store_destroy(store);
        return Err("the platform made no player".into());
    }
    let tick = CobaltSystemTimerCallback::new(on_tick);
    let timer = cobalt_system_set_timer(TICK_MS, true, &tick);
    if timer == COBALT_RUNTIME_INVALID_HANDLE {
        cobalt_player_destroy(player);
        cobalt_buffer_store_destroy(store);
        return Err("the platform made no timer".into());
    }

    let audio_end = audio.iter().flat_map(|(_, stream)| &stream.samples).map(|s| s.timestamp);
    let video_end = video.iter().flat_map(|(_, stream)| &stream.samples).map(|s| s.timestamp);
    let last_timestamp = audio_end.chain(video_end).max().unwrap_or(0);
    log(&format!("made a player: the media ends at {:.2} s", seconds(last_timestamp)));
    PLAYBACK.with(|playback| {
        *playback.borrow_mut() = Some(Playback {
            store,
            player,
            timer,
            audio_samples,
            video_samples,
            has_audio: audio.is_some(),
            has_video: video.is_some(),
            last_timestamp,
            position: 0,
            ticks_at_position: 0,
            ticks: 0,
            result: None,
            _decoder_status: decoder_status,
            _status: status,
            _error: error,
            _tick: tick,
        });
    });
    Ok(())
}

fn player_info(player: CobaltRuntimeHandle) -> CobaltPlayerInfo {
    let mut info = CobaltPlayerInfo {
        current_media_timestamp: 0,
        duration: 0,
        start_date: 0,
        frame_width: 0,
        frame_height: 0,
        is_paused: false,
        volume: 0.0,
        total_video_frames: 0,
        dropped_video_frames: 0,
        corrupted_video_frames: 0,
        playback_rate: 0.0,
    };
    cobalt_player_get_info(player, &mut info);
    info
}

// The status callback of the player.
fn on_status(player: CobaltRuntimeHandle, state: CobaltPlayerState) {
    PLAYBACK.with(|playback| {
        let mut playback = playback.borrow_mut();
        let Some(playback) = playback.as_mut().filter(|playback| playback.player == player) else {
            return;
        };
        log(&format!("the player is {state:?}"));
        match state {
            CobaltPlayerState::Initialized => playback.write_everything(),
            CobaltPlayerState::EndOfStream => {
                let position = player_info(player).current_media_timestamp;
                let ended = position.saturating_add(END_TOLERANCE_US) >= playback.last_timestamp;
                if !ended {
                    log(&format!("the playback ended early, at {:.2} s", seconds(position)));
                }
                playback.result.get_or_insert(ended);
            }
            _ => {}
        }
    });
}

// The error callback of the player.
fn on_error(player: CobaltRuntimeHandle, error: CobaltPlayerError, message: &str) {
    PLAYBACK.with(|playback| {
        let mut playback = playback.borrow_mut();
        let Some(playback) = playback.as_mut().filter(|playback| playback.player == player) else {
            return;
        };
        log(&format!("the player has an error, {error:?}: {message}"));
        playback.result = Some(false);
    });
}

// The callback of the timer.
fn on_tick() {
    let result = PLAYBACK.with(|playback| {
        let mut playback = playback.borrow_mut();
        let playback = playback.as_mut()?;
        if playback.result.is_none() {
            playback.watch();
        }
        playback.result
    });
    // The playback is taken out before it is ended, so that nothing is
    // borrowed when its callbacks are dropped: this one too, which runs now.
    if let Some(ok) = result {
        if let Some(playback) = PLAYBACK.with(|playback| playback.borrow_mut().take()) {
            playback.end(ok);
        }
    }
}

impl Playback {
    // Gives the player all that it plays: it takes samples ahead of time.
    fn write_everything(&self) {
        cobalt_player_seek(self.player, 0);
        if self.has_audio {
            cobalt_player_write_audio_samples(self.player, &self.audio_samples);
            cobalt_player_write_end_of_stream(self.player, CobaltMediaType::Audio);
        }
        if self.has_video {
            cobalt_player_write_video_samples(self.player, &self.video_samples);
            cobalt_player_write_end_of_stream(self.player, CobaltMediaType::Video);
        }
        log(&format!(
            "wrote {} samples, and the end of the stream",
            self.audio_samples.len() + self.video_samples.len()
        ));
    }

    // One tick: tells the page where the player is, and sees whether it
    // moves.
    fn watch(&mut self) {
        let info = player_info(self.player);
        let position = info.current_media_timestamp;
        if position == self.position {
            self.ticks_at_position += 1;
        } else {
            self.position = position;
            self.ticks_at_position = 0;
        }
        self.ticks += 1;
        // Once a second.
        if self.ticks % 2 == 0 {
            let mut text = format!("at {:.2} s", seconds(position));
            if self.has_video {
                text += &format!(
                    ", {} video frames, {} of them dropped",
                    info.total_video_frames, info.dropped_video_frames
                );
            }
            log(&text);
        }
        if self.ticks_at_position >= STALLED_TICKS {
            log(&format!("the player has not moved for {} s", STALLED_TICKS * TICK_MS / 1000));
            self.result = Some(false);
        }
    }

    // Destroys what the playback has in the host, and tells the page how it
    // went. The callbacks are dropped after it, with `self`.
    fn end(self, ok: bool) {
        cobalt_system_cancel_timer(self.timer);
        cobalt_player_destroy(self.player);
        cobalt_buffer_store_destroy(self.store);
        log(if ok { "the playback played to its end" } else { "the playback failed" });
        done(ok);
    }
}
