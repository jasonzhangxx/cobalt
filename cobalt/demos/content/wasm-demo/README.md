# Cobalt Wasm ABI demo

Instantiates `foo_demo.wasm` with `CobaltWebAssembly.instantiate()` on the main
thread and in a dedicated worker, and checks the results. The module imports
`cobalt_foo.foo`, `cobalt_foo.boo` and `cobalt_dogfood.woo` from Cobalt (see
`cobalt/wasm/README.md`) and `demo.done` from the page.

## Run

From the Cobalt `src` directory:

```sh
python3 -m http.server 8000
out/linux-x64x11_devel/cobalt \
    --url=http://127.0.0.1:8000/cobalt/demos/content/wasm-demo/wasm-demo.html
```

`CobaltWebAssembly` is only exposed in secure contexts; `http://127.0.0.1` and
`http://localhost` count as secure.

Each check prints a `PASS` or `FAIL` line on the page and to the console,
starting with the ABI version (`CobaltWebAssembly.abiVersion`). Each thread
also checks that a reserved import module name is rejected, and that a second
instance on the same thread is rejected (one instance per thread).

## foo_demo.wasm

`foo_demo.wasm` is built in google3 from Rust, with the Cobalt Wasm runtime
framework (`video/youtube/tv/cobalt/wasm/framework`), and copied here:

```sh
blaze build -c opt //video/youtube/tv/cobalt/wasm/demos/foo_demo:foo_demo.wasm
cp blaze-genfiles/video/youtube/tv/cobalt/wasm/demos/foo_demo/foo_demo.wasm \
    <cobalt src>/cobalt/demos/content/wasm-demo/
```

Its source is `video/youtube/tv/cobalt/wasm/demos/foo_demo/foo_demo.rs`:

```
imports  cobalt_foo.foo       () -> ()
         cobalt_foo.boo       (i32, i32) -> i32
         cobalt_dogfood.woo   () -> i32
         demo.done            (boo_result: i32, woo_result: i32) -> ()
exports  run(a: i32, b: i32) -> i32
             foo(); r = boo(a, b); w = woo(); demo.done(r, w); return r
         _initialize()        Emscripten reactor initialization
         memory
```
