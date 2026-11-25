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

// Generated from player.widl. The host API of the interface `player`: its
// constants and types, and the functions that host code implements (imports)
// and calls (exports). Do not edit.
//
// Players: the playback of the elementary streams of media. It follows
// starboard/player.h.
//
// A player is named by a handle, which create() gives. The app makes a
// player for each playback, and destroys it afterwards. The callbacks of a
// player run on the instance's thread, after the import that caused them has
// returned.
//
// To change this file, change the IDL file and run
// cobalt/wasm/tools/regen.py.

#ifndef COBALT_WASM_GEN_HOST_PLAYER_HOST_H_
#define COBALT_WASM_GEN_HOST_PLAYER_HOST_H_

#include <stddef.h>
#include <stdint.h>

#include <string_view>

#include "base/containers/span.h"
#include "base/functional/callback.h"
#include "cobalt/wasm/gen/host/drm_host.h"
#include "cobalt/wasm/gen/host/media_host.h"
#include "cobalt/wasm/gen/host/runtime_host.h"
#include "cobalt/wasm/host/core/wasm_env.h"

namespace cobalt::wasm {

// The duration of media whose duration is not known, such as a live stream.
inline constexpr int64_t COBALT_PLAYER_NO_DURATION = -1;

// The ticket that a player has before the first call of seek(). The player
// uses it for its first StatusCallback, with INITIALIZED.
inline constexpr int32_t COBALT_PLAYER_INITIAL_TICKET = 0;

// How far past the playback position the app writes audio samples, in
// microseconds: 0.5 seconds when every audio connector is local, and 10
// seconds when one is remote (get_audio_configuration()).
inline constexpr int64_t COBALT_PLAYER_WRITE_DURATION_LOCAL = 500000;
inline constexpr int64_t COBALT_PLAYER_WRITE_DURATION_REMOTE = 10000000;

// Whether a decoder can take more samples.
enum CobaltPlayerDecoderState : uint32_t {
  // The decoder asks for more samples.
  COBALT_PLAYER_DECODER_STATE_NEEDS_DATA = 0,
};

// The state of the playback.
enum CobaltPlayerState : uint32_t {
  // The player has just been made. It expects a call of seek(), to start
  // prerolling.
  COBALT_PLAYER_STATE_INITIALIZED = 0,
  // The player collects enough data to fill its pipeline, before it starts
  // to present. After the first preroll there is always a video frame to
  // show, also when a seek makes the player preroll again.
  COBALT_PLAYER_STATE_PREROLLING = 1,
  // The player presents media: it plays, or it is paused. This state says
  // that the preroll has ended.
  COBALT_PLAYER_STATE_PRESENTING = 2,
  // The player presents media, and is paused at the end of the stream.
  COBALT_PLAYER_STATE_END_OF_STREAM = 3,
  // The player is destroyed, and no more callbacks follow.
  COBALT_PLAYER_STATE_DESTROYED = 4,
};

enum CobaltPlayerError : uint32_t {
  COBALT_PLAYER_ERROR_DECODE = 0,
  // What the player can play has changed, likely because the system has
  // changed: an external GPU that decodes VP9 has been taken away, for
  // example. The app can try the playback again, maybe with another codec.
  COBALT_PLAYER_ERROR_CAPABILITY_CHANGED = 1,
};

// How the decoded video frames are output.
enum CobaltPlayerOutputMode : uint32_t {
  // The player makes a texture that the client draws each frame.
  COBALT_PLAYER_OUTPUT_MODE_DECODE_TO_TEXTURE = 0,
  // The platform shows the video on a layer far in the background, and puts
  // the graphics plane on top of it. The client punches a hole of alpha out
  // of the graphics plane, for the video to show through.
  COBALT_PLAYER_OUTPUT_MODE_PUNCH_OUT = 1,
  // Not an output mode.
  COBALT_PLAYER_OUTPUT_MODE_INVALID = 2,
};

// What create() and get_preferred_output_mode() need to know of a playback.
struct CobaltPlayerCreationParam {
  // The DRM system, if the stream has encrypted parts: a handle of the
  // interface drm. 0 if it has none.
  CobaltRuntimeHandle drm_system;
  // The audio stream. If its codec is NONE, the media has no audio track.
  CobaltMediaAudioStreamInfo audio_stream_info;
  // The video stream. If its codec is NONE, the media is audio only.
  CobaltMediaVideoStreamInfo video_stream_info;
  CobaltPlayerOutputMode output_mode;
};

// Where the side data of a sample comes from.
enum CobaltPlayerSampleSideDataType : uint32_t {
  // The BlockAdditional data of a Matroska or WebM container. Its first 8
  // bytes are the BlockAddID, in big-endian order, and the content of the
  // BlockAdditional follows.
  COBALT_PLAYER_SAMPLE_SIDE_DATA_TYPE_MATROSKA_BLOCK_ADDITIONAL = 0,
};

// Side data of a video sample: binary data that comes with it.
struct CobaltPlayerSampleSideData {
  CobaltPlayerSampleSideDataType side_data_type;
  base::span<const uint8_t> data;
};

// An audio sample to write: a whole audio frame.
struct CobaltPlayerAudioSample {
  // The data of the sample. The player copies it in write_audio_samples(),
  // and owns the copy: the app can free its data when the call returns.
  base::span<const uint8_t> buffer;
  // The timestamp of the sample, in microseconds.
  int64_t timestamp;
  CobaltMediaAudioSampleInfo info;
  // What decrypts the sample: one element if the sample is encrypted, and
  // none if it is not.
  base::span<const CobaltDrmSampleInfo> drm_info;
};

// A video sample to write: a sequence of whole NAL units.
struct CobaltPlayerVideoSample {
  // The data of the sample. The player copies it in write_video_samples(),
  // and owns the copy: the app can free its data when the call returns.
  base::span<const uint8_t> buffer;
  // The timestamp of the sample, in microseconds.
  int64_t timestamp;
  // The side data of the sample, if it has any.
  base::span<const CobaltPlayerSampleSideData> side_data;
  CobaltMediaVideoSampleInfo info;
  // What decrypts the sample: one element if the sample is encrypted, and
  // none if it is not.
  base::span<const CobaltDrmSampleInfo> drm_info;
};

// The state of a playback at one moment.
struct CobaltPlayerInfo {
  // The position of the playback, as exact as it can be, in microseconds.
  alignas(8) int64_t current_media_timestamp;
  // The duration of the media, as far as it is known, in microseconds.
  alignas(8) int64_t duration;
  // The start date of the media, in microseconds since 1601-01-01 UTC.
  alignas(8) int64_t start_date;
  // The size of the frame that is shown, in pixels. 0 if the player does not
  // give it.
  int32_t frame_width;
  int32_t frame_height;
  // Whether the playback is paused.
  bool is_paused;
  // The volume of the player, from 0 to 1.
  alignas(8) double volume;
  // The video frames that the player has got since it was made.
  int32_t total_video_frames;
  // The video frames that were decoded but not shown since then.
  int32_t dropped_video_frames;
  // The video frames that could not be decoded since then.
  int32_t corrupted_video_frames;
  // The rate of the playback: 1.0 is the normal speed.
  alignas(8) double playback_rate;
};
static_assert(sizeof(CobaltPlayerInfo) == 72 && alignof(CobaltPlayerInfo) == 8);
static_assert(offsetof(CobaltPlayerInfo, current_media_timestamp) == 0);
static_assert(offsetof(CobaltPlayerInfo, duration) == 8);
static_assert(offsetof(CobaltPlayerInfo, start_date) == 16);
static_assert(offsetof(CobaltPlayerInfo, frame_width) == 24);
static_assert(offsetof(CobaltPlayerInfo, frame_height) == 28);
static_assert(offsetof(CobaltPlayerInfo, is_paused) == 32);
static_assert(offsetof(CobaltPlayerInfo, volume) == 40);
static_assert(offsetof(CobaltPlayerInfo, total_video_frames) == 48);
static_assert(offsetof(CobaltPlayerInfo, dropped_video_frames) == 52);
static_assert(offsetof(CobaltPlayerInfo, corrupted_video_frames) == 56);
static_assert(offsetof(CobaltPlayerInfo, playback_rate) == 64);

// Says that a decoder of the player has changed its state, after a call of
// seek() or of a write function: never before the first seek(). `ticket` is
// that of the last seek() that the player had got. After NEEDS_DATA the app
// makes at most one call to write samples of `media_type`, or to write the
// end of its stream, and then waits for the next NEEDS_DATA.
// typedef void DecoderStatusCallback(Handle player, media::Type media_type,
//                                    DecoderState state, int32_t ticket);
using CobaltPlayerDecoderStatusCallback =
    base::RepeatingCallback<void(CobaltRuntimeHandle player,
                                 CobaltMediaType media_type,
                                 CobaltPlayerDecoderState state,
                                 int32_t ticket)>;

// Says that the state of the playback has changed. `ticket` is that of the
// last seek() that the player had got.
// typedef void StatusCallback(Handle player, State state, int32_t ticket);
using CobaltPlayerStatusCallback = base::RepeatingCallback<
    void(CobaltRuntimeHandle player, CobaltPlayerState state, int32_t ticket)>;

// Says that the player has an error. `message` says more about it, for a
// person to read: it can be empty.
// typedef void ErrorCallback(Handle player, Error error, string message);
using CobaltPlayerErrorCallback =
    base::RepeatingCallback<void(CobaltRuntimeHandle player,
                                 CobaltPlayerError error,
                                 std::string_view message)>;

// Imports: the host implements these.

// Makes a player, with everything that it needs to work. The result is 0 if
// the platform can't have one more player, or can't make this one.
// `window` is where the player shows its video: 0 for the window that the
// platform has. The callbacks are those of the player for as long as it
// exists. No decoder of the player asks for data before the first seek().
// MODULE_IMPORT Handle create(Handle window, CreationParam creation_param,
//                             DecoderStatusCallback decoder_status_callback,
//                             StatusCallback status_callback,
//                             ErrorCallback error_callback);
CobaltRuntimeHandle cobalt_player_create(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle window,
    const CobaltPlayerCreationParam& creation_param,
    CobaltPlayerDecoderStatusCallback decoder_status_callback,
    CobaltPlayerStatusCallback status_callback,
    CobaltPlayerErrorCallback error_callback);

// Gives the output mode that the platform prefers for the playback that
// `creation_param` describes. If its `output_mode` is INVALID, the app has no
// wish. If not, the result is that mode if the platform supports it, and
// else as with INVALID. It does not say whether the media can be played.
// MODULE_IMPORT OutputMode get_preferred_output_mode(
//     CreationParam creation_param);
CobaltPlayerOutputMode cobalt_player_get_preferred_output_mode(
    const WasmEnvPtr& env,
    const CobaltPlayerCreationParam& creation_param);

// Destroys a player, with everything that it has. No callback of the player
// runs after it, and the handle is not one of a player any more.
// MODULE_IMPORT void destroy(Handle player);
void cobalt_player_destroy(const WasmEnvPtr& env, CobaltRuntimeHandle player);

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
void cobalt_player_seek(const WasmEnvPtr& env,
                        CobaltRuntimeHandle player,
                        int64_t seek_to_timestamp,
                        int32_t ticket);

// Writes audio samples to the player: at least one, and at most
// get_maximum_number_of_samples_per_write(). The player copies the samples
// in the call, and keeps nothing of `samples` after it. The samples can have
// another codec or mime than the ones before them, if
// media::can_change_type() allows that change.
// MODULE_IMPORT void write_audio_samples(Handle player,
//                                        ARRAY(AudioSample) samples);
void cobalt_player_write_audio_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle player,
    base::span<const CobaltPlayerAudioSample> samples);

// Writes video samples to the player, as write_audio_samples() does for
// audio.
// MODULE_IMPORT void write_video_samples(Handle player,
//                                        ARRAY(VideoSample) samples);
void cobalt_player_write_video_samples(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle player,
    base::span<const CobaltPlayerVideoSample> samples);

// Gives the most samples of `media_type` that one call can write.
// MODULE_IMPORT int32_t get_maximum_number_of_samples_per_write(
//     Handle player, media::Type media_type);
int32_t cobalt_player_get_maximum_number_of_samples_per_write(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle player,
    CobaltMediaType media_type);

// Tells the player that the stream of `media_type` has no more samples. A
// call of seek() undoes it, as it does the samples that were written.
// MODULE_IMPORT void write_end_of_stream(Handle player,
//                                        media::Type media_type);
void cobalt_player_write_end_of_stream(const WasmEnvPtr& env,
                                       CobaltRuntimeHandle player,
                                       CobaltMediaType media_type);

// Sets where the player shows its video, in the coordinates of the graphics
// plane: the upper left corner, and the size. It takes effect with the next
// frame of the graphics. Of two players that overlap, the one with the
// larger `z_index` is on top. Only a player with the output mode PUNCH_OUT
// uses it. It can be called for every frame of the graphics.
// MODULE_IMPORT void set_bounds(Handle player, int32_t z_index, int32_t x,
//                               int32_t y, int32_t width, int32_t height);
void cobalt_player_set_bounds(const WasmEnvPtr& env,
                              CobaltRuntimeHandle player,
                              int32_t z_index,
                              int32_t x,
                              int32_t y,
                              int32_t width,
                              int32_t height);

// Sets the rate of the playback: 1.0 is the normal speed, and 0.0 pauses.
// The result is false if the player can't play at that rate: a negative
// rate, or one that is too high.
// MODULE_IMPORT bool set_playback_rate(Handle player, double playback_rate);
bool cobalt_player_set_playback_rate(const WasmEnvPtr& env,
                                     CobaltRuntimeHandle player,
                                     double playback_rate);

// Sets the volume of the player, from 0.0, which is silent, to 1.0.
// MODULE_IMPORT void set_volume(Handle player, double volume);
void cobalt_player_set_volume(const WasmEnvPtr& env,
                              CobaltRuntimeHandle player,
                              double volume);

// Gives the state of the playback as it is now. It is cheap, and can be
// called often.
// MODULE_IMPORT void get_info(Handle player, Info* info);
void cobalt_player_get_info(const WasmEnvPtr& env,
                            CobaltRuntimeHandle player,
                            CobaltPlayerInfo* info);

// Gives the configuration of the audio output `index` that the player uses.
// The result is false if the player has no such output: with `index` 0, it
// has no audio output. The app takes its audio write duration from it:
// WRITE_DURATION_REMOTE if one of the connectors is remote or wireless, and
// WRITE_DURATION_LOCAL if not, or if there is no output.
// MODULE_IMPORT bool get_audio_configuration(
//     Handle player, int32_t index, media::AudioConfiguration* configuration);
bool cobalt_player_get_audio_configuration(
    const WasmEnvPtr& env,
    CobaltRuntimeHandle player,
    int32_t index,
    CobaltMediaAudioConfiguration* configuration);

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_GEN_HOST_PLAYER_HOST_H_
