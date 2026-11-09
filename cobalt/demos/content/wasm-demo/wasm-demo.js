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

// Runs foo_demo.wasm against Cobalt's Wasm ABI. Shared by wasm-demo.html
// (main thread) and wasm-demo-worker.js (dedicated worker).
//
// foo_demo.wasm (built in google3, see README.md):
//   imports cobalt_foo.foo, cobalt_foo.boo, cobalt_dogfood.woo (from Cobalt)
//           demo.done(boo_result: i32, woo_result: i32)  (from this script)
//   exports run(a: i32, b: i32) -> i32: calls foo(), then boo(a, b), then
//           woo(), then demo.done(boo(a, b), woo()); returns boo(a, b).

const WOO_VALUE = 42;

// Calls `log(message, className)` for each line of output.
async function runWasmDemo(where, log) {
  const prefix = '[' + where + '] ';
  const pass = (message) => log(prefix + 'PASS ' + message, 'pass');
  const fail = (message) => log(prefix + 'FAIL ' + message, 'fail');

  if (typeof CobaltWebAssembly === 'undefined') {
    fail('CobaltWebAssembly is not defined (not Cobalt, or not a secure ' +
         'context).');
    return;
  }

  const version = CobaltWebAssembly.abiVersion;
  if (version && Number.isInteger(version.major) &&
      Number.isInteger(version.minor)) {
    pass(`Cobalt Wasm ABI ${version.major}.${version.minor}`);
  } else {
    fail('CobaltWebAssembly.abiVersion is ' + JSON.stringify(version));
  }

  let bytes;
  try {
    const response = await fetch('foo_demo.wasm');
    if (!response.ok) {
      throw new Error('HTTP ' + response.status);
    }
    bytes = await response.arrayBuffer();
  } catch (e) {
    fail('Fetching foo_demo.wasm failed: ' + e);
    return;
  }

  // The page's own import, next to Cobalt's implicit ones.
  const doneCalls = [];
  const imports = {
    demo: {
      done: (booResult, wooResult) => doneCalls.push([booResult, wooResult]),
    },
  };

  let instance;
  try {
    ({instance} = await CobaltWebAssembly.instantiate(bytes, imports));
    // An Emscripten reactor must initialize before its other exports run.
    if (instance.exports._initialize) {
      instance.exports._initialize();
    }
    pass('CobaltWebAssembly.instantiate()');
  } catch (e) {
    fail('CobaltWebAssembly.instantiate() threw: ' + e);
    return;
  }

  const cases = [
    {a: 2, b: 3, expected: 5},
    {a: 0x7fffffff, b: 1, expected: -0x80000000},  // Wraps.
    {a: -1, b: -1, expected: -2},
  ];
  for (const {a, b, expected} of cases) {
    doneCalls.length = 0;
    const result = instance.exports.run(a, b);
    const done = doneCalls[0];
    const ok = result === expected && doneCalls.length === 1 &&
        done[0] === expected && done[1] === WOO_VALUE;
    const message = `run(${a}, ${b}): boo = ${result}, ` +
        `demo.done(${done ? done.join(', ') : ''})`;
    if (ok) {
      pass(message);
    } else {
      fail(message + `, expected boo = ${expected}, woo = ${WOO_VALUE}`);
    }
  }

  // Import module names starting with "cobalt_" are reserved.
  try {
    await CobaltWebAssembly.instantiate(
        bytes, {...imports, cobalt_foo: {boo: (a, b) => a - b}});
    fail('A reserved import module name was accepted.');
  } catch (e) {
    if (e instanceof TypeError) {
      pass('A reserved import module name is rejected: ' + e.message);
    } else {
      fail('A reserved import module name threw ' + e);
    }
  }

  // One instance per thread: this thread still has `instance`.
  try {
    await CobaltWebAssembly.instantiate(bytes, imports);
    fail('A second instance on this thread was accepted.');
  } catch (e) {
    if (e.name === 'InvalidStateError') {
      pass('A second instance on this thread is rejected: ' + e.message);
    } else {
      fail('A second instance on this thread threw ' + e);
    }
  }
  // Keeps the instance alive until here.
  instance.exports.run(0, 0);
}
