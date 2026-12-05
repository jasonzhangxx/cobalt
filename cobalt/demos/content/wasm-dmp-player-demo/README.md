# Wasm dmp player demo

A guest module of the Cobalt Wasm IDL (`cobalt/wasm`) that plays `.dmp` files:
the demuxed samples that the player tests of Starboard play. The demo runs the
Rust guest binding and the host code of Cobalt together. The app puts the
bytes of the samples of a file into a buffer store, makes a player for it,
writes the samples to the player, and follows the playback with a timer and
with the callbacks of the player.

## Files

| File | What it is |
| --- | --- |
| `index.html`, `main.js` | The page. It starts the worker, and shows what the app says. |
| `worker.js` | Loads the module and the `.dmp` files, instantiates the module with `CobaltWebAssembly.instantiate()`, and calls the app. |
| `app/` | The app, in Rust: `lib.rs` has what the page calls, `dmp.rs` reads a `.dmp` file, and `player.rs` plays it. |
| `binding/Cargo.toml` | Makes a Cargo package of the generated guest binding, `cobalt/wasm/gen/guest`, where it is. |
| `build_app.py` | Builds `app/` into `dmp_player.wasm`, and checks the module against the IDL. |
| `dmp_player.wasm` | The app, built. It is checked in. |

## How to run

1.  Build Cobalt, and get the `.dmp` files of the Starboard tests:

    ```sh
    autoninja -C out/linux-x64x11_devel cobalt \
        starboard/shared/starboard/player:player_download_test_data
    ```

    The files are then in
    `out/linux-x64x11_devel/test/starboard/shared/starboard/player/testdata/`.

2.  Serve the source tree, from its root, as `cobalt/demos/readme.md` says:

    ```sh
    python3 -m http.server
    ```

    A guest module runs only on a page of https or of localhost.

3.  Run Cobalt with the page. The parameter `audio` is the URL of the `.dmp`
    file whose audio is played, and `video` that of the file whose video is
    played. The page takes one of them, or both: they are then played
    together. Five seconds of video:

    ```sh
    D=/out/linux-x64x11_devel/test/starboard/shared/starboard/player/testdata
    out/linux-x64x11_devel/cobalt --url="http://127.0.0.1:8000/cobalt/demos/content/wasm-dmp-player-demo/index.html?video=$D/vertical_144p_60_fps_278_vp9.dmp"
    ```

    Six minutes of audio, with video for the first twenty seconds:

    ```sh
    out/linux-x64x11_devel/cobalt --url="http://127.0.0.1:8000/cobalt/demos/content/wasm-dmp-player-demo/index.html?audio=$D/beneath_the_canopy_opus_stereo.dmp&video=$D/beneath_the_canopy_248_vp9.dmp"
    ```

    The parameter `features` gives the player experimental features of the
    platform, each a key and a number: the page can do without it. With
    `&features=Media.EnableFlushDuringSeek=1;Media.NdkAudioMode=2` at the end
    of the URL, the player is made with those two. The platform does nothing
    with a key that it does not know.

    The video is shown in a `<video>` element that fills the window. The
    page gives the element a number, the video surface id, and the app makes
    its player with the same id: Cobalt pairs the two, and the player shows
    its video where the element is. A player of media that has video can't
    be made without one. The id is 1. The parameter `surface` gives another:
    with `&surface=7` at the end of the URL it is 7. The page also shows what
    the element says: that it plays, and the size of its video.

The page shows what the app does, and `PASS` when the player has played to
the end of the media, or `FAIL`. The same lines are in the log of Cobalt, each
after `wasm-dmp-player-demo:`. For the first of the two:

```
the video is shown in a <video> element, with the video surface id 1
the <video> element has a video of 1920 x 1080
the Cobalt Wasm ABI of the host is 0.1
a file of 69557 bytes: Vp9 video, 144 x 256, 300 samples, 3 of them key frames
the player is made with the video surface id 1
the buffer store has 300 buffers, 16733 bytes
the <video> element has a video of 144 x 256
made a player: the media ends at 4.98 s
the player is Initialized
wrote 300 samples, and the end of the stream
the player is Prerolling
the <video> element plays
the player is Presenting
at 0.94 s, 69 video frames, 0 of them dropped
...
the player is EndOfStream
the <video> element is paused
the playback played to its end
```

The playback fails if the player has an error, if it ends more than a second
before its last sample, or if its position does not change for ten seconds.
The page also shows `FAIL` if the app says nothing for thirty seconds: Cobalt
ends an app that traps in a callback, and does not tell the page.

## How to build the app

```sh
cobalt/demos/content/wasm-dmp-player-demo/build_app.py
```

It builds `dmp_player.wasm` with the Rust toolchain of the source tree, and
downloads nothing. Run it, and check the new module in, when `app/` or the
IDL files of `cobalt/wasm` change: the app is built with the binding of the
tree, and a module of another version of the IDL is not instantiated.
`build_app.py --check` says whether the module that is checked in fits the
IDL of the tree, without building.

## What the demo does not do

-   **Show the video.** The player decodes the video and counts its frames,
    which the page shows. In a Linux build, nothing of the video was on the
    screen when this was written.
-   **Encrypted media.** The app has no DRM system: a file with encrypted
    samples is refused.
-   **A choice of output mode.** The player takes punch-out only for now, so
    that is what the app asks for.
-   **Seeking, or changing the stream.** The app writes every sample once,
    and plays from the start to the end.
-   **Every codec on every platform.** The platform decides what it decodes.
    The player tells an error for a codec that it has no decoder for, and
    the demo shows `FAIL` with the message of the player.
