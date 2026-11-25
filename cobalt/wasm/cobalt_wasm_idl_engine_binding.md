# Cobalt Wasm IDL: Engine Binding

This document defines how the generated host code (Part IV of the Cobalt Wasm IDL specification) is connected to a WebAssembly engine, such as V8. It is for those who bring the binding to an engine. Host code and app code never deal with it.

| Part | Content |
|---|---|
| I. The engine binding | the rules, which hold for every engine |
| II. The V8 binding *(informative)* | how the binding for V8 follows the rules, with examples |
| III. Instantiation in Cobalt *(informative)* | how a page instantiates a guest module, and how long the instance lives |
| Appendices *(informative)* | example files, and the files and folders |

*The specification* is the Cobalt Wasm IDL specification. This document uses its terms and its conventions (chapter 2 of the specification). A rule of this document has a name that starts with `E`, such as E5.2. A name that starts with `R`, such as R16.27, is a rule of the specification. A chapter, a section or an appendix that is cited with no document is one of this document.

# Part I. The engine binding

## 1. Overview

The layers, from host code down to the engine:

| Layer | Content | Written by |
|---|---|---|
| host code | implements the imports, and calls the exports | hand |
| glue | `<interface>_glue.cc` (16.9 of the specification) | the IDL generator |
| support code | the files of `cobalt/wasm/host/core/`: `wasm_env.h` and the others (16.2 of the specification) | hand, once |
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
| `name` | its Wasm name: for an import its name in the namespace (R12.1), such as `create`; for an export its whole name (R13.1), such as `cobalt_runtime_run_vi` |
| `raw_function` | the name of its raw function (R16.27), which is in the namespace `cobalt::wasm::raw` |
| `params` | the Wasm types of its parameters, in order (R12.2, R13.9): a list of `"i32"`, `"i64"`, `"f32"` and `"f64"` |
| `results` | the Wasm type of its result (R11.9): a list with one type, or an empty list |
| `raw_params` | the names of the raw function's parameters after `env`, in order (R16.28): one for each entry of `params` |

- **E3.2** The binding description has nothing else of the IDL: no type of the IDL. It is all that an engine generator reads. An engine generator MUST refuse a binding description whose `version` it does not know. An engine binding depends on Wasm types only. An engine generator builds no name from parts: it takes each Wasm name as the binding description has it, and where it needs a name for a function, it uses the name of the raw function.
- **E3.3** In the code of an engine binding, a Wasm parameter of a function has the name that the binding description gives it. Every other parameter and every local variable has a name that ends in an underscore, as in the glue (R16.33). No IDL name ends in one (R5.1), so none of them clashes with a parameter of the IDL.

## 4. The env of an instance
- **E4.1** The engine layer defines one class that is derived from `WasmEnv` (16.2 of the specification): the *env class* of the engine. There is one object of it for each instance. Where a raw function gets a `WasmEnv&`, it is an object of that class: the engine layer and the engine binding MAY cast it.
- **E4.2** The env class defines `GetMemory(address, size)`, which `WasmEnv` declares: it returns the guest's bytes from `address` to `address + size`, as the memory is when it is called. If they are not all inside the memory, it returns a span of another size. The support code defines every other member of `WasmEnv` (`cobalt/wasm/host/core/wasm_env.h`).
- **E4.3** The engine layer creates the env on the instance's thread, and gives the constructor of `WasmEnv` the task runner of that thread. The engine runs the instance on it. Everything that this document describes happens on that thread (R7.14).
- **E4.4** A span that `GetMemory` returns is valid until the import that is running returns: the memory can grow, and move, whenever guest code runs (R14.1). An engine layer MAY keep the place and the size of the memory from one call of `GetMemory` to the next. It MUST then look them up again when an import starts, and after a call from host to guest, unless the memory can't grow.
- **E4.5** The engine layer and the engine binding report a fault with `Fault()` of `WasmEnv`. When the engine has collected an instance, which is no fault, the engine layer calls `MarkDead()` of `WasmEnv`. Either way the instance is dead from then on (chapter 15 of the specification): every `WasmEnvPtr` to it is null (R16.6), and the payload of a call in progress is dropped. Both are called on the instance's thread. They can be called inside an import, inside a call from host to guest, and while the engine collects garbage: they call nothing of the engine, and the resources of the instance are told later, in a task (R15.7). The engine layer destroys the env on the instance's thread. The env class MAY keep what it holds of the instance in the engine until it is destroyed.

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
  5. If the export has a result (R11.9), and what the guest returned is not of the Wasm type that the IDL files give the export, it reports a fault, and returns the zero value. An engine layer that checks the Wasm types when it instantiates a guest module (R14.6) need not look. For an export with no result, the raw function need not look at what the guest returned.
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

This part shows the binding for V8: what V8 offers, the files, what the engine generator for V8 writes, and the engine layer that the generated code is built on.

The examples are parts of the files of the source tree: the engine binding for V8, in `cobalt/wasm/gen/v8/`, and the binding description, `cobalt/wasm/gen/host/binding_description.json`. Both are generated from the IDL files of `cobalt/wasm/idl/`, which declare the interfaces `runtime`, `drm`, `media`, `player` and `system` (4.7 and 10.1 of the specification show `runtime.widl` and `system.widl`). Two more interfaces show what these five do not have:

| Interface | What it is | What it shows |
|---|---|---|
| `app` | the example interface of 10.2 of the specification. It is not in the source tree. Its files are generated with a `runtime` that also declares the run function `run_i`. | an export that is not a run function, and a run function with a result |
| `zeta` | test data of the engine generator for V8: an interface of `cobalt/wasm/tools/v8_binding/testdata/matrix_description.json`, a binding description that is written for the tests. No IDL file declares it. | a function with every Wasm type, and parameters that have the names of the binding's own variables |

## 8. What V8 offers

- **Imports.** V8 has no C++ function type for a Wasm import. An import is a JavaScript function, here one made from a `v8::FunctionTemplate`. Such a function can have two C++ entry points. The *slow* one, a `v8::FunctionCallback`, gets JavaScript values. The *fast* one, a `v8::CFunction`, gets C++ values, and V8 calls it straight from the guest's compiled code, with no JavaScript in between. V8 uses the fast one for an import if the function has no `v8::Signature`, accepts any receiver, and has C++ parameter types that match the Wasm type that the module declares, with 64-bit integers declared as `kBigInt`. In every other case it uses the slow one: when the flag `--turbo-fast-api-calls` is off, when a script calls the function, or when this build of V8 can't pass a type of the signature to C++ directly (the warning at the end of chapter 10).
- **Exports.** An export is a JavaScript function too. C++ calls it with `v8::Function::Call`, with JavaScript values: an `i32` as a Number, an `i64` as a BigInt, an `f32` and an `f64` as a Number.
- **Instantiation.** V8 can compile a module from C++ (`v8::WasmModuleObject::Compile`), but has no C++ function that instantiates one. An embedder instantiates a module with a function of JavaScript: Blink calls `WebAssembly.instantiate` (chapter 15). The engine layer has the steps before and after that call (chapter 12).
- **Types.** V8 does not compare the Wasm type that a module declares for an import with the function it is given: any JavaScript function is accepted for any type, and the values are converted. It has no C++ function that tells the type of an import or an export. So this binding does not check the types (chapter 13).

## 9. Files

| File | Written by | Lines | Content |
|---|---|---|---|
| `cobalt/wasm/v8/v8_wasm_env.h`, `.cc` | hand | 197 and 349 | `V8WasmEnv`, the env class, with the steps of an instantiation (`Create`, `AddImports`, `Attach`), with `FromOptions` and `FromV8Info` for the import binding, and with `trap_message()`; `V8WasmEnv::ExportCall`, for the export binding |
| `cobalt/wasm/v8/v8_wasm_values.h` | hand | 146 | how each Wasm type crosses: four overloaded functions for each direction |
| `v8/include/v8-wasm.h`, `v8/src/api/api.cc` | hand: a patch for V8 | 21 added | `WasmMemoryObject::IsAtMaximum()`, which tells whether a memory can grow |
| `cobalt/wasm/gen/v8/v8_binding_table.h` | the engine generator for V8 | 70 | the binding table: the imports and the exports, as the engine layer needs them (below, and Appendix A.2) |
| `cobalt/wasm/gen/v8/v8_import_binding.cc` | the engine generator for V8 | 1374 | the fast and the slow function of each import, and the definition of `GetV8Imports()` |
| `cobalt/wasm/gen/v8/v8_export_binding.cc` | the engine generator for V8 | 89 | the definition of each raw export function |
| `cobalt/wasm/gen/v8/sources.gni` | the engine generator for V8 | 25 | the list of the three generated files above, for the build (`cobalt/wasm/BUILD.gn`) |

The line counts are those of the whole files, as they are checked in. The generated files have theirs for the five interfaces of `cobalt/wasm/idl/`: 36 imports, of which `take` is one, and 4 exports, which are the run functions of `runtime`.

This engine layer has what every embedder of V8 needs. What Blink adds to it, so that a page can instantiate a guest module, is in Part III.

*The binding table* is the one generated file that the engine layer includes. It has the tables of E5.1 and E6.1, in the form that V8 needs (Appendix A.2):

| Name | What it is |
|---|---|
| `V8Import` | a struct for one import: its Wasm namespace, its name, and its two binding functions (chapter 10) |
| `GetV8Imports()` | every import, as a list of `V8Import`. `v8_import_binding.cc` defines it. |
| `V8Export` | an `enum class` with an enumerator for each export, which has the export's Wasm name, such as `V8Export::cobalt_runtime_run_vi`. Its value is the index of the export. |
| `kV8ExportNames` | the Wasm name of each export, at the index of the export |

The exports are in the order of the binding description. The engine layer looks each export up by its name, and keeps the function that it finds at the index of the export (chapter 12). A raw export function gets the function back with the enumerator of its export (chapter 11).

Each of the three generated C++ files starts with three comments: a licence comment, a comment that says that the engine generator for V8 has written the file, and how the file is made again, and a comment that says what the file is. Appendix A.2 shows a file with the last two. Every other example of generated code in this document is a part of a file, and starts after them.

## 10. The import binding

For each import the engine generator writes two functions, which do the steps of E5.2. Each has the name of the import's raw function, in the namespace `fast` or `slow`. These are the two of `cobalt_system.set_timer`, the import `set_timer` of `system` (10.1 of the specification). From the namespace `fast` of `cobalt/wasm/gen/v8/v8_import_binding.cc`:

```cpp
// cobalt_system.set_timer: [i32 i32 i32] -> [i32]
uint32_t cobalt_system_set_timer(v8::Local<v8::Object> receiver_,
                                 uint32_t delay_ms,
                                 uint32_t repeat,
                                 uint32_t callback,
                                 v8::FastApiCallbackOptions& options_) {
  V8WasmEnv* env_ = V8WasmEnv::FromOptions(options_);
  if (!env_) {
    return 0;
  }
  return raw::cobalt_system_set_timer(*env_, delay_ms, repeat, callback);
}
```

From the namespace `slow` of the same file:

```cpp
// cobalt_system.set_timer: [i32 i32 i32] -> [i32]
void cobalt_system_set_timer(const v8::FunctionCallbackInfo<v8::Value>& info_) {
  v8::Local<v8::Context> context_ = info_.GetIsolate()->GetCurrentContext();
  uint32_t delay_ms;
  uint32_t repeat;
  uint32_t callback;
  if (!ArgFromV8(context_, info_[0], &delay_ms) ||
      !ArgFromV8(context_, info_[1], &repeat) ||
      !ArgFromV8(context_, info_[2], &callback)) {
    return;  // The conversion has thrown.
  }
  // After the conversions: they can run a script, which can shut the
  // instance down.
  V8WasmEnv* env_ = V8WasmEnv::FromV8Info(info_);
  if (!env_) {
    SetResult(info_, uint32_t{0});
    return;
  }
  SetResult(info_,
            raw::cobalt_system_set_timer(*env_, delay_ms, repeat, callback));
}
```

`V8WasmEnv::FromOptions` and `V8WasmEnv::FromV8Info` are hand-written (`v8_wasm_env.cc`): the first is for the fast function, the second for the slow one. Each does steps 1 to 3 of E5.2: it takes the env of the thread, and returns null if there is none, if the instance is dead, or if it is not ready (chapter 12).

- **The parameters have the names of the raw function's parameters** (R16.28), which the binding description carries. Every name that the binding adds ends in an underscore: `receiver_`, `options_`, `info_`, `context_`, `env_` (E3.3). No IDL name ends in one, so the two can't clash. The import `get_info(Handle player, Info* info)` of `player` (`cobalt/wasm/idl/player.widl`) has a parameter `info`. Without the underscores it would clash with the `info` of the slow function, and the function would not compile. From the namespace `slow` of `cobalt/wasm/gen/v8/v8_import_binding.cc`:

```cpp
// cobalt_player.get_info: [i32 i32] -> []
void cobalt_player_get_info(const v8::FunctionCallbackInfo<v8::Value>& info_) {
  v8::Local<v8::Context> context_ = info_.GetIsolate()->GetCurrentContext();
  uint32_t player;
  uint32_t info;
  if (!ArgFromV8(context_, info_[0], &player) ||
      !ArgFromV8(context_, info_[1], &info)) {
    return;  // The conversion has thrown.
  }
  // After the conversions: they can run a script, which can shut the
  // instance down.
  V8WasmEnv* env_ = V8WasmEnv::FromV8Info(info_);
  if (!env_) {
    return;
  }
  raw::cobalt_player_get_info(*env_, player, info);
}
```

- **The slow function finds the env after it has converted the arguments.** A conversion of a value that does not come from Wasm can run a script, which can shut the instance down.
- **A function with no result** returns nothing in both forms. The two functions of `cobalt_player.destroy`, from the namespace `fast` and from the namespace `slow` of the same file:

```cpp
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
```

```cpp
// cobalt_player.destroy: [i32] -> []
void cobalt_player_destroy(const v8::FunctionCallbackInfo<v8::Value>& info_) {
  v8::Local<v8::Context> context_ = info_.GetIsolate()->GetCurrentContext();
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

- **A 64-bit integer.** An `i64` is a `uint64_t` in the fast function and a BigInt in the slow one. The import `seek(Handle player, int64_t seek_to_timestamp, int32_t ticket)` of `player` has one. Its slow function converts the argument with the `ArgFromV8` for a `uint64_t`, which takes a BigInt (chapter 11). Its fast function, from the namespace `fast` of the same file:

```cpp
// cobalt_player.seek: [i32 i64 i32] -> []
void cobalt_player_seek(v8::Local<v8::Object> receiver_,
                        uint32_t player,
                        uint64_t seek_to_timestamp,
                        uint32_t ticket,
                        v8::FastApiCallbackOptions& options_) {
  V8WasmEnv* env_ = V8WasmEnv::FromOptions(options_);
  if (!env_) {
    return;
  }
  raw::cobalt_player_seek(*env_, player, seek_to_timestamp, ticket);
}
```

- **Every Wasm type**, from `zeta`, the interface of the test data (`cobalt/wasm/tools/v8_binding/testdata/matrix_description.json`). Its import `mix_i64` has a parameter of each Wasm type, and its result is an `i64`. The parameters are named after things that the binding uses itself, `info`, `v8`, `options` and `receiver`, to show that they do not clash. A parameter named `v8` does not hide the namespace `v8`: C++ looks only for namespaces and types in front of `::`. The test data gives the raw function of `mix_i64` the name `cobalt_zeta_raw_mix_i64`, and the binding functions have that name (E3.2). From the import binding that the engine generator writes for the test data, the function in the namespace `fast`:

```cpp
// cobalt_zeta.mix_i64: [i32 i64 f32 f64] -> [i64]
uint64_t cobalt_zeta_raw_mix_i64(v8::Local<v8::Object> receiver_,
                                 uint32_t info,
                                 uint64_t v8,
                                 float options,
                                 double receiver,
                                 v8::FastApiCallbackOptions& options_) {
  V8WasmEnv* env_ = V8WasmEnv::FromOptions(options_);
  if (!env_) {
    return 0;
  }
  return raw::cobalt_zeta_raw_mix_i64(*env_, info, v8, options, receiver);
}
```

And the function in the namespace `slow`:

```cpp
// cobalt_zeta.mix_i64: [i32 i64 f32 f64] -> [i64]
void cobalt_zeta_raw_mix_i64(const v8::FunctionCallbackInfo<v8::Value>& info_) {
  v8::Local<v8::Context> context_ = info_.GetIsolate()->GetCurrentContext();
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
  SetResult(info_,
            raw::cobalt_zeta_raw_mix_i64(*env_, info, v8, options, receiver));
}
```

The table of the imports, with the fast function of each import declared to V8. `v8_binding_table.h` declares `GetV8Imports()`, and `v8_import_binding.cc` defines it, because the binding functions are there. It is a function, and not a constant: V8 makes a `v8::CFunction` when the program runs (`v8::CFunction::Make` is not `constexpr`). From `cobalt/wasm/gen/v8/v8_import_binding.cc`, with the first two and the last four of its 36 rows:

```cpp
base::span<const V8Import> GetV8Imports() {
  // An i64 is a 64-bit integer in a fast function, and a BigInt in a slow
  // one.
  constexpr auto kBigInt = v8::CFunctionInfo::Int64Representation::kBigInt;
  static const V8Import kImports[] = {
      {"cobalt_runtime", "take", &slow::cobalt_runtime_take,
       v8::CFunction::Make(&fast::cobalt_runtime_take, kBigInt)},
      {"cobalt_drm", "create_system", &slow::cobalt_drm_create_system,
       v8::CFunction::Make(&fast::cobalt_drm_create_system, kBigInt)},
      // ...
      {"cobalt_system", "monotonic_time", &slow::cobalt_system_monotonic_time,
       v8::CFunction::Make(&fast::cobalt_system_monotonic_time, kBigInt)},
      {"cobalt_system", "wall_time", &slow::cobalt_system_wall_time,
       v8::CFunction::Make(&fast::cobalt_system_wall_time, kBigInt)},
      {"cobalt_system", "set_timer", &slow::cobalt_system_set_timer,
       v8::CFunction::Make(&fast::cobalt_system_set_timer, kBigInt)},
      {"cobalt_system", "cancel_timer", &slow::cobalt_system_cancel_timer,
       v8::CFunction::Make(&fast::cobalt_system_cancel_timer, kBigInt)},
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

The binding is correct on every build: the two functions of an import do the same (E5.2), and only the cost of a call differs. In the IDL, a parameter or a result of the type `int64_t` or `uint64_t` is an `i64`, a `float` is an `f32`, and a `double` is an `f64`. A string, an array, a struct, and any parameter with `*` are passed as `i32` values. So an import that the guest calls often on 32-bit devices takes its 64-bit and floating-point values in a struct, or with `*`. Of the 36 imports of the source tree, four are not fast there: `seek` of `player`, which has an `int64_t` parameter, `set_volume` and `set_playback_rate` of `player`, which have a `double` parameter, and `get_buffer_garbage_collection_duration_threshold` of `media`, whose result is an `int64_t`. `write_audio_samples(Handle player, ARRAY(AudioSample) samples)` of `player` is fast there: the 64-bit timestamp of a sample is inside the struct `AudioSample`. So is `monotonic_time(Timestamp* time)` of `system`, which gives its 64-bit time with `*`.

This is what V8 does in the Chrobalt tree: `CanOptimizeFastSignature` in `v8/src/compiler/fast-api-calls.cc`, with `V8_TARGET_ARCH_64_BIT` and `V8_ENABLE_FP_PARAMS_IN_C_LINKAGE`, and `V8_ENABLE_TURBOFAN` in `v8/src/wasm/module-instantiate.cc`.

## 11. The export binding

For each export the engine generator defines the raw function. It does the steps of E6.2 with `V8WasmEnv::ExportCall`, which is hand-written (`v8_wasm_env.cc`). The start of the code of `cobalt/wasm/gen/v8/v8_export_binding.cc`, with the first two run functions of `runtime` (4.7 of the specification):

```cpp
namespace cobalt::wasm::raw {

// cobalt_runtime_run_v: [i32] -> []
void cobalt_runtime_run_v(WasmEnv& env, uint32_t id) {
  V8WasmEnv::ExportCall call_(env, V8Export::cobalt_runtime_run_v);
  v8::Local<v8::Value> args_[] = {
      ArgToV8(call_.isolate(), id),
  };
  call_.Run(args_);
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

A run function with a result ends with the `Run` function of its Wasm type. No callback type of the source tree has a result, so its `runtime` has no such run function. `ReadyCallback` of `app` has the signature `i`, and the `runtime` of 10.2 of the specification declares `run_i` for it. From `v8_export_binding.cc` as it is generated with `app` and with that `runtime`:

```cpp
// cobalt_runtime_run_i: [i32] -> [i32]
uint32_t cobalt_runtime_run_i(WasmEnv& env, uint32_t id) {
  V8WasmEnv::ExportCall call_(env, V8Export::cobalt_runtime_run_i);
  v8::Local<v8::Value> args_[] = {
      ArgToV8(call_.isolate(), id),
  };
  return call_.RunI32(args_);
}
```

An export that is not a run function is bound in the same way. An export without a payload has its parameters as Wasm values. An export with a payload has one Wasm parameter, the payload size. These are `on_suspend` and `on_deep_link` of `app`, from the same file:

```cpp
// cobalt_app_on_suspend: [i32] -> []
void cobalt_app_on_suspend(WasmEnv& env, uint32_t will_resume) {
  V8WasmEnv::ExportCall call_(env, V8Export::cobalt_app_on_suspend);
  v8::Local<v8::Value> args_[] = {
      ArgToV8(call_.isolate(), will_resume),
  };
  call_.Run(args_);
}

// cobalt_app_on_deep_link: [i32] -> [i32]
uint32_t cobalt_app_on_deep_link(WasmEnv& env, uint32_t payload_size) {
  V8WasmEnv::ExportCall call_(env, V8Export::cobalt_app_on_deep_link);
  v8::Local<v8::Value> args_[] = {
      ArgToV8(call_.isolate(), payload_size),
  };
  return call_.RunI32(args_);
}
```

Every Wasm type, and a function with no parameters, from `zeta`, the interface of the test data (chapter 10). The locals of a raw export function are `call_` and `args_`; the parameters of the export of `zeta` are named `call`, `args`, `result` and `v8`. The test data gives that export the Wasm name `zeta_sum_f64`, and its raw function the name `cobalt_zeta_custom_sum`: the enumerator of `V8Export` has the first, and the function has the second (E3.2). From the export binding that the engine generator writes for the test data:

```cpp
// zeta_sum_f64: [i32 i64 f32 f64] -> [f64]
double cobalt_zeta_custom_sum(WasmEnv& env,
                              uint32_t call,
                              uint64_t args,
                              float result,
                              double v8) {
  V8WasmEnv::ExportCall call_(env, V8Export::zeta_sum_f64);
  v8::Local<v8::Value> args_[] = {
      ArgToV8(call_.isolate(), call),
      ArgToV8(call_.isolate(), args),
      ArgToV8(call_.isolate(), result),
      ArgToV8(call_.isolate(), v8),
  };
  return call_.RunF64(args_);
}

// zeta_ping: [] -> []
void cobalt_zeta_ping(WasmEnv& env) {
  V8WasmEnv::ExportCall call_(env, V8Export::zeta_ping);
  call_.Run({});
}
```

`V8WasmEnv::ExportCall` holds what one call needs: a handle scope, the context of the instance, the function that was looked up for the export, and a weak pointer to the env. It is a class inside `V8WasmEnv`, so the env gives out none of its V8 objects. `Run` is for an export with no result; `RunI32`, `RunI64`, `RunF32` and `RunF64` give a result of that Wasm type. Each makes the call and does steps 3 and 4 of E6.2: it gives the zero value if the instance is dead or gone after the call, or if the guest trapped. The four with a result then do steps 5 and 6: if the result is not of the expected kind, they report a fault, and give the zero value. `Run` does not look at what the export returned (chapter 13). During the call a `v8::MicrotasksScope` with `kDoNotRunMicrotasks` is open (E6.3). The text of a trap is read from the `v8::Message` of the exception: turning the exception itself into text would run a script.

`V8WasmEnv::trap_message()` gives what ended the instance, if a call of an export did: the text of the exception that ended the call, which is a trap of the guest or an argument that V8 could not convert (chapter 13), or, for a result of another kind, a text that says so. It is empty after any other fault, and when V8 has collected the instance.

How each Wasm value crosses (`v8_wasm_values.h`):

| Wasm type | C++ type (R16.27) | Argument of an export | Result of an export | Argument of an import, slow function | Result of an import, slow function |
|---|---|---|---|---|---|
| `i32` | `uint32_t` | `v8::Integer::NewFromUnsigned` | the Number, which V8 gives as a signed 32-bit integer, as 32 bits | `Uint32Value` | a Number |
| `i64` | `uint64_t` | `v8::BigInt::NewFromUnsigned` | `BigInt::Uint64Value` | `ToBigInt`, `Uint64Value` | a BigInt |
| `f32` | `float` | `v8::Number::New` | the Number, as a `float` | `NumberValue`, as a `float` | a Number |
| `f64` | `double` | `v8::Number::New` | the Number | `NumberValue` | a Number |

In the fast function of an import no value is converted: V8 passes the C++ types. The result of an export is looked at before it is read: an `i32` has to be a 32-bit integer, an `i64` a BigInt, and an `f32` or an `f64` a Number (chapter 13). What an export with no result returns is not looked at.

## 12. Instantiation, and the env

`V8WasmEnv` has the steps of E7.1 as three functions (`v8_wasm_env.h`). They are for an embedder that has V8 instantiate the module itself, as Blink does (Part III):

| Function | Step of E7.1 | What it does |
|---|---|---|
| `Create` | 1 | It creates the env. It returns nothing if the thread has an env, or has had one. |
| `AddImports` | 2 | It adds the import binding to the import object of the embedder: one object for each namespace, with a function for each row of `GetV8Imports()`. The embedder then has V8 instantiate the module with that object. A start function runs then. |
| `Attach` | 3 and 4 | It takes the export `memory` and the function of each name of `kV8ExportNames` from the instance, and keeps handles to them in the env: the functions in an array, at their index. It starts to watch the instance, and marks it ready. It fails if one is missing, or if a start function has called an import: the instance is dead then. |

*The instance.* The env does not keep the instance alive. In V8, an exported function keeps its instance alive, and the instance keeps every exported function: V8 collects them together. So the handles of the env to the export functions are weak, and so is its handle to the instance. That one has a callback: when V8 has collected the instance, the callback calls `MarkDead()`, and the instance is dead (E4.5). Whoever holds the instance, its exports object or one of its exported functions keeps the guest alive; the memory alone does not. During a call from host to guest, the raw export function holds the function of the export, so V8 does not collect the instance in the middle of a call. Between "nothing holds the instance" and the collection, the instance works as before.

*One instance for each thread.* In this first version, a thread has one instance in its life. `V8WasmEnv::Create` gives no env if the thread has an env, or has had one. For a new instance the thread is made again: a page that runs its guest in a dedicated worker ends the worker and starts another. This keeps the engine layer simple. A thread-local pointer names the env of the thread, and `FromOptions` and `FromV8Info` take it. An env is never replaced. So nothing frees the place of a thread when an instance is collected or dead, and the function of an import, which can outlive its env, can only ever meet its own env. `FromOptions` and `FromV8Info` get what V8 passes to the function of an import, and do not use it in this version. They stay two functions for a later one: if a thread can get a second env, the function of an import carries the id of its env as its data, and these two read it.

*The memory.* The env keeps a handle to the `WebAssembly.Memory` object. When it attaches the memory, it asks V8 whether the memory is at its maximum: `WasmMemoryObject::IsAtMaximum()`, which a patch adds to V8 (`v8/include/v8-wasm.h`): the public interface of V8 had no function for it, and V8 knows the answer already. Such a memory can't grow, and never moves. The env keeps where it is, and how large, for its whole life, and `GetMemory` is one comparison. For any other memory, `GetMemory` asks V8 at each call where the memory is (E4.4). So a guest that is linked with a maximum memory size equal to the initial one is faster. The specification does not ask for that.

*The env class.* `V8WasmEnv` defines `GetMemory()`, and no other member of `WasmEnv`. It gives the task runner of the instance's thread to the constructor of `WasmEnv`. To know whether the instance is dead, the engine layer asks `GetWeakPtr()`, which is null then. The env keeps its handles until it is destroyed. On a dead instance nothing uses them: no import of the instance runs any more (E5.2), and the glue calls no raw export function of a dead instance.

## 13. A guest module with other Wasm types

The host and the guest are built from the same IDL files (R9.1), so a guest module whose import or export has another Wasm type than Part III of the specification gives it is a build mistake. This binding does not look for it when it instantiates the module (R14.6 asks for that with SHOULD), because V8 has no function that tells the types. What happens then:

| An export | When it shows | How |
|---|---|---|
| is missing | at instantiation | The lookup by name finds nothing, and the instantiation fails. |
| has an `i64` parameter where another type is expected, or the reverse | at the first call | V8 can't convert the argument, and the call fails. The raw export function reports a fault. |
| has no result, or an `i64` result, where an `i32`, an `f32` or an `f64` is expected | at the first call | The raw export function looks at the result before it reads it, and reports a fault. |
| has no result, or an `i32`, an `f32` or an `f64` result, where an `i64` is expected | at the first call | The same. |
| has an `f32` or an `f64` result where an `i32` is expected | at the first call that returns a number that is not a 32-bit integer | The same. A number that is a 32-bit integer is read as the `i32`. |
| has an `i32` result where an `f32` or an `f64` is expected | never | The result is a Number either way. |
| has a result where the IDL files give none | never | The raw export function does not look at what such an export returns. |
| has an `i32` parameter where an `f32` or an `f64` is expected, or the reverse | never | V8 converts the argument. |
| has another number of parameters | never | V8 drops arguments that are too many, and passes 0 for missing ones. |

| An import | When it shows | How |
|---|---|---|
| any difference | not at instantiation | V8 accepts the module, and calls the slow function of the import, which gets the values that V8 converted. |
| has `i64` where another type is expected, or the reverse | at the first call | The conversion in the slow function throws, the guest's call ends as a trap, and the raw export function reports a fault. |
| any other difference | never | The slow function gets numbers either way. |

# Part III. Instantiation in Cobalt *(informative)*

This part describes how a guest module is instantiated in Cobalt, where the engine is V8 inside Blink: the function that a page calls, what that function does, and how long the instance lives. The code is in `third_party/blink/renderer/modules/cobalt/wasm/`: `CobaltWebAssembly`, and `CobaltWasmContext`, which owns the env of a context. Both are hand-written, and are built on `V8WasmEnv` (chapter 12).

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
2. It creates the env, with `V8WasmEnv::Create` (E7.1, step 1). The `CobaltWasmContext` of the context owns it. If the thread has an env, or has had one, also one whose instantiation is in progress or has failed (chapter 16), it creates none, and rejects the promise with an `InvalidStateError`, whose message is "A thread has one Cobalt Wasm instance in its life, and this thread has its instance, or has had it." The env that the thread has, and its instance, stay as they are.
3. It adds the import binding to the import object, with `AddImports`: one object for each `cobalt_` namespace, with a function for each row of `GetV8Imports()` (chapter 9).
4. It calls `WebAssembly.instantiate(source, imports)` of V8, which compiles and instantiates the module (E7.1, step 2). A start function runs here. If it calls an import of a `cobalt_` namespace, the instantiation fails in the next step (E7.4).
5. When V8 is done, it attaches the instance, with `Attach`: the env takes the memory, and the function of each name of `kV8ExportNames`, from the exports of the instance, starts to watch the instance, and marks it ready (E7.1, steps 3 and 4). If the memory or an export is missing, or if a start function has called an import of a `cobalt_` namespace, it rejects the promise with a `WebAssembly.LinkError`.
6. It resolves the promise with what V8 gave. Script gets the instance only now, so script can't call the guest before step 5.

If the instantiation fails, the env is destroyed, and the promise is rejected. If the env was created by then, the thread has had its instance.

Cobalt trusts the script of the page, as it trusts the guest. `instantiate()` calls `WebAssembly.instantiate` of the context, and reads the `exports` of the instance, and script can replace both. The host stays safe either way: it checks every address that the guest passes (R12.9), and the kind of every result that it reads (E6.2).

## 16. One instance for each thread

A guest runs in a dedicated worker. A window does not have `CobaltWebAssembly`, for two reasons. Guest code would block the page while it runs. And a thread has one instance in its life (chapter 12): the main thread lives as long as the app, so it could never get a new instance, not after a reload, a navigation, or a fault.

The thread of a worker ends with the worker. A page that needs a new instance, after a fault or after an instantiation that failed, ends the worker and starts another.

So an import finds its env through the thread: `V8WasmEnv::FromOptions` and `V8WasmEnv::FromV8Info` take the env of the thread, which a thread-local pointer names. The thread never gets a second env, so a function of an import that has outlived its instance never reaches another instance: its import does nothing.

## 17. How long an instance lives

Script decides how long an instance lives. It lives for as long as script can reach the `instance` object, its `exports` object, or one of its exported functions. The memory of the instance alone does not keep it. The env does not keep the instance alive (chapter 12). The env itself belongs to the context: `CobaltWasmContext` owns it.

The env stops in these cases:

| When | What happens |
|---|---|
| V8 has collected the instance | Script no longer holds it. The env is marked dead at once, and the resources of the instance are destroyed in a task that follows (R15.7). The env is destroyed when the worker ends. |
| The worker ends: the page ends it or goes away, or the worker closes itself | The context of the worker is destroyed. Script can't run in it any more, so the guest can't either. The env is destroyed at once, and the resources of the instance with it, even if V8 has not collected the instance. |
| The instantiation fails | See chapter 15. |

When the env stops, every `WasmEnvPtr` to it is null, as for a dead instance (R16.6). The thread gets no new instance (chapter 16).

> [!WARNING]
> Script has to keep `instance` reachable for as long as the guest is to run, for example in a global variable. Cobalt calls the exports and the callbacks of the guest without script. If script drops `instance`, V8 can collect the instance at any time, and these calls then stop, with no error.

After a fault the instance is dead (chapter 15 of the specification), and its resources are destroyed in a task that follows (R15.7). Its env stays until the worker ends. For a new instance the page starts over, with a new worker.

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

## A.1 `binding_description.json`

From `cobalt/wasm/gen/host/binding_description.json`, which the IDL generator writes for the IDL files of `cobalt/wasm/idl/`: the object of `runtime`, which is the first of its five interface objects, and the object of `system`, which is the last. Each function is on one line.

```json
{
  "version": 1,
  "interfaces": [
    {
      "name": "runtime",
      "namespace": "cobalt_runtime",
      "raw_header": "cobalt/wasm/gen/host/runtime_raw.h",
      "imports": [
        {"name": "take", "raw_function": "cobalt_runtime_take", "params": ["i32", "i32"], "results": ["i32"], "raw_params": ["dst", "size"]}
      ],
      "exports": [
        {"name": "cobalt_runtime_run_v", "raw_function": "cobalt_runtime_run_v", "params": ["i32"], "results": [], "raw_params": ["id"]},
        {"name": "cobalt_runtime_run_vi", "raw_function": "cobalt_runtime_run_vi", "params": ["i32", "i32"], "results": [], "raw_params": ["id", "a0"]},
        {"name": "cobalt_runtime_run_viii", "raw_function": "cobalt_runtime_run_viii", "params": ["i32", "i32", "i32", "i32"], "results": [], "raw_params": ["id", "a0", "a1", "a2"]},
        {"name": "cobalt_runtime_run_viiii", "raw_function": "cobalt_runtime_run_viiii", "params": ["i32", "i32", "i32", "i32", "i32"], "results": [], "raw_params": ["id", "a0", "a1", "a2", "a3"]}
      ]
    },
    ...
    {
      "name": "system",
      "namespace": "cobalt_system",
      "raw_header": "cobalt/wasm/gen/host/system_raw.h",
      "imports": [
        {"name": "monotonic_time", "raw_function": "cobalt_system_monotonic_time", "params": ["i32"], "results": [], "raw_params": ["time"]},
        {"name": "wall_time", "raw_function": "cobalt_system_wall_time", "params": ["i32"], "results": [], "raw_params": ["time"]},
        {"name": "set_timer", "raw_function": "cobalt_system_set_timer", "params": ["i32", "i32", "i32"], "results": ["i32"], "raw_params": ["delay_ms", "repeat", "callback"]},
        {"name": "cancel_timer", "raw_function": "cobalt_system_cancel_timer", "params": ["i32"], "results": [], "raw_params": ["timer"]}
      ],
      "exports": []
    }
  ]
}
```

From `binding_description.json` as it is generated with `app` (10.2 of the specification), the object of `app`:

```json
    {
      "name": "app",
      "namespace": "cobalt_app",
      "raw_header": "cobalt/wasm/gen/host/app_raw.h",
      "imports": [
        {"name": "set_tags", "raw_function": "cobalt_app_set_tags", "params": ["i32", "i32"], "results": [], "raw_params": ["tags", "tags_count"]},
        {"name": "when_ready", "raw_function": "cobalt_app_when_ready", "params": ["i32"], "results": [], "raw_params": ["callback"]}
      ],
      "exports": [
        {"name": "cobalt_app_on_suspend", "raw_function": "cobalt_app_on_suspend", "params": ["i32"], "results": [], "raw_params": ["will_resume"]},
        {"name": "cobalt_app_on_deep_link", "raw_function": "cobalt_app_on_deep_link", "params": ["i32"], "results": ["i32"], "raw_params": ["payload_size"]}
      ]
    },
```

In that file, the `exports` of `runtime` start with the run function that the `runtime` of 10.2 of the specification adds:

```json
        {"name": "cobalt_runtime_run_i", "raw_function": "cobalt_runtime_run_i", "params": ["i32"], "results": ["i32"], "raw_params": ["id"]},
```

## A.2 `v8_binding_table.h`, which the engine generator for V8 writes from it

`cobalt/wasm/gen/v8/v8_binding_table.h`, whole, without its licence comment:

```cpp
// Generated by the engine generator for V8 from the binding description. Do
// not edit.
//
// To change this file, change the IDL files and run
// cobalt/wasm/tools/regen.py.

// The binding table for V8: the imports and the exports of the IDL files,
// as the engine layer for V8 needs them to instantiate a guest module.

#ifndef COBALT_WASM_GEN_V8_V8_BINDING_TABLE_H_
#define COBALT_WASM_GEN_V8_V8_BINDING_TABLE_H_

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
  cobalt_runtime_run_v,
  cobalt_runtime_run_vi,
  cobalt_runtime_run_viii,
  cobalt_runtime_run_viiii,
};

// The Wasm name of each export, at the index of the export.
inline constexpr auto kV8ExportNames = std::to_array<const char*>({
    "cobalt_runtime_run_v",
    "cobalt_runtime_run_vi",
    "cobalt_runtime_run_viii",
    "cobalt_runtime_run_viiii",
});

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_GEN_V8_V8_BINDING_TABLE_H_
```

With `app`, and with the `runtime` of 10.2 of the specification, the file has three more exports. From `v8_binding_table.h` as it is generated with them:

```cpp
enum class V8Export : size_t {
  cobalt_runtime_run_i,
  cobalt_runtime_run_v,
  cobalt_runtime_run_vi,
  cobalt_runtime_run_viii,
  cobalt_runtime_run_viiii,
  cobalt_app_on_suspend,
  cobalt_app_on_deep_link,
};

// The Wasm name of each export, at the index of the export.
inline constexpr auto kV8ExportNames = std::to_array<const char*>({
    "cobalt_runtime_run_i",
    "cobalt_runtime_run_v",
    "cobalt_runtime_run_vi",
    "cobalt_runtime_run_viii",
    "cobalt_runtime_run_viiii",
    "cobalt_app_on_suspend",
    "cobalt_app_on_deep_link",
});
```

# Appendix B. Files and folders *(informative)*

The files of the host side, and who writes each. The paths are those of the `#include` lines in this document and in the specification. The generated files are checked in, in the folder `gen/`.

```
cobalt/wasm/
  host/                              the host binding, for every engine
    core/                              support code                        hand
      wasm_env.h, wasm_env.cc            WasmEnv, WasmEnvPtr, Fault(), MarkDead()
      wasm_resource.h, wasm_resource.cc  WasmResource
      arena.h, arena.cc                  Arena
      payload.h, payload.cc              Payload
      guest_memory.h, guest_memory.cc    checked access to the guest's memory
      wire.h                             wire::Pair
      runtime_take.cc                    the raw function of the import take
  v8/                                engine layer for V8                   hand
    v8_wasm_env.h, v8_wasm_env.cc      V8WasmEnv, V8WasmEnv::ExportCall
    v8_wasm_values.h                   how each Wasm value crosses
  gen/                               generated files only
    host/                              the generated host binding
      <interface>_host.h                                                   IDL generator
      <interface>_raw.h                                                    IDL generator
      <interface>_glue.cc                                                  IDL generator
      binding_description.json                                             IDL generator
      sources.gni                        the list of the C++ files above   IDL generator
    v8/                                the generated engine binding for V8
      v8_binding_table.h                                                   engine generator for V8
      v8_import_binding.cc                                                 engine generator for V8
      v8_export_binding.cc                                                 engine generator for V8
      sources.gni                        the list of the three files       engine generator for V8

third_party/blink/renderer/modules/cobalt/wasm/
                                     engine layer in Blink                 hand
  cobalt_web_assembly.idl, .h, .cc     CobaltWebAssembly
  cobalt_wasm_context.h, .cc           the owner of the env of a context

v8/                                  a patch                               hand
  include/v8-wasm.h, src/api/api.cc    WasmMemoryObject::IsAtMaximum()
```

| Folder | Defined in |
|---|---|
| `cobalt/wasm/host/core/` | 16.2 of the specification |
| `cobalt/wasm/gen/host/`, the files of an interface | 16.1 of the specification |
| `cobalt/wasm/gen/host/binding_description.json` | chapter 3 |
| `cobalt/wasm/v8/` | chapters 9 to 12 |
| `cobalt/wasm/gen/v8/` | chapters 9 to 11, Appendix A.2 |
| `third_party/blink/renderer/modules/cobalt/wasm/` | Part III |
| `v8/` | chapter 12 |

The code depends in one direction: Blink on `cobalt/wasm/v8`, that on `cobalt/wasm/host/core`, and the generated files of `gen/host/` on `cobalt/wasm/host/core`; those of `gen/v8/` on `cobalt/wasm/v8`, on `cobalt/wasm/host/core` and on `gen/host/`. Three hand-written parts each include one generated header: `cobalt/wasm/host/core` includes `runtime_raw.h`, `cobalt/wasm/v8` includes `v8_binding_table.h`, and Blink includes `runtime_host.h` of `gen/host/`, for the version of the ABI (chapter 14). Everything under `cobalt/wasm` is in the namespace `cobalt::wasm`.

What a generator has to know of the paths:

- **The IDL generator** writes the `raw_header` of each interface into the binding description as an `#include` line has it: `cobalt/wasm/gen/host/<interface>_raw.h`.
- **The engine generator for V8** writes these `#include` lines: each `raw_header`, `cobalt/wasm/gen/v8/v8_binding_table.h`, `cobalt/wasm/v8/v8_wasm_env.h`, `cobalt/wasm/v8/v8_wasm_values.h`, and, in `v8_export_binding.cc`, `cobalt/wasm/host/core/wasm_env.h`.

Not defined by this document or by the specification:

- how a generator is called, and how the generated files are made again: the two generators and `regen.py`, which runs them, are in `cobalt/wasm/tools/`, and the document "Cobalt Wasm IDL: Generators" defines them;
- where the IDL files are (`cobalt/wasm/idl/`), and where the host's functions of the imports are defined (folders of `cobalt/wasm/host/`, by area; `cobalt/wasm/host/stub/` has stubs of the imports whose host code is not written yet);
- the build targets (`cobalt/wasm/BUILD.gn`), and which headers a file under `cobalt/wasm` may include (`cobalt/wasm/DEPS`);
- the files of the guest binding (`cobalt/wasm/guest/` and `cobalt/wasm/gen/guest/`; Part V of the specification).
