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
// do without it. The page also tells the worker the size of the window,
// where the video is shown.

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

// The size of the window, in the pixels of the screen: the bounds of a player
// are in those. It is 0 x 0 while the window has no size yet, which is so on
// Android when the page starts.
function windowSize() {
  const ratio = window.devicePixelRatio || 1;
  return {
    width: Math.round(window.innerWidth * ratio),
    height: Math.round(window.innerHeight * ratio),
  };
}

const parameters = new URLSearchParams(location.search);
const audioUrl = parameters.get('audio');
const videoUrl = parameters.get('video');
const features = parameters.get('features');
let worker = null;
// The size that the worker has, if it has one: only a new size is sent.
let sentSize = null;

// Tells the worker the size of the window, if the window has a size, and
// another one than the worker has.
function sendWindowSize() {
  const size = windowSize();
  if (size.width <= 0 || size.height <= 0) {
    return;
  }
  if (sentSize && sentSize.width === size.width &&
      sentSize.height === size.height) {
    return;
  }
  sentSize = size;
  worker.postMessage({type: 'bounds', width: size.width, height: size.height});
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
  });
  // The video fills the window. The worker gets the size of the window now,
  // if the window has one, and whenever the window gets another one.
  sendWindowSize();
  window.addEventListener('resize', sendWindowSize);
  waitForTheApp();
}
