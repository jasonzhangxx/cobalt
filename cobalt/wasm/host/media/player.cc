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

#include "cobalt/wasm/host/media/player.h"

#include <stddef.h>
#include <string.h>

#include <algorithm>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/logging.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "cobalt/wasm/host/common/starboard_conversions.h"
#include "media/starboard/sbplayer_interface.h"
#include "starboard/extension/experimental/experimental_features.h"
#include "starboard/system.h"
#include "starboard/window.h"

namespace cobalt::wasm {

namespace {

// Starboard's player functions: the interface that a test has set, or else
// one object for the whole process. That object has no state, so the players
// of all instances can call it, each on its own thread.
::media::SbPlayerInterface* GetSbPlayerInterface() {
  if (auto* testing_interface = ::media::GetSbPlayerInterfaceForTesting()) {
    return testing_interface;
  }
  static base::NoDestructor<::media::DefaultSbPlayerInterface>
      default_interface;
  return default_interface.get();
}

// Gives Starboard the experimental features of the players that the current
// thread makes from now on: Starboard reads them when it makes a player, from
// the thread that makes it. A feature that is not in `features` has its
// default. On Android SbPlayerCreate() is a fatal error on a thread that has
// set none, so they are set also when `features` is empty. The features that
// Cobalt has, the settings of h5vcc.settings, are not added. Does nothing on
// a platform without the extension.
void SetExperimentalFeaturesForCurrentThread(
    base::span<const CobaltPlayerExperimentalFeature> features) {
  const auto* api = static_cast<
      const StarboardExtensionExperimentalFeaturesConfigurationApi*>(
      SbSystemGetExtension(
          kStarboardExtensionExperimentalFeaturesConfigurationName));
  if (!api ||
      strcmp(api->name,
             kStarboardExtensionExperimentalFeaturesConfigurationName) != 0 ||
      api->version < 1) {
    return;
  }
  // Starboard takes keys that end with a 0, and copies them. `keys` has its
  // full size reserved, so that a key stays where its entry points.
  std::vector<std::string> keys;
  keys.reserve(features.size());
  std::vector<StarboardExperimentalFeatureEntry> entries;
  entries.reserve(features.size());
  for (const CobaltPlayerExperimentalFeature& feature : features) {
    keys.push_back(ToCString(feature.key));
    entries.push_back({keys.back().c_str(), feature.value});
  }
  const StarboardExtensionExperimentalFeatures sb_features = {entries.data(),
                                                              entries.size()};
  api->SetExperimentalFeaturesForCurrentThread(&sb_features);
}

}  // namespace

struct Player::AudioStreamInfo {
  // A copy of the stream info of the guest, as Starboard takes it. A codec
  // that is not of the enum becomes NONE, which says that the media has no
  // audio. The other values are those of the guest.
  explicit AudioStreamInfo(const CobaltMediaAudioStreamInfo& from);

  // The same for Starboard, in `to`. Its pointers are to this object:
  // Starboard copies what it needs in the call that it is given to.
  void ToSbMediaAudioStreamInfo(SbMediaAudioStreamInfo* to) const;
  // Makes it the stream info of `info`, which is of an audio sample.
  void FillSbSampleInfo(SbPlayerSampleInfo* info) const;

  SbMediaAudioCodec codec;
  std::string mime;
  uint16_t number_of_channels;
  uint32_t samples_per_second;
  uint16_t bits_per_sample;
  std::vector<uint8_t> audio_specific_config;
};

// The same for video.
struct Player::VideoStreamInfo {
  explicit VideoStreamInfo(const CobaltMediaVideoStreamInfo& from);

  void ToSbMediaVideoStreamInfo(SbMediaVideoStreamInfo* to) const;
  void FillSbSampleInfo(SbPlayerSampleInfo* info) const;

  SbMediaVideoCodec codec;
  std::string mime;
  std::string max_video_capabilities;
  int frame_width;
  int frame_height;
  SbMediaColorMetadata color_metadata;
};

// Starboard has the channels and the bits of a sample in 16 bits: a larger
// number becomes the largest that it has.
Player::AudioStreamInfo::AudioStreamInfo(const CobaltMediaAudioStreamInfo& from)
    : codec(ToSbMediaAudioCodec(from.codec)),
      mime(ToCString(from.mime)),
      number_of_channels(
          base::saturated_cast<uint16_t>(from.number_of_channels)),
      samples_per_second(from.samples_per_second),
      bits_per_sample(base::saturated_cast<uint16_t>(from.bits_per_sample)),
      audio_specific_config(from.audio_specific_config.begin(),
                            from.audio_specific_config.end()) {}

void Player::AudioStreamInfo::ToSbMediaAudioStreamInfo(
    SbMediaAudioStreamInfo* to) const {
  *to = {};
  to->codec = codec;
  to->mime = mime.c_str();
  to->number_of_channels = number_of_channels;
  to->samples_per_second = samples_per_second;
  to->bits_per_sample = bits_per_sample;
  // Starboard has the size in 16 bits: it sees no more of a larger config.
  to->audio_specific_config_size =
      base::saturated_cast<uint16_t>(audio_specific_config.size());
  to->audio_specific_config = audio_specific_config.data();
}

void Player::AudioStreamInfo::FillSbSampleInfo(SbPlayerSampleInfo* info) const {
  ToSbMediaAudioStreamInfo(&info->audio_sample_info.stream_info);
}

Player::VideoStreamInfo::VideoStreamInfo(const CobaltMediaVideoStreamInfo& from)
    : codec(ToSbMediaVideoCodec(from.codec)),
      mime(ToCString(from.mime)),
      max_video_capabilities(ToCString(from.max_video_capabilities)),
      frame_width(from.frame_width),
      frame_height(from.frame_height) {
  ToSbMediaColorMetadata(from.color_metadata, &color_metadata);
}

void Player::VideoStreamInfo::ToSbMediaVideoStreamInfo(
    SbMediaVideoStreamInfo* to) const {
  *to = {};
  to->codec = codec;
  to->mime = mime.c_str();
  to->max_video_capabilities = max_video_capabilities.c_str();
  to->frame_width = frame_width;
  to->frame_height = frame_height;
  to->color_metadata = color_metadata;
}

void Player::VideoStreamInfo::FillSbSampleInfo(SbPlayerSampleInfo* info) const {
  ToSbMediaVideoStreamInfo(&info->video_sample_info.stream_info);
}

template <typename StreamInfo>
Player::Stream<StreamInfo>::Stream(StreamInfo stream_info) {
  runs_.push_back({std::move(stream_info), {}});
}

template <typename StreamInfo>
void Player::Stream<StreamInfo>::UpdateStreamInfo(StreamInfo stream_info) {
  if (runs_.back().samples.empty()) {
    // No sample waits with the stream info that the player had.
    runs_.back().stream_info = std::move(stream_info);
  } else {
    // The samples that wait keep the stream info that they were written
    // with: the samples that are written from now on are a new run.
    runs_.push_back({std::move(stream_info), {}});
  }
}

template <typename StreamInfo>
void Player::Stream<StreamInfo>::AddSample(
    scoped_refptr<MediaStore::Sample> sample) {
  // It is of the stream info that the player has now, which is that of the
  // last run. Starboard gets the two together later.
  runs_.back().samples.push_back(std::move(sample));
}

template <typename StreamInfo>
void Player::Stream<StreamInfo>::ReachEndOfStream() {
  has_eos_ = true;
}

template <typename StreamInfo>
void Player::Stream<StreamInfo>::Reset() {
  StreamInfo stream_info = std::move(runs_.back().stream_info);
  runs_.clear();
  runs_.push_back({std::move(stream_info), {}});
  has_eos_ = false;
}

template <typename StreamInfo>
void Player::Stream<StreamInfo>::TakeSamples(
    size_t max_count,
    std::vector<scoped_refptr<MediaStore::Sample>>* samples,
    std::vector<SbPlayerSampleInfo>* infos) {
  // A run that is not the last, and whose samples are all given, is done.
  while (runs_.size() > 1 && runs_.front().samples.empty()) {
    runs_.pop_front();
  }
  // The samples of one run, so of one stream info.
  Run& run = runs_.front();
  for (size_t count = 0; count < max_count && !run.samples.empty(); ++count) {
    // What is the sample's own, and then the stream info, which is the
    // player's: the two come together here, as in SbPlayerBridge. The stream
    // info points to the run, which stays until the next call.
    infos->emplace_back();
    run.samples.front()->FillSbSampleInfo(&infos->back());
    run.stream_info.FillSbSampleInfo(&infos->back());
    samples->push_back(std::move(run.samples.front()));
    run.samples.pop_front();
  }
}

// static
CobaltPlayerOutputMode Player::GetPreferredOutputMode(
    SbDrmSystem sb_drm_system,
    const CobaltMediaAudioStreamInfo& audio_stream_info,
    const CobaltMediaVideoStreamInfo& video_stream_info,
    CobaltPlayerOutputMode output_mode) {
  // A playback has audio or video.
  const bool has_audio =
      audio_stream_info.codec != COBALT_MEDIA_AUDIO_CODEC_NONE;
  const bool has_video =
      video_stream_info.codec != COBALT_MEDIA_VIDEO_CODEC_NONE;
  if (!has_audio && !has_video) {
    LOG(ERROR) << "player: the media has no audio and no video.";
    return COBALT_PLAYER_OUTPUT_MODE_INVALID;
  }

  const AudioStreamInfo audio_info(audio_stream_info);
  const VideoStreamInfo video_info(video_stream_info);
  if ((has_audio && audio_info.codec == kSbMediaAudioCodecNone) ||
      (has_video && video_info.codec == kSbMediaVideoCodecNone)) {
    LOG(ERROR) << "player: the stream info is not valid.";
    return COBALT_PLAYER_OUTPUT_MODE_INVALID;
  }
  SbPlayerCreationParam param = {};
  param.drm_system = sb_drm_system;
  audio_info.ToSbMediaAudioStreamInfo(&param.audio_stream_info);
  video_info.ToSbMediaVideoStreamInfo(&param.video_stream_info);
  param.output_mode = ToSbPlayerOutputMode(output_mode);
  return FromSbPlayerOutputMode(
      GetSbPlayerInterface()->GetPreferredOutputMode(&param));
}

Player::Player(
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
    CobaltPlayerErrorCallback error_callback)
    : WasmResource(kType),
      HostPlayerClient(video_surface_id),
      task_runner_(env->task_runner()),
      store_(std::move(store)),
      decoder_status_callback_(std::move(decoder_status_callback)),
      status_callback_(std::move(status_callback)),
      error_callback_(std::move(error_callback)),
      sb_player_interface_(GetSbPlayerInterface()) {
  weak_this_ = weak_factory_.GetWeakPtr();

  // A playback has audio or video.
  const bool has_audio =
      audio_stream_info.codec != COBALT_MEDIA_AUDIO_CODEC_NONE;
  const bool has_video =
      video_stream_info.codec != COBALT_MEDIA_VIDEO_CODEC_NONE;
  if (!has_audio && !has_video) {
    LOG(ERROR) << "player: the media has no audio and no video.";
    return;
  }
  // 0 is no surface, and video has to be shown on one.
  if (has_video && video_surface_id == 0) {
    LOG(ERROR) << "player: the media has video, so the video surface id "
                  "can't be 0.";
    return;
  }

  AudioStreamInfo audio_info(audio_stream_info);
  VideoStreamInfo video_info(video_stream_info);
  if ((has_audio && audio_info.codec == kSbMediaAudioCodecNone) ||
      (has_video && video_info.codec == kSbMediaVideoCodecNone)) {
    LOG(ERROR) << "player: the stream info is not valid.";
    return;
  }

  // The stream infos point to `audio_info` and `video_info`: Starboard
  // copies what it needs when it makes the player.
  SbPlayerCreationParam param = {};
  param.drm_system = sb_drm_system;
  audio_info.ToSbMediaAudioStreamInfo(&param.audio_stream_info);
  video_info.ToSbMediaVideoStreamInfo(&param.video_stream_info);
  param.output_mode = ToSbPlayerOutputMode(output_mode);
  SetExperimentalFeaturesForCurrentThread(experimental_features);
  // No window, and no graphics context provider: only decode-to-texture
  // needs one. Starboard can call back before this returns: a callback only
  // posts a task, which runs after the constructor.
  sb_player_ = sb_player_interface_->Create(
      kSbWindowInvalid, &param, &Player::OnSbDeallocateSample,
      &Player::OnSbDecoderStatus, &Player::OnSbPlayerStatus,
      &Player::OnSbPlayerError, this, nullptr);
  if (!SbPlayerIsValid(sb_player_)) {
    LOG(ERROR) << "player: the platform can't make the player.";
    return;
  }
  // The player has a stream for a stream info that has a codec, and that
  // stream info is the first that the stream has. Starboard is asked once
  // how many samples it takes in a write: the number stays the same.
  if (has_audio) {
    audio_stream_.emplace(std::move(audio_info));
    audio_max_samples_per_write_ = static_cast<size_t>(
        std::max(1, sb_player_interface_->GetMaximumNumberOfSamplesPerWrite(
                        sb_player_, kSbMediaTypeAudio)));
  }
  if (has_video) {
    video_width_ = video_info.frame_width;
    video_height_ = video_info.frame_height;
    video_stream_.emplace(std::move(video_info));
    video_max_samples_per_write_ = static_cast<size_t>(
        std::max(1, sb_player_interface_->GetMaximumNumberOfSamplesPerWrite(
                        sb_player_, kSbMediaTypeVideo)));
  }
  // The player is made, and can be called by the registry from here on. A
  // web player that came first says where the video is, and learns that it
  // has a host player.
  Register();
  PublishPlayerState();
}

Player::~Player() {
  DestroySbPlayer();
}

void Player::OnWasmEnvShutdown() {
  DestroySbPlayer();
}

void Player::OnWebPlayerBoundsChanged(const WasmPlayerBounds& bounds) {
  if (!task_runner_->RunsTasksInCurrentSequence()) {
    // The thread of the web player, with the lock of the registry held:
    // nothing of the player is used here but what a thread of Starboard
    // uses too.
    task_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&Player::OnWebPlayerBoundsChanged, weak_this_, bounds));
    return;
  }
  is_placed_by_web_player_ = true;
  if (!is_valid()) {
    return;
  }
  sb_player_interface_->SetBounds(sb_player_, bounds.z_index, bounds.x,
                                  bounds.y, bounds.width, bounds.height);
}

void Player::PublishPlayerState() {
  if (!is_valid()) {
    return;
  }
  WasmPlayerState state;
  state.has_audio = audio_stream_.has_value();
  state.has_video = video_stream_.has_value();
  state.video_width = video_width_;
  state.video_height = video_height_;
  state.playing = has_presented_ && playback_rate_ > 0.0;
  state.audible = state.has_audio && volume_ > 0.0;
  UpdateHostPlayerState(state);
}

void Player::DestroySbPlayer() {
  // The registry calls the player no more, and the web player learns that
  // this host player is gone. It comes first: the registry can call the
  // player on another thread until it has returned.
  Unregister();
  // Not is_valid(): a player that has had an error has its SbPlayer still.
  if (SbPlayerIsValid(sb_player_)) {
    // No callback of Starboard comes after this, as SbPlayerBridge has it.
    // The tasks that they have posted do nothing: the player is not valid.
    sb_player_interface_->Destroy(sb_player_);
    sb_player_ = kSbPlayerInvalid;
  }
  // The player has no stream any more, and lets go of its samples:
  // Starboard has done with them.
  audio_stream_.reset();
  video_stream_.reset();
  written_samples_.clear();
}

void Player::WritePendingSamples() {
  // Starboard asks when it can take more, for audio as for video: the player
  // does not hold audio back, which starboard/player.h allows. The guest is
  // not asked: the samples wait in the streams, or come with its next write.
  // If no sample waits, and the stream has not ended, Starboard waits.
  if (is_valid() && audio_stream_ && audio_needs_data_) {
    std::vector<scoped_refptr<MediaStore::Sample>> samples;
    std::vector<SbPlayerSampleInfo> infos;
    audio_stream_->TakeSamples(audio_max_samples_per_write_, &samples, &infos);
    if (!samples.empty()) {
      WriteToSbPlayer(kSbMediaTypeAudio, std::move(samples), infos);
      audio_needs_data_ = false;
    } else if (audio_stream_->has_eos()) {
      sb_player_interface_->WriteEndOfStream(sb_player_, kSbMediaTypeAudio);
      audio_needs_data_ = false;
    }
  }
  if (is_valid() && video_stream_ && video_needs_data_) {
    std::vector<scoped_refptr<MediaStore::Sample>> samples;
    std::vector<SbPlayerSampleInfo> infos;
    video_stream_->TakeSamples(video_max_samples_per_write_, &samples, &infos);
    if (!samples.empty()) {
      WriteToSbPlayer(kSbMediaTypeVideo, std::move(samples), infos);
      video_needs_data_ = false;
    } else if (video_stream_->has_eos()) {
      sb_player_interface_->WriteEndOfStream(sb_player_, kSbMediaTypeVideo);
      video_needs_data_ = false;
    }
  }
}

void Player::WriteToSbPlayer(
    SbMediaType media_type,
    std::vector<scoped_refptr<MediaStore::Sample>> samples,
    const std::vector<SbPlayerSampleInfo>& infos) {
  // The player keeps each sample until Starboard gives it back:
  // HandleDeallocateSample().
  for (size_t i = 0; i < samples.size(); ++i) {
    written_samples_.emplace(infos[i].buffer, std::move(samples[i]));
  }
  // Starboard copies the stream infos in the write.
  sb_player_interface_->WriteSamples(sb_player_, media_type, infos.data(),
                                     static_cast<int>(infos.size()));
}

void Player::Seek(int64_t seek_to_timestamp) {
  if (!is_valid()) {
    return;
  }
  // What was written is of the old position. The samples that Starboard has
  // stay until it gives them back.
  if (audio_stream_) {
    audio_stream_->Reset();
  }
  if (video_stream_) {
    video_stream_->Reset();
  }
  audio_needs_data_ = false;
  video_needs_data_ = false;
  // No media has a position before 0.
  seek_to_timestamp = std::max<int64_t>(seek_to_timestamp, 0);
  ticket_ = ticket_ == std::numeric_limits<int>::max() ? 1 : ticket_ + 1;
  sb_player_interface_->Seek(sb_player_, base::Microseconds(seek_to_timestamp),
                             ticket_);
  // Starboard asks for samples with the new ticket: HandleDecoderStatus().
}

void Player::UpdateAudioStreamInfo(
    const CobaltMediaAudioStreamInfo& stream_info) {
  // A stream that the player was made with stays, and no stream comes later:
  // the new stream info has a codec, and the player has the stream. A player
  // that is destroyed has no stream. The platform is not asked whether it
  // allows the change: the guest asks, with can_change_type() of media.widl.
  AudioStreamInfo info(stream_info);
  if (!audio_stream_ || info.codec == kSbMediaAudioCodecNone) {
    LOG(ERROR) << "player: the player can't take the audio stream info: it "
                  "keeps the one that it has.";
    return;
  }
  audio_stream_->UpdateStreamInfo(std::move(info));
}

// As UpdateAudioStreamInfo().
void Player::UpdateVideoStreamInfo(
    const CobaltMediaVideoStreamInfo& stream_info) {
  VideoStreamInfo info(stream_info);
  if (!video_stream_ || info.codec == kSbMediaVideoCodecNone) {
    LOG(ERROR) << "player: the player can't take the video stream info: it "
                  "keeps the one that it has.";
    return;
  }
  // The web player is told the new size now, though the samples that were
  // written before are still to be played.
  video_width_ = info.frame_width;
  video_height_ = info.frame_height;
  video_stream_->UpdateStreamInfo(std::move(info));
  PublishPlayerState();
}

void Player::WriteSamples(base::span<const CobaltMediaStoreSampleId> samples) {
  if (!is_valid()) {
    return;
  }
  if (!store_) {
    ReportError("the media store of the player is destroyed.");
    return;
  }
  // Each sample goes to the stream of its media type. A sample that can't be
  // written is an error of the player: it takes no more, and gives Starboard
  // nothing more, also not the samples before that one.
  for (CobaltMediaStoreSampleId id : samples) {
    scoped_refptr<MediaStore::Sample> sample = store_->GetSample(id);
    if (!sample) {
      ReportError(base::NumberToString(id) +
                  " is not the id of a sample of the media store.");
      return;
    }
    if (sample->type() == kSbMediaTypeAudio) {
      if (!audio_stream_ || audio_stream_->has_eos()) {
        ReportError(
            "an audio sample is written to a player that has no "
            "audio stream, or after the end of the audio stream.");
        return;
      }
      audio_stream_->AddSample(std::move(sample));
    } else {
      if (!video_stream_ || video_stream_->has_eos()) {
        ReportError(
            "a video sample is written to a player that has no "
            "video stream, or after the end of the video stream.");
        return;
      }
      video_stream_->AddSample(std::move(sample));
    }
  }
  // If Starboard waits for samples, it gets them now.
  WritePendingSamples();
}

void Player::WriteEndOfStream(CobaltMediaType media_type) {
  if (!is_valid()) {
    return;
  }
  // Nothing for a number that is not a media type, and for a stream that
  // the player has not.
  if (media_type == COBALT_MEDIA_TYPE_AUDIO && audio_stream_) {
    audio_stream_->ReachEndOfStream();
  } else if (media_type == COBALT_MEDIA_TYPE_VIDEO && video_stream_) {
    video_stream_->ReachEndOfStream();
  }
  WritePendingSamples();
}

void Player::SetBounds(int32_t z_index,
                       int32_t x,
                       int32_t y,
                       int32_t width,
                       int32_t height) {
  // The web player places the player once it has said where the video is.
  if (!is_valid() || is_placed_by_web_player_ || width < 0 || height < 0) {
    return;
  }
  sb_player_interface_->SetBounds(sb_player_, z_index, x, y, width, height);
}

bool Player::SetPlaybackRate(double playback_rate) {
  constexpr double kMinPlaybackRate = 0.0;
  constexpr double kMaxPlaybackRate = 16.0;
  if (!is_valid()) {
    return false;
  }
  playback_rate = std::clamp(playback_rate, kMinPlaybackRate, kMaxPlaybackRate);
  if (!sb_player_interface_->SetPlaybackRate(sb_player_, playback_rate)) {
    return false;
  }
  playback_rate_ = playback_rate;
  PublishPlayerState();
  return true;
}

void Player::SetVolume(double volume) {
  constexpr double kMinVolume = 0.0;
  constexpr double kMaxVolume = 1.0;
  if (!is_valid()) {
    return;
  }
  volume_ = std::clamp(volume, kMinVolume, kMaxVolume);
  sb_player_interface_->SetVolume(sb_player_, volume_);
  PublishPlayerState();
}

void Player::GetInfo(CobaltPlayerInfo* info) {
  // An info of zeros if the SbPlayer is destroyed, or has had an error.
  SbPlayerInfo sb_info = {};
  if (is_valid()) {
    sb_player_interface_->GetInfo(sb_player_, &sb_info);
  }
  FromSbPlayerInfo(sb_info, info);
}

// static
void Player::OnSbDecoderStatus(SbPlayer sb_player,
                               void* context,
                               SbMediaType type,
                               SbPlayerDecoderState state,
                               int ticket) {
  // The one state is "needs data".
  Player* self = static_cast<Player*>(context);
  self->task_runner_->PostTask(
      FROM_HERE, base::BindOnce(&Player::HandleDecoderStatus, self->weak_this_,
                                type, ticket));
}

// static
void Player::OnSbPlayerStatus(SbPlayer sb_player,
                              void* context,
                              SbPlayerState state,
                              int ticket) {
  Player* self = static_cast<Player*>(context);
  self->task_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(&Player::RunStatus, self->weak_this_, state, ticket));
}

// static
void Player::OnSbPlayerError(SbPlayer sb_player,
                             void* context,
                             SbPlayerError error,
                             const char* message) {
  // The player plays nothing more, from now. `message` is gone when this
  // returns: the task has a copy.
  Player* self = static_cast<Player*>(context);
  self->has_error_ = true;
  self->task_runner_->PostTask(
      FROM_HERE, base::BindOnce(&Player::RunError, self->weak_this_, error,
                                FromSbString(message)));
}

// static
void Player::OnSbDeallocateSample(SbPlayer sb_player,
                                  void* context,
                                  const void* sample_buffer) {
  Player* self = static_cast<Player*>(context);
  self->task_runner_->PostTask(FROM_HERE,
                               base::BindOnce(&Player::HandleDeallocateSample,
                                              self->weak_this_, sample_buffer));
}

void Player::HandleDecoderStatus(SbMediaType type, int ticket) {
  // A ticket that is not that of the last seek is of an earlier seek.
  if (!is_valid() || ticket != ticket_) {
    return;
  }
  if (type == kSbMediaTypeAudio) {
    audio_needs_data_ = true;
  } else if (type == kSbMediaTypeVideo) {
    video_needs_data_ = true;
  }
  WritePendingSamples();
}

void Player::HandleDeallocateSample(const void* sample_buffer) {
  // Starboard has done with the sample. If the store has it no more, its
  // memory is free now.
  const auto it = written_samples_.find(sample_buffer);
  if (it != written_samples_.end()) {
    written_samples_.erase(it);
  }
}

void Player::RunStatus(SbPlayerState state, int ticket) {
  // A ticket that is not that of the last seek is of an earlier seek. The
  // guest is told that the player is made also if it has called seek()
  // already.
  if (!is_valid() ||
      (ticket != ticket_ && state != kSbPlayerStateInitialized)) {
    return;
  }
  if (state == kSbPlayerStatePresenting && !has_presented_) {
    // The web player learns that the player plays, if its rate is above 0.
    has_presented_ = true;
    PublishPlayerState();
  }
  status_callback_.Run(handle(), FromSbPlayerState(state));
}

void Player::RunError(SbPlayerError error, const std::string& message) {
  // Not is_valid(), which is false already: `has_error_` was set when the
  // task was posted. The guest is told for as long as the SbPlayer is there.
  if (!SbPlayerIsValid(sb_player_)) {
    return;
  }
  error_callback_.Run(handle(), FromSbPlayerError(error), message);
}

void Player::ReportError(const std::string& message) {
  LOG(ERROR) << "player: " << message;
  has_error_ = true;
  // Starboard has no error for what the player itself finds: "decode" is the
  // one that is not about the platform.
  task_runner_->PostTask(FROM_HERE,
                         base::BindOnce(&Player::RunError, weak_this_,
                                        kSbPlayerErrorDecode, message));
}

}  // namespace cobalt::wasm
