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

#ifndef COBALT_WASM_HOST_MEDIA_PLAYER_H_
#define COBALT_WASM_HOST_MEDIA_PLAYER_H_

#include <stddef.h>
#include <stdint.h>

#include <atomic>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "base/containers/circular_deque.h"
#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/single_thread_task_runner.h"
#include "cobalt/wasm/gen/host/media_host.h"
#include "cobalt/wasm/gen/host/media_store_host.h"
#include "cobalt/wasm/gen/host/player_host.h"
#include "cobalt/wasm/host/core/wasm_env.h"
#include "cobalt/wasm/host/core/wasm_resource.h"
#include "cobalt/wasm/host/media/media_store.h"
#include "cobalt/wasm/host/media/wasm_player_registry.h"
#include "starboard/drm.h"
#include "starboard/media.h"
#include "starboard/player.h"

namespace media {
class SbPlayerInterface;
}  // namespace media

namespace cobalt::wasm {

// A player of player.widl: an SbPlayer, the samples that it has still to
// play, and the callbacks of the guest. The env of the instance owns it, as
// a resource: create() gives it to the env, and destroy() removes it.
//
// The guest writes samples of the player's media store ahead of time. They
// wait in the player, audio and video apart, and the player gives them to
// Starboard when its decoders ask: the guest is not asked.
//
// Every function of the player runs on one thread, the thread of the Wasm
// instance: the imports, and the Handle*() and Run*() functions. Starboard
// calls back on its own threads, and the OnSb*() functions do nothing there
// but post a Handle*() or Run*() function to the instance's thread, as
// DrmSystem does. So the player needs no lock. The one member that a thread
// of Starboard writes is `has_error_`, which is atomic. The player registry
// calls OnWebPlayerBoundsChanged() on the thread of a web player, and it
// does the same there: it posts itself to the instance's thread.
//
// A player that the guest makes with a video surface id is paired with the
// web player of the <video> element that has the same id, through the
// player registry: the player is a HostPlayerClient. It tells the web
// player the size of its video, and whether it plays and can be heard, and
// the web player tells it where the video is: from then on the guest does
// not place the player.
//
// The video surface id 0 is no surface. A player of media that has video
// can't have it: the constructor makes no player for it. A player of media
// that has no video can: it is then paired with nothing.
class Player final : public WasmResource,
                     public WasmPlayerRegistry::HostPlayerClient {
 public:
  static constexpr WasmResourceType kType = WasmResourceType::kPlayer;

  // The output mode that the platform prefers for a playback, as
  // get_preferred_output_mode() of player.widl has it. `sb_drm_system` is
  // kSbDrmSystemInvalid if the stream has no encrypted parts.
  // COBALT_PLAYER_OUTPUT_MODE_INVALID if the codec of both stream infos is
  // NONE, or if the codec of one is not a codec of the enum.
  static CobaltPlayerOutputMode GetPreferredOutputMode(
      SbDrmSystem sb_drm_system,
      const CobaltMediaAudioStreamInfo& audio_stream_info,
      const CobaltMediaVideoStreamInfo& video_stream_info,
      CobaltPlayerOutputMode output_mode);

  // Asks Starboard for a player. `env` is not null, and `store` is a media
  // store of that env, and not null. `sb_drm_system` is kSbDrmSystemInvalid
  // if the stream has no encrypted parts. `video_surface_id` is the one of
  // create() of player.widl: any number, but not 0 if the media has video,
  // which is_valid() says. `output_mode` is punch-out, the one that the
  // first version has: the caller has checked it.
  // `experimental_features` are those that Starboard makes the player with:
  // they are the guest's, and are read only in the constructor. If is_valid()
  // is true, the caller gives the object to that env at once, with
  // AddResource().
  Player(
      const WasmEnvPtr& env,
      base::WeakPtr<MediaStore> store,
      SbDrmSystem sb_drm_system,
      uint32_t video_surface_id,
      const CobaltMediaAudioStreamInfo& audio_stream_info,
      const CobaltMediaVideoStreamInfo& video_stream_info,
      CobaltPlayerOutputMode output_mode,
      base::span<const CobaltPlayerExperimentalFeature> experimental_features,
      CobaltPlayerDecoderStatusCallback decoder_status_callback,
      CobaltPlayerStatusCallback status_callback,
      CobaltPlayerErrorCallback error_callback);
  // Destroys the SbPlayer: no callback of Starboard comes after that.
  ~Player() override;

  // Whether the player can play: Starboard made it, it is not destroyed, and
  // it has had no error.
  bool is_valid() const { return SbPlayerIsValid(sb_player_) && !has_error_; }

  // The imports of player.widl for a player, one for one. Each checks what
  // the guest gave, and calls Starboard. One that can't do what it is asked
  // does nothing, and so does each of them if is_valid() is false.
  void Seek(int64_t seek_to_timestamp);
  void UpdateAudioStreamInfo(const CobaltMediaAudioStreamInfo& stream_info);
  void UpdateVideoStreamInfo(const CobaltMediaVideoStreamInfo& stream_info);
  // One call can have audio samples and video samples together: each sample
  // goes to the stream of its media type. A sample that can't be written is
  // an error of the player, and the samples after it are not looked at.
  void WriteSamples(base::span<const CobaltMediaStoreSampleId> samples);
  void WriteEndOfStream(CobaltMediaType media_type);
  // Nothing once the web player has said where the video is: it places the
  // player from then on.
  void SetBounds(int32_t z_index,
                 int32_t x,
                 int32_t y,
                 int32_t width,
                 int32_t height);
  // A rate outside 0 to 16, and a volume outside 0 to 1, count as the
  // nearest number inside.
  bool SetPlaybackRate(double playback_rate);
  void SetVolume(double volume);
  // An info of zeros if is_valid() is false.
  void GetInfo(CobaltPlayerInfo* info);

 private:
  // A copy of an audio and of a video stream info of the guest, with their
  // strings. The player has those of create(), and then those of the last
  // updates. They are defined in player.cc.
  struct AudioStreamInfo;
  struct VideoStreamInfo;

  // One stream of the player, audio or video: the stream infos that it has
  // had, and the samples that wait for Starboard. `StreamInfo` is
  // AudioStreamInfo or VideoStreamInfo. Its functions are in player.cc.
  template <typename StreamInfo>
  class Stream {
   public:
    // A stream with no sample. `stream_info` is the first stream info that
    // the player has for it: it has a codec.
    explicit Stream(StreamInfo stream_info);
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;

    // Whether ReachEndOfStream() was called, and Reset() was not since.
    bool has_eos() const { return has_eos_; }

    // Makes `stream_info` the stream info that the player has, for the
    // samples that are added from now on.
    void UpdateStreamInfo(StreamInfo stream_info);
    // Puts `sample`, which is of the media type of the stream, after the
    // samples that wait, with the stream info that the player has now.
    void AddSample(scoped_refptr<MediaStore::Sample> sample);
    // The guest has written the end of the stream: it follows the samples
    // that wait.
    void ReachEndOfStream();
    // Lets go of the samples that wait, and of the end of the stream. The
    // stream info that the player has now stays.
    void Reset();
    // Takes the samples of the next write to Starboard out of those that
    // wait, and puts them at the end of `samples`: at most `max_count`, and
    // all of one stream info, as Starboard takes no change of the stream
    // inside a write. `infos` gets one info for each, in the same order. The
    // stream infos of `infos` point into this stream: they are good until
    // the next call of a function of it that is not const. Nothing if no
    // sample waits.
    void TakeSamples(size_t max_count,
                     std::vector<scoped_refptr<MediaStore::Sample>>* samples,
                     std::vector<SbPlayerSampleInfo>* infos);

   private:
    // Samples that the guest wrote while the player had one stream info, in
    // the order in which it wrote them. Starboard has not been given them.
    struct Run {
      StreamInfo stream_info;
      base::circular_deque<scoped_refptr<MediaStore::Sample>> samples;
    };

    // Never empty. The last run has the stream info that the player has now:
    // a sample that is added goes to it, and a new stream info makes a new
    // one. Starboard is given the samples of the first run, so each sample
    // goes to it with the stream info that the player had when the sample
    // was added.
    base::circular_deque<Run> runs_;
    // ReachEndOfStream() was called, and Reset() was not since.
    bool has_eos_ = false;
  };

  // WasmResource: the instance ends. The SbPlayer is destroyed here, and not
  // only in the destructor, so that it is gone before the env destroys a DRM
  // system.
  void OnWasmEnvShutdown() override;

  // WasmPlayerRegistry::HostPlayerClient: the web player says where the
  // video is. The registry calls it on any thread: on another thread than
  // that of the instance, it only posts itself to that thread.
  void OnWebPlayerBoundsChanged(const WasmPlayerBounds& bounds) override;

  // Tells the web player the state of the player as it is now. Nothing if
  // the player can't play, or is paired with nothing.
  void PublishPlayerState();

  void DestroySbPlayer();

  // Gives Starboard the next samples that wait, or the end of the stream,
  // for each stream for which Starboard has asked for data and has got none
  // since.
  void WritePendingSamples();
  // One write to Starboard: `samples`, with their `infos`, one for each. It
  // has a sample at least.
  void WriteToSbPlayer(SbMediaType media_type,
                       std::vector<scoped_refptr<MediaStore::Sample>> samples,
                       const std::vector<SbPlayerSampleInfo>& infos);

  // The callbacks of Starboard, on its threads. `context` is the Player.
  // Each posts the function of the same name below to the instance's thread.
  // OnSbPlayerError() also sets `has_error_`, and they do nothing else.
  static void OnSbDecoderStatus(SbPlayer sb_player,
                                void* context,
                                SbMediaType type,
                                SbPlayerDecoderState state,
                                int ticket);
  static void OnSbPlayerStatus(SbPlayer sb_player,
                               void* context,
                               SbPlayerState state,
                               int ticket);
  static void OnSbPlayerError(SbPlayer sb_player,
                              void* context,
                              SbPlayerError error,
                              const char* message);
  static void OnSbDeallocateSample(SbPlayer sb_player,
                                   void* context,
                                   const void* sample_buffer);

  // On the instance's thread, from a task that a callback of Starboard
  // posted.
  void HandleDecoderStatus(SbMediaType type, int ticket);
  void HandleDeallocateSample(const void* sample_buffer);
  // Each runs a callback of the guest. The guest can destroy the player in
  // it, so nothing of `this` is used after the callback has run.
  void RunStatus(SbPlayerState state, int ticket);
  void RunError(SbPlayerError error, const std::string& message);

  // Tells the guest of an error that the player itself has found, with
  // `message`, and sets `has_error_`. It posts RunError(), so the error
  // callback of the guest runs after the import that is running has
  // returned.
  void ReportError(const std::string& message);

  const scoped_refptr<base::SingleThreadTaskRunner> task_runner_;
  // The media store whose samples the player plays. Null from when the guest
  // has destroyed the store.
  const base::WeakPtr<MediaStore> store_;
  // Not used right now: the player answers its decoders by itself,
  // and never runs it.
  const CobaltPlayerDecoderStatusCallback decoder_status_callback_;
  const CobaltPlayerStatusCallback status_callback_;
  const CobaltPlayerErrorCallback error_callback_;
  // Starboard's player functions. Not owned: see GetSbPlayerInterface() in
  // player.cc.
  const raw_ptr<::media::SbPlayerInterface> sb_player_interface_;
  SbPlayer sb_player_ = kSbPlayerInvalid;
  // The player has had an error, of Starboard or one that it found itself:
  // it plays nothing more. Atomic, because OnSbPlayerError() sets it on a
  // thread of Starboard. It is never false again.
  std::atomic<bool> has_error_{false};
  // The ticket of the last seek. A callback of Starboard with another one
  // is of an earlier seek, and is dropped.
  int ticket_ = SB_PLAYER_INITIAL_TICKET;
  // What the web player is told. The rate and the volume are those that the
  // guest set last, and those that Starboard makes a player with until the
  // guest sets them. The size is that of the video stream info that the
  // guest gave last, and 0 if the player has no video.
  double playback_rate_ = 1.0;
  double volume_ = 1.0;
  int video_width_ = 0;
  int video_height_ = 0;
  // The web player has said where the video is: the bounds of the guest
  // count no more.
  bool is_placed_by_web_player_ = false;
  // Starboard has said once that the player presents. The player counts as
  // playing from then on, while its rate is above 0, and not from when it is
  // made: a guest that wants its player paused sets the rate 0 before that.
  // It is never false again: a player that prerolls after a seek, or that is
  // at the end of its stream, still counts as playing.
  bool has_presented_ = false;
  // The audio and the video stream of the player. The constructor makes one
  // when it has made the SbPlayer, if the stream info of create() has a
  // codec, and it is there until the SbPlayer is destroyed: no stream comes
  // or goes in between.
  std::optional<Stream<AudioStreamInfo>> audio_stream_;
  std::optional<Stream<VideoStreamInfo>> video_stream_;
  // Starboard has asked for data of the media type, with the ticket of the
  // last seek, and has got none since.
  bool audio_needs_data_ = false;
  bool video_needs_data_ = false;
  // The most samples of the media type that Starboard takes in one write.
  // At least 1: a write has a sample.
  size_t audio_max_samples_per_write_ = 1;
  size_t video_max_samples_per_write_ = 1;
  // The samples that were written to Starboard, audio and video, by the
  // address of their bytes, each until Starboard gives it back: it names a
  // sample by that address, and does not say its media type. A sample can be
  // there twice: the guest can write it again after a seek.
  std::unordered_multimap<const void*, scoped_refptr<MediaStore::Sample>>
      written_samples_;
  // Set before the SbPlayer is made, and the same from then on: a callback
  // of Starboard copies it on its own thread. A weak pointer may be copied
  // on any thread. The factory may not be asked for one there.
  base::WeakPtr<Player> weak_this_;
  base::WeakPtrFactory<Player> weak_factory_{this};
};

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_HOST_MEDIA_PLAYER_H_
