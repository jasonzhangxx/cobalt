# Cobalt Wasm IDL: Generators

This document defines the two tools that write the generated code of the Cobalt Wasm IDL: the *IDL generator* and the *engine generator for V8*. It is for those who build Cobalt and its guest, and for those who change the tools. Host code and app code never deal with it.

| Part | Content |
|---|---|
| I. Overview | the two generators, and what each reads and writes |
| II. The IDL generator | how it is run, what it checks, and what it writes |
| III. The engine generator for V8 | how it is run, and what it writes |
| IV. Tests *(informative)* | how the tools are tested |

*The specification* is the Cobalt Wasm IDL specification, and *the engine binding document* is "Cobalt Wasm IDL: Engine Binding". This document uses their terms and conventions (chapter 2 of the specification). A rule of this document has a name that starts with `G`, such as G5.2. A name that starts with `R` is a rule of the specification, and one that starts with `E` a rule of the engine binding document. A chapter or a section that is cited with no document is one of this document.

The two generators exist as working scripts, `widl_gen.py` and `v8_binding_gen.py`, each in a folder of its own under `cobalt/wasm/tools/`. Every example of generated code in this document is output of these scripts: a part of a file that is checked in under `cobalt/wasm/gen/`, unless the example says otherwise.

This document is about the two generators and their tests. Where the generated code is kept and how it is built are not its subject. A third script, `cobalt/wasm/tools/regen.py`, runs the two generators on the IDL files of the source tree; the comment at its start says what it does.

# Part I. Overview

## 1. The generators

```
IDL files (.widl)
        |
        v
+---------------------------------------------+
| widl_gen.py: the IDL generator              |
|   front end   read, parse, check, lay out   |
|   emitters    C++ host binding              |---> <interface>_host.h, _raw.h, _glue.cc, sources.gni
|               Rust guest binding            |---> <interface>.rs, _raw.rs, _glue.rs, lib.rs
|               binding description           |---> binding_description.json
+---------------------------------------------+                 |
                                                                v
                                        +----------------------------------+
                                        | v8_binding_gen.py:               |
                                        | the engine generator for V8      |---> v8_binding_table.h,
                                        +----------------------------------+     v8_import_binding.cc,
                                                                                 v8_export_binding.cc,
                                                                                 sources.gni
```

- **G1.1** There are two programs. The *IDL generator*, `widl_gen.py`, reads the IDL files and writes the host binding (Part IV of the specification), the guest binding (Part V) and the binding description (chapter 3 of the engine binding document). It can also write the list of the generated C++ files, for the build (G7.6). The *engine generator for V8*, `v8_binding_gen.py`, reads the binding description and writes the engine binding for V8 (chapters 5 and 6 of the engine binding document), and it can write the list of its files too (G12.6). Another engine gets an engine generator of its own, and nothing else changes.
- **G1.2** The two programs share no code. An engine generator reads the binding description and no IDL file (E3.2): the description is the whole contract between the two.
- **G1.3** Both are Python 3 scripts that use the standard library only. They need no build step and no package, so the same scripts run by hand, from another script, and from a step of a build.
- **G1.4** The IDL generator has no file format of its own between its front end and its emitters. A run that writes only some of the outputs reads and checks all the IDL files again (G4.1). So one run can write every output, and a run can also write the host binding alone, or the guest binding alone.
- **G1.5** A generator lays its output out with the formatter of the language: `clang-format` for C++ and `rustfmt` for Rust (G6.4). The generator itself only breaks lines of comments.

*Informative.* Why Python: every machine that builds the Chromium tree has the Python that the tree's own scripts need, so the generators need no build of their own. Other generators of the tree are Python scripts too, such as `gpu/command_buffer/build_gles2_cmd_buffer.py`. The grammar of the IDL is small (Appendix A of the specification), so the parser is written by hand, as a recursive descent. Python's integers are exact, which R6.15 asks for, and its floats are 64-bit IEEE 754 numbers, which R6.17 asks for.

## 2. Terms

This document uses the terms of the specification and of the engine binding document. It adds these:

| Term | Meaning |
|---|---|
| run | one execution of a generator |
| front end | the part of the IDL generator that reads, parses and checks the IDL files, and works out every layout number |
| emitter | a part of the IDL generator that writes one kind of output from what the front end has worked out |
| include root | the directory that the paths of `#include` lines are relative to (G4.3) |
| source tree | the Chrobalt source tree. Its *root* is the directory that has `cobalt/` in it. |
| diagnostic | an error or a warning that a generator reports (5.3) |
| echo | the comment above a piece of generated code that repeats the IDL declaration it is generated from (G6.7) |

# Part II. The IDL generator

## 3. Running it

```
widl_gen.py [options] FILE.widl ...
```

- **G3.1** The arguments are the IDL files: all of them, in every run (G4.1). The options are:

| Option | Meaning | Default |
|---|---|---|
| `--include-root=DIR` | the include root (G4.3) | `.` |
| `--interfaces=a,b,...` | the interfaces that the caller expects (G4.6) | no check |
| `--host-out-dir=DIR` | writes the C++ host binding to `DIR` | not written |
| `--guest-out-dir=DIR` | writes the Rust guest binding to `DIR` | not written |
| `--description-out=FILE` | writes the binding description to `FILE` | not written |
| `--sources-gni-out=FILE` | writes the list of the generated C++ files to `FILE`, for a `BUILD.gn` file (G7.6) | not written |
| `--gen-include-dir=DIR` | the directory of the generated C++ files, as an `#include` line has it: a path from the root of the source tree (G7.1, G7.6) | `cobalt/wasm/gen/host` |
| `--core-include-dir=DIR` | the directory of the C++ support code, as an `#include` line has it: a path from the root of the source tree | `cobalt/wasm/host/core` |
| `--rust-support-modules=a,b,...` | the modules of the Rust support code, which `lib.rs` declares (G8.2) | `callbacks,panics,payload,wire` |
| `--rust-support-dir=PATH` | the directory of the Rust support files, as a path from the directory of `lib.rs`, such as `../../guest` (G8.2) | the directory of `lib.rs` |
| `--clang-format=PATH`, `--clang-format-style=STYLE` | the `clang-format` to run on the C++ files, and its `--style` | not laid out; `Chromium` |
| `--rustfmt=PATH`, `--rustfmt-config=FILE` | the `rustfmt` to run on the Rust files, and its `rustfmt.toml` | not laid out; none |
| `--werror` | a warning fails the run | off |

- **G3.2** With no output option, a run only checks the IDL files.
- **G3.3** The exit status of a run is:

| Status | Meaning |
|---|---|
| 0 | The IDL files keep every rule, and what the options ask for is written. |
| 1 | An IDL file breaks a rule (or, with `--werror`, has a warning), or one of the IDL files can't be read. Nothing is written. |
| 2 | The generator can't run: an option is wrong, a formatter fails, or a file can't be written. |

- **G3.4** A run writes all of its files or none (G6.1). It writes nothing else: no log, and nothing outside the directories that the options name. Diagnostics go to the standard error stream.

*Example.* A run that writes every output for the IDL files of the source tree, laid out, from the root of the source tree. The formatters are those of the source tree, for Linux:

```
python3 cobalt/wasm/tools/widl/widl_gen.py \
    --include-root=. \
    --host-out-dir=cobalt/wasm/gen/host \
    --description-out=cobalt/wasm/gen/host/binding_description.json \
    --sources-gni-out=cobalt/wasm/gen/host/sources.gni \
    --guest-out-dir=cobalt/wasm/gen/guest --rust-support-dir=../../guest \
    --clang-format=buildtools/linux64-format/clang-format \
    --clang-format-style=file:.clang-format \
    --rustfmt=third_party/rust-toolchain/bin/rustfmt \
    --rustfmt-config=.rustfmt.toml \
    cobalt/wasm/idl/drm.widl cobalt/wasm/idl/media.widl cobalt/wasm/idl/player.widl \
    cobalt/wasm/idl/runtime.widl cobalt/wasm/idl/sample_store.widl \
    cobalt/wasm/idl/system.widl
```

`regen.py` makes this run for every `*.widl` file of `cobalt/wasm/idl/`, with the files sorted by name, and then the run of the engine generator (chapter 10) on the binding description, with `--out-dir=cobalt/wasm/gen/v8`, `--sources-gni-out=cobalt/wasm/gen/v8/sources.gni` and the same two options for `clang-format`. It has the two generators write into a temporary directory, and puts the files in place when both runs have succeeded: the files are the same as those that the two runs write in place.

And a run by hand that only checks the IDL files (G3.2):

```
python3 cobalt/wasm/tools/widl/widl_gen.py --include-root=. cobalt/wasm/idl/*.widl
```

## 4. The IDL files of a run

- **G4.1** Every run reads all the IDL files, whatever it writes. The checks across interfaces need them all (R4.11, R4.25, R5.5, R5.6, R5.14, R5.19), and so do `lib.rs` and the binding description.
- **G4.2** R4.1 says what an IDL file is: its extension and its encoding. A line ends with a line feed, or with a carriage return and a line feed. A file MUST NOT have any other control character than a tab, in a comment or outside: a comment goes into generated code (G6.6), where a stray carriage return would end it. A file that is given twice is read once.
- **G4.3** The path of an `#include` line is relative to the *include root*, and to nothing else: not to the directory of the file that has the line. So an include is written the same way in every file, as in the IDL files of the source tree: `#include "cobalt/wasm/idl/runtime.widl"` with the root of the source tree as the include root.
- **G4.4** An included file MUST be one of the files of the run. An include of another file is an error, and so is an include of a file that does not exist. The generator reads no file that it was not given, so its caller knows every input of a run.
- **G4.5** *The order of the interfaces.* The files are processed in the order in which they are given, each after the files that it includes, which are taken in the order of its `#include` lines. The interfaces of a file are processed in the order in which the file declares them. This order is *the order of the IDL files*: it is the order of the interfaces in the binding description (E3.1), and it decides which declaration is "earlier" (R4.13).

  *Informative.* For the IDL files of the source tree the order is `runtime`, `drm`, `media`, `sample_store`, `player`, `system`, when the six files are given sorted by name: `drm.widl`, the first file, includes `runtime.widl`, and `player.widl` includes `media.widl` and `sample_store.widl`, which includes `drm.widl`. The order in which the files are given changes the order only of two interfaces of which neither includes the other, directly or indirectly: here that of `media` and each of `drm` and `sample_store`, and that of `system` and each of `drm`, `media`, `sample_store` and `player`. In whatever order the six files are given, `runtime` is the first interface, `sample_store` comes after `drm`, and `player` comes after `media` and `sample_store`. A caller that gives the files sorted by name, as one does that takes every file of a directory, gets the same order on every machine, with no list that someone keeps.
- **G4.6** With `--interfaces`, the interfaces that have declarations (R4.9) MUST be exactly the ones that the option names. An interface that the option does not name, and a name with no such interface, are errors, which cite G4.6. The option is for a caller that has to know the names of the generated files before the run, as a step of a build has to: the generated files are named after the interfaces (R4.12). A caller that takes the files of a run as they come does not need it.
## 5. Checking

### 5.1 What is checked

- **G5.1** The IDL generator checks every rule of Parts II and III of the specification that an IDL file can break: chapters 4 to 8, and the rules of chapter 13 on signatures. It checks them before it writes anything. The tests have at least one failing input for each of these rules (13.2).
- **G5.2** The front end works in these steps:

| Step | What it does | On an error |
|---|---|---|
| 1. read | reads a file, and splits it into tokens; keeps the comments (G6.6) | a file that can't be used is reported, and the generator goes on with the next file; the run stops after the last file |
| 2. parse | builds the declarations of the file by the grammar (Appendix A of the specification) | the run stops at the first syntax error (G5.3) |
| 3. order | resolves the includes, and puts the files in order (G4.4, G4.5) | reported; then the run stops |
| 4. resolve | for each declaration, in order: resolves its names, computes its constant expressions, checks the rules on it, and works out its layout and its Wasm types | the declaration is given up (G5.4) |
| 5. whole set | checks what needs every interface: `runtime` (4.7 of the specification), the signatures of the callback types, the generated names, and the list of interfaces | reported |

Steps 1 and 2 are done together, file by file, in the order in which the files are given: a file is read and parsed before the next file is read. A file *can't be used* if its name does not end in `.widl`, if it can't be read, or if it is not UTF-8 text (R4.1). The errors of files are collected: one run reports every file that it can't use, and stops before step 3. It still parses the files that it can use, so a syntax error in one of them stops the run at once, before the files after it are read.

- **G5.3** A *syntax error* ends the run at once, with that one error: the first one of the file, in the order of its text. This includes a token that the IDL does not have, such as `/*`, `#define` or `[`. It is the last message of the run. Before it come the messages for files that can't be used (G5.2), and for an enum or a struct with nothing between its braces (R6.6, R6.30), which does not stop the parser.
- **G5.4** A declaration that breaks any other rule is reported, with the first rule that it breaks, and *given up*: the run goes on with the next declaration, so one run reports the broken declarations of all the files. A declaration that uses one that was given up is given up too, with no message of its own: one mistake gives one message.

  *Informative.* A declaration gets one message, also when it breaks two rules: a struct with two bad fields is reported for the first. The second shows in the next run.
- **G5.5** A rule that the specification states with SHOULD gives a *warning*, and the run goes on: a file that R4.12 advises against, and an array that is the element of another array and has no typedef (R6.43). `--werror` makes a warning fail the run.

### 5.2 Rules that this document adds

- **G5.6** Inside an enum, a name that is written on its own refers to an earlier enumerator of that enum, if there is one of that name (R5.12), and to a constant otherwise.
- **G5.7** The generator accepts 64 levels of parentheses and of `ARRAY(…)` inside one another, counted together. More is a syntax error.

### 5.3 Diagnostics

- **G5.8** A diagnostic has this form, which compilers use, so that an editor can jump to the place:

  ```
  <file>:<line>:<column>: <error or warning>: [<rule>] <text>
  <line number> | <the line of the IDL file>
                | <a caret under the place>
  ```

  `<file>` is the path as it was given to the generator. `<rule>` is the rule of the specification that the file breaks (2.1 of the specification), or a rule of this document, such as `G4.6`. A few messages have no rule: an include of a file that is not given (G4.4), a file that can't be read (G5.2), and a syntax error that no rule is about, such as a parameter list with no comma between two parameters. A diagnostic about the run or about a whole file, and not about a place in a file, starts with `widl_gen:` in place of the file and the place, and has no line of a file under it: `widl_gen: error: can't read 'cobalt/wasm/idl/speaker.widl': No such file or directory`.

*Example.* One run on a file with four broken declarations, whose name is not that of its interface. The file is made up for this example, and so are the files of the next two: the source tree has no `tuner.widl`, `amplifier.widl` or `mixer.widl`.

```
cobalt/wasm/idl/tuner.widl:8:3: error: [R6.31] the type of a field is a scalar type, string, an array type or a struct; not a callback type or void
    8 |   TuneCallback on_tune;
      |   ^~~~~~~~~~~~
cobalt/wasm/idl/tuner.widl:13:10: error: [R6.8] two enumerators of one enum can't have the same value: 'IDLE' is 0 too
   13 |   BUSY = 0,
      |          ^
cobalt/wasm/idl/tuner.widl:16:15: error: [R7.2] a result is void or a scalar type: an integer type, a float type, bool or an enum
   16 | MODULE_IMPORT string get_name(uint32_t station);
      |               ^~~~~~
cobalt/wasm/idl/tuner.widl:17:68: error: [R5.18] the C++ glue of 'set_labels' would have two variables named 'labels_wire_': one for 'labels_wire', and one for 'labels'
   17 | MODULE_IMPORT void set_labels(ARRAY(string) labels, ARRAY(uint8_t) labels_wire);
      |                                                                    ^~~~~~~~~~~
cobalt/wasm/idl/tuner.widl:3:11: warning: [R4.12] 'cobalt/wasm/idl/tuner.widl' declares 'radio': a file should contain one interface, and have its name
    3 | interface radio {
      |           ^~~~~
```

A syntax error, which stops the run:

```
cobalt/wasm/idl/amplifier.widl:5:3: error: [R6.32] expected ';' after a field, found 'double'
    5 |   double volume;
      |   ^~~~~~
```

An include of a file that the generator was not given:

```
cobalt/wasm/idl/mixer.widl:2:10: error: 'cobalt/wasm/idl/drm.widl' is included, but is not in the list of IDL files given to the generator
    2 | #include "cobalt/wasm/idl/drm.widl"
      |          ^~~~~~~~~~~~~~~~~~~~~~~~~~
```

## 6. What is written, for every output

- **G6.1** *All or nothing.* The generator makes every output of the run in memory, formatter included, before it writes the first file. If anything fails, it writes nothing.
- **G6.2** *Deterministic.* The output depends only on the IDL files, on the options, on the order in which the files are given (G4.5) and on the version of the formatter. It has no date, no path of the machine and no name of a user: the year of the licence comment (G6.5) is a part of the generator's own text, and not the year of the run. Two runs with the same input give the same bytes. A check that compares generated files with what a new run writes depends on it.
- **G6.3** *Files.* A generated file is UTF-8 text with `\n` line ends. R16.1 and R17.1 say which files are written.
- **G6.4** *Layout.* The C++ files are laid out by `clang-format` with the style of the Chromium tree, its `.clang-format`. The Rust files are laid out by `rustfmt` with the `.rustfmt.toml` of the Chromium tree, which has lines of 100 columns and `use_small_heuristics = "Max"`, and for the 2021 edition (R17.7): the generator gives `rustfmt` the edition itself, whatever the file says.

  The caller gives the formatters and their files with options (G3.1). A run without them leaves the code as the emitters write it, one statement on each line, which compiles and is not meant to be read. Generated code that is checked in, or that a document shows, is laid out.

  A laid-out file is one that its formatter leaves as it is. So a checked-in generated file passes the format check of the tree as a hand-written file does, and someone who runs a formatter over the tree does not change it. (Checked on the generated files of the source tree, and on those of `zoo` and of `wide` (13.2): `clang-format` and `rustfmt` give each of the 69 files back unchanged, and `gn format` each of the three `sources.gni` of the IDL generator, and the one of the engine generator.)

  *Informative.* The examples of generated code in the three documents are parts of laid-out files: of the checked-in files of `cobalt/wasm/gen/`, or of files that the generators write in the same way for an interface that is not in the source tree, such as `app` (10.2 of the specification). So an example breaks its lines where the file does.
- **G6.5** *The first comments.* A generated C++ or Rust file starts with the copyright header that the hand-written files of `cobalt/` have, as `//` comments, and then a blank line: `Copyright 2026 The Cobalt Authors. All Rights Reserved.` and the notice of the Apache License 2.0. The header is fixed text of the generator, year included (G6.2), and there is no option for it: the `cpplint` of the tree asks for it in every C++ file.

  Then a file of the IDL generator has a comment that says which IDL file it is generated from, what it is, and, in C++, "Do not edit". In Rust it is a `//!` comment.

  That comment ends with a paragraph of its own, which tells a reader how the file is changed: `To change this file, change the IDL file and run cobalt/wasm/tools/regen.py.` A file that is generated from all the IDL files, which `lib.rs`, `sources.gni` and the files of the engine generator are, has `the IDL files` there. The path of the script is fixed text of the generator too.

  The three C++ files of the engine generator have two comments after the header, in the other order. The first says that the engine generator for V8 has generated the file from the binding description, and "Do not edit", and it ends with the paragraph on how the file is changed. The second, after a blank line, says what the file is. `cobalt/wasm/gen/v8/v8_export_binding.cc` starts so.

  `sources.gni` has the header and then one comment, with `#`: the one of the IDL generator and the one of the engine generator. The comment says what the file is and "Do not edit", and ends with the paragraph on how the file is changed. The binding description has no comment at all: JSON has none.

  The start of `cobalt/wasm/gen/host/system_host.h`:

  ```cpp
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

  // Generated from system.widl. The host API of the interface `system`: its
  // constants and types, and the functions that host code implements (imports)
  // and calls (exports). Do not edit.
  //
  // To change this file, change the IDL file and run
  // cobalt/wasm/tools/regen.py.

  #ifndef COBALT_WASM_GEN_HOST_SYSTEM_HOST_H_
  #define COBALT_WASM_GEN_HOST_SYSTEM_HOST_H_
  ```
- **G6.6** *Comments of the IDL files.* The generator carries these comments into the files that people read, `<interface>_host.h` and `<interface>.rs`, as `//` comments with the text unchanged:

  | Comment in the IDL file | Goes |
  |---|---|
  | the `//` lines right above a declaration, an enumerator or a field, with no blank line between | above what is generated for it |
  | a `//` comment after a constant, a typedef, an enumerator or a field, on the same line | after what is generated for it, on the same line |
  | the `//` lines right above `interface` | in `<interface>_host.h`, into the first comment of the file, before its last paragraph (G6.5); in `<interface>.rs`, into a `//` comment of its own, after the `//!` comment |
  | any other comment: at the start of a file, between declarations with blank lines around it, inside a parameter list | nowhere |

  A name of the IDL in a comment stays as it is written: `TICKET_INVALID` in the comments of `drm.widl`, not `COBALT_DRM_TICKET_INVALID`. The formatter can break a comment line that is too long for the file: the Chromium tree's `.rustfmt.toml` has `wrap_comments`. A comment above a typedef of a variable-length array, which has no generated type (R16.9, R17.8), goes nowhere. Comments go by lines: of two fields or enumerators that are written on one line, both get the comment lines above that line, and only the last one gets the comment after it.

  *Example.* `cobalt/wasm/idl/runtime.widl` has two comment lines right above `interface runtime`. They are in the first comment of `cobalt/wasm/gen/host/runtime_host.h`, before `To change this file`, and in a `//` comment after the `//!` comment of `cobalt/wasm/gen/guest/runtime.rs`.
- **G6.7** *Echoes.* Above the code for an import, an export or a callback type, a generated file has the declaration as a comment: the *echo*. It is the declaration on one line, with single spaces. If that is longer than 80 columns, it is broken after commas of the parameter list, and the next lines start under the first parameter. If a parameter does not fit there, the parameter list starts on the next line, four columns in. If a parameter does not fit there either, the echo is broken between words, wherever a parameter ends: that is the last resort. So no line of an echo is longer than 80 columns, and a formatter leaves it as it is, unless one word of the declaration is too long for a line, or the declaration up to its `(` is.

  The files with echoes are `<interface>_host.h`, `<interface>_glue.cc`, `<interface>.rs` and `<interface>_glue.rs`. The raw files, `_raw.h` and `_raw.rs`, have no echoes and none of the comments of G6.6. The functions of `runtime` have no echoes either: outside the raw files, the only generated code for them is that of the run functions in `runtime_glue.rs` (R17.43), which has one comment above them all.

  *Example.* The echo of `get_audio_configuration` in `cobalt/wasm/gen/host/media_host.h` has its parameters on the next line. From `system_host.h` of the same directory, an echo of one line, and one that is broken under the first parameter:

  ```cpp
  // typedef void TimerCallback();
  // ...
  // MODULE_IMPORT Handle set_timer(uint32_t delay_ms, bool repeat,
  //                                TimerCallback callback);
  ```

## 7. The C++ files

Chapter 16 of the specification defines the content of the three C++ files of an interface. This chapter adds what a generator has to decide beyond it.

- **G7.1** *The frame of a file.* A header has an include guard that is made from its path: `COBALT_WASM_GEN_HOST_SYSTEM_HOST_H_` for `cobalt/wasm/gen/host/system_host.h`. A header that has no content has no include guard: it is its first comments (G6.5), and nothing else. The raw header of an interface that has constants only is such a file, and so is its glue file. A file includes what its own text uses, and nothing else:

  | Used in the file | Include |
  |---|---|
  | `offsetof`, `size_t` | `<stddef.h>` |
  | a fixed-width integer type | `<stdint.h>` |
  | `memset` | `<string.h>` |
  | `std::array`, `std::string_view` | `<array>`, `<string_view>` |
  | `base::span`, `base::RepeatingCallback`, `base::BindRepeating` | `base/containers/span.h`, `base/functional/callback.h`, `base/functional/bind.h` |
  | `WasmEnv`, `WasmEnvPtr` | `wasm_env.h` of the support code |
  | `Payload` | `payload.h` of the support code |
  | `wire::Pair` | `wire.h` of the support code |
  | `GuestValue`, `GuestArray`, `GuestString` | `guest_memory.h` of the support code |
  | a generated type of another interface | that interface's `_host.h` |
  | a wire struct of another interface | that interface's `_raw.h` |

  `UNSAFE_BUFFERS` is not in the table: a glue file has no include of its own for it. It gets the macro through `wasm_env.h`, which includes `base/compiler_specific.h`, and which every glue file that has content includes.

  A raw header includes the `_host.h` files of the interfaces whose types its wire structs use. A glue file includes the `_host.h` and the `_raw.h` of its interface, the `_raw.h` of every interface that has a wire struct it converts, and `runtime_raw.h` if it runs a callback. It does not repeat the includes that these headers already have for the types of the API.
- **G7.2** *The order in `<interface>_host.h`:* the constants, types and callback types, in the order of the IDL file; then the imports; then the exports. Constants that follow one another are written with no blank line between them, and so are type aliases, unless one has a comment of its own.
- **G7.3** *The order in `<interface>_raw.h`:* the wire structs, in the namespace `wire`; then, in the namespace `raw`, the imports and then the exports.
- **G7.4** *The order in `<interface>_glue.cc`:* in an unnamed namespace, the `GuestValue` overloads (R16.36), then the `ToWire` functions (R16.41), then the functions that callbacks run (R16.39), each group in the order in which the IDL files declare the types; then, in the namespace `raw`, the raw functions of the imports; then the functions of the exports.

  *Informative.* A glue file has these functions also for an indirect struct or a callback type that another interface declares (R16.36, R16.39, R16.41). Why `RunC` is in each glue file that binds the callback type, and not once, in the glue file of the interface that declares it: a callback type that no import of its interface takes would get a function that nothing calls, which a compiler reports. A callback type of another interface needs a function that the file which binds it can see. One `RunC` for each callback type, in the glue file of its interface and declared in a header, was looked at and not taken: the raw header would get declarations with host types, `runtime` has no glue file for a callback type of its own (R16.8), and `GuestValue` and `ToWire` are already defined in each file that uses them.
- **G7.5** *Constants.* A constant is written as the value that the front end has computed, not as its expression (R6.19):

  | Type | C++ | Rust |
  |---|---|---|
  | an integer type | the decimal number. A value above 2⁶³ − 1 has the suffix `u`. −2⁶³ is written `(-9223372036854775807 - 1)`, because C++ has no literal for it. | the decimal number |
  | `double` | the shortest decimal text that gives the value back, with a `.` or an exponent in it: `0.25`, `1.0`, `1e+17` | the same text |
  | `float` | the shortest decimal text that gives the `float` back, with the suffix `f`: `0.1f` | the same text, without the suffix |
  | `string` | the literal, in double quotes | the same |

- **G7.6** *The list of the files.* With `--sources-gni-out=FILE`, the generator writes a GN file that has one list: every generated C++ file of the run, sorted by name, each as a path from the root of the source tree, which is `//` and the directory of `--gen-include-dir`. The name of the list is that directory in lower case, with one `_` for every run of other characters than letters and digits, without a `_` at its end, and then `_sources`: `cobalt_wasm_gen_host_sources` with the default. A `BUILD.gn` file imports the file and takes the list as the sources of its target, so a new interface needs no change to it. The file starts with the comments of G6.5, and is written as `gn format` leaves it.

  So that the path and the name are valid in GN, in an `#include` line and in an include guard, the directory of `--gen-include-dir` MUST be a path from the root of the source tree: its parts, with one `/` between two of them, have letters, digits, `_`, `-` and `.` only; the first part starts with a letter, and every other part with a letter, a digit or `_`. So the path does not start with `/`, and it has no part `.` or `..`. A part can have a `.` inside, as in `alt/v1.0`. A `/` at its end is dropped. The IDL generator refuses another value, and the same holds for its `--core-include-dir`, and for the three options of this kind of the engine generator (G10.1).

  The option does not need `--host-out-dir`: the names of the files depend only on the interfaces. The engine generator has the same option, for its own files (G12.6).

*Example.* `cobalt/wasm/gen/host/sources.gni` is this file for the IDL files of the source tree: its list, `cobalt_wasm_gen_host_sources`, has 17 files.

*Example (informative).* R16.35 and R16.38 name the variables that the glue has for an array whose elements are not plain, at every depth. No interface of the source tree has an array of arrays. This is what the generator writes, with the formatter of the source tree, for an array of arrays of strings of the test interface `zoo` (`cobalt/wasm/tools/widl/testdata/zoo/zoo.widl`, 13.2): `MODULE_IMPORT void set_names(Names names, NameLists groups, ...)`, where `NameLists` is `ARRAY(ARRAY(string))`. The part of its raw function for `groups`:

```cpp
base::span<const wire::Pair> groups_wire_;
if (!GuestArray(env, groups, groups_count, &groups_wire_)) {
  return;
}
auto* groups_data_ = static_cast<base::span<const std::string_view>*>(
    env.import_arena().Allocate(groups_wire_.size() *
                                sizeof(base::span<const std::string_view>)));
base::span<base::span<const std::string_view>> groups_ =
    UNSAFE_BUFFERS(base::span<base::span<const std::string_view>>(
        groups_data_, groups_wire_.size()));
for (size_t i0_ = 0; i0_ < groups_wire_.size(); ++i0_) {
  base::span<const wire::Pair> groups_wire1_;
  if (!GuestArray(env, groups_wire_[i0_].address, groups_wire_[i0_].count,
                  &groups_wire1_)) {
    return;
  }
  auto* groups_data1_ =
      static_cast<std::string_view*>(env.import_arena().Allocate(
          groups_wire1_.size() * sizeof(std::string_view)));
  base::span<std::string_view> groups1_ = UNSAFE_BUFFERS(
      base::span<std::string_view>(groups_data1_, groups_wire1_.size()));
  for (size_t i1_ = 0; i1_ < groups_wire1_.size(); ++i1_) {
    if (!GuestString(env, groups_wire1_[i1_].address,
                     groups_wire1_[i1_].count, &groups1_[i1_])) {
      return;
    }
  }
  groups_[i0_] = groups1_;
}
```

And the same type in an export, `on_names`:

```cpp
auto* groups_ = static_cast<wire::Pair*>(payload_.AllocateArray(
    groups.size(), sizeof(wire::Pair), &header_->groups));
for (size_t i0_ = 0; i0_ < groups.size(); ++i0_) {
  auto* groups1_ = static_cast<wire::Pair*>(payload_.AllocateArray(
      groups[i0_].size(), sizeof(wire::Pair), UNSAFE_BUFFERS(&groups_[i0_])));
  for (size_t i1_ = 0; i1_ < groups[i0_].size(); ++i1_) {
    UNSAFE_BUFFERS(groups1_[i1_]) = payload_.AppendString(groups[i0_][i1_]);
  }
}
```

## 8. The Rust files

Chapter 17 of the specification defines the content of the Rust files. This chapter adds what a generator has to decide beyond it.

- **G8.1** *`use` lines.* R17.3 asks for a `use` line for each thing of another file that a generated file uses, and for nothing else: the binding crate is built with warnings as errors, and an unused `use` is a warning. The generator writes the lines for `core` first, then those for the crate, each group sorted by path, with the names of one module in one line.
- **G8.2** *`lib.rs`.* The modules of the support code come from the option `--rust-support-modules`, so that the caller decides which files the support code has. They are the modules of the support code that R5.19 keeps the names of the interfaces apart from. `lib.rs` declares them in the order of their names, each with `#[allow(dead_code)]`, and then the three modules of each interface that has declarations, in the order of the interfaces' names (R17.2).

  Without `--rust-support-dir`, the support files are in the directory of `lib.rs`. With `--rust-support-dir=PATH` they are in another directory, which R17.2 allows, and the declaration of each support module also has the attribute `#[path = "PATH/<module>.rs"]`. `PATH` is written into a Rust string as it is, so it has `/` between its parts; a `/` at its end is dropped. The generator refuses a `PATH` that can't be written so: one that has a `"`, a `\`, or a character that is not printable, such as a tab. `PATH` is a path from the directory of `lib.rs`: the generator also refuses one that is empty, and one that starts with `/`, which would be a path of the machine (G6.2). The name of a module in the crate does not change with it, `crate::wire` either way, so no other generated file depends on the option.

  For example, with the hand-written support files in `cobalt/wasm/guest/` and the generated files in `cobalt/wasm/gen/guest/`, the option is `--rust-support-dir=../../guest`, and `cobalt/wasm/gen/guest/lib.rs` is the root of the binding crate. The support code then starts like this:

  ```rust
  // Support code. App code can't use it (R17.6). The interfaces of a build need
  // not use all of it.
  #[allow(dead_code)]
  #[path = "../../guest/callbacks.rs"]
  mod callbacks;
  #[allow(dead_code)]
  #[path = "../../guest/panics.rs"]
  mod panics;
  ```
- **G8.3** *The order in `<interface>.rs`:* as in the C++ header (G7.2): the constants and types in the order of the IDL file, the imports, and then the trait of the exports with the `pub use` of the macro.
- **G8.4** *The order in `<interface>_raw.rs`:* the layout checks of the structs, the checks of the enums, the block of the Wasm imports, and the Wasm exports.
- **G8.5** *The order in `<interface>_glue.rs`:* `from_raw` of each enum, `resolve` of each indirect struct, the callback types, the imports, and then the exports: the declarations of the app's functions, the glue functions, and the macro. In `runtime_glue.rs`, the registries and the glue functions of the run functions (R17.43) come after `resolve` and before the callback types.
- **G8.6** *`#[allow(dead_code)]` on `from_raw`* (R17.42). Generated code calls `from_raw` of an enum if the enum is the result of an import, or a scalar parameter of an export or of a callback type, in any interface of the run. Every other enum gets the attribute.

## 9. The binding description

Chapter 3 of the engine binding document defines the binding description: its members, and its `version`. This chapter adds what a generator has to decide beyond it:

- **G9.1** The IDL generator writes the `version` 1 (E3.1). A change of the format that an engine generator has to know about gets the next number.
- **G9.2** `raw_header` is the path of `<interface>_raw.h` under the directory of `--gen-include-dir`. With the default that is `cobalt/wasm/gen/host/<interface>_raw.h`.
- **G9.3** The file is laid out with one function on each line, so that a change of one function is a change of one line.

*Example.* The start of `cobalt/wasm/gen/host/binding_description.json`. Its interfaces are in the order of G4.5: `runtime`, `drm`, `media`, `sample_store`, `player`, `system`.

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
        ...
```

# Part III. The engine generator for V8

## 10. Running it

```
v8_binding_gen.py --description=FILE --out-dir=DIR [options]
```

- **G10.1** The options are:

| Option | Meaning | Default |
|---|---|---|
| `--description=FILE` | the binding description to read | required |
| `--out-dir=DIR` | where the three files are written | required |
| `--sources-gni-out=FILE` | writes the list of the three files to `FILE`, for a `BUILD.gn` file (G12.6) | not written |
| `--gen-include-dir=DIR` | the directory of these three files, as an `#include` line has it: a path from the root of the source tree, as G7.6 says for the IDL generator | `cobalt/wasm/gen/v8` |
| `--engine-include-dir=DIR` | the directory of the engine layer for V8, in the same form | `cobalt/wasm/v8` |
| `--core-include-dir=DIR` | the directory of the C++ support code, in the same form | `cobalt/wasm/host/core` |
| `--clang-format=PATH`, `--clang-format-style=STYLE` | as for the IDL generator (G3.1) | not laid out; `Chromium` |

- **G10.2** The exit status is 0 if the files are written, 1 if the binding description is not one that the generator understands (G11.1), and 2 if the generator can't run. G6.1 to G6.5 hold for it too: all or nothing, deterministic, laid out by `clang-format`, and with the first comments that G6.5 gives for its files.

## 11. Reading the binding description

- **G11.1** The generator refuses a description that it does not understand in full, with a message that names the place, such as `interfaces[1].imports[0].params`. It refuses:
  - a file that can't be read or is not JSON, or whose `version` is missing or is not the number 1 (E3.2, G9.1);
  - an object with a member that E3.1 does not have, or without one that it has;
  - a name that is not a lower-case name (R5.1): the name of an interface, a Wasm name, the name of a raw function, or the name of a raw parameter. No such name ends in an underscore, so none clashes with a name that the generator adds (E3.3);
  - a name that the generator writes into C++ as an identifier, and that is a C++ keyword or a name that the generated functions use themselves (`env`, `uint32_t`, `uint64_t`, and the names that R5.15 lists after the keywords, `size_t` to `unix`). These are the Wasm name of an export, which is an enumerator of `V8Export`, the name of a raw function, and the name of a raw parameter. The name of an interface and the Wasm name of an import are in strings and in comments only: an import named `delete` is accepted, as the IDL accepts it;
  - two objects with the same interface `name`;
  - a raw function whose name does not start with the `namespace` of its interface and `_`. A raw function has the generated name of its import or export (R16.27, and 5.5 of the specification), so every real one does; the rule keeps out names that C++ has taken in other ways, such as the macro `offsetof`;
  - a `namespace` that is not `cobalt_` and the name of its interface (R12.1);
  - a `raw_header` that is not the path of a `.h` file under an include directory. The parts of such a path, with one `/` between two of them, have letters, digits, `_`, `-` and `.` only, and none starts with a `.`: so an absolute path is refused, and so is one with a part `.` or `..`. A part can have a `.` inside: `alt/v1.0/player_raw.h` is accepted, as is every `raw_header` that the IDL generator writes for a directory that it accepts (G7.6, G9.2);
  - a Wasm type other than `i32`, `i64`, `f32` and `f64`, in `params` or in `results`, or more than one result;
  - `raw_params` with another number of names than `params` has types, or two parameters of one function with the same name;
  - two imports with the same Wasm name in one namespace, two exports with the same Wasm name, or two functions with the same raw function.

## 12. What it writes

Part II of the engine binding document shows the three files, as informative text. For the engine generator they are normative: the generator writes these files, in this form.

- **G12.1** `v8_binding_table.h` has `V8Import`, the declaration of `GetV8Imports()`, the `enum class V8Export` with one enumerator for each export, named as the export's Wasm name, and `kV8ExportNames`. The exports are in the order of the binding description. For a description with no export, `kV8ExportNames` is a `std::array<const char*, 0>`.
- **G12.2** `v8_import_binding.cc` has, for each import, in the order of the binding description, a function in the namespace `fast` and one in the namespace `slow`, each with the name of the import's raw function, and then the definition of `GetV8Imports()`, with one row for each import. Both functions do the steps of E5.2. All fast functions come first, and then all slow ones.
- **G12.3** `v8_export_binding.cc` has the definition of each raw export function, in the order of the binding description. Each does the steps of E6.2 with `V8WasmEnv::ExportCall`.
- **G12.4** Each of the two `.cc` files includes `<stdint.h>`, and then, in one block: the raw header of every interface that has a function in the file, as the description names it; the binding table of `--gen-include-dir`; `v8_wasm_env.h` and `v8_wasm_values.h` of `--engine-include-dir`; and two headers of V8. For `v8_import_binding.cc` the interfaces are those with an import, and the headers of V8 are `v8/include/v8-fast-api-calls.h` and `v8/include/v8-function-callback.h`. For `v8_export_binding.cc` the interfaces are those with an export, and the headers of V8 are `v8/include/v8-local-handle.h` and `v8/include/v8-value.h`; this file also includes `wasm_env.h` of `--core-include-dir`, which `v8_import_binding.cc` does not. G10.1 has the defaults of these options. `v8_binding_table.h` includes `<stddef.h>`, `<array>`, `base/containers/span.h`, and the two headers of V8 that `v8_import_binding.cc` includes.
- **G12.5** The generated code uses these names of the hand-written engine layer, and no other. A change to one of them is a change to the generator.

| Name | Used for |
|---|---|
| `V8WasmEnv::FromOptions(options_)` | steps 1 to 3 of E5.2 in the fast function of an import: the env, or null |
| `V8WasmEnv::FromV8Info(info_)` | the same in the slow function of an import |
| `ArgFromV8(context_, info_[i], &p)`, `SetResult(info_, value)` | the arguments and the result of an import, in its slow function |
| `V8WasmEnv::ExportCall call_(env, V8Export::<name>)`, `call_.isolate()`, `call_.Run`, `RunI32`, `RunI64`, `RunF32`, `RunF64` | a raw export function |
| `ArgToV8(call_.isolate(), p)` | the arguments of an export |

*Informative.* The names that find the env, and the class of an export call, are constants of `v8_binding/emit.py`, in one place. The engine layer changed these names twice while the generator was written, and each time the generated code changed in one line of every function, and nothing else did.

- **G12.6** With `--sources-gni-out=FILE`, the generator writes a GN file with one list, as G7.6 says for the IDL generator: the three files, sorted by name, each as a path from the root of the source tree. With the default of `--gen-include-dir` the list is `cobalt_wasm_gen_v8_sources`. The files are always the same three; the list is there so that a `BUILD.gn` file names no generated file itself.

*Example.* The slow function of the import `cobalt_system.set_timer`, from `cobalt/wasm/gen/v8/v8_import_binding.cc`:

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

Its fast function, in the same file, gets the env with `V8WasmEnv::FromOptions(options_)` and calls the raw function. The slow function of `cobalt_player.get_info` has the parameter `info` of the binding description next to its own `info_`: a name that the generator adds ends in an underscore, and no name of the description does (G11.1).

No export of the source tree has a result: `cobalt/wasm/gen/v8/v8_export_binding.cc` has the run functions only. This raw function is from the `v8_export_binding.cc` that the generator writes when `app` (10.2 of the specification) is among the IDL files:

```cpp
// cobalt_app_on_deep_link: [i32] -> [i32]
uint32_t cobalt_app_on_deep_link(WasmEnv& env, uint32_t payload_size) {
  V8WasmEnv::ExportCall call_(env, V8Export::cobalt_app_on_deep_link);
  v8::Local<v8::Value> args_[] = {
      ArgToV8(call_.isolate(), payload_size),
  };
  return call_.RunI32(args_);
}
```

# Part IV. Tests *(informative)*

## 13. How the generators are tested

### 13.1 The tests of the scripts

Each generator has its tests in its own folder: the test code in `tests/`, and what the tests read in `testdata/`. So the tests of the IDL generator are in `cobalt/wasm/tools/widl/tests/`, and those of the engine generator for V8 in `cobalt/wasm/tools/v8_binding/tests/`. The tests need Python only: no formatter, no compiler, no network. Each file is run by itself, as `python3 widl/tests/lexer_test.py` from `cobalt/wasm/tools/`, and all the files of one generator with `python3 -m unittest discover -s widl/tests -p '*_test.py'` or with `-s v8_binding/tests`.

There is one test file for each step of a generator. The tests of the two generators share nothing.

In `widl/tests/`:

| File | Tests | What it tests |
|---|---|---|
| `lexer_test.py` | 12 | `widl/lexer.py` alone: the tokens and their places, numbers, strings, `#include`, the comments that are kept, line ends, the place of the end of the file, and the tokens that the IDL does not have |
| `parser_test.py` | 13 | `widl/parser.py` alone: the forms of names (R5.1, R5.2), the node of each kind of declaration, the type of a constant with its place, expressions and their precedence, arrays inside arrays, the 64 levels of G5.7, syntax errors, and which comments a declaration gets |
| `analyzer_test.py` | 25 | `widl/analyzer.py`: the order of the files (G4.5), names, constant expressions, constants whose type is a typedef (R6.13), layouts, Wasm types, signatures of callback types, headers of payloads, generated names, and that a broken declaration is given up with one message (G5.4) |
| `rule_cases_test.py` | 305 | every case of `testdata/errors/` and `testdata/ok/`, through the whole front end (13.2): one test for each case, and one that the cases are found |
| `emit_cpp_test.py` | 23 | the C++ text: the glue of one small interface, function by function (16.9 of the specification); the frame and the includes of a file (G7.1), the order (G7.2 to G7.4), `alignas(8)` (R16.11), constants (G7.5), the variables of nested arrays (R16.35, R16.38), comments and echoes (G6.6, G6.7); the first comments of every file (G6.5); `sources.gni` (G7.6) |
| `emit_rust_test.py` | 17 | the Rust text: the glue of the same small interface, function by function (17.8 of the specification); `use` lines (G8.1), `lib.rs` (G8.2), the order (G8.3 to G8.5), the closure `f_` and its result (R17.39), `from_raw` (G8.6), types of `runtime` (R17.43); the first comments of every file (G6.5); `lib.rs` with the support files in another directory (G8.2) |
| `emit_description_test.py` | 5 | the binding description: the raw parameters of strings, arrays and payloads, `version`, the order, the interfaces that are left out, `raw_header`, one function on each line (chapter 9); no comment (G6.5) |
| `widl_gen_test.py` | 15 | the command line: the options, the exit status (G3.3), a run that only checks (G3.2), all or nothing (G6.1), `--werror`, `--interfaces`, the formatter options with a stand-in for a formatter, and that the output is the same for two runs (G6.2); the order of the input files: every order gives the same files where the includes fix the order of the interfaces, as in `zoo` and in `wide`, and between files of which neither includes the other it changes only what follows the order of the IDL files (G4.5), which is the order of the interfaces in the binding description, and the order of the functions of G7.4 in a glue file; `--sources-gni-out` and `--rust-support-dir`; what the include directories can be (G7.6) |

In `v8_binding/tests/`:

| File | Tests | What it tests |
|---|---|---|
| `description_test.py` | 18 | `v8_binding/description.py` alone: each thing that it refuses (G11.1), with the place that the message names, and what is near to it and is accepted |
| `emit_test.py` | 7 | `v8_binding/emit.py` alone: the three files (G12.1 to G12.5): the table, the fast and the slow function of an import, the function of an export, the includes; `sources.gni` (G12.6) |
| `v8_binding_gen_test.py` | 14 | the command line: the options and the exit status (G10.1, G10.2), the formatter option with a stand-in for a formatter, all or nothing, the same output for two runs, and one run from a description to the three files; `--sources-gni-out` (G12.6); what the include directories can be (G7.6) |

`testing_util.py` and `v8_testing_util.py` have what the test files of one generator share. The result on the scripts in the tree: 415 tests of the IDL generator and 39 of the engine generator, all pass, in about 3 seconds, with Python 3.13 and with the Python 3.11 of the Chrobalt tree. A test of a test: 48 small breaks were made in copies of the scripts, at least one for each test file, and each made a test fail.

**No generated code is stored for the tests.** A test that needs the output of a generator makes it in a temporary directory, checks the text that the rule is about, and removes the directory. There are no golden files: a change of the output does not show as a difference of a stored file. Where generated code is checked in, it shows as a difference of those files. For a construct that only a test interface has, it shows only if a test looks at that text. The tests of the two emitters therefore have the whole glue of one small interface in their own code, function by function: an import with a string, an array, `T*`, `ARRAY(T)*`, an enum and a callback, and exports with and without a payload.

**The tests of the engine generator read hand-written binding descriptions**, in `v8_binding/testdata/` and in the test code. They never run the IDL generator: the binding description is the whole contract between the two (G1.2). No test runs one generator on the output of the other. `regen.py`, which does that for the source tree, has no tests of its own: it only runs the two scripts.

### 13.2 What the tests read

| In `widl/testdata/` | Content |
|---|---|
| `errors/` | 278 cases: one small IDL file, or a directory of them, for each thing that the IDL generator refuses or warns about. The file says in comments which diagnostics it expects (`// expect: 12: error: [R6.30]`): the line, error or warning, and the rule. The run has to give exactly these, each as often as it is expected. A case with no such comment fails. |
| `ok/` | 24 cases that are close to an error and have to be accepted, with no diagnostic |
| `runtime.widl` | the `runtime` that a case includes, if it has none of its own |
| `zoo/` | `runtime.widl`, `shapes.widl` and `zoo.widl`: the constructs of the IDL that a small example does not have (below) |
| `wide/` | `runtime.widl` and `wide.widl`: every way in which a 64-bit number can be a member (R16.11) |

`v8_binding/testdata/` has two binding descriptions, written by hand. `examples_description.json` has three interfaces that are made up for the tests, `runtime`, `player` and `demo`: its `player` is not the interface of the source tree. `matrix_description.json` has every Wasm type as a parameter and as a result, interfaces with imports only, with exports only and with no function, and names that are near to the names that the generator adds.

The error cases cover 76 rules of the specification, which is every rule that a message of the generator cites, and the two rules of this document that a message cites: G4.6 and G5.7. The rules of chapters 4 to 8 that have no error case are those that an IDL file can't break: rules on how values are passed when the program runs (such as R6.3, R6.10, R6.38, R7.13 to R7.15), rules on what an author means (R6.11, R6.28), and R4.2.

Two more error cases are not files of `errors/`: one with a carriage return in a comment, and one that is not UTF-8 (R4.1). The pre-commit hooks of Cobalt would change such files. `rule_cases_test.py` has their bytes in its own code, and writes them into a temporary directory when it runs. So there are 280 error cases in all: 278 that are stored, and 2 that the test makes.

`zoo` has:

- arrays of arrays, two and three levels deep, of strings, of plain elements and of indirect structs, as parameters of imports and of exports and as fields;
- every type as a result: signed and unsigned, 32 and 64 bits, `float`, `double`, `bool`, an enum;
- every form of `*`: a number, a `bool`, an enum, a fixed-size array, a plain struct, a typedef, and buffers of structs, of numbers and of enums;
- fixed-size arrays and plain structs by value, in both directions;
- constants of every type, with every operator, and with the smallest value of each signed integer type and the largest of each unsigned one;
- typedefs of typedefs, of fixed-size arrays and of variable-length arrays;
- callback types with scalar parameters of every Wasm type, one with a parameter named `f`, one with more parameters than `MAX_CALLBACK_PARAMS`, two with payloads that hold nested arrays and indirect structs, and one that another interface declares;
- an enum with the value 2³¹, and one with the value 2³² − 1.

`wide` has `int64_t`, `uint64_t` and `double` after 32-bit and 1-byte members; typedefs of them, and typedefs of typedefs; fixed-size arrays of them, also inside one another; structs that have such members only inside another struct, or inside an array of structs; an indirect struct with them; and exports and callback types whose payload headers have them.

The IDL files of the source tree, and the `app.widl` of 10.2 of the specification, are not among the files that the tests read: where a test has an interface with one of their names, it is a small one of its own. The tests read no file of `cobalt/wasm/idl/` or of `cobalt/wasm/gen/`, and they do not compare anything with the code blocks of the three documents.

### 13.3 The generated code

The tests of 13.1 check what the scripts write, as text. Whether that text is right is checked by building and running it, which needs a C++ compiler, a Rust compiler and a Wasm engine. Such tests exist for `zoo` and `wide`, and are not in the tree yet. The support code that they need is: `cobalt/wasm/host/core/` for C++, and `cobalt/wasm/guest/` for Rust. The test interfaces of 13.2 are not among the IDL files of the product, so their generated code needs tests of its own.

### 13.4 What a change to a generator has to pass

1. The tests of 13.1, with no failure.
2. A new rule or a new refusal has an error case, and an `ok` case next to it. A change of what an emitter writes has a test in the file of that emitter.
3. The generated C++ and Rust of `zoo` and of `wide` build with warnings as errors, and the tests of 13.3 pass. The C++ is also compiled for 32-bit x86, and its tests are run as 32-bit x86 programs (R16.11).
4. Where generated code is checked in, it is generated again, with `regen.py`, and the files that change are part of the change. A change to a generator so shows what it does to the real interfaces.
5. The Python files are laid out by `yapf` with `cobalt/.style.yapf`, and `pylint` with the tree's `.pylintrc` reports nothing: the pre-commit hooks of Cobalt ask for both.
