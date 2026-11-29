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

//! Reads a .dmp file: the access units of one audio or video stream, as
//! Starboard dumps them. The format is what VideoDmpReader reads, in
//! starboard/shared/starboard/player/video_dmp_reader.cc and
//! video_dmp_common.cc. The tests of Starboard play the same files.
//!
//! A file is a byte order mark, a version, and then records, each a type and
//! its content: the codec of the audio, the codec of the video, and one
//! record for each access unit. Numbers are in the byte order of the machine
//! that wrote the file, which the byte order mark tells.
//!
//! Nothing here uses the Cobalt binding: the numbers of a file are kept as
//! they are, and player.rs makes the types of the binding from them.

use std::ops::Range;

const BYTE_ORDER_MARK: u32 = 0x7654_3210;
const SUPPORTED_VERSION: u32 = 0x0000_1000;

// The types of the records: 'acfg', 'vcfg', 'adat' and 'vdat'.
const RECORD_AUDIO_CONFIG: u32 = 0x6163_6667;
const RECORD_VIDEO_CONFIG: u32 = 0x7663_6667;
const RECORD_AUDIO_ACCESS_UNIT: u32 = 0x6164_6174;
const RECORD_VIDEO_ACCESS_UNIT: u32 = 0x7664_6174;

/// Why a file can't be read.
pub type Error = &'static str;

/// A .dmp file that was read: its bytes, and where its streams are in them.
pub struct Dmp {
    bytes: Vec<u8>,
    /// The audio stream, if the file has one with samples.
    pub audio: Option<AudioStream>,
    /// The video stream, if the file has one with samples.
    pub video: Option<VideoStream>,
}

/// An audio stream of a file. The numbers are those of SbMediaAudioStreamInfo.
pub struct AudioStream {
    /// A value of SbMediaAudioCodec. Not 0, which is no codec.
    pub codec: u32,
    pub number_of_channels: u16,
    pub samples_per_second: u32,
    pub bits_per_sample: u16,
    /// Where the AudioSpecificConfig is in the file. It can be empty.
    pub audio_specific_config: Range<usize>,
    pub samples: Vec<AudioSample>,
}

pub struct AudioSample {
    /// In microseconds.
    pub timestamp: i64,
    /// Where the data of the sample is in the file.
    pub data: Range<usize>,
}

/// A video stream of a file.
pub struct VideoStream {
    /// A value of SbMediaVideoCodec. Not 0, which is no codec.
    pub codec: u32,
    /// The stream info of the first sample.
    pub info: VideoInfo,
    pub samples: Vec<VideoSample>,
}

pub struct VideoSample {
    /// In microseconds.
    pub timestamp: i64,
    /// Where the data of the sample is in the file.
    pub data: Range<usize>,
    pub is_key_frame: bool,
}

/// What a file has of the stream of a video sample. The numbers are those of
/// SbMediaVideoStreamInfo and SbMediaColorMetadata, in their order.
#[derive(Clone, Copy, Default)]
pub struct VideoInfo {
    pub frame_width: i32,
    pub frame_height: i32,
    pub bits_per_channel: u32,
    pub chroma_subsampling_horizontal: u32,
    pub chroma_subsampling_vertical: u32,
    pub cb_subsampling_horizontal: u32,
    pub cb_subsampling_vertical: u32,
    pub chroma_siting_horizontal: u32,
    pub chroma_siting_vertical: u32,
    /// The ten numbers of SbMediaMasteringMetadata.
    pub mastering_metadata: [f32; 10],
    pub max_cll: u32,
    pub max_fall: u32,
    /// Values of SbMediaPrimaryId, SbMediaTransferId, SbMediaMatrixId and
    /// SbMediaRangeId.
    pub primaries: u32,
    pub transfer: u32,
    pub matrix: u32,
    pub range: u32,
    pub custom_primary_matrix: [f32; 12],
}

impl Dmp {
    /// Reads the file whose content is `bytes`.
    pub fn parse(bytes: Vec<u8>) -> Result<Dmp, Error> {
        let (audio, video) = parse_streams(&bytes)?;
        Ok(Dmp { bytes, audio, video })
    }

    /// The bytes of the file at `range`, which is of one of its streams.
    pub fn bytes(&self, range: &Range<usize>) -> &[u8] {
        &self.bytes[range.clone()]
    }
}

fn parse_streams(bytes: &[u8]) -> Result<(Option<AudioStream>, Option<VideoStream>), Error> {
    let mut reader = Reader { bytes, position: 0, swap: false };
    let mark = reader.u32()?;
    if mark != BYTE_ORDER_MARK {
        if mark.swap_bytes() != BYTE_ORDER_MARK {
            return Err("not a .dmp file: it has no byte order mark");
        }
        reader.swap = true;
    }
    if reader.u32()? != SUPPORTED_VERSION {
        return Err("a .dmp file of a version that is not supported");
    }

    // The stream info of the audio, with no samples yet: they are apart, so
    // that a file can give the stream info again.
    let mut audio: Option<AudioStream> = None;
    let mut audio_samples = Vec::new();
    let mut video_codec = 0;
    let mut video_info: Option<VideoInfo> = None;
    let mut video_samples = Vec::new();
    // A file ends where no further record type can be read, as for
    // VideoDmpReader.
    while reader.remaining() >= 4 {
        match reader.u32()? {
            RECORD_AUDIO_CONFIG => {
                // The codec is there twice: before the stream info, and in it.
                let codec = reader.u32()?;
                if codec != 0 {
                    let stream = reader.audio_stream()?;
                    if stream.codec != codec {
                        return Err("the file names two audio codecs");
                    }
                    audio = Some(stream);
                }
            }
            RECORD_VIDEO_CONFIG => video_codec = reader.u32()?,
            RECORD_AUDIO_ACCESS_UNIT => {
                let (timestamp, data) = reader.access_unit()?;
                // Each sample repeats the stream info of the file.
                reader.audio_stream()?;
                audio_samples.push(AudioSample { timestamp, data });
            }
            RECORD_VIDEO_ACCESS_UNIT => {
                let (timestamp, data) = reader.access_unit()?;
                let (is_key_frame, info) = reader.video_sample_info()?;
                video_info.get_or_insert(info);
                video_samples.push(VideoSample { timestamp, data, is_key_frame });
            }
            _ => return Err("a record of a type that is not known"),
        }
    }

    let audio = match audio {
        Some(stream) if !audio_samples.is_empty() => {
            Some(AudioStream { samples: audio_samples, ..stream })
        }
        None if !audio_samples.is_empty() => {
            return Err("the file has audio samples, and no audio codec");
        }
        _ => None,
    };
    let video = match video_info {
        Some(info) if video_codec != 0 => {
            Some(VideoStream { codec: video_codec, info, samples: video_samples })
        }
        Some(_) => return Err("the file has video samples, and no video codec"),
        None => None,
    };
    Ok((audio, video))
}

// Reads the numbers of a file, from its start to its end. A read past the end
// is an error, and never a panic: the file is not trusted.
struct Reader<'a> {
    bytes: &'a [u8],
    position: usize,
    // The file has the other byte order than little-endian, which is the
    // byte order of a Wasm module.
    swap: bool,
}

impl Reader<'_> {
    fn remaining(&self) -> usize {
        self.bytes.len() - self.position
    }

    // Where the next `size` bytes are, which it passes over.
    fn take(&mut self, size: usize) -> Result<Range<usize>, Error> {
        if size > self.remaining() {
            return Err("the file ends in the middle of a record");
        }
        let start = self.position;
        self.position += size;
        Ok(start..self.position)
    }

    fn array<const N: usize>(&mut self) -> Result<[u8; N], Error> {
        let range = self.take(N)?;
        let mut array = [0; N];
        array.copy_from_slice(&self.bytes[range]);
        if self.swap {
            array.reverse();
        }
        Ok(array)
    }

    fn u16(&mut self) -> Result<u16, Error> {
        Ok(u16::from_le_bytes(self.array()?))
    }

    fn u32(&mut self) -> Result<u32, Error> {
        Ok(u32::from_le_bytes(self.array()?))
    }

    fn i32(&mut self) -> Result<i32, Error> {
        Ok(i32::from_le_bytes(self.array()?))
    }

    fn i64(&mut self) -> Result<i64, Error> {
        Ok(i64::from_le_bytes(self.array()?))
    }

    fn f32(&mut self) -> Result<f32, Error> {
        Ok(f32::from_le_bytes(self.array()?))
    }

    // An SbMediaAudioStreamInfo, as the file has it. Its `samples` are empty.
    fn audio_stream(&mut self) -> Result<AudioStream, Error> {
        let codec = self.u32()?;
        // The format tag, which Starboard has no more.
        self.u16()?;
        let number_of_channels = self.u16()?;
        let samples_per_second = self.u32()?;
        // The average bytes per second and the block alignment, which
        // Starboard has no more.
        self.u32()?;
        self.u16()?;
        let bits_per_sample = self.u16()?;
        let config_size = self.u16()?;
        let audio_specific_config = self.take(config_size as usize)?;
        Ok(AudioStream {
            codec,
            number_of_channels,
            samples_per_second,
            bits_per_sample,
            audio_specific_config,
            samples: Vec::new(),
        })
    }

    // The start of the record of an access unit, which audio and video
    // share: its timestamp, and where its data is.
    fn access_unit(&mut self) -> Result<(i64, Range<usize>), Error> {
        let timestamp = self.i64()?;
        // A bool is four bytes in a file.
        if self.u32()? != 0 {
            // What decrypts the sample: its initialization vector, its key
            // id and its subsamples. The demo has no DRM system.
            return Err("the file has encrypted samples, which the demo can't play");
        }
        let size = self.u32()?;
        let data = self.take(size as usize)?;
        if data.is_empty() {
            return Err("the file has a sample with no data");
        }
        Ok((timestamp, data))
    }

    // An SbMediaVideoSampleInfo, as the file has it: whether the sample is a
    // key frame, and its stream info.
    fn video_sample_info(&mut self) -> Result<(bool, VideoInfo), Error> {
        // The codec, which the record of the video codec has too.
        self.u32()?;
        let is_key_frame = self.u32()? != 0;
        let info = VideoInfo {
            frame_width: self.i32()?,
            frame_height: self.i32()?,
            bits_per_channel: self.u32()?,
            chroma_subsampling_horizontal: self.u32()?,
            chroma_subsampling_vertical: self.u32()?,
            cb_subsampling_horizontal: self.u32()?,
            cb_subsampling_vertical: self.u32()?,
            chroma_siting_horizontal: self.u32()?,
            chroma_siting_vertical: self.u32()?,
            mastering_metadata: self.f32_array()?,
            max_cll: self.u32()?,
            max_fall: self.u32()?,
            primaries: self.u32()?,
            transfer: self.u32()?,
            matrix: self.u32()?,
            range: self.u32()?,
            custom_primary_matrix: self.f32_array()?,
        };
        Ok((is_key_frame, info))
    }

    fn f32_array<const N: usize>(&mut self) -> Result<[f32; N], Error> {
        let mut array = [0.0; N];
        for value in &mut array {
            *value = self.f32()?;
        }
        Ok(array)
    }
}
