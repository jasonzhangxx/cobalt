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

//! The app of the Wasm dmp player demo: a guest module of the Cobalt Wasm IDL
//! that plays .dmp files with the interfaces media_store, player and system.
//!
//! The page drives it: worker.js instantiates the module, and calls the
//! exports of this file. The app tells the page what happens with the two
//! imports of the namespace "demo", which worker.js gives.
//!
//!   demo_alloc(size)            makes a buffer for a file or a text, and
//!                               gives its address
//!   demo_set_audio_dmp(buffer)  reads the .dmp file that the page put in the
//!                               buffer: its audio is the audio to play
//!   demo_set_video_dmp(buffer)  the same, for the video to play
//!   demo_set_experimental_features(buffer)
//!                               reads the text that the page put in the
//!                               buffer, "Key=1;Other.Key=2": the
//!                               experimental features of the player
//!   demo_set_video_bounds(width, height)
//!                               says where the video is shown: in a
//!                               rectangle of this size, at the top left of
//!                               the window
//!   demo_play()                 plays the audio and the video that were set,
//!                               or the one of them that was
//!
//!   demo.log(text, size)        a line of text for the page to show
//!   demo.done(ok)               the playback is over: 1 if it played to its
//!                               end

mod dmp;
mod player;

use std::cell::RefCell;
use std::sync::Once;

use dmp::Dmp;

#[link(wasm_import_module = "demo")]
extern "C" {
    #[link_name = "log"]
    fn demo_log(text: *const u8, size: usize);
    #[link_name = "done"]
    fn demo_done(ok: u32);
}

/// Shows a line of text on the page.
fn log(text: &str) {
    // SAFETY: the page reads `size` bytes at `text`, which are those of the
    // string, during the call.
    unsafe { demo_log(text.as_ptr(), text.len()) }
}

/// Tells the page that the playback is over, and whether it played to its
/// end.
fn done(ok: bool) {
    // SAFETY: the import takes a number.
    unsafe { demo_done(ok as u32) }
}

thread_local! {
    // The buffers of demo_alloc() that the page has not given back yet.
    static BUFFERS: RefCell<Vec<Vec<u8>>> = const { RefCell::new(Vec::new()) };
    // The file whose audio the next demo_play() plays, and the file whose
    // video it plays, if the page has set them.
    static AUDIO: RefCell<Option<Dmp>> = const { RefCell::new(None) };
    static VIDEO: RefCell<Option<Dmp>> = const { RefCell::new(None) };
}

// What every export does first. A panic is a trap, which says nothing to the
// page: the hook sends the message, and says that the demo is over, before
// the module traps.
fn init() {
    static INIT: Once = Once::new();
    INIT.call_once(|| {
        std::panic::set_hook(Box::new(|info| {
            log(&format!("the app panicked: {info}"));
            done(false);
        }));
    });
}

/// Makes a buffer of `size` bytes in the memory of the app, for the page to
/// copy a file or a text into. The result is its address, or 0 if there is
/// no memory for it. The buffer is the app's until demo_set_audio_dmp(),
/// demo_set_video_dmp() or demo_set_experimental_features() takes it.
#[no_mangle]
pub extern "C" fn demo_alloc(size: usize) -> *mut u8 {
    init();
    let mut buffer = Vec::new();
    if size == 0 || buffer.try_reserve_exact(size).is_err() {
        return std::ptr::null_mut();
    }
    buffer.resize(size, 0);
    let address = buffer.as_mut_ptr();
    BUFFERS.with(|buffers| buffers.borrow_mut().push(buffer));
    address
}

// Takes the bytes that the page has copied into `buffer`, a buffer of
// demo_alloc(). The buffer is gone after the call. `None` if `buffer` is no
// such buffer: a line of the log says so.
fn take_buffer(buffer: *const u8) -> Option<Vec<u8>> {
    // The buffer is found by its address, so the app reads no memory at an
    // address that the page made up.
    let bytes = BUFFERS.with(|buffers| {
        let mut buffers = buffers.borrow_mut();
        let index = buffers.iter().position(|bytes| bytes.as_ptr() == buffer)?;
        Some(buffers.swap_remove(index))
    });
    if bytes.is_none() {
        log("the address is not that of a buffer of demo_alloc()");
    }
    bytes
}

// Reads the .dmp file that the page has copied into `buffer`, a buffer of
// demo_alloc(). The buffer is gone after the call. `None` if `buffer` is no
// such buffer, or if the file can't be read or played: a line of the log
// says why.
fn read_dmp(buffer: *const u8) -> Option<Dmp> {
    let bytes = take_buffer(buffer)?;
    let size = bytes.len();
    let file = match Dmp::parse(bytes) {
        Ok(file) => file,
        Err(error) => {
            log(&format!("can't read the file: {error}"));
            return None;
        }
    };
    match player::describe(&file) {
        Ok(text) => log(&format!("a file of {size} bytes: {text}")),
        Err(error) => {
            log(&format!("can't play the file: {error}"));
            return None;
        }
    }
    Some(file)
}

/// Sets the audio that demo_play() plays: the audio stream of the .dmp file
/// that the page has copied into `buffer`, a buffer of demo_alloc(). It
/// takes the place of the audio that was set before. The buffer is gone
/// after the call. The result is 1, or 0 if the file can't be used, as when
/// it has no audio: a line of the log says why, and the audio that was set
/// before stays.
#[no_mangle]
pub extern "C" fn demo_set_audio_dmp(buffer: *const u8) -> u32 {
    init();
    let Some(file) = read_dmp(buffer) else {
        return 0;
    };
    if file.audio.is_none() {
        log("the file has no audio");
        return 0;
    }
    AUDIO.with(|audio| *audio.borrow_mut() = Some(file));
    1
}

/// Sets the video that demo_play() plays, as demo_set_audio_dmp() sets the
/// audio.
#[no_mangle]
pub extern "C" fn demo_set_video_dmp(buffer: *const u8) -> u32 {
    init();
    let Some(file) = read_dmp(buffer) else {
        return 0;
    };
    if file.video.is_none() {
        log("the file has no video");
        return 0;
    }
    VIDEO.with(|video| *video.borrow_mut() = Some(file));
    1
}

// The experimental features of the text `text`: "Key=1;Other.Key=2", a
// key and a number for each, as the switch --enable-h5vcc-settings of Cobalt
// has them. An error if a part of the text is not a key and a number.
fn parse_experimental_features(text: &str) -> Result<Vec<(String, i64)>, String> {
    let mut features = Vec::new();
    for part in text.split(';').map(str::trim).filter(|part| !part.is_empty()) {
        let feature = part.split_once('=').and_then(|(key, value)| {
            let key = key.trim();
            let value = value.trim().parse::<i64>().ok()?;
            (!key.is_empty()).then(|| (key.to_string(), value))
        });
        match feature {
            Some(feature) => features.push(feature),
            None => return Err(format!("\"{part}\" is not a key and a number")),
        }
    }
    Ok(features)
}

/// Sets the experimental features of the player that demo_play() makes: the
/// text that the page has copied into `buffer`, a buffer of demo_alloc(), has
/// them as "Key=1;Other.Key=2". They take the place of those that were set
/// before. The buffer is gone after the call. The result is 1, or 0 if the
/// text can't be used: a line of the log says why, and the features that
/// were set before stay. Without them, the player has none.
#[no_mangle]
pub extern "C" fn demo_set_experimental_features(buffer: *const u8) -> u32 {
    init();
    let Some(bytes) = take_buffer(buffer) else {
        return 0;
    };
    let features = match String::from_utf8(bytes) {
        Ok(text) => parse_experimental_features(&text),
        Err(_) => Err("the text is not UTF-8".into()),
    };
    match features {
        Ok(features) => {
            player::set_experimental_features(features);
            1
        }
        Err(error) => {
            log(&format!("can't use the experimental features: {error}"));
            0
        }
    }
}

/// Says where the video is shown: in a rectangle of `width` x `height`
/// pixels, at the top left of the window. The app can't ask for the size of
/// the window, so the page gives it. The bounds stay until they are set
/// again: they are those of the video that plays now, and of the next
/// demo_play(). Without them, the video is where the platform puts it.
#[no_mangle]
pub extern "C" fn demo_set_video_bounds(width: i32, height: i32) {
    init();
    log(&format!("the video is shown in {width} x {height} pixels"));
    player::set_video_bounds(width, height);
}

/// Plays the audio and the video that were set, together, or the one of them
/// that was set. No audio and no video is set after the call. The result is
/// 1 if the playback has started: the app then tells its progress with
/// demo.log(), and its end with demo.done(). The result is 0 if it can't
/// start: a line of the log says why, and demo.done() is not called.
#[no_mangle]
pub extern "C" fn demo_play() -> u32 {
    init();
    let audio = AUDIO.with(|audio| audio.borrow_mut().take());
    let video = VIDEO.with(|video| video.borrow_mut().take());
    match player::play(audio.as_ref(), video.as_ref()) {
        Ok(()) => 1,
        Err(error) => {
            log(&format!("can't play: {error}"));
            0
        }
    }
}
