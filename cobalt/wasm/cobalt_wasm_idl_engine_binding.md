# Cobalt Wasm IDL: Engine Binding

This document defines how the generated host code (Part IV of the Cobalt Wasm IDL specification) is connected to a WebAssembly engine, such as V8. It is for those who bring the binding to an engine. Host code and app code never deal with it.

| Part | Content |
|---|---|
| I. The engine binding | the rules, which hold for every engine |
| II. The V8 binding *(informative)* | how the binding for V8 follows the rules, with examples |
| III. Instantiation in Cobalt *(informative)* | how a page instantiates a guest module, and how long the instance lives |
| Appendices *(informative)* | example files, the engine layer for V8, a patch for V8, the engine layer in Blink, and the files and folders |

*The specification* is the Cobalt Wasm IDL specification. This document uses its terms and its conventions (chapter 2 of the specification). A rule of this document has a name that starts with `E`, such as E5.2. A name that starts with `R`, such as R16.27, is a rule of the specification. A chapter, a section or an appendix that is cited with no document is one of this document.

# Part I. The engine binding

## 1. Overview

The layers, from host code down to the engine:

| Layer | Content | Written by |
|---|---|---|
| host code | implements the imports, and calls the exports | hand |
| glue | `<interface>_glue.cc` (16.9 of the specification) | the IDL generator |
| support code | `wasm_env.h`, `wasm_env.cc`, `guest_memory.h`, `guest_memory.cc`, `runtime_take.cc` (16.2 of the specification) | hand, once |
| binding description | the Wasm name, the Wasm types and the raw function of each import and export (chapter 3) | the IDL generator |
| engine binding | the import binding and the export binding (chapters 5 and 6) | the engine generator |
| engine layer | the env class, instantiation, and what the engine binding is built on (chapters 4 and 7) | hand, once for each engine |

The first four are the same for every engine. The last two differ from engine to engine. Chapter 9 lists their files for V8.

The two generators meet at the *raw functions* (16.8 of the specification). The IDL generator declares every raw function, in `<interface>_raw.h`. Who defines a raw function, and who calls it, depends on the direction:

| Raw function of | Defined by | Called by |
|---|---|---|
| an import | the glue, which the IDL generator writes | the import binding, which the engine generator writes |
| an export | the export binding, which the engine generator writes | the glue, which the IDL generator writes |

The raw function of the import `take` is the one that no generator defines: it is in the support code.

*A call of an import*, from the guest to the host:

```
guest code
  -> engine
  -> import binding function     engine generator: finds the env; dead instance -> zero value
       calls
  -> raw import function         IDL generator (glue): checks addresses, builds the host's types
  -> the host's function         host code
```

*A call of an export*, from the host to the guest:

```
host code
  -> the export's function       IDL generator (glue): builds the payload
       calls
  -> raw export function         engine generator: converts the Wasm values, calls the engine
  -> engine
  -> guest code                  takes the payload (an import)
```

## 2. Terms
This document uses the terms of the specification (2.2 of the specification), among them *engine*, *IDL generator* and *engine generator*. It adds these:

| Term | Meaning |
|---|---|
| engine layer | the hand-written code for one engine (E2.1) |
| engine binding | the code that the engine generator writes for one engine (E2.1) |
| binding description | the file that lists every import and export for an engine generator (E3.1) |
| env class | the class of the engine layer that is derived from `WasmEnv` (E4.1) |

- **E2.1** The code between the host binding (Part IV of the specification) and an engine has two parts:

| Part | Written by | Content |
|---|---|---|
| the *engine layer* | hand, once for each engine | the env class of an instance (chapter 4), instantiation (chapter 7), and whatever the engine binding of that engine is built on |
| the *engine binding* | the engine generator of that engine, from the binding description (chapter 3) | the import binding (chapter 5) and the export binding (chapter 6) |

- **E2.2** Nothing outside these two parts depends on the engine. The glue, the support code, host code and the binding description are the same for every engine.
- **E2.3** A program is built with the engine layer and the engine binding of one engine: each raw export function is defined once (E6.1).

## 3. The binding description
- **E3.1** The IDL generator writes the *binding description*, the file `binding_description.json`. It is a JSON object with two members:

| Member | Content |
|---|---|
| `version` | the version of the format of the binding description: the number 1 for the format of this document. It is not the version of the ABI (R4.21). |
| `interfaces` | a list with one object for each interface that has an import or an export, in the order of the IDL files: the files in the order in which they are given to the IDL generator, each after the files that it includes, and the interfaces of a file in the order in which the file declares them |

  An interface object has these members:

| Member | Content |
|---|---|
| `name` | the name of the interface, such as `player` |
| `namespace` | the Wasm namespace of the interface's imports (R12.1), such as `cobalt_player` |
| `raw_header` | the path of the file that declares the interface's raw functions, as an `#include` line has it |
| `imports` | a list with one object for each import of the interface, in the order in which the interface declares them. `take` is an import of `runtime` (R4.24). |
| `exports` | the same for the exports of the interface. The run functions are exports of `runtime` (R4.25). |

  An import or export object has these members:

| Member | Content |
|---|---|
| `name` | its Wasm name: for an import its name in the namespace (R12.1), such as `create`; for an export its whole name (R13.1), such as `cobalt_player_on_suspend` |
| `raw_function` | the name of its raw function (R16.27), which is in the namespace `cobalt::wasm::raw` |
| `params` | the Wasm types of its parameters, in order (R12.2, R13.9): a list of `"i32"`, `"i64"`, `"f32"` and `"f64"` |
| `results` | the Wasm type of its result (R11.9): a list with one type, or an empty list |
| `raw_params` | the names of the raw function's parameters after `env`, in order (R16.28): one for each entry of `params` |

- **E3.2** The binding description has nothing else of the IDL: no type of the IDL. It is all that an engine generator reads. An engine generator MUST refuse a binding description whose `version` it does not know. An engine binding depends on Wasm types only. An engine generator builds no name from parts: it takes each Wasm name as the binding description has it, and where it needs a name for a function, it uses the name of the raw function.
- **E3.3** In the code of an engine binding, a Wasm parameter of a function has the name that the binding description gives it. Every other parameter and every local variable has a name that ends in an underscore, as in the glue (R16.33). No IDL name ends in one (R5.1), so none of them clashes with a parameter of the IDL.

## 4. The env of an instance
- **E4.1** The engine layer defines one class that is derived from `WasmEnv` (16.2 of the specification): the *env class* of the engine. There is one object of it for each instance. Where a raw function gets a `WasmEnv&`, it is an object of that class: the engine layer and the engine binding MAY cast it.
- **E4.2** The env class defines `GetMemory(address, size)`, which `WasmEnv` declares: it returns the guest's bytes from `address` to `address + size`, as the memory is when it is called. If they are not all inside the memory, it returns a span of another size. The support code defines every other member of `WasmEnv` (Appendix B of the specification).
- **E4.3** The engine layer creates the env on the instance's thread, and gives the constructor of `WasmEnv` the task runner of that thread. The engine runs the instance on it. Everything that this document describes happens on that thread (R7.14).
- **E4.4** A span that `GetMemory` returns is valid until the import that is running returns: the memory can grow, and move, whenever guest code runs (R14.1). An engine layer MAY keep the place and the size of the memory from one call of `GetMemory` to the next. It MUST then look them up again when an import starts, and after a call from host to guest, unless the memory can't grow.
- **E4.5** The engine layer and the engine binding report a fault with `Fault()` of `WasmEnv`. The instance is dead from then on (chapter 15 of the specification): every `WasmEnvPtr` to it is null (R16.6), and the payload of a call in progress is dropped. `Fault()` can be called inside an import, and inside a call from host to guest. The env class MAY keep what it holds of the instance in the engine until it is destroyed.

## 5. The import binding
- **E5.1** For each import of the binding description, the import binding has the *binding function* that the engine calls when the guest calls the import. An engine can need more than one function for an import (as V8 does: chapter 10). The import binding also has a table that lists the binding functions by Wasm namespace and name. The engine layer gives them to the engine when it instantiates a guest module (E7.1).
- **E5.2** A binding function does these steps:
  1. It finds the env of the instance whose guest code made the call.
  2. If there is none, or if the instance is dead, it does not call the raw function, and returns the zero value (R15.4, R15.5).
  3. If the instance is not ready (E7.1), it does not call the raw function, and returns the zero value. The instantiation then fails (E7.4).
  4. Otherwise it calls the import's raw function (R16.29) with the env and the Wasm arguments, and returns its result.
- **E5.3** A binding function passes each Wasm value as it is, in the C++ type that R16.27 gives. It checks no value. All checks of an import are in its raw function (R12.9).
- **E5.4** While a binding function runs, the engine is in the middle of a call that the guest made. A binding function, and what it calls, MUST NOT run guest code (R7.15). An engine can limit further what may run then (as V8 does: chapter 10).

## 6. The export binding
- **E6.1** For each export of the binding description, the export binding defines the export's raw function (R16.27, R16.30). The export binding also has a table of the export names, which the engine layer uses to look the exports up (E7.1).
- **E6.2** A raw export function does these steps:
  1. It takes what the engine layer has looked up for the export (E7.2).
  2. It calls the guest's export with the Wasm arguments, each as it is.
  3. If the instance is dead or gone when the call has returned, it returns the zero value, whatever the guest returned (R15.3). This covers a fault in an import that the guest called, and host code that shut the instance down or destroyed its env during the call. The raw function MUST NOT use the env after the call until it knows that the env still exists.
  4. If the guest trapped, it reports a fault (E4.5), and returns the zero value.
  5. If the result is not of the Wasm type that the IDL files give the export, it reports a fault, and returns the zero value. An engine layer that checks the Wasm types when it instantiates a guest module (R14.6) need not look.
  6. Otherwise it returns the result of the guest's export, as it is.
- **E6.3** From the moment a raw export function is called to the moment it returns, only guest code runs, and the imports that it calls. In an engine that also runs scripts, the raw function MUST NOT run a script itself then, and MUST NOT let a pending microtask run: for the support code a call from host to guest is still in progress, and a script could start another one (R16.25). An import outside the `cobalt_` namespaces is not part of the engine binding (E7.5): what it runs when the guest calls it is up to whoever gave it.
- **E6.4** A raw export function has no check of its own before the call: it is called only as R16.27 says, for an instance that is ready and not dead.

## 7. Instantiation
- **E7.1** To instantiate a guest module, the engine layer does these steps, in this order:
  1. It creates the env (E4.1).
  2. It has the engine instantiate the module, and gives it the binding functions of the import binding for the module's imports in the `cobalt_` namespaces. If the module has a start function, the engine runs it now.
  3. It looks up the module's memory, which is the export `memory` (R14.1), and the function of every export that the export binding lists (E6.1), and keeps them in the env. If one is missing, the instantiation fails (R14.6).
  4. It marks the instance *ready*. From now on its imports run (E5.2), and host code can call its exports.
- **E7.2** The exports are looked up once, in step 3. A raw export function looks nothing up by name (R16.30).
- **E7.3** If a step fails, the instantiation fails: the env is destroyed, and host code never gets it. The engine layer need not compare the Wasm types of the guest module's imports and exports with those of the IDL files (R14.6).
- **E7.4** If a guest module calls an import of a `cobalt_` namespace while it is instantiated, which R14.7 forbids, the import does nothing (E5.2), and the instantiation fails.
- **E7.5** How host code asks for an instance, which imports outside the `cobalt_` namespaces a guest module can have, and how long an instance lives, are not rules of this document (chapter 3 of the specification). Part III describes them for Cobalt.

# Part II. The V8 binding *(informative)*

This part shows the binding for V8: what V8 offers, the files, what the engine generator for V8 writes, and the engine layer that the generated code is built on. The examples are for the interfaces `runtime`, `player` and `demo`.

## 8. What V8 offers

- **Imports.** V8 has no C++ function type for a Wasm import. An import is a JavaScript function, here one made from a `v8::FunctionTemplate`. Such a function can have two C++ entry points. The *slow* one, a `v8::FunctionCallback`, gets JavaScript values. The *fast* one, a `v8::CFunction`, gets C++ values, and V8 calls it straight from the guest's compiled code, with no JavaScript in between. V8 uses the fast one for an import if the function has no `v8::Signature`, accepts any receiver, and has C++ parameter types that match the Wasm type that the module declares, with 64-bit integers declared as `kBigInt`. In every other case it uses the slow one: when the flag `--turbo-fast-api-calls` is off, when a script calls the function, or when this build of V8 can't pass a type of the signature to C++ directly (the warning at the end of chapter 10).
- **Exports.** An export is a JavaScript function too. C++ calls it with `v8::Function::Call`, with JavaScript values: an `i32` as a Number, an `i64` as a BigInt, an `f32` and an `f64` as a Number.
- **Instantiation.** V8 can compile a module from C++ (`v8::WasmModuleObject::Compile`), but has no C++ function that instantiates one. The engine layer calls the JavaScript constructor `WebAssembly.Instance`.
- **Types.** V8 does not compare the Wasm type that a module declares for an import with the function it is given: any JavaScript function is accepted for any type, and the values are converted. It has no C++ function that tells the type of an import or an export. So this binding does not check the types (chapter 13).

## 9. Files

| File | Written by | Lines | Content |
|---|---|---|---|
| `cobalt/wasm/v8/v8_wasm_env.h`, `.cc` | hand | Appendix B.1, B.2 | `V8WasmEnv`, the env class, with the steps of an instantiation (`Create`, `AddImports`, `Attach`), and with `FromOptions` and `FromV8Info` for the import binding; `V8WasmEnv::ExportCall`, for the export binding |
| `cobalt/wasm/v8/v8_wasm_values.h` | hand | Appendix B.3 | how each Wasm type crosses: four overloaded functions for each direction |
| `v8/include/v8-wasm.h`, `v8/src/api/api.cc` | hand: a patch for V8 | Appendix C | `WasmMemoryObject::IsAtMaximum()`, which tells whether a memory can grow |
| `cobalt/wasm/v8/gen/v8_binding_table.h` | the engine generator for V8 | Appendix A.2 | the binding table: the imports and the exports, as the engine layer needs them (below) |
| `cobalt/wasm/v8/gen/v8_import_binding.cc` | the engine generator for V8 | 443 for the 12 imports of the examples | the fast and the slow function of each import, and the definition of `GetV8Imports()` |
| `cobalt/wasm/v8/gen/v8_export_binding.cc` | the engine generator for V8 | 96 for the 8 exports of the examples | the definition of each raw export function |

This engine layer has what every embedder of V8 needs. What Blink adds to it, so that a page can instantiate a guest module, is in Part III and in Appendix D.

*The binding table* is the one generated file that the engine layer includes. It has the tables of E5.1 and E6.1, in the form that V8 needs (Appendix A.2):

| Name | What it is |
|---|---|
| `V8Import` | a struct for one import: its Wasm namespace, its name, and its two binding functions (chapter 10) |
| `GetV8Imports()` | every import, as a list of `V8Import`. `v8_import_binding.cc` defines it. |
| `V8Export` | an `enum class` with an enumerator for each export, which has the export's Wasm name, such as `V8Export::cobalt_player_on_suspend`. Its value is the index of the export. |
| `kV8ExportNames` | the Wasm name of each export, at the index of the export |

The exports are in the order of the binding description. The engine layer looks each export up by its name, and keeps the function that it finds at the index of the export (chapter 12). A raw export function gets the function back with the enumerator of its export (chapter 11).

A generated file starts with a comment that says what it is (Appendix A.2). It can have a licence comment before it, and the first comment can end with a paragraph that tells how the file is made again, as R16.1 says for the files of the IDL generator. The examples of this document leave those two out.

## 10. The import binding

For each import the engine generator writes two functions, which do the steps of E5.2. Each has the name of the import's raw function, in the namespace `fast` or `slow`. These are the two of `cobalt_player.create`, in `v8_import_binding.cc`:

```cpp
// In the namespace `fast`:
// cobalt_player.create: [i32 i32 i32] -> [i32]
uint32_t cobalt_player_create(v8::Local<v8::Object> receiver_,
                              uint32_t surface_token,
                              uint32_t surface_token_len,
                              uint32_t on_error,
                              v8::FastApiCallbackOptions& options_) {
  V8WasmEnv* env_ = V8WasmEnv::FromOptions(options_);
  if (!env_) {
    return 0;
  }
  return raw::cobalt_player_create(
      *env_, surface_token, surface_token_len, on_error);
}

// In the namespace `slow`:
// cobalt_player.create: [i32 i32 i32] -> [i32]
void cobalt_player_create(const v8::FunctionCallbackInfo<v8::Value>& info_) {
  v8::Local<v8::Context> context_ =
      info_.GetIsolate()->GetCurrentContext();
  uint32_t surface_token;
  uint32_t surface_token_len;
  uint32_t on_error;
  if (!ArgFromV8(context_, info_[0], &surface_token) ||
      !ArgFromV8(context_, info_[1], &surface_token_len) ||
      !ArgFromV8(context_, info_[2], &on_error)) {
    return;  // The conversion has thrown.
  }
  // After the conversions: they can run a script, which can shut the
  // instance down.
  V8WasmEnv* env_ = V8WasmEnv::FromV8Info(info_);
  if (!env_) {
    SetResult(info_, uint32_t{0});
    return;
  }
  SetResult(info_, raw::cobalt_player_create(
      *env_, surface_token, surface_token_len, on_error));
}
```

`V8WasmEnv::FromOptions` and `V8WasmEnv::FromV8Info` are hand-written (Appendix B.2): the first is for the fast function, the second for the slow one. Each does steps 1 to 3 of E5.2: it takes the env of the thread, and returns null if there is none, if the instance is dead, or if it is not ready (chapter 12).

- **The parameters have the names of the raw function's parameters** (R16.28), which the binding description carries. Every name that the binding adds ends in an underscore: `receiver_`, `options_`, `info_`, `context_`, `env_` (E3.3). No IDL name ends in one, so the two can't clash. Without the underscores, the import `get_info(handle player, info* info)` of `player` would not compile: its parameter `info` would clash with the `info` of the slow function.
- **The slow function finds the env after it has converted the arguments.** A conversion of a value that does not come from Wasm can run a script, which can shut the instance down.
- **A function with no result** returns nothing in both forms:

```cpp
// In the namespace `fast`:
// cobalt_player.destroy: [i32] -> []
void cobalt_player_destroy(v8::Local<v8::Object> receiver_,
                           uint32_t player,
                           v8::FastApiCallbackOptions& options_) {
  V8WasmEnv* env_ = V8WasmEnv::FromOptions(options_);
  if (!env_) {
    return;
  }
  raw::cobalt_player_destroy(*env_, player);
}

// In the namespace `slow`:
// cobalt_player.destroy: [i32] -> []
void cobalt_player_destroy(const v8::FunctionCallbackInfo<v8::Value>& info_) {
  v8::Local<v8::Context> context_ =
      info_.GetIsolate()->GetCurrentContext();
  uint32_t player;
  if (!ArgFromV8(context_, info_[0], &player)) {
    return;  // The conversion has thrown.
  }
  // After the conversions: they can run a script, which can shut the
  // instance down.
  V8WasmEnv* env_ = V8WasmEnv::FromV8Info(info_);
  if (!env_) {
    return;
  }
  raw::cobalt_player_destroy(*env_, player);
}
```

- **Every Wasm type**, from `scalars`, an interface that exists for tests only. An `i64` is a `uint64_t` in the fast function and a BigInt in the slow one. The parameters of `scalars` are named after things that the binding uses itself, `info`, `v8`, `options` and `receiver` here, to show that they do not clash. A parameter named `v8` does not hide the namespace `v8`: C++ looks only for namespaces and types in front of `::`.

```cpp
// In the namespace `fast`:
// cobalt_scalars.mix: [i32 i64 f32 f64] -> [i64]
uint64_t cobalt_scalars_mix(v8::Local<v8::Object> receiver_,
                            uint32_t info,
                            uint64_t v8,
                            float options,
                            double receiver,
                            v8::FastApiCallbackOptions& options_) {
  V8WasmEnv* env_ = V8WasmEnv::FromOptions(options_);
  if (!env_) {
    return 0;
  }
  return raw::cobalt_scalars_mix(*env_, info, v8, options, receiver);
}

// In the namespace `slow`:
// cobalt_scalars.mix: [i32 i64 f32 f64] -> [i64]
void cobalt_scalars_mix(const v8::FunctionCallbackInfo<v8::Value>& info_) {
  v8::Local<v8::Context> context_ =
      info_.GetIsolate()->GetCurrentContext();
  uint32_t info;
  uint64_t v8;
  float options;
  double receiver;
  if (!ArgFromV8(context_, info_[0], &info) ||
      !ArgFromV8(context_, info_[1], &v8) ||
      !ArgFromV8(context_, info_[2], &options) ||
      !ArgFromV8(context_, info_[3], &receiver)) {
    return;  // The conversion has thrown.
  }
  // After the conversions: they can run a script, which can shut the
  // instance down.
  V8WasmEnv* env_ = V8WasmEnv::FromV8Info(info_);
  if (!env_) {
    SetResult(info_, uint64_t{0});
    return;
  }
  SetResult(info_, raw::cobalt_scalars_mix(*env_, info, v8, options, receiver));
}
```

The table of the imports, with the fast function of each import declared to V8. `v8_binding_table.h` declares `GetV8Imports()`, and `v8_import_binding.cc` defines it, because the binding functions are there. It is a function, and not a constant: V8 makes a `v8::CFunction` when the program runs (`v8::CFunction::Make` is not `constexpr`).

```cpp
base::span<const V8Import> GetV8Imports() {
  // An i64 is a 64-bit integer in a fast function, and a BigInt in a slow
  // one.
  constexpr auto kBigInt = v8::CFunctionInfo::Int64Representation::kBigInt;
  static const V8Import kImports[] = {
      {"cobalt_runtime", "take", &slow::cobalt_runtime_take,
       v8::CFunction::Make(&fast::cobalt_runtime_take, kBigInt)},
      {"cobalt_player", "create", &slow::cobalt_player_create,
       v8::CFunction::Make(&fast::cobalt_player_create, kBigInt)},
      {"cobalt_player", "destroy", &slow::cobalt_player_destroy,
       v8::CFunction::Make(&fast::cobalt_player_destroy, kBigInt)},
      {"cobalt_player", "write_sample", &slow::cobalt_player_write_sample,
       v8::CFunction::Make(&fast::cobalt_player_write_sample, kBigInt)},
      {"cobalt_player", "get_info", &slow::cobalt_player_get_info,
       v8::CFunction::Make(&fast::cobalt_player_get_info, kBigInt)},
      {"cobalt_player", "get_video_size", &slow::cobalt_player_get_video_size,
       v8::CFunction::Make(&fast::cobalt_player_get_video_size, kBigInt)},
      {"cobalt_player", "get_state", &slow::cobalt_player_get_state,
       v8::CFunction::Make(&fast::cobalt_player_get_state, kBigInt)},
      {"cobalt_demo", "get_name", &slow::cobalt_demo_get_name,
       v8::CFunction::Make(&fast::cobalt_demo_get_name, kBigInt)},
      {"cobalt_demo", "set_tags", &slow::cobalt_demo_set_tags,
       v8::CFunction::Make(&fast::cobalt_demo_set_tags, kBigInt)},
      {"cobalt_demo", "set_playlist", &slow::cobalt_demo_set_playlist,
       v8::CFunction::Make(&fast::cobalt_demo_set_playlist, kBigInt)},
      {"cobalt_demo", "set_library", &slow::cobalt_demo_set_library,
       v8::CFunction::Make(&fast::cobalt_demo_set_library, kBigInt)},
      {"cobalt_demo", "watch", &slow::cobalt_demo_watch,
       v8::CFunction::Make(&fast::cobalt_demo_watch, kBigInt)},
  };
  return kImports;
}
```

*What may run inside an import.* A fast function runs in the middle of the guest's compiled code. V8 requires that it runs no script and allocates nothing in V8's heap. So the same holds for the raw function, the glue, and the host's function of every import: they are plain C++ that does not call into V8. Host code that has to run a script because of an import posts a task. `Fault()` can run inside an import: it is support code, and does not call into V8. For a memory that can grow, `GetMemory` creates a handle to read the place of the memory, which is allowed too.

**Warning** *(informative)*: **on some builds, an import with an `i64`, an `f32` or an `f64` always uses the slow function.** V8 calls the fast function only if it can pass every value of the import's Wasm type to C++ directly, and that depends on the build:

| Build of V8 | Imports that use the fast function |
|---|---|
| 64-bit (x64, arm64) | every import. Two builds that no device has are exceptions: on macOS for arm64, an import with more than 7 Wasm parameters uses the slow function, and so does an import with an `f32` or an `f64` on a build that runs the compiled code in V8's simulator. |
| 32-bit (arm, x86), such as `android-arm` and `android-x86` | an import whose parameters and result are all `i32`. If one of them is an `i64`, an `f32` or an `f64`, V8 calls the slow function, every time. The slow function converts each value, and an `i64` is a BigInt there, which V8 allocates. |
| without V8's optimizing compiler, as on tvOS | none |

The binding is correct on every build: the two functions of an import do the same (E5.2), and only the cost of a call differs. In the IDL, a parameter or a result of the type `int64_t` or `uint64_t` is an `i64`, a `float` is an `f32`, and a `double` is an `f64`. A string, an array, a struct, and any parameter with `*` are passed as `i32` values. So an import that the guest calls often on 32-bit devices takes its 64-bit and floating-point values in a struct, or with `*`: `write_sample(handle, sample)` is fast there, and an import with an `int64_t` parameter is not.

This is what V8 does in the Chrobalt tree: `CanOptimizeFastSignature` in `v8/src/compiler/fast-api-calls.cc`, with `V8_TARGET_ARCH_64_BIT` and `V8_ENABLE_FP_PARAMS_IN_C_LINKAGE`, and `V8_ENABLE_TURBOFAN` in `v8/src/wasm/module-instantiate.cc`.

## 11. The export binding

For each export the engine generator defines the raw function. It does the steps of E6.2 with `V8WasmEnv::ExportCall`, which is hand-written (Appendix B.2). The start of `v8_export_binding.cc`, with the two run functions of the examples:

```cpp
namespace cobalt::wasm::raw {

// cobalt_runtime_run_i: [i32] -> [i32]
uint32_t cobalt_runtime_run_i(WasmEnv& env, uint32_t id) {
  V8WasmEnv::ExportCall call_(env, V8Export::cobalt_runtime_run_i);
  v8::Local<v8::Value> args_[] = {
      ArgToV8(call_.isolate(), id),
  };
  return call_.RunI32(args_);
}

// cobalt_runtime_run_vi: [i32 i32] -> []
void cobalt_runtime_run_vi(WasmEnv& env, uint32_t id, uint32_t a0) {
  V8WasmEnv::ExportCall call_(env, V8Export::cobalt_runtime_run_vi);
  v8::Local<v8::Value> args_[] = {
      ArgToV8(call_.isolate(), id),
      ArgToV8(call_.isolate(), a0),
  };
  call_.Run(args_);
}
```

An export with a payload has one Wasm parameter, the payload size:

```cpp
// cobalt_demo_on_message: [i32] -> [i32]
uint32_t cobalt_demo_on_message(WasmEnv& env, uint32_t payload_size) {
  V8WasmEnv::ExportCall call_(env, V8Export::cobalt_demo_on_message);
  v8::Local<v8::Value> args_[] = {
      ArgToV8(call_.isolate(), payload_size),
  };
  return call_.RunI32(args_);
}
```

Every Wasm type, and a function with no parameters, from the interface `scalars`. The locals of a raw export function are `call_`, `args_` and `result_`; the parameters of `scalars` are named `call`, `args`, `result` and `v8`:

```cpp
// cobalt_scalars_sum: [i32 i64 f32 f64] -> [f64]
double cobalt_scalars_sum(WasmEnv& env,
                          uint32_t call,
                          uint64_t args,
                          float result,
                          double v8) {
  V8WasmEnv::ExportCall call_(env, V8Export::cobalt_scalars_sum);
  v8::Local<v8::Value> args_[] = {
      ArgToV8(call_.isolate(), call),
      ArgToV8(call_.isolate(), args),
      ArgToV8(call_.isolate(), result),
      ArgToV8(call_.isolate(), v8),
  };
  return call_.RunF64(args_);
}

// cobalt_scalars_ping: [] -> []
void cobalt_scalars_ping(WasmEnv& env) {
  V8WasmEnv::ExportCall call_(env, V8Export::cobalt_scalars_ping);
  call_.Run({});
}
```

`V8WasmEnv::ExportCall` holds what one call needs: a handle scope, the context of the instance, the function that was looked up for the export, and a weak pointer to the env. It is a class inside `V8WasmEnv`, so the env gives out none of its V8 objects. `Run` is for an export with no result; `RunI32`, `RunI64`, `RunF32` and `RunF64` give a result of that Wasm type. Each makes the call and does steps 3 to 6 of E6.2: it gives the zero value if the instance is dead or gone after the call, if the guest trapped, or if the result is not of the expected kind. During the call a `v8::MicrotasksScope` with `kDoNotRunMicrotasks` is open (E6.3). The text of a trap is read from the `v8::Message` of the exception: turning the exception itself into text would run a script.

How each Wasm value crosses (`v8_wasm_values.h`):

| Wasm type | C++ type (R16.27) | Argument of an export | Result of an export | Argument of an import, slow function | Result of an import, slow function |
|---|---|---|---|---|---|
| `i32` | `uint32_t` | `v8::Integer::NewFromUnsigned` | the Number, which V8 gives as a signed 32-bit integer, as 32 bits | `Uint32Value` | a Number |
| `i64` | `uint64_t` | `v8::BigInt::NewFromUnsigned` | `BigInt::Uint64Value` | `ToBigInt`, `Uint64Value` | a BigInt |
| `f32` | `float` | `v8::Number::New` | the Number, as a `float` | `NumberValue`, as a `float` | a Number |
| `f64` | `double` | `v8::Number::New` | the Number | `NumberValue` | a Number |

In the fast function of an import no value is converted: V8 passes the C++ types. The result of an export is looked at before it is read: an `i32` has to be a 32-bit integer, an `i64` a BigInt, and an `f32` or an `f64` a Number (chapter 13).

## 12. Instantiation, and the env

`V8WasmEnv` has the steps of E7.1 as three functions (Appendix B.2). They are for an embedder that has V8 instantiate the module itself, as Blink does (Part III):

| Function | Step of E7.1 | What it does |
|---|---|---|
| `Create` | 1 | It creates the env. It returns nothing if the thread has an env, or has had one. |
| `AddImports` | 2 | It adds the import binding to the import object of the embedder: one object for each namespace, with a function for each row of `GetV8Imports()`. The embedder then has V8 instantiate the module with that object. A start function runs then. |
| `Attach` | 3 and 4 | It takes the export `memory` and the function of each name of `kV8ExportNames` from the instance, and keeps handles to them in the env: the functions in an array, at their index. It starts to watch the instance, and marks it ready. It fails if one is missing, or if a start function has called an import: the instance is dead then. |

*The instance.* The env does not keep the instance alive. In V8, an exported function keeps its instance alive, and the instance keeps every exported function: V8 collects them together. So the handles of the env to the export functions are weak, and so is its handle to the instance. That one has a callback: when V8 has collected the instance, the callback reports a fault, and the instance is dead (E4.5). Whoever holds the instance, its exports object or one of its exported functions keeps the guest alive; the memory alone does not. During a call from host to guest, the raw export function holds the function of the export, so V8 does not collect the instance in the middle of a call. Between "nothing holds the instance" and the collection, the instance works as before.

*One instance for each thread.* In this first version, a thread has one instance in its life. `V8WasmEnv::Create` gives no env if the thread has an env, or has had one. For a new instance the thread is made again: a page that runs its guest in a dedicated worker ends the worker and starts another. This keeps the engine layer simple. A thread-local pointer names the env of the thread, and `FromOptions` and `FromV8Info` take it. An env is never replaced. So nothing frees the place of a thread when an instance is collected or dead, and the function of an import, which can outlive its env, can only ever meet its own env. `FromOptions` and `FromV8Info` get what V8 passes to the function of an import, and do not use it in this version. They stay two functions for a later one: if a thread can get a second env, the function of an import carries the id of its env as its data, and these two read it.

*The memory.* The env keeps a handle to the `WebAssembly.Memory` object. When it attaches the memory, it asks V8 whether the memory is at its maximum: `WasmMemoryObject::IsAtMaximum()`, which a patch adds to V8 (Appendix C). Such a memory can't grow, and never moves. The env keeps where it is, and how large, for its whole life, and `GetMemory` is one comparison. For any other memory, `GetMemory` asks V8 at each call where the memory is (E4.4). So a guest that is linked with a maximum memory size equal to the initial one is faster. The specification does not ask for that.

*The env class.* `V8WasmEnv` defines `GetMemory()`, and no other member of `WasmEnv`. It gives the task runner of the instance's thread to the constructor of `WasmEnv`. To know whether the instance is dead, the engine layer asks `GetWeakPtr()`, which is null then. The env keeps its handles until it is destroyed. On a dead instance nothing uses them: no import of the instance runs any more (E5.2), and the glue calls no raw export function of a dead instance.

## 13. A guest module with other Wasm types

The host and the guest are built from the same IDL files (R9.1), so a guest module whose import or export has another Wasm type than Part III of the specification gives it is a build mistake. This binding does not look for it when it instantiates the module (R14.6 asks for that with SHOULD), because V8 has no function that tells the types. What happens then:

| An export | When it shows | How |
|---|---|---|
| is missing | at instantiation | The lookup by name finds nothing, and the instantiation fails. |
| has `i64` where another type is expected, or the reverse | at the first call | V8 can't convert the argument, and the call fails. The raw export function reports a fault. |
| has a result of another kind: none, a number, or an `i64` | at the first call | The raw export function looks at the result before it reads it, and reports a fault. |
| has `i32` where `f32` or `f64` is expected, or the reverse | never | V8 converts the value. |
| has another number of parameters | never | V8 drops arguments that are too many, and passes 0 for missing ones. |

| An import | When it shows | How |
|---|---|---|
| any difference | not at instantiation | V8 accepts the module, and calls the slow function of the import, which gets the values that V8 converted. |
| has `i64` where another type is expected, or the reverse | at the first call | The conversion in the slow function throws, the guest's call ends as a trap, and the raw export function reports a fault. |
| any other difference | never | The slow function gets numbers either way. |

# Part III. Instantiation in Cobalt *(informative)*

This part describes how a guest module is instantiated in Cobalt, where the engine is V8 inside Blink: the function that a page calls, what that function does, and how long the instance lives. Appendix D has the code: `CobaltWebAssembly`, and `CobaltWasmContext`, which owns the env of a context. Both are built on `V8WasmEnv` (chapter 12).

## 14. The `CobaltWebAssembly` API

Script instantiates a guest module with `CobaltWebAssembly.instantiate()`. The API is in dedicated workers only, in secure contexts. A window does not have it (chapter 16):

```webidl
// Instantiates a guest module of the Cobalt Wasm IDL. A guest runs in a
// dedicated worker: a window does not have this.
[
    Exposed=DedicatedWorker,
    SecureContext
] namespace CobaltWebAssembly {
    // The version of the Cobalt Wasm ABI: {major, minor}.
    [CallWith=ScriptState] readonly attribute object abiVersion;

    // Like WebAssembly.instantiate(source, importObject), with the same
    // results. It also binds every import of a "cobalt_" namespace.
    // `importObject` has the other imports of the module: it must not have a
    // property whose name starts with "cobalt_". A thread has one instance
    // in its life: on a thread that has had one, this rejects with an
    // InvalidStateError.
    [CallWith=ScriptState, RaisesException] Promise<any> instantiate(
        any source, optional object importObject);
};
```

| Member | What it is |
|---|---|
| `abiVersion` | an object with the members `major` and `minor`: the ABI version that `runtime` declares (R4.21). How a page uses it is not defined yet (chapter 9 of the specification). |
| `instantiate(source, importObject)` | instantiates a guest module. `source` and the result are those of `WebAssembly.instantiate()`: the bytes of a module give an object with `module` and `instance`, and a `WebAssembly.Module` gives the instance. `importObject` has the imports of the module that are not in a `cobalt_` namespace. It must not have a property whose name starts with `cobalt_`. |

Cobalt keeps the rules of this document for the imports of the `cobalt_` namespaces, which it binds. The imports that the page gives with `importObject` are the page's own: Cobalt passes them to V8 as they are, and the page is responsible for what they do.

> [!WARNING]
> A function that the page gives as an import runs in the middle of the guest's code, and that can be inside a call from Cobalt to the guest. It should not call an export of the guest: the guest would be entered again while it runs, which the guest binding does not expect. Cobalt does not prevent it.

## 15. What `instantiate()` does

1. It copies the imports of the page from `importObject` into a new import object. It rejects the promise with a `TypeError` if one of them has a name that starts with `cobalt_`.
2. It creates the env, with `V8WasmEnv::Create` (E7.1, step 1). The `CobaltWasmContext` of the context owns it. It rejects the promise with an `InvalidStateError` if the thread has an env, or has had one, also one whose instantiation is in progress or has failed (chapter 16).
3. It adds the import binding to the import object, with `AddImports`: one object for each `cobalt_` namespace, with a function for each row of `GetV8Imports()` (chapter 9).
4. It calls `WebAssembly.instantiate(source, imports)` of V8, which compiles and instantiates the module (E7.1, step 2). A start function runs here. If it calls an import of a `cobalt_` namespace, the instantiation fails in the next step (E7.4).
5. When V8 is done, it attaches the instance, with `Attach`: the env takes the memory, and the function of each name of `kV8ExportNames`, from the exports of the instance, starts to watch the instance, and marks it ready (E7.1, steps 3 and 4). If an export is missing, it rejects the promise with a `WebAssembly.LinkError`.
6. It resolves the promise with what V8 gave. Script gets the instance only now, so script can't call the guest before step 5.

If the instantiation fails, the env is destroyed, and the promise is rejected. If the env was created by then, the thread has had its instance.

Cobalt trusts the script of the page, as it trusts the guest. `instantiate()` calls `WebAssembly.instantiate` of the context, and reads the `exports` of the instance, and script can replace both. The host stays safe either way: it checks every address that the guest passes (R12.9), and the kind of every result (E6.2).

## 16. One instance for each thread

A guest runs in a dedicated worker. A window does not have `CobaltWebAssembly`, for two reasons. Guest code would block the page while it runs. And a thread has one instance in its life (chapter 12): the main thread lives as long as the app, so it could never get a new instance, not after a reload, a navigation, or a fault.

The thread of a worker ends with the worker. A page that needs a new instance, after a fault or after an instantiation that failed, ends the worker and starts another.

So an import finds its env through the thread: `V8WasmEnv::FromOptions` and `V8WasmEnv::FromV8Info` take the env of the thread, which a thread-local pointer names. The thread never gets a second env, so a function of an import that has outlived its instance never reaches another instance: its import does nothing.

## 17. How long an instance lives

Script decides how long an instance lives. It lives for as long as script can reach the `instance` object, its `exports` object, or one of its exported functions. The memory of the instance alone does not keep it. The env does not keep the instance alive (chapter 12). The env itself belongs to the context: `CobaltWasmContext` owns it.

The env stops in these cases:

| When | What happens |
|---|---|
| V8 has collected the instance | Script no longer holds it. The env is marked dead at once. It is destroyed when the worker ends. |
| The worker ends: the page ends it or goes away, or the worker closes itself | The context of the worker is destroyed. Script can't run in it any more, so the guest can't either. The env is destroyed at once, even if V8 has not collected the instance. |
| The instantiation fails | See chapter 15. |

When the env stops, every `WasmEnvPtr` to it is null, as for a dead instance (R16.6). The thread gets no new instance (chapter 16).

> [!WARNING]
> Script has to keep `instance` reachable for as long as the guest is to run, for example in a global variable. Cobalt calls the exports and the callbacks of the guest without script. If script drops `instance`, V8 can collect the instance at any time, and these calls then stop, with no error.

A fault does not end the life of an instance. The instance is dead (chapter 15 of the specification), and its env stays until the worker ends. For a new instance the page starts over, with a new worker.

## 18. An example

The guest runs in a dedicated worker (chapter 16). The script of the worker:

```js
// guest_worker.js
// The worker keeps the instance reachable: see the warning of chapter 17.
let guest = null;

async function startGuest(url) {
  const response = await fetch(url);
  const bytes = await response.arrayBuffer();

  // Cobalt binds the imports of the cobalt_ namespaces. The worker gives the
  // other imports of the module, if it has any.
  const result = await CobaltWebAssembly.instantiate(bytes, {
    page: {log_number: (value) => console.log(value)},
  });
  guest = result.instance;
}

startGuest('app.wasm').then(
    () => self.postMessage({started: true}),
    (error) => self.postMessage({started: false, reason: String(error)}));
```

The script of the page:

```js
function startGuestWorker() {
  const worker = new Worker('guest_worker.js');
  worker.onmessage = (event) => {
    if (!event.data.started) {
      // The module is not valid, or it does not export what the IDL files
      // declare. This worker can't have another instance: for a new try,
      // the page ends it and starts a new worker.
      console.error(event.data.reason);
      worker.terminate();
    }
  };
  return worker;
}

let guestWorker = startGuestWorker();
```

From then on Cobalt calls the exports that the IDL files declare, and the callbacks that the guest passes. How the guest starts to run is not defined yet.

# Appendix A. Example files *(informative)*

## A.1 `binding_description.json`, for `runtime`, `player` and `demo`

Written by hand here, as the IDL generator would write it. Each function is on one line.

```json
{
  "version": 1,
  "interfaces": [
    {
      "name": "runtime",
      "namespace": "cobalt_runtime",
      "raw_header": "cobalt/wasm/host/gen/runtime_raw.h",
      "imports": [
        {"name": "take", "raw_function": "cobalt_runtime_take", "params": ["i32", "i32"], "results": ["i32"], "raw_params": ["dst", "size"]}
      ],
      "exports": [
        {"name": "cobalt_runtime_run_i", "raw_function": "cobalt_runtime_run_i", "params": ["i32"], "results": ["i32"], "raw_params": ["id"]},
        {"name": "cobalt_runtime_run_vi", "raw_function": "cobalt_runtime_run_vi", "params": ["i32", "i32"], "results": [], "raw_params": ["id", "a0"]}
      ]
    },
    {
      "name": "player",
      "namespace": "cobalt_player",
      "raw_header": "cobalt/wasm/host/gen/player_raw.h",
      "imports": [
        {"name": "create", "raw_function": "cobalt_player_create", "params": ["i32", "i32", "i32"], "results": ["i32"], "raw_params": ["surface_token", "surface_token_len", "on_error"]},
        {"name": "destroy", "raw_function": "cobalt_player_destroy", "params": ["i32"], "results": [], "raw_params": ["player"]},
        {"name": "write_sample", "raw_function": "cobalt_player_write_sample", "params": ["i32", "i32"], "results": ["i32"], "raw_params": ["player", "sample"]},
        {"name": "get_info", "raw_function": "cobalt_player_get_info", "params": ["i32", "i32"], "results": ["i32"], "raw_params": ["player", "info"]},
        {"name": "get_video_size", "raw_function": "cobalt_player_get_video_size", "params": ["i32", "i32"], "results": ["i32"], "raw_params": ["player", "video_size"]},
        {"name": "get_state", "raw_function": "cobalt_player_get_state", "params": ["i32"], "results": ["i32"], "raw_params": ["player"]}
      ],
      "exports": [
        {"name": "cobalt_player_on_suspend", "raw_function": "cobalt_player_on_suspend", "params": ["i32"], "results": [], "raw_params": ["will_resume"]}
      ]
    },
    {
      "name": "demo",
      "namespace": "cobalt_demo",
      "raw_header": "cobalt/wasm/host/gen/demo_raw.h",
      "imports": [
        {"name": "get_name", "raw_function": "cobalt_demo_get_name", "params": ["i32", "i32", "i32"], "results": ["i32"], "raw_params": ["item", "name", "name_count"]},
        {"name": "set_tags", "raw_function": "cobalt_demo_set_tags", "params": ["i32", "i32"], "results": [], "raw_params": ["tags", "tags_count"]},
        {"name": "set_playlist", "raw_function": "cobalt_demo_set_playlist", "params": ["i32"], "results": [], "raw_params": ["playlist"]},
        {"name": "set_library", "raw_function": "cobalt_demo_set_library", "params": ["i32"], "results": [], "raw_params": ["library"]},
        {"name": "watch", "raw_function": "cobalt_demo_watch", "params": ["i32", "i32"], "results": [], "raw_params": ["on_ready", "on_stats"]}
      ],
      "exports": [
        {"name": "cobalt_demo_on_deep_link", "raw_function": "cobalt_demo_on_deep_link", "params": ["i32"], "results": ["i32"], "raw_params": ["payload_size"]},
        {"name": "cobalt_demo_on_tags", "raw_function": "cobalt_demo_on_tags", "params": ["i32"], "results": [], "raw_params": ["payload_size"]},
        {"name": "cobalt_demo_on_message", "raw_function": "cobalt_demo_on_message", "params": ["i32"], "results": ["i32"], "raw_params": ["payload_size"]},
        {"name": "cobalt_demo_on_sample", "raw_function": "cobalt_demo_on_sample", "params": ["i32"], "results": [], "raw_params": ["payload_size"]},
        {"name": "cobalt_demo_on_library", "raw_function": "cobalt_demo_on_library", "params": ["i32"], "results": [], "raw_params": ["payload_size"]}
      ]
    }
  ]
}
```

## A.2 `v8_binding_table.h`, which the engine generator for V8 writes from it

```cpp
// Generated by the engine generator for V8 from the binding description. Do
// not edit.

// The binding table for V8: the imports and the exports of the IDL files,
// as the engine layer for V8 needs them to instantiate a guest module.

#ifndef COBALT_WASM_V8_GEN_V8_BINDING_TABLE_H_
#define COBALT_WASM_V8_GEN_V8_BINDING_TABLE_H_

#include <stddef.h>

#include <array>

#include "base/containers/span.h"
#include "v8/include/v8-fast-api-calls.h"
#include "v8/include/v8-function-callback.h"

namespace cobalt::wasm {

// One import, bound for V8. `slow` and `fast` are its two binding functions.
// V8 calls `fast` straight from the guest's code. In every other case it
// calls `slow`: for example when a script calls the import.
struct V8Import {
  const char* wasm_namespace;
  const char* name;
  v8::FunctionCallback slow;
  v8::CFunction fast;
};

// Every import of the IDL files, bound. v8_import_binding.cc defines it.
base::span<const V8Import> GetV8Imports();

// The exports, by index: each enumerator has the Wasm name of its export.
// The engine layer keeps what it has looked up for an export at the index
// of the export.
enum class V8Export : size_t {
  cobalt_runtime_run_i,
  cobalt_runtime_run_vi,
  cobalt_player_on_suspend,
  cobalt_demo_on_deep_link,
  cobalt_demo_on_tags,
  cobalt_demo_on_message,
  cobalt_demo_on_sample,
  cobalt_demo_on_library,
};

// The Wasm name of each export, at the index of the export.
inline constexpr auto kV8ExportNames = std::to_array<const char*>({
    "cobalt_runtime_run_i",
    "cobalt_runtime_run_vi",
    "cobalt_player_on_suspend",
    "cobalt_demo_on_deep_link",
    "cobalt_demo_on_tags",
    "cobalt_demo_on_message",
    "cobalt_demo_on_sample",
    "cobalt_demo_on_library",
});

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_V8_GEN_V8_BINDING_TABLE_H_
```

# Appendix B. The engine layer for V8 *(informative)*

Hand-written (chapters 9 to 12). The embedder owns the env, and whoever holds the instance decides how long the instance lives.

## B.1 `cobalt/wasm/v8/v8_wasm_env.h`

```cpp
#ifndef COBALT_WASM_V8_V8_WASM_ENV_H_
#define COBALT_WASM_V8_V8_WASM_ENV_H_

#include <stdint.h>

#include <array>
#include <memory>
#include <string>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/single_thread_task_runner.h"
#include "cobalt/wasm/host/core/wasm_env.h"
#include "cobalt/wasm/v8/gen/v8_binding_table.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-fast-api-calls.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-wasm.h"
#include "v8/include/v8-weak-callback-info.h"

// The engine layer for V8. It is written by hand. The generated binding for
// V8 (v8_import_binding.cc, v8_export_binding.cc) is built on it. The one
// generated file that it includes is the binding table, v8_binding_table.h:
// the imports and the exports of the IDL files.

namespace cobalt::wasm {

// The env of an instance in V8. A thread has one instance in its life.
//
// The env does not keep the instance alive. Whoever holds the
// WebAssembly.Instance object, or a thing that belongs to it, such as one of
// its exported functions, does: in a page, that is script. When V8 has
// collected the instance, the instance is dead, as after a fault.
class V8WasmEnv final : public WasmEnv {
 public:
  // The steps of an instantiation, for an embedder that has V8 instantiate
  // the module itself, as Blink does. They run on the thread of the
  // instance, with `context` entered.
  //
  // 1. Creates the env of the instance that is about to be made in
  // `context`, on the current thread, which becomes the thread of the
  // instance. `task_runner` runs tasks on that thread. Returns null if the
  // thread has an env, or has had one.
  static std::unique_ptr<V8WasmEnv> Create(
      v8::Local<v8::Context> context,
      scoped_refptr<base::SingleThreadTaskRunner> task_runner);

  // 2. Adds the import binding to `import_object`: one object for each
  // `cobalt_` namespace, with a function for each import. The embedder then
  // has V8 instantiate the module with `import_object`. Returns false if V8
  // has thrown.
  [[nodiscard]] bool AddImports(v8::Local<v8::Object> import_object);

  // 3. Takes the memory and the function of every export from `instance`,
  // the WebAssembly.Instance that V8 has made, starts to watch it, and marks
  // the instance ready. Returns false, with the reason in `*error`, if the
  // guest module has called an import while it was instantiated, or if it
  // does not export its memory and every export of the IDL files (R14.6).
  // The embedder then destroys the env.
  [[nodiscard]] bool Attach(v8::Local<v8::Object> instance, std::string* error);

  ~V8WasmEnv() override;

  // WasmEnv:
  base::span<uint8_t> GetMemory(uint32_t address, uint32_t size) override;

  // For the import binding: the env of the instance whose import is called,
  // or null if the import must not run (R15.5): the instance is dead or gone.
  // An import that the guest calls before the instance is instantiated in
  // full is a fault, and does not run either. FromOptions() is for the fast
  // function of an import, and FromV8Info() for the slow one.
  //
  // Both give the env of the thread. In this version they do not use what V8
  // passes to the function: an import's function can outlive its env, but
  // the thread never gets another one, so the function can only meet its
  // own. If a thread can get a second env one day, the function has to carry
  // the id of its env as its data, and these two read it.
  static V8WasmEnv* FromOptions(const v8::FastApiCallbackOptions& options);
  static V8WasmEnv* FromV8Info(const v8::FunctionCallbackInfo<v8::Value>& info);

  // For the export binding: one call of one export. A raw export function
  // makes one, converts its arguments, and calls one of the Run functions.
  class ExportCall {
   public:
    // `env` is a V8WasmEnv, and is not dead (R16.27).
    ExportCall(WasmEnv& env, V8Export index);
    ExportCall(const ExportCall&) = delete;
    ExportCall& operator=(const ExportCall&) = delete;
    ~ExportCall();

    v8::Isolate* isolate() const { return isolate_; }

    // Calls the export with `args`. Run() is for an export with no result,
    // and the others give the result of the Wasm type in their name. They
    // give the zero value (R15.3) if the instance is dead or gone after the
    // call:
    //   - the guest has trapped, which is reported as a fault here;
    //   - a call that the guest made was a fault;
    //   - the env was destroyed during the call;
    //   - the result is not of the Wasm type that the IDL files give the
    //     export, which is reported as a fault here too.
    void Run(base::span<v8::Local<v8::Value>> args);
    uint32_t RunI32(base::span<v8::Local<v8::Value>> args);
    uint64_t RunI64(base::span<v8::Local<v8::Value>> args);
    float RunF32(base::span<v8::Local<v8::Value>> args);
    double RunF64(base::span<v8::Local<v8::Value>> args);

   private:
    // Makes the call. Returns nothing if the instance is dead or gone after
    // it.
    v8::MaybeLocal<v8::Value> Call(base::span<v8::Local<v8::Value>> args);

    // The export has returned a value of another type than the IDL files
    // give it: a fault.
    void WrongResult();

    // The env of the call. Null once the instance is dead or gone: after
    // the guest has run, the env is used only if this is not null.
    const WasmEnvPtr env_;
    v8::Isolate* const isolate_;
    v8::HandleScope handle_scope_;
    v8::Local<v8::Context> context_;
    v8::Context::Scope context_scope_;
    // The function of the export. From the start of the call to its end it
    // keeps the function alive, and with it the instance.
    v8::Local<v8::Function> function_;
  };

  // What ended the instance, if a trap or a result of the wrong type did.
  // It is empty after another fault, and when V8 has collected the instance.
  const std::string& trap_message() const { return trap_message_; }

 private:
 private:
  V8WasmEnv(v8::Local<v8::Context> context,
            scoped_refptr<base::SingleThreadTaskRunner> task_runner);

  // What FromOptions() and FromV8Info() share.
  static V8WasmEnv* ForImport();

  // Takes the memory and the functions of the exports from `exports`, the
  // exports object of the instance.
  bool AttachExports(v8::Local<v8::Object> exports, std::string* error);

  // V8 has collected the instance.
  static void OnInstanceCollected(const v8::WeakCallbackInfo<V8WasmEnv>& info);

  v8::Isolate* const isolate_;
  v8::Global<v8::Context> context_;
  // Whether the instance is instantiated in full. Until then its imports do
  // not run.
  bool is_ready_ = false;

  // The WebAssembly.Instance, once it is attached. The handle is weak: it
  // does not keep the instance alive, and V8 calls OnInstanceCollected()
  // when it has collected the instance.
  v8::Global<v8::Object> instance_;

  // The guest's memory. Empty until the exports are attached. A memory does
  // not keep its instance alive.
  v8::Global<v8::WasmMemoryObject> memory_object_;
  // For a memory that can't grow: where it is. Such a memory never moves,
  // and `memory_store_` keeps its bytes alive. Both are empty for a memory
  // that can grow: GetMemory() then asks V8 each time.
  std::shared_ptr<v8::BackingStore> memory_store_;
  base::span<uint8_t> memory_;

  // The function of each export, by index. The handles are weak: a function
  // keeps its instance alive. V8 collects the functions with the instance,
  // and not before.
  std::array<v8::Global<v8::Function>, kV8ExportNames.size()> exports_;

  std::string trap_message_;
};

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_V8_V8_WASM_ENV_H_
```

## B.2 `cobalt/wasm/v8/v8_wasm_env.cc`

```cpp
#include "cobalt/wasm/v8/v8_wasm_env.h"

#include <string_view>
#include <tuple>
#include <utility>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "cobalt/wasm/v8/v8_wasm_values.h"
#include "v8/include/v8-array-buffer.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-template.h"
#include "v8/include/v8-value.h"
#include "v8/include/v8-wasm.h"
#include "v8/include/v8-weak-callback-info.h"

namespace cobalt::wasm {

namespace {

// The env of this thread, while it exists. The env sets the pointer when it
// is created, and clears it when it is destroyed.
constinit thread_local V8WasmEnv* current_env = nullptr;
// Whether this thread has had an env. A thread has one instance in its life.
// So an import's function, which can outlive its env, never meets the env
// of another instance. If a thread may get a second env one day, the
// function has to carry the id of its env (FromOptions, FromV8Info).
constinit thread_local bool thread_had_env = false;

v8::Local<v8::String> ToV8String(v8::Isolate* isolate, const char* text) {
  return v8::String::NewFromUtf8(isolate, text).ToLocalChecked();
}

// The text of the exception that `try_catch` has caught. It is the text of
// the message that V8 made when the exception was thrown: reading it runs no
// script. Turning the exception itself into text would.
std::string ExceptionText(v8::Isolate* isolate, const v8::TryCatch& try_catch) {
  v8::Local<v8::Message> message = try_catch.Message();
  if (message.IsEmpty()) {
    return "unknown error";
  }
  v8::String::Utf8Value text(isolate, message->Get());
  return *text ? std::string(*text, text.length()) : "unknown error";
}

}  // namespace

// static
std::unique_ptr<V8WasmEnv> V8WasmEnv::Create(
    v8::Local<v8::Context> context,
    scoped_refptr<base::SingleThreadTaskRunner> task_runner) {
  if (thread_had_env) {
    return nullptr;
  }
  return std::unique_ptr<V8WasmEnv>(
      new V8WasmEnv(context, std::move(task_runner)));
}

bool V8WasmEnv::AddImports(v8::Local<v8::Object> import_object) {
  v8::Local<v8::Context> context = context_.Get(isolate_);
  std::string_view current_namespace;
  v8::Local<v8::Object> namespace_object;
  for (const V8Import& import : GetV8Imports()) {
    if (namespace_object.IsEmpty() ||
        current_namespace != import.wasm_namespace) {
      // A new object for the namespace: the imports of one namespace are in
      // a row in the table. It has no prototype: a lookup finds only what
      // is put here.
      current_namespace = import.wasm_namespace;
      namespace_object =
          v8::Object::New(isolate_, v8::Null(isolate_), nullptr, nullptr, 0);
      if (import_object
              ->CreateDataProperty(
                  context, ToV8String(isolate_, import.wasm_namespace),
                  namespace_object)
              .IsNothing()) {
        return false;
      }
    }
    // The function has no signature and accepts any receiver: only then
    // does V8 call `fast` straight from the guest's code. It has no data: it
    // finds its env through the thread.
    v8::Local<v8::FunctionTemplate> function_template =
        v8::FunctionTemplate::New(
            isolate_, import.slow, v8::Local<v8::Value>(),
            v8::Local<v8::Signature>(),
            static_cast<int>(import.fast.ArgumentCount()) - 1,
            v8::ConstructorBehavior::kThrow,
            v8::SideEffectType::kHasSideEffect, &import.fast);
    function_template->SetAcceptAnyReceiver(true);
    v8::Local<v8::Function> function;
    if (!function_template->GetFunction(context).ToLocal(&function) ||
        namespace_object
            ->CreateDataProperty(context, ToV8String(isolate_, import.name),
                                 function)
            .IsNothing()) {
      return false;
    }
  }
  return true;
}

bool V8WasmEnv::Attach(v8::Local<v8::Object> instance, std::string* error) {
  if (!GetWeakPtr()) {
    // An import that ran too early has reported a fault (ForImport).
    *error = "the guest module called an import while it was instantiated";
    return false;
  }
  v8::TryCatch try_catch(isolate_);
  v8::Local<v8::Value> exports;
  if (!instance->Get(context_.Get(isolate_), ToV8String(isolate_, "exports"))
           .ToLocal(&exports) ||
      !exports->IsObject()) {
    *error = "the instance has no exports";
    return false;
  }
  if (!AttachExports(exports.As<v8::Object>(), error)) {
    return false;
  }
  instance_.Reset(isolate_, instance);
  instance_.SetWeak(this, &V8WasmEnv::OnInstanceCollected,
                    v8::WeakCallbackType::kParameter);
  // From now on the imports run, and the host can call the exports.
  is_ready_ = true;
  return true;
}

// static
void V8WasmEnv::OnInstanceCollected(
    const v8::WeakCallbackInfo<V8WasmEnv>& info) {
  // This runs inside a garbage collection of V8, so it must not call into
  // V8, except to reset the handle. Fault() is support code, and does not.
  V8WasmEnv* env = info.GetParameter();
  env->instance_.Reset();
  // No guest code can run any more. The instance is dead, as after a fault:
  // the support code has this one way to say so. The handles to the export
  // functions are empty now, and nothing uses them on a dead instance.
  env->Fault();
}

V8WasmEnv::V8WasmEnv(v8::Local<v8::Context> context,
                     scoped_refptr<base::SingleThreadTaskRunner> task_runner)
    : WasmEnv(std::move(task_runner)),
      isolate_(v8::Isolate::GetCurrent()),
      context_(isolate_, context) {
  DCHECK(!thread_had_env);
  thread_had_env = true;
  current_env = this;
}

V8WasmEnv::~V8WasmEnv() {
  // From now on, an import's function of this instance finds no env.
  DCHECK(current_env == this);
  current_env = nullptr;
}

bool V8WasmEnv::AttachExports(v8::Local<v8::Object> exports,
                              std::string* error) {
  v8::Local<v8::Context> context = context_.Get(isolate_);
  // Instantiation fails if the memory or an export of the IDL files is
  // missing (R14.6). The Wasm types of the exports are not checked here.
  v8::Local<v8::Value> memory;
  if (!exports->Get(context, ToV8String(isolate_, "memory")).ToLocal(&memory) ||
      !memory->IsWasmMemoryObject()) {
    *error = "the instance does not export its memory";
    return false;
  }
  v8::Local<v8::WasmMemoryObject> memory_object =
      memory.As<v8::WasmMemoryObject>();
  memory_object_.Reset(isolate_, memory_object);
  if (memory_object->IsAtMaximum()) {
    // The memory can't grow, so it never moves: its place is good for the
    // life of the env. `memory_store_` keeps the bytes alive.
    memory_store_ = memory_object->Buffer()->GetBackingStore();
    // SAFETY: the backing store holds ByteLength() bytes at Data().
    memory_ = UNSAFE_BUFFERS(base::span<uint8_t>(
        static_cast<uint8_t*>(memory_store_->Data()),
        memory_store_->ByteLength()));
  }
  for (size_t i = 0; i < kV8ExportNames.size(); ++i) {
    v8::Local<v8::Value> function;
    if (!exports->Get(context, ToV8String(isolate_, kV8ExportNames[i]))
             .ToLocal(&function) ||
        !function->IsFunction()) {
      *error =
          std::string("the instance does not export ") + kV8ExportNames[i];
      return false;
    }
    exports_[i].Reset(isolate_, function.As<v8::Function>());
    // Weak: a function keeps its instance alive, and the env must not.
    exports_[i].SetWeak();
  }
  return true;
}

base::span<uint8_t> V8WasmEnv::GetMemory(uint32_t address, uint32_t size) {
  // A memory that can't grow: where it is was kept.
  base::span<uint8_t> memory = memory_;
  if (!memory_store_) {
    if (memory_object_.IsEmpty()) {
      return {};
    }
    // The memory can grow, and move, whenever guest code runs: V8 tells
    // where it is now. This creates handles. It allocates nothing in V8's
    // heap and runs no script, so a fast function may do it.
    v8::HandleScope handle_scope(isolate_);
    v8::Local<v8::ArrayBuffer> buffer = memory_object_.Get(isolate_)->Buffer();
    // SAFETY: the buffer holds ByteLength() bytes at Data(). They stay there
    // until guest code runs again.
    memory = UNSAFE_BUFFERS(base::span<uint8_t>(
        static_cast<uint8_t*>(buffer->Data()), buffer->ByteLength()));
  }
  if (uint64_t{address} + size > memory.size()) {
    return {};
  }
  return memory.subspan(address, size);
}

// static
V8WasmEnv* V8WasmEnv::FromOptions(const v8::FastApiCallbackOptions&) {
  return ForImport();
}

// static
V8WasmEnv* V8WasmEnv::FromV8Info(const v8::FunctionCallbackInfo<v8::Value>&) {
  return ForImport();
}

// static
V8WasmEnv* V8WasmEnv::ForImport() {
  V8WasmEnv* env = current_env;
  if (!env || !env->GetWeakPtr()) {
    return nullptr;  // The env is gone, or the instance is dead.
  }
  if (!env->is_ready_) {
    // The start function of the module calls an import.
    env->Fault();
    return nullptr;
  }
  return env;
}

V8WasmEnv::ExportCall::ExportCall(WasmEnv& env, V8Export index)
    : env_(env.GetWeakPtr()),
      isolate_(static_cast<V8WasmEnv&>(env).isolate_),
      handle_scope_(isolate_),
      context_(static_cast<V8WasmEnv&>(env).context_.Get(isolate_)),
      context_scope_(context_),
      function_(static_cast<V8WasmEnv&>(env)
                    .exports_[static_cast<size_t>(index)]
                    .Get(isolate_)) {
  DCHECK(env_);
  // The function is there as long as the instance is not dead.
  DCHECK(!function_.IsEmpty());
}

V8WasmEnv::ExportCall::~ExportCall() = default;

v8::MaybeLocal<v8::Value> V8WasmEnv::ExportCall::Call(
    base::span<v8::Local<v8::Value>> args) {
  // The binding runs no script in this function, and lets no microtask of a
  // script run: only the guest's code runs, and the imports that it calls.
  v8::MicrotasksScope no_microtasks(context_,
                                    v8::MicrotasksScope::kDoNotRunMicrotasks);
  v8::TryCatch try_catch(isolate_);
  v8::MaybeLocal<v8::Value> result =
      function_->Call(context_, v8::Undefined(isolate_),
                      static_cast<int>(args.size()), args.data());
  if (!env_) {
    // The instance is dead or gone: a call that the guest made was a fault,
    // or the env was destroyed.
    return {};
  }
  if (try_catch.HasCaught()) {
    // The guest trapped, or V8 could not convert an argument to the type
    // that the guest module has for it. Either is a fault.
    V8WasmEnv& env = static_cast<V8WasmEnv&>(*env_);
    env.trap_message_ = ExceptionText(isolate_, try_catch);
    env.Fault();
    return {};
  }
  return result;
}

void V8WasmEnv::ExportCall::WrongResult() {
  V8WasmEnv& env = static_cast<V8WasmEnv&>(*env_);
  env.trap_message_ =
      "an export returned a value of another type than the IDL files give it";
  env.Fault();
}

void V8WasmEnv::ExportCall::Run(base::span<v8::Local<v8::Value>> args) {
  std::ignore = Call(args);
}

uint32_t V8WasmEnv::ExportCall::RunI32(base::span<v8::Local<v8::Value>> args) {
  v8::Local<v8::Value> value;
  uint32_t result = 0;
  if (Call(args).ToLocal(&value) && !ResultFromV8(value, &result)) {
    WrongResult();
  }
  return result;
}

uint64_t V8WasmEnv::ExportCall::RunI64(base::span<v8::Local<v8::Value>> args) {
  v8::Local<v8::Value> value;
  uint64_t result = 0;
  if (Call(args).ToLocal(&value) && !ResultFromV8(value, &result)) {
    WrongResult();
  }
  return result;
}

float V8WasmEnv::ExportCall::RunF32(base::span<v8::Local<v8::Value>> args) {
  v8::Local<v8::Value> value;
  float result = 0;
  if (Call(args).ToLocal(&value) && !ResultFromV8(value, &result)) {
    WrongResult();
  }
  return result;
}

double V8WasmEnv::ExportCall::RunF64(base::span<v8::Local<v8::Value>> args) {
  v8::Local<v8::Value> value;
  double result = 0;
  if (Call(args).ToLocal(&value) && !ResultFromV8(value, &result)) {
    WrongResult();
  }
  return result;
}

}  // namespace cobalt::wasm
```

## B.3 `cobalt/wasm/v8/v8_wasm_values.h`

```cpp
#ifndef COBALT_WASM_V8_V8_WASM_VALUES_H_
#define COBALT_WASM_V8_V8_WASM_VALUES_H_

#include <stdint.h>

#include "v8/include/v8-context.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-value.h"

// How a Wasm value crosses between a raw function (R16.27) and V8, where V8
// handles it as a JavaScript value: an i32 as a Number, an i64 as a BigInt,
// an f32 and an f64 as a Number. Hand-written, for the generated binding.

namespace cobalt::wasm {

// An argument of an import, in the slow function. Returns false if the
// conversion throws: only for a value that does not come from Wasm.
inline bool ArgFromV8(v8::Local<v8::Context> context,
                      v8::Local<v8::Value> value,
                      uint32_t* out) {
  return value->Uint32Value(context).To(out);
}

inline bool ArgFromV8(v8::Local<v8::Context> context,
                      v8::Local<v8::Value> value,
                      uint64_t* out) {
  v8::Local<v8::BigInt> big_int;
  if (!value->ToBigInt(context).ToLocal(&big_int)) {
    return false;
  }
  *out = big_int->Uint64Value();
  return true;
}

inline bool ArgFromV8(v8::Local<v8::Context> context,
                      v8::Local<v8::Value> value,
                      float* out) {
  double number;
  if (!value->NumberValue(context).To(&number)) {
    return false;
  }
  *out = static_cast<float>(number);
  return true;
}

inline bool ArgFromV8(v8::Local<v8::Context> context,
                      v8::Local<v8::Value> value,
                      double* out) {
  return value->NumberValue(context).To(out);
}

// An argument of an export.
inline v8::Local<v8::Value> ArgToV8(v8::Isolate* isolate, uint32_t value) {
  return v8::Integer::NewFromUnsigned(isolate, value);
}

inline v8::Local<v8::Value> ArgToV8(v8::Isolate* isolate, uint64_t value) {
  return v8::BigInt::NewFromUnsigned(isolate, value);
}

inline v8::Local<v8::Value> ArgToV8(v8::Isolate* isolate, float value) {
  return v8::Number::New(isolate, value);
}

inline v8::Local<v8::Value> ArgToV8(v8::Isolate* isolate, double value) {
  return v8::Number::New(isolate, value);
}

// The result of an import, in the slow function.
inline void SetResult(const v8::FunctionCallbackInfo<v8::Value>& info,
                      uint32_t value) {
  info.GetReturnValue().Set(value);
}

inline void SetResult(const v8::FunctionCallbackInfo<v8::Value>& info,
                      uint64_t value) {
  info.GetReturnValue().Set(
      v8::BigInt::NewFromUnsigned(info.GetIsolate(), value));
}

inline void SetResult(const v8::FunctionCallbackInfo<v8::Value>& info,
                      float value) {
  info.GetReturnValue().Set(static_cast<double>(value));
}

inline void SetResult(const v8::FunctionCallbackInfo<v8::Value>& info,
                      double value) {
  info.GetReturnValue().Set(value);
}

// The result of an export. Returns false, and leaves `*out` as it is, if the
// value is not of the kind that the Wasm type has in JavaScript: the guest
// module then has another type for the export than the IDL files give it
// (R14.4), which nothing has checked before (R14.6).
inline bool ResultFromV8(v8::Local<v8::Value> value, uint32_t* out) {
  if (!value->IsInt32()) {
    return false;
  }
  *out = static_cast<uint32_t>(value.As<v8::Int32>()->Value());
  return true;
}

inline bool ResultFromV8(v8::Local<v8::Value> value, uint64_t* out) {
  if (!value->IsBigInt()) {
    return false;
  }
  *out = value.As<v8::BigInt>()->Uint64Value();
  return true;
}

inline bool ResultFromV8(v8::Local<v8::Value> value, float* out) {
  if (!value->IsNumber()) {
    return false;
  }
  *out = static_cast<float>(value.As<v8::Number>()->Value());
  return true;
}

inline bool ResultFromV8(v8::Local<v8::Value> value, double* out) {
  if (!value->IsNumber()) {
    return false;
  }
  *out = value.As<v8::Number>()->Value();
  return true;
}

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_V8_V8_WASM_VALUES_H_
```

# Appendix C. A patch for V8 *(informative)*

The engine layer for V8 asks V8 whether a memory is at its maximum, and so can't grow (chapter 12). The public interface of V8 has no function for that, so this patch adds one, `v8::WasmMemoryObject::IsAtMaximum()`. V8 knows the answer already: the patch only gives it out.

```diff
diff --git a/v8/include/v8-wasm.h b/v8/include/v8-wasm.h
index 3afaab9aa00..2b069dc1c22 100644
--- a/v8/include/v8-wasm.h
+++ b/v8/include/v8-wasm.h
@@ -76,6 +76,12 @@ class V8_EXPORT WasmMemoryObject : public Object {
    */
   Local<ArrayBuffer> Buffer();
 
+  /**
+   * Returns true if the memory can never grow: it has a declared maximum,
+   * and its size is that maximum. The memory then never moves either.
+   */
+  bool IsAtMaximum();
+
   V8_INLINE static WasmMemoryObject* Cast(Value* value) {
 #ifdef V8_ENABLE_CHECKS
     CheckCast(value);
diff --git a/v8/src/api/api.cc b/v8/src/api/api.cc
index 1298ed3d34f..d61602ae104 100644
--- a/v8/src/api/api.cc
+++ b/v8/src/api/api.cc
@@ -8809,6 +8809,19 @@ Local<ArrayBuffer> v8::WasmMemoryObject::Buffer() {
 #endif  // V8_ENABLE_WEBASSEMBLY
 }
 
+bool v8::WasmMemoryObject::IsAtMaximum() {
+#if V8_ENABLE_WEBASSEMBLY
+  auto obj = Utils::OpenDirectHandle(this);
+  if (!obj->has_maximum_pages()) {
+    return false;
+  }
+  return obj->array_buffer()->byte_length() ==
+         static_cast<size_t>(obj->maximum_pages()) * i::wasm::kWasmPageSize;
+#else
+  UNREACHABLE();
+#endif  // V8_ENABLE_WEBASSEMBLY
+}
+
 CompiledWasmModule WasmModuleObject::GetCompiledModule() {
 #if V8_ENABLE_WEBASSEMBLY
   auto obj = i::Cast<i::WasmModuleObject>(Utils::OpenDirectHandle(this));
```

# Appendix D. The engine layer in Blink *(informative)*

Hand-written. `CobaltWebAssembly` has the function that a page calls (chapters 14 and 15). `CobaltWasmContext` owns the env of a context (chapter 17). Both are built on `V8WasmEnv` (Appendix B). The IDL file `cobalt_web_assembly.idl` is in chapter 14.

## D.1 `third_party/blink/renderer/modules/cobalt/wasm/cobalt_web_assembly.h`

```cpp
#ifndef THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WEB_ASSEMBLY_H_
#define THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WEB_ASSEMBLY_H_

#include "third_party/blink/renderer/bindings/core/v8/idl_types.h"
#include "third_party/blink/renderer/bindings/core/v8/script_promise.h"
#include "third_party/blink/renderer/bindings/core/v8/script_value.h"
#include "third_party/blink/renderer/modules/modules_export.h"
#include "third_party/blink/renderer/platform/bindings/script_wrappable.h"

namespace blink {

class ExceptionState;
class ScriptState;

// The namespace CobaltWebAssembly of cobalt_web_assembly.idl.
class MODULES_EXPORT CobaltWebAssembly final : public ScriptWrappable {
  DEFINE_WRAPPERTYPEINFO();

 public:
  // {major, minor}: the constants ABI_VERSION_MAJOR and ABI_VERSION_MINOR of
  // the interface `runtime`.
  static ScriptObject abiVersion(ScriptState* script_state);

  static ScriptPromise<IDLAny> instantiate(ScriptState* script_state,
                                           const ScriptValue& source,
                                           ExceptionState& exception_state);
  static ScriptPromise<IDLAny> instantiate(ScriptState* script_state,
                                           const ScriptValue& source,
                                           const ScriptObject& import_object,
                                           ExceptionState& exception_state);

 private:
  CobaltWebAssembly() = default;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WEB_ASSEMBLY_H_
```

## D.2 `third_party/blink/renderer/modules/cobalt/wasm/cobalt_web_assembly.cc`

```cpp
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_web_assembly.h"

#include <string>
#include <string_view>

#include "cobalt/wasm/host/gen/runtime_host.h"
#include "cobalt/wasm/v8/v8_wasm_env.h"
#include "third_party/blink/renderer/bindings/core/v8/script_promise.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_context.h"
#include "third_party/blink/renderer/platform/bindings/exception_state.h"
#include "third_party/blink/renderer/platform/bindings/script_state.h"
#include "third_party/blink/renderer/platform/bindings/v8_binding.h"
#include "third_party/blink/renderer/platform/bindings/v8_throw_exception.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/heap/member.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h"
#include "third_party/blink/renderer/platform/wtf/vector.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"

namespace blink {

namespace {

// Import namespaces that start with this are reserved for the Cobalt Wasm
// IDL (R14.2).
constexpr std::string_view kReservedPrefix = "cobalt_";

// A new import object, with no prototype, that has the imports of the page:
// the enumerable properties of `import_object` with a string as their name,
// its own and inherited ones. Each is read once, here. Returns nothing, with
// an exception pending, if reading one throws, or if a name is reserved.
//
// The imports of the page are copied, so that the object that gets the
// functions of the Cobalt imports never reaches script: a getter of
// `import_object` runs with `import_object` as its receiver.
v8::MaybeLocal<v8::Object> CopyImportObject(
    v8::Local<v8::Context> context,
    v8::Local<v8::Object> import_object) {
  v8::Isolate* isolate = context->GetIsolate();
  Vector<v8::Local<v8::Name>> names;
  Vector<v8::Local<v8::Value>> values;
  if (!import_object.IsEmpty()) {
    v8::Local<v8::Array> property_names;
    if (!import_object
             ->GetPropertyNames(context,
                                v8::KeyCollectionMode::kIncludePrototypes,
                                static_cast<v8::PropertyFilter>(
                                    v8::ONLY_ENUMERABLE | v8::SKIP_SYMBOLS),
                                v8::IndexFilter::kIncludeIndices,
                                v8::KeyConversionMode::kConvertToString)
             .ToLocal(&property_names)) {
      return {};
    }
    for (uint32_t i = 0; i < property_names->Length(); ++i) {
      v8::Local<v8::Value> name;
      v8::Local<v8::Value> value;
      if (!property_names->Get(context, i).ToLocal(&name) ||
          !name->IsString()) {
        return {};
      }
      v8::String::Utf8Value utf8(isolate, name);
      if (*utf8 &&
          std::string_view(*utf8, utf8.length()).starts_with(kReservedPrefix)) {
        V8ThrowException::ThrowTypeError(
            isolate,
            "The import object has a property whose name starts with "
            "\"cobalt_\". These names are reserved for Cobalt.");
        return {};
      }
      if (!import_object->Get(context, name).ToLocal(&value)) {
        return {};
      }
      names.push_back(name.As<v8::Name>());
      values.push_back(value);
    }
  }
  return v8::Object::New(isolate, v8::Null(isolate), names.data(),
                         values.data(), names.size());
}

// Calls WebAssembly.instantiate(source, imports) of the context, and
// returns its promise. Returns nothing, with an exception pending, if the
// call throws. V8 has no C++ function that instantiates a module.
v8::MaybeLocal<v8::Promise> CallWebAssemblyInstantiate(
    v8::Local<v8::Context> context,
    v8::Local<v8::Value> source,
    v8::Local<v8::Object> imports) {
  v8::Isolate* isolate = context->GetIsolate();
  v8::Local<v8::Value> web_assembly;
  v8::Local<v8::Value> instantiate;
  if (!context->Global()
           ->Get(context, V8AtomicString(isolate, "WebAssembly"))
           .ToLocal(&web_assembly)) {
    return {};
  }
  if (!web_assembly->IsObject()) {
    V8ThrowException::ThrowTypeError(isolate, "WebAssembly is not available.");
    return {};
  }
  if (!web_assembly.As<v8::Object>()
           ->Get(context, V8AtomicString(isolate, "instantiate"))
           .ToLocal(&instantiate)) {
    return {};
  }
  if (!instantiate->IsFunction()) {
    V8ThrowException::ThrowTypeError(
        isolate, "WebAssembly.instantiate is not a function.");
    return {};
  }
  v8::Local<v8::Value> arguments[] = {source, imports};
  v8::Local<v8::Value> result;
  if (!instantiate.As<v8::Function>()
           ->Call(context, web_assembly, std::size(arguments), arguments)
           .ToLocal(&result)) {
    return {};
  }
  if (!result->IsPromise()) {
    // Only a WebAssembly.instantiate that script has replaced gives
    // something else.
    V8ThrowException::ThrowTypeError(
        isolate, "WebAssembly.instantiate did not return a promise.");
    return {};
  }
  return result.As<v8::Promise>();
}

// The WebAssembly.Instance in `result`, which is what
// WebAssembly.instantiate() resolves with: {module, instance} for the bytes
// of a module, and the instance itself for a WebAssembly.Module. Returns
// nothing if there is none.
v8::MaybeLocal<v8::Object> InstanceOf(v8::Local<v8::Context> context,
                                      v8::Local<v8::Value> result) {
  v8::Isolate* isolate = context->GetIsolate();
  if (!result->IsObject()) {
    return {};
  }
  v8::TryCatch try_catch(isolate);
  v8::Local<v8::Value> instance = result;
  // Only a property of the object itself counts: an instance has none.
  v8::Local<v8::String> name = V8AtomicString(isolate, "instance");
  if (result.As<v8::Object>()->HasOwnProperty(context, name).FromMaybe(false) &&
      !result.As<v8::Object>()->Get(context, name).ToLocal(&instance)) {
    return {};
  }
  if (!instance->IsObject()) {
    return {};
  }
  return instance.As<v8::Object>();
}

// V8 has instantiated the module. Attaches the instance to the env, and
// passes the result on. Script gets the instance only after this.
class OnInstantiated final
    : public ThenCallable<IDLAny, OnInstantiated, IDLAny> {
 public:
  explicit OnInstantiated(CobaltWasmContext* wasm_context)
      : wasm_context_(wasm_context) {}

  ScriptValue React(ScriptState* script_state, ScriptValue result) {
    v8::Isolate* isolate = script_state->GetIsolate();
    std::string error;
    // The env is gone if the context was destroyed in the meantime.
    cobalt::wasm::V8WasmEnv* env = wasm_context_->env();
    v8::Local<v8::Object> instance;
    if (!env) {
      error = "the execution context is destroyed";
    } else if (!InstanceOf(script_state->GetContext(), result.V8Value())
                    .ToLocal(&instance)) {
      error = "WebAssembly.instantiate() gave no instance";
    } else if (env->Attach(instance, &error)) {
      return result;
    }
    wasm_context_->DestroyEnv();
    V8ThrowException::ThrowWasmLinkError(
        isolate, String::FromUTF8("CobaltWebAssembly.instantiate(): " + error));
    return ScriptValue();
  }

  void Trace(Visitor* visitor) const override {
    visitor->Trace(wasm_context_);
    ThenCallable<IDLAny, OnInstantiated, IDLAny>::Trace(visitor);
  }

 private:
  Member<CobaltWasmContext> wasm_context_;
};

// V8 could not compile or instantiate the module. Destroys the env, and
// passes the error on.
class OnInstantiateFailed final
    : public ThenCallable<IDLAny, OnInstantiateFailed, IDLAny> {
 public:
  explicit OnInstantiateFailed(CobaltWasmContext* wasm_context)
      : wasm_context_(wasm_context) {}

  ScriptValue React(ScriptState* script_state, ScriptValue reason) {
    wasm_context_->DestroyEnv();
    V8ThrowException::ThrowException(script_state->GetIsolate(),
                                     reason.V8Value());
    return ScriptValue();
  }

  void Trace(Visitor* visitor) const override {
    visitor->Trace(wasm_context_);
    ThenCallable<IDLAny, OnInstantiateFailed, IDLAny>::Trace(visitor);
  }

 private:
  Member<CobaltWasmContext> wasm_context_;
};

ScriptPromise<IDLAny> Instantiate(ScriptState* script_state,
                                  const ScriptValue& source,
                                  v8::Local<v8::Object> import_object,
                                  ExceptionState& exception_state) {
  v8::Isolate* isolate = script_state->GetIsolate();
  v8::Local<v8::Context> context = script_state->GetContext();
  // Every failure below is an exception of V8. This passes it to
  // `exception_state`, and the bindings make a rejected promise of it.
  TryRethrowScope rethrow_scope(isolate, exception_state);

  // The imports of the page. This can run script, so it comes before the env
  // exists.
  v8::Local<v8::Object> imports;
  if (!CopyImportObject(context, import_object).ToLocal(&imports)) {
    return EmptyPromise();
  }

  // 1. The env. It throws if the thread has had an instance.
  CobaltWasmContext& wasm_context =
      CobaltWasmContext::From(*ExecutionContext::From(script_state));
  cobalt::wasm::V8WasmEnv* env = wasm_context.CreateEnv(script_state);
  if (!env) {
    return EmptyPromise();
  }

  // 2. The Cobalt imports, and the instantiation by V8.
  v8::Local<v8::Promise> promise;
  if (!env->AddImports(imports) ||
      !CallWebAssemblyInstantiate(context, source.V8Value(), imports)
           .ToLocal(&promise)) {
    wasm_context.DestroyEnv();
    return EmptyPromise();
  }

  // 3. When V8 is done, the env attaches the instance: before script gets
  // the instance, because the promise that is returned here settles after
  // that.
  ScriptPromise<IDLAny> result =
      ScriptPromise<IDLAny>::FromV8Promise(isolate, promise)
          .Then(script_state,
                MakeGarbageCollected<OnInstantiated>(&wasm_context),
                MakeGarbageCollected<OnInstantiateFailed>(&wasm_context));
  if (result.IsEmpty()) {
    // then() has thrown before it took the two reactions.
    wasm_context.DestroyEnv();
  }
  return result;
}

}  // namespace

// static
ScriptObject CobaltWebAssembly::abiVersion(ScriptState* script_state) {
  v8::Isolate* isolate = script_state->GetIsolate();
  v8::Local<v8::Name> names[] = {V8AtomicString(isolate, "major"),
                                 V8AtomicString(isolate, "minor")};
  v8::Local<v8::Value> values[] = {
      v8::Integer::NewFromUnsigned(
          isolate, cobalt::wasm::COBALT_RUNTIME_ABI_VERSION_MAJOR),
      v8::Integer::NewFromUnsigned(
          isolate, cobalt::wasm::COBALT_RUNTIME_ABI_VERSION_MINOR)};
  return ScriptObject(isolate,
                      v8::Object::New(isolate, v8::Null(isolate), names, values,
                                      std::size(names)));
}

// static
ScriptPromise<IDLAny> CobaltWebAssembly::instantiate(
    ScriptState* script_state,
    const ScriptValue& source,
    ExceptionState& exception_state) {
  return Instantiate(script_state, source, v8::Local<v8::Object>(),
                     exception_state);
}

// static
ScriptPromise<IDLAny> CobaltWebAssembly::instantiate(
    ScriptState* script_state,
    const ScriptValue& source,
    const ScriptObject& import_object,
    ExceptionState& exception_state) {
  return Instantiate(script_state, source,
                     import_object.V8ObjectFor(script_state), exception_state);
}

}  // namespace blink
```

## D.3 `third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_context.h`

```cpp
#ifndef THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WASM_CONTEXT_H_
#define THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WASM_CONTEXT_H_

#include <memory>

#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/execution_context/execution_context_lifecycle_observer.h"
#include "third_party/blink/renderer/modules/modules_export.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/supplementable.h"

namespace cobalt::wasm {
class V8WasmEnv;
}  // namespace cobalt::wasm

namespace blink {

class ScriptState;

// The owner of the env of a guest's instance, for one execution context.
// That is a dedicated worker: only there does script have CobaltWebAssembly.
// It is used on the thread of the context only.
//
// The env is created when script asks for an instance. It is destroyed when
// the context is destroyed, which is when the worker ends, or when the
// instantiation fails. Script decides how long the instance lives: when V8
// has collected the instance, the env is dead, and stays here until the
// context is destroyed.
class MODULES_EXPORT CobaltWasmContext final
    : public GarbageCollected<CobaltWasmContext>,
      public Supplement<ExecutionContext>,
      public ExecutionContextLifecycleObserver {
 public:
  static const char kSupplementName[];

  static CobaltWasmContext& From(ExecutionContext& context);

  explicit CobaltWasmContext(ExecutionContext& context);
  CobaltWasmContext(const CobaltWasmContext&) = delete;
  CobaltWasmContext& operator=(const CobaltWasmContext&) = delete;
  ~CobaltWasmContext();

  // Creates the env of the instance that is about to be made in the context
  // of `script_state`. Returns null, with an exception pending, if the
  // context is destroyed, or if the thread has an env, or has had one.
  cobalt::wasm::V8WasmEnv* CreateEnv(ScriptState* script_state);

  // The env, or null if there is none.
  cobalt::wasm::V8WasmEnv* env() const { return env_.get(); }

  // The instantiation has failed: destroys the env.
  void DestroyEnv();

  // ExecutionContextLifecycleObserver:
  void ContextDestroyed() override;

  void Trace(Visitor* visitor) const override;

 private:
  std::unique_ptr<cobalt::wasm::V8WasmEnv> env_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_MODULES_COBALT_WASM_COBALT_WASM_CONTEXT_H_
```

## D.4 `third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_context.cc`

```cpp
#include "third_party/blink/renderer/modules/cobalt/wasm/cobalt_wasm_context.h"

#include <utility>

#include "base/check.h"
#include "cobalt/wasm/v8/v8_wasm_env.h"
#include "third_party/blink/public/platform/task_type.h"
#include "third_party/blink/renderer/bindings/core/v8/v8_throw_dom_exception.h"
#include "third_party/blink/renderer/core/dom/dom_exception.h"
#include "third_party/blink/renderer/platform/bindings/script_state.h"
#include "third_party/blink/renderer/platform/bindings/v8_throw_exception.h"

namespace blink {

// static
const char CobaltWasmContext::kSupplementName[] = "CobaltWasmContext";

// static
CobaltWasmContext& CobaltWasmContext::From(ExecutionContext& context) {
  CobaltWasmContext* supplement =
      Supplement<ExecutionContext>::From<CobaltWasmContext>(context);
  if (!supplement) {
    supplement = MakeGarbageCollected<CobaltWasmContext>(context);
    Supplement<ExecutionContext>::ProvideTo(context, supplement);
  }
  return *supplement;
}

CobaltWasmContext::CobaltWasmContext(ExecutionContext& context)
    : Supplement<ExecutionContext>(context),
      ExecutionContextLifecycleObserver(&context) {}

CobaltWasmContext::~CobaltWasmContext() {
  // ContextDestroyed() has destroyed the env, before the context, which owns
  // this object, could be collected.
  DCHECK(!env_);
}

cobalt::wasm::V8WasmEnv* CobaltWasmContext::CreateEnv(
    ScriptState* script_state) {
  v8::Isolate* isolate = script_state->GetIsolate();
  ExecutionContext* context = GetExecutionContext();
  if (!context || context->IsContextDestroyed()) {
    V8ThrowException::ThrowTypeError(isolate,
                                     "The execution context is destroyed.");
    return nullptr;
  }
  DCHECK(!env_);
  env_ = cobalt::wasm::V8WasmEnv::Create(
      script_state->GetContext(),
      context->GetTaskRunner(TaskType::kInternalDefault));
  if (!env_) {
    V8ThrowDOMException::Throw(
        isolate, DOMExceptionCode::kInvalidStateError,
        "A thread has one Cobalt Wasm instance in its life, and this thread "
        "has had its instance.");
  }
  return env_.get();
}

void CobaltWasmContext::DestroyEnv() {
  // Moved out first: destroying the env makes every WasmEnvPtr to it null,
  // and host code can react to that.
  std::unique_ptr<cobalt::wasm::V8WasmEnv> env = std::move(env_);
}

void CobaltWasmContext::ContextDestroyed() {
  DestroyEnv();
}

void CobaltWasmContext::Trace(Visitor* visitor) const {
  Supplement<ExecutionContext>::Trace(visitor);
  ExecutionContextLifecycleObserver::Trace(visitor);
}

}  // namespace blink
```

# Appendix E. Files and folders *(informative)*

The files of the host side, and who writes each. The paths are those of the `#include` lines in this document and in the specification. The generated files are checked in, in the folders `gen/`.

```
cobalt/wasm/
  host/                              the host binding, for every engine
    core/                              support code                        hand
      wasm_env.h, wasm_env.cc            WasmEnv, WasmEnvPtr, Fault()
      guest_memory.h, guest_memory.cc    checked access to the guest's memory
      runtime_take.cc                    the raw function of the import take
    gen/                               generated
      <interface>_host.h                                                   IDL generator
      <interface>_raw.h                                                    IDL generator
      <interface>_glue.cc                                                  IDL generator
      binding_description.json                                             IDL generator
  v8/                                engine layer for V8                   hand
    v8_wasm_env.h, v8_wasm_env.cc      V8WasmEnv, V8WasmEnv::ExportCall
    v8_wasm_values.h                   how each Wasm value crosses
    gen/                               generated
      v8_binding_table.h                                                   engine generator for V8
      v8_import_binding.cc                                                 engine generator for V8
      v8_export_binding.cc                                                 engine generator for V8

third_party/blink/renderer/modules/cobalt/wasm/
                                     engine layer in Blink                 hand
  cobalt_web_assembly.idl, .h, .cc     CobaltWebAssembly
  cobalt_wasm_context.h, .cc           the owner of the env of a context

v8/                                  a patch                               hand
  include/v8-wasm.h, src/api/api.cc    WasmMemoryObject::IsAtMaximum()
```

| Folder | Defined in |
|---|---|
| `cobalt/wasm/host/core/` | 16.2 and Appendix B of the specification |
| `cobalt/wasm/host/gen/`, the files of an interface | 16.1 of the specification |
| `cobalt/wasm/host/gen/binding_description.json` | chapter 3 |
| `cobalt/wasm/v8/` | chapter 12, Appendix B |
| `cobalt/wasm/v8/gen/` | chapters 9 to 11, Appendix A.2 |
| `third_party/blink/renderer/modules/cobalt/wasm/` | Part III, Appendix D |
| `v8/` | Appendix C |

The code depends in one direction: Blink on `cobalt/wasm/v8`, that on `cobalt/wasm/host/core`, and the generated files of each folder `gen/` on the hand-written code next to them; those of `v8/gen/` also on `cobalt/wasm/host`. Everything under `cobalt/wasm` is in the namespace `cobalt::wasm`.

What a generator has to know of the paths:

- **The IDL generator** writes the `raw_header` of each interface into the binding description as an `#include` line has it: `cobalt/wasm/host/gen/<interface>_raw.h`.
- **The engine generator for V8** writes these `#include` lines: each `raw_header`, `cobalt/wasm/v8/gen/v8_binding_table.h`, `cobalt/wasm/v8/v8_wasm_env.h`, `cobalt/wasm/v8/v8_wasm_values.h`, and `cobalt/wasm/host/core/wasm_env.h`.

Not defined by this document or by the specification:

- how the generated files are made again;
- where the IDL files are (`cobalt/wasm/idl/`), and where the host's functions of the imports are defined (folders of `cobalt/wasm/host/`, by area);
- how a generator is called, and the build targets;
- the files of the guest binding (`cobalt/wasm/guest/`; Part V of the specification).
