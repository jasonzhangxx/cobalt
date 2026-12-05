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

// The page of the Wasm dmp player demo. It starts the worker that runs the
// app (worker.js), and shows what the worker says. The .dmp files to play
// are parameters of the URL of the page: `audio` is the URL of the file
// whose audio is played, and `video` that of the file whose video is played.
// The page needs one of the two at least. The parameter `features` has the
// experimental features of the player, as "Key=1;Other.Key=2": the page can
// do without it.
//
// The video is shown in a <video> element that fills the window. A player
// of media that has video needs a video surface: the page makes the element,
// and gives the element and the worker the same number, the video surface
// id. Cobalt pairs the element with the player that the app makes with that
// id, and the player shows its video where the element is. The id is 1, or
// the number above 0 that the parameter `surface` has. A page that plays
// audio only makes no element.

'use strict';

const statusElement = document.getElementById('status');
const logElement = document.getElementById('log');

// The app says something at least once a second while it plays. If the page
// hears nothing for this long, the app has stopped: Cobalt ends a guest that
// traps in a callback, and tells no one.
const SILENCE_LIMIT_MS = 30000;

let finished = false;
let silenceTimer = 0;

function log(text) {
  logElement.textContent += text + '\n';
  // For the log of Cobalt.
  console.log('wasm-dmp-player-demo: ' + text);
}

// The demo is over: the first call says how it went. The title of the page
// says it too, for a script that runs the demo.
function finish(ok) {
  if (finished) {
    return;
  }
  finished = true;
  clearTimeout(silenceTimer);
  statusElement.textContent = ok ? 'PASS' : 'FAIL';
  statusElement.className = ok ? 'pass' : 'fail';
  document.title = ok ? 'PASS' : 'FAIL';
  console.log('wasm-dmp-player-demo: ' + (ok ? 'PASS' : 'FAIL'));
}

// Starts to wait for the next word of the app.
function waitForTheApp() {
  clearTimeout(silenceTimer);
  if (!finished) {
    silenceTimer = setTimeout(() => {
      log(`the app has said nothing for ${SILENCE_LIMIT_MS / 1000} s`);
      finish(false);
    }, SILENCE_LIMIT_MS);
  }
}

const parameters = new URLSearchParams(location.search);
const audioUrl = parameters.get('audio');
const videoUrl = parameters.get('video');
const features = parameters.get('features');
// The video surface id of the player: 0, which is no surface, if the page
// plays no video. Else the number of the parameter `surface`, or 1 if that
// is not a number above 0.
const videoSurfaceId = videoUrl ?
    Math.max(0, parseInt(parameters.get('surface'), 10) || 0) || 1 :
    0;
let worker = null;
// Makes the element that shows the video of the player with the video
// surface id `id`: a <video> whose URL is a blob: URL with the fragment
// "cobalt-video-surface=<id>". Cobalt gives such an element a web player
// that plays nothing: it puts a hole for the video where the element is,
// and tells the player of the app where that is. The blob has nothing: only
// the URL counts.
function addVideoElement(id) {
  const video = document.createElement('video');
  video.id = 'video';
  video.src = URL.createObjectURL(new Blob([])) + '#cobalt-video-surface=' + id;
  // The element follows the player of the app: it plays while that one
  // plays. The page shows it, to say that the two are paired.
  video.addEventListener('playing', () => log('the <video> element plays'));
  video.addEventListener('pause', () => log('the <video> element is paused'));
  video.addEventListener(
      'resize',
      () =>
          log(`the <video> element has a video of ${video.videoWidth} x ` +
              `${video.videoHeight}`));
  video.addEventListener(
      'error', () => log('the <video> element has an error'));
  document.body.appendChild(video);
}
if (!audioUrl && !videoUrl) {
  log('No file to play. Give a .dmp file in the URL of the page, or two:');
  log('  index.html?audio=<URL of a .dmp file>&video=<URL of a .dmp file>');
  finish(false);
} else {
  statusElement.textContent = 'Playing';
  worker = new Worker('worker.js');
  worker.onmessage = (event) => {
    waitForTheApp();
    if (event.data.type === 'log') {
      log(event.data.text);
    } else if (event.data.type === 'done') {
      finish(event.data.ok);
    }
  };
  worker.onerror = (event) => {
    log('the worker has an error: ' + event.message);
    finish(false);
  };
  worker.postMessage({
    type: 'start',
    wasmUrl: 'dmp_player.wasm',
    audioUrl,
    videoUrl,
    features,
    videoSurfaceId,
  });
  if (videoSurfaceId) {
    // The element fills the window, and Cobalt places the video of the
    // player with the same id there.
    log(`the video is shown in a <video> element, with the video surface ` +
        `id ${videoSurfaceId}`);
    addVideoElement(videoSurfaceId);
  }
  waitForTheApp();
}
