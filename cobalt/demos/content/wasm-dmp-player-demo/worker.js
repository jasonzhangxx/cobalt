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

// The worker of the Wasm dmp player demo. A guest module of the Cobalt Wasm
// IDL runs in a dedicated worker: only there is CobaltWebAssembly. The page
// (main.js) sends one message
// {type: 'start', wasmUrl, audioUrl, videoUrl, features}, with the URL of the
// module, the URL of the .dmp file of the audio, the URL of the .dmp file of
// the video, and the experimental features of the player, as the text
// "Key=1;Other.Key=2". One of the two files can be missing: its URL is then
// null. So can the features. The page also sends a message
// {type: 'bounds', width, height} with the size of the window, in the pixels
// of the screen, when the window has a size, and for each new size: before
// the start message, or after it. The worker answers with messages
// {type: 'log', text} and, once, {type: 'done', ok}.

'use strict';

// The instance of the app. The worker keeps it: Cobalt ends an instance that
// script has let go.
let instance = null;

// The size of the window, {width, height}, once the page has told it: the
// video is shown in a rectangle of this size.
let videoBounds = null;

// Whether the app has a video to show, so that it is told the bounds.
let hasVideo = false;

function log(text) {
  postMessage({type: 'log', text});
}

// Tells the page that the demo is over: once, whoever says it first. A panic
// of the app in one of its exports says it, and then the export throws.
let isDone = false;
function done(ok) {
  if (!isDone) {
    isDone = true;
    postMessage({type: 'done', ok});
  }
}

// The text of `size` bytes at `address` of the app's memory. The buffer of
// the memory is read each time: it is another one after the memory has grown.
function textAt(address, size) {
  const bytes = new Uint8Array(instance.exports.memory.buffer, address, size);
  return new TextDecoder().decode(bytes);
}

// The imports of the app that are not Cobalt's: the namespace "demo" of
// app/src/lib.rs.
const demoImports = {
  log: (address, size) => log(textAt(address, size)),
  done: (ok) => done(ok !== 0),
};

async function fetchBytes(url) {
  const response = await fetch(url);
  if (!response.ok) {
    throw new Error(`can't load ${url}: HTTP status ${response.status}`);
  }
  return response.arrayBuffer();
}

// Copies `file`, the content of the .dmp file at `url`, into the memory of the
// app, and gives it to `setDmp`: demo_set_audio_dmp or demo_set_video_dmp of
// the app.
function giveFile(app, setDmp, file, url) {
  if (file.byteLength === 0) {
    throw new Error(`${url} is empty`);
  }
  const buffer = app.demo_alloc(file.byteLength);
  if (buffer === 0) {
    throw new Error(`the app has no memory for ${file.byteLength} bytes`);
  }
  new Uint8Array(app.memory.buffer, buffer, file.byteLength)
      .set(new Uint8Array(file));
  if (!setDmp(buffer)) {
    throw new Error(`the app could not use ${url}`);
  }
}

// Copies `features`, the text of the experimental features of the player,
// into the memory of the app, and gives it to the app.
function giveExperimentalFeatures(app, features) {
  const text = new TextEncoder().encode(features);
  const buffer = app.demo_alloc(text.byteLength);
  if (buffer === 0) {
    throw new Error(`the app has no memory for ${text.byteLength} bytes`);
  }
  new Uint8Array(app.memory.buffer, buffer, text.byteLength).set(text);
  if (!app.demo_set_experimental_features(buffer)) {
    throw new Error(`the app could not use the features "${features}"`);
  }
}

async function run({wasmUrl, audioUrl, videoUrl, features}) {
  if (typeof CobaltWebAssembly === 'undefined') {
    throw new Error(
        'CobaltWebAssembly is not defined: the demo needs a Cobalt that has ' +
        'the Cobalt Wasm IDL, and a page of https or of localhost');
  }
  const {major, minor} = CobaltWebAssembly.abiVersion;
  log(`the Cobalt Wasm ABI of the host is ${major}.${minor}`);

  // Everything is loaded before the app starts: an import can't wait.
  const [wasm, audio, video] = await Promise.all([
    fetchBytes(wasmUrl),
    audioUrl ? fetchBytes(audioUrl) : null,
    videoUrl ? fetchBytes(videoUrl) : null,
  ]);
  const result = await CobaltWebAssembly.instantiate(wasm, {demo: demoImports});
  instance = result.instance;
  const app = instance.exports;
  if (audio) {
    giveFile(app, app.demo_set_audio_dmp, audio, audioUrl);
  }
  if (video) {
    giveFile(app, app.demo_set_video_dmp, video, videoUrl);
    hasVideo = true;
    // The video fills the window. The page says how large that is: a worker
    // has no window, and neither has the app. If the page has not said it
    // yet, the video is where the platform puts it until the page does.
    if (videoBounds) {
      app.demo_set_video_bounds(videoBounds.width, videoBounds.height);
    }
  }
  if (features) {
    giveExperimentalFeatures(app, features);
  }
  if (!app.demo_play()) {
    throw new Error('the app could not start the playback');
  }
  // The playback goes on in callbacks that Cobalt runs: the timer of the
  // app, and the callbacks of its player. The app calls done() at its end.
}

// The window has a size, or another size. The app is told now if it has a
// video, and else when it gets one: the app moves the video of a playback
// that is in progress.
function setVideoBounds(width, height) {
  videoBounds = {width, height};
  if (instance && hasVideo && !isDone) {
    instance.exports.demo_set_video_bounds(width, height);
  }
}

// An export that throws has trapped. Cobalt does not know it, and would go on
// running the callbacks of an app that stopped halfway: the worker ends, and
// the instance with it.
function fail(error) {
  log(String(error));
  done(false);
  close();
}

onmessage = (event) => {
  if (event.data.type === 'start') {
    run(event.data).catch(fail);
  } else if (event.data.type === 'bounds') {
    try {
      setVideoBounds(event.data.width, event.data.height);
    } catch (error) {
      fail(error);
    }
  }
};
