# Cobalt Wasm ABI

Import modules that Cobalt provides to WebAssembly modules. A page or a
dedicated worker instantiates a module with `CobaltWebAssembly.instantiate()`,
which takes the same arguments and returns the same results as
`WebAssembly.instantiate()`, but also binds every Cobalt import module:

```js
const {instance} = await CobaltWebAssembly.instantiate(bytes, {
  // The page's own imports, as for WebAssembly.instantiate().
  env: {log: (x) => console.log(x)},
});
instance.exports.run();
CobaltWebAssembly.abiVersion;  // {major, minor}
```

*   Import module names that start with `cobalt_` are reserved for Cobalt:
    `CobaltWebAssembly.instantiate()` rejects an import object that has one.
*   **One instance per thread:** while a thread (the page's main thread or a
    worker) has a Cobalt Wasm instance, or an instantiation in progress,
    another `CobaltWebAssembly.instantiate()` rejects with an
    `InvalidStateError` ("one instance per thread"). The thread can
    instantiate again once V8 has garbage collected the instance.

## Layout

This directory holds the ABI and its implementations, independent of any Wasm
engine (DEPS forbids V8 here). A binding backend binds them to an engine:
today, Blink's `CobaltWebAssembly`
(`third_party/blink/renderer/modules/cobalt/wasm/`).

```
abi/              The ABI: one plain C header per import module (<abi>.h
                  declares cobalt_<abi>), the single source of truth. abi.gni
                  lists them; common.h defines the grammar and the version
                  (major.minor). The headers are for the host and the
                  generator: Wasm guests use the generated bindings.
wasm_env.h        WasmEnv, the env every host implementation gets: guest
                  memory, task runner, teardown observers. Abstract: the
                  backend provides the memory.
host/             The host implementation of each ABI, one directory each.
import_table.gni  cobalt_wasm_import_table(): generates a backend's table of
                  every import.
tools/            gen_wasm_abi.py (the generator), copy_abi_to_google3.sh.
test/             FakeWasmEnv, for testing host implementations without V8.
```

Blink's backend, in `third_party/blink/renderer/modules/cobalt/wasm/`:

```
cobalt_web_assembly     The CobaltWebAssembly namespace (IDL).
cobalt_wasm_context     The thread's instance: owns its env, tracks the
                        instance, attaches its memory.
cobalt_wasm_env         CobaltWasmEnv, the V8 WasmEnv: function data, guest
                        memory.
wasm_bind.h             The bind header: generates an import's fast and slow
                        V8 entry points from its implementation.
wasm_import_registry    Builds an instance's import object.
```

## How an import is bound

1.  `abi/foo.h` declares the import `cobalt_foo.boo`: the header's name
    gives the module, and the function's name the import's name.
    ```c
    // Returns a + b, wrapping on overflow.
    int32_t cobalt_foo_boo(int32_t a, int32_t b);
    ```
2.  The generator (run by GN) declares the host implementation, with the
    instance's env first, in `gen/cobalt/wasm/host_imports.h`:
    ```cpp
    namespace cobalt::wasm::host {
    int32_t cobalt_foo_boo(WasmEnv& env, int32_t a, int32_t b);
    }
    ```
3.  `host/foo/foo_imports.cc` implements it. A missing implementation fails
    to link; a wrong signature fails to compile.
4.  Each backend generates its import table with `cobalt_wasm_import_table()`,
    naming its bind header and namespace:
    ```gn
    cobalt_wasm_import_table("cobalt_wasm_import_table") {
      bind_header = "third_party/blink/renderer/modules/cobalt/wasm/wasm_bind.h"
      bind_namespace = "blink"
    }
    ```
    The generated file includes the bind header and lists every import:
    ```cpp
    namespace blink {
    base::span<const WasmImport> GetCobaltWasmImports() {
      static const WasmImport kImports[] = {
          COBALT_WASM_BIND("cobalt_foo", "boo",
                           ::cobalt::wasm::host::cobalt_foo_boo),
          ...
    ```
    A bind header provides, in its namespace, the `WasmImport` type, the
    `COBALT_WASM_BIND(module, name, function)` macro and the declaration of
    `GetCobaltWasmImports()`. Another engine (e.g. wee8) would add its own
    bind header and table.

In Blink, `COBALT_WASM_BIND` generates two entry points with the same
behavior:

*   **fast**, a `v8::CFunction` that V8 calls directly from Wasm (its
    `kWasmToJSFastApi` import path) when the module declares the import with
    the matching Wasm type. No V8 flag is needed beyond the default
    `--turbo-fast-api-calls`. 64-bit integers use V8's BigInt representation,
    so they match Wasm `i64`.
*   **slow**, a `v8::FunctionCallback`, for every other case: a mismatched
    declared type, V8 without fast API calls, or a call from JavaScript. It
    converts the arguments in order and stops at the first that throws.

For V8 to use the fast path, an import's function has no `v8::Signature` and
accepts any receiver, so imports never depend on a receiver. They get the
instance's env through the function's data instead.

## The env (`WasmEnv`)

Each `CobaltWebAssembly.instantiate()` creates one env for the instance, like
the `env` of a wee8 host function. Every Cobalt import function of the
instance carries it, so the host implementation knows which instance called.

*   **Guest memory:** when instantiation resolves, the instance's exported
    `memory` is attached. `env.GetMemory(ptr, len)` returns a
    bounds-checked span (empty if the range is outside the memory), valid
    during the current import call only. `memory.grow` may move the memory, so
    it's looked up on every call, unless it's at its declared maximum (e.g.
    built with Emscripten's `-sALLOW_MEMORY_GROWTH=0`): then it can't grow,
    and its location is cached once. Cobalt finds out with
    `WebAssembly.Memory.prototype.type()`, from V8's type reflection, which it
    enables with `--experimental-wasm-type-reflection` in its default
    `--js-flags`. Without it, memory is looked up on every call.
*   **Task runner:** `env.PostTask()` runs a task on the instance's thread,
    unless the env has shut down by then. It may be called on any thread,
    e.g. from a Starboard callback.
*   **Teardown:** resources live in per-ABI managers, which observe the env
    (`AddObserver()`); `OnWasmEnvShutdown()` tells them to free what the env
    owns. The env shuts down and is freed when V8 has collected the instance,
    when instantiation fails, or when its context is destroyed (navigation,
    worker termination).
*   **Lifetime:** the import functions' data is a raw pointer to the env.
    That's safe because anything that can call an import keeps the instance
    alive, so the env outlives every call. (Cobalt doesn't use iframes, whose
    script could keep running after their context is destroyed.)

## Adding an ABI

1.  Write `abi/<abi>.h` (module `cobalt_<abi>`) and add it to `abi/abi.gni`.
2.  Implement every import in `host/<abi>/<abi>_imports.cc`, and add it to
    the `host` target in `BUILD.gn`.
3.  Copy the Rust bindings to google3: `tools/copy_abi_to_google3.sh <google3>`.
4.  Bump `COBALT_WASM_ABI_VERSION_MINOR` (additions) or `_MAJOR` (incompatible
    changes) in `abi/common.h`.

## Wasm guests (google3)

`tools/copy_abi_to_google3.sh <google3 dir>` generates the Rust bindings (one
module per header, `unsafe` `extern "C"` declarations) and an expected-imports
manifest, and copies them to `video/youtube/tv/cobalt/wasm/abi/`. Apps use the
safe Cobalt Wasm runtime framework (`video/youtube/tv/cobalt/wasm/framework/`)
built on them.

## Tests

```sh
python3 cobalt/wasm/tools/gen_wasm_abi_test.py
autoninja -C out/linux-x64x11_devel cobalt_unittests blink_unittests
out/linux-x64x11_devel/cobalt_unittests --gtest_filter='WasmEnv*:FooImports*:DogfoodImports*'
out/linux-x64x11_devel/blink_unittests --single-process-tests \
    --gtest_filter='CobaltWebAssembly*:CobaltWasmEnv*:WasmBind*:WasmImportRegistry*'
```
