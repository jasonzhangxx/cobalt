# Cobalt Wasm IDL

Cobalt runs an app that is compiled to WebAssembly. Cobalt is the *host*, written in C++. The app is the *guest*, written in Rust. The Cobalt Wasm IDL is the language in which the functions and the data types that cross between the two are declared, once. Generators read the IDL files and write the code of both sides, so that host code and app code call each other with ordinary C++ and Rust types.

**An IDL file** looks like C declarations:

```c
interface player {

typedef uint32_t handle;
struct info { int64_t position; double volume; uint32_t flags; };
typedef void error_callback(uint32_t code, string message);

MODULE_IMPORT handle create(string surface_token, error_callback on_error);
MODULE_IMPORT bool get_info(handle player, info* info);
MODULE_EXPORT void on_suspend(bool will_resume);

}
```

**What crosses**

| | Declared as | Implemented by | Called by |
|---|---|---|---|
| an import | `MODULE_IMPORT` | the host | the guest |
| an export | `MODULE_EXPORT` | the guest | the host |
| a callback | a parameter of an import, of a callback type | the guest, as a closure | the host, later |

The data types are integers, floats, `bool`, enums, strings, arrays and structs.

**How a call works**

- **Values.** A scalar crosses as a Wasm value. A string, an array or a struct crosses as bytes in the guest's memory, in a layout that Part III fixes.
- **From guest to host.** The guest passes addresses. The host checks every one, and uses the data where it is: nothing is copied.
- **From host to guest.** The host puts the arguments into one block, the payload. The guest copies it once, into memory that it chooses. The guest exports no function that allocates.
- **Lifetimes.** Arguments are borrowed: the receiver uses them until the call returns, and copies what it keeps.
- **Threads.** An instance runs on one thread, and the host never calls the guest while an import is running. What arrives later comes through a callback.
- **Faults.** A guest bug that the host detects is a fault. It ends the instance and nothing else: from then on every call does nothing, and returns the zero value.

**What is generated**

```
IDL files -> IDL generator -> host binding (C++)       Part IV
                           -> guest binding (Rust)     Part V
                           -> binding description -> engine generator -> engine binding
```

Host code and app code depend on the two bindings only. Only the engine binding knows the WebAssembly engine, such as V8.

**The documents**

| Document | Content |
|---|---|
| this document | the IDL, the wire ABI, the C++ host binding, and the Rust guest binding |
| the engine binding document | how the host binding is connected to an engine; the binding for V8; how a guest is instantiated in Cobalt |
| the IDL generator document | the tool that reads IDL files |

# Part I. Overview

## 1. Goals and scope

### 1.1 Goals
- **One declaration.** Every function and type that crosses between host and guest is declared once, in an IDL file. Both sides are generated from it.
- **Plain code on both sides.** Host code and app code use ordinary C++ and Rust types. They do not deal with Wasm values, addresses or layouts: the bindings do (Parts IV and V).
- **A wire ABI that is written down.** Part III defines every Wasm value and every byte that crosses, so each binding can be written, checked and tested against it without the other.
- **A low cost for each call.** Arguments are borrowed. The host uses the guest's data where it is (R12.5), and data for the guest is copied once, into memory that the guest chooses (13.4).
- **A guest bug does not damage the host.** The host checks every address that the guest passes (R12.9). A bug that the host detects is a fault: it ends the instance, and nothing else (chapter 15).
- **Host code does not depend on the engine.** Only the engine binding knows the WebAssembly engine.

### 1.2 Non-goals
- **Other languages.** The IDL and the wire ABI do not depend on C++ or Rust, but only these two bindings are specified.
- **Defence against a hostile guest.** The guest is an app that is built with the generated guest binding. The host's checks keep a guest bug from making the host read or write outside the guest's memory (R12.9), and end the instance when they find one (chapter 15). They do not cover every value: R12.10 and 15.3 list what the host does not check.
- **Calls that nest, and threads.** An instance runs on one thread (R7.14), and the host never calls the guest while an import is running (R7.15). A function gives its result when it returns: what arrives later is delivered through a callback.

### 1.3 Web IDL and WIT *(informative)*
Two existing interface languages were looked at. This document borrows from the way both are written, and uses neither.
- **Web IDL** declares interfaces for JavaScript. Its bindings pass JavaScript values, so a WebAssembly guest reaches them through the engine's JavaScript layer. The Cobalt Wasm IDL declares WebAssembly functions, and data with a fixed layout in the guest's memory.
- **WIT**, with the Canonical ABI of the WebAssembly component model, declares interfaces between components. Here the guest is a plain WebAssembly module (R14.1), and arguments are borrowed and used in place rather than copied to the other side. The guest exports no function that allocates memory for the host: it copies what the host sends into memory of its own choice (13.4).

## 2. Terms and conventions

### 2.1 Conventions
- **MUST**, **MUST NOT**, **SHOULD** and **MAY** mark normative rules. Each rule has a number, such as R4.1, which the IDL generator's error messages cite.
- Text marked *informative*, and every example, is not normative.
- A section is cited by its number, such as 13.4, and a rule as R13.9.

### 2.2 Terms

| Term | Meaning |
|---|---|
| host | Cobalt, which implements imports in C++ |
| guest, guest module | the *guest* is the app that Cobalt runs. It is written in Rust and compiled to one WebAssembly module, the *guest module*. |
| instance | one instantiated guest module; it runs on one thread |
| interface | a named group of declarations, written as an `interface` block (4.3) |
| import | a function the host implements and the guest calls |
| export | a function the guest implements and the host calls by name |
| callback | a guest closure that the guest passes to an import and the host calls later |
| IDL generator | the tool that reads IDL files and writes the host binding, the guest binding and the binding description (R16.2) |
| engine generator | a tool that reads the binding description and writes the code that connects the host binding to one engine. It reads no IDL file. The engine binding document defines it. |
| binding | the generated code of one side, with its support code: the *host binding* (Part IV) and the *guest binding* (Part V) |
| host code | the hand-written C++ code of Cobalt that implements imports, and calls exports and callbacks |
| app code | the hand-written Rust code of the guest |
| support code | hand-written code that a binding is built on, the same for every interface (16.2, 17.2) |
| glue | the generated code between the functions that host code or app code sees and the raw functions (16.9, 17.8) |
| raw function | a function whose parameters and result are the Wasm values of Part III (16.8). The Rust binding has raw items in the same role (17.7). |
| payload | the block of bytes that carries the arguments of an export or a callback (R13.9) |
| callback id | the number by which the guest passes a callback (R13.2) |
| signature | the letters that name the Wasm type of a callback type (R13.5) |
| fault | a guest bug that the host detects (15.1) |
| dead | what an instance is once the host has shut it down (15.2) |
| zero value | what a call returns when it can't reach the other side (R15.4) |
| engine | the software that runs a guest module, such as V8. The engine binding document defines the *engine layer* and the *engine binding*, which connect the host binding to it. |

## 3. Runtime model
This chapter gathers what the other parts say about how host and guest run together, and points to the rules. It adds no rule of its own yet.

### 3.1 Instances and threads
- An *instance* is one guest module that the host has instantiated (chapter 14). It has one memory (R14.1).
- An instance runs on one thread, the *instance's thread*: imports, exports and callbacks all run on it (R7.14). Host code on another thread posts a task to the instance's thread (R16.7, R16.23).
- *Informative.* In Cobalt, script in a dedicated worker asks for an instance, with `CobaltWebAssembly.instantiate()`, and a thread has one instance in its life. Script keeps the instance alive: the instance is dead once script has let go of it and the engine has collected it, and it is gone when the worker ends. Part III of the engine binding document describes this.

### 3.2 When each function may be called

| Function | Called by | When | Rules |
|---|---|---|---|
| an import | the guest | whenever guest code runs, but not while the guest module is instantiated. On a dead instance it does nothing. | R14.7, R15.5 |
| `take` | the guest | once, while the guest handles a call that has a payload | R13.13, R13.15, R13.16 |
| an export | host code | on the instance's thread, once the guest module is instantiated in full (E7.1 of the engine binding document), while no import of the instance is running and no other call from host to guest is in progress. On a dead instance the call does nothing. | R7.15, R15.6, R16.25, R16.26 |
| a callback | host code | as an export. The guest passes a callback to an import, and the host can run it only after that import has returned. Host code keeps it for as long as it wants; running a callback that the guest has dropped does nothing. | R7.15, R13.4, R13.8, R16.21 to R16.23 |

### 3.3 No re-entry
While an import is running, the host calls no export and runs no callback. It does so later, from a task on the instance's thread (R7.15). Three things follow:
- At most one call from host to guest is in progress, so `take` has one payload to serve (R13.15).
- The guest's memory does not change while an import runs, so host code can use the guest's data in place for the whole call (R16.16, R16.17).
- A function of host code that breaks the rule is a fatal error of the host (R16.23, R16.25).

### 3.4 Argument lifetimes
Arguments are borrowed. The receiver of a string, an array or a struct uses it until the call returns, and copies what it needs to keep (R7.13).

| Call | Who keeps the data, and how long |
|---|---|
| an import | The guest leaves its data in place and unchanged until the import returns (R12.5). Host code sees it there. |
| an export or a callback | Host code keeps its arguments valid and unchanged until the call returns (R16.25). The guest gets one copy, with `take` (13.4), which lives until the export or callback returns (R17.33). |

A callback itself is not an argument of this kind: host code keeps it after the import has returned (R16.22), and the guest decides how long its id stays in use (R13.4).

### 3.5 Faults and dead instances
A guest bug that the host detects is a fault (15.1). A fault is unrecoverable: the host shuts the instance down, and the instance is dead from then on (R15.1). On a dead instance every import does nothing (R15.5), the host does not call the guest (R15.6), and a call from host to guest that was in progress returns the zero value (R15.3). In the host binding, the weak pointer by which host code names an instance is null once the instance is dead (R16.6).

---

# Part II. The IDL

The IDL describes the functions and data types that cross between host and guest. Its syntax is based on C declarations, but an IDL file is not C source: only the IDL generator reads it.

## 4. Files and interfaces

### 4.1 IDL files
- **R4.1** An IDL file MUST have the extension `.widl`. It MUST be UTF-8 text, and outside comments it MUST contain only ASCII characters.
- **R4.2** IDL files are input to the IDL generator only. They MUST NOT be included in, or compiled as, C or C++ source.

### 4.2 What a file contains
- **R4.3** A file consists of includes (4.4), followed by one or more interface blocks (4.3).
- **R4.4** An interface contains declarations of these kinds:

| Declaration | Section |
|---|---|
| constant | 6.5 |
| enum | 6.4 |
| struct | 6.8 |
| typedef | 6.10 |
| callback type | 6.11 |
| import | 7.1 |
| export | 7.2 |

- **R4.5** Outside an interface block, a file MUST contain only includes and comments. Every declaration is inside an interface block.
- **R4.6** Every include MUST come before the first interface block.
- **R4.7** The only preprocessor line is `#include` (4.4). A file MUST NOT contain `#define`, `#if`, `#ifdef`, `#ifndef`, `#pragma`, include guards or `extern "C"`.

### 4.3 Interfaces
An *interface* is a named group of declarations. Its functions and types belong together, as those of a player do.
```c
interface player {

typedef uint32_t handle;

struct info {
  int64_t position;
  double volume;
};

MODULE_IMPORT handle create(string surface_token);
MODULE_IMPORT bool get_info(handle player, info* info);
MODULE_IMPORT void destroy(handle player);

MODULE_EXPORT void on_suspend(bool will_resume);

}
```
- **R4.8** An interface block consists of `interface`, the interface's name, and its declarations in braces. There is no `;` after the closing brace.
- **R4.9** An interface MAY have no declarations. The IDL generator then generates nothing for it.
- **R4.10** The interface name MUST be a lower-case name (R5.1).
- **R4.11** An interface has exactly one block. Two interface blocks MUST NOT have the same name, whether they are in one file or in different files given to the IDL generator.
- **R4.12** A file MAY contain more than one interface. A file SHOULD contain one interface and have that interface's name as its base name: `player.widl` holds `interface player`. The generated files are named after the interface, not after the IDL file (the IDL generator document).
- **R4.13** A name MUST be declared before it is used: earlier in the same interface, in an earlier interface of the same file, or in an included file.
- **R4.14** Each declaration belongs to the interface whose block contains it. Including a file does not move its declarations into another interface.

**What an interface becomes** *(informative)*

| In | An interface becomes | For `player` |
|---|---|---|
| the guest module | an import namespace, `cobalt_<interface>`, and the start of every export name | imports in the namespace `cobalt_player`; exports named `cobalt_player_…` |
| the generated C++ and Rust code | the start of every generated name | `cobalt_player_create`, `CobaltPlayerInfo`, `COBALT_PLAYER_KEY_ID_SIZE` |
| the IDL generator's output | a set of generated files, named after the interface | files named `player…` |

Chapter 5 defines how a name of one interface is used in another, and how the generated names are built.

### 4.4 Includes
```c
#include "cobalt/wasm/idl/runtime.widl"
```
- **R4.15** An include MUST name an IDL file, in double quotes, with the `.widl` extension. The angle-bracket form MUST NOT be used. C and C++ headers can't be included.
- **R4.16** A file MAY use the types, callback types, constants and enumerators declared in the files it includes, directly or indirectly.
- **R4.17** A file MUST NOT include itself, directly or indirectly.
- **R4.18** A file reached through more than one include is read once.

How the IDL generator resolves the path is defined in the IDL generator document.

### 4.5 Comments
- **R4.19** A comment starts with `//` and runs to the end of the line. Block comments (`/* */`) MUST NOT be used.

### 4.6 Built-in names
These names are part of the language. A file uses them without including anything, and nothing else can be given one of them (R5.20).

| Kind | Names |
|---|---|
| integer types | `int32_t`, `uint32_t`, `int64_t`, `uint64_t` |
| byte element type | `uint8_t` (array elements only, 6.2) |
| float types | `float`, `double` |
| boolean type | `bool` |
| text type | `string` |
| array types | `ARRAY` |
| no value | `void` |
| function markers | `MODULE_IMPORT`, `MODULE_EXPORT` |
| declaration words | `interface`, `typedef`, `struct`, `enum`, `const`, `#include` |

### 4.7 The `runtime` interface
`runtime` holds what every interface shares, and the functions that carry callback arguments between host and guest.
```c
// runtime.widl
interface runtime {

const uint32_t ABI_VERSION_MAJOR = 1;
const uint32_t ABI_VERSION_MINOR = 0;

// The most parameters that a callback passes as Wasm values.
const uint32_t MAX_CALLBACK_PARAMS = 5;

// Byte data.
typedef ARRAY(uint8_t) bytes;

struct size {
  uint32_t width;
  uint32_t height;
};

// Copies the payload of the call in progress into the guest's memory.
MODULE_IMPORT bool take(uint32_t dst, uint32_t size);

// One run function for each callback signature in use.
MODULE_EXPORT void run_vi(uint32_t id, uint32_t a0);

}
```
- **R4.20** The IDL files given to the IDL generator MUST declare an interface named `runtime`.
- **R4.21** `runtime` MUST declare the `uint32_t` constants `ABI_VERSION_MAJOR` and `ABI_VERSION_MINOR`. Together they are the version of the ABI that the IDL files describe. Chapter 9 will define how the version is used.
- **R4.22** `runtime` MUST declare the `uint32_t` constant `MAX_CALLBACK_PARAMS`, with a value of at least 1. It is the largest number of parameters that a callback type passes as Wasm values: a callback type with more parameters passes them in the payload (R13.9). A run function MUST NOT have more than that many parameters after `id`.
- **R4.23** A name declared in `runtime` can be used in every interface without a qualifier (chapter 5). The names are not built in: a file that uses one MUST include the file that declares `runtime`, directly or through another include (4.4).
- **R4.24** `runtime` MUST declare the import `take`, exactly as shown above. Section 13.4 defines what it does.
- **R4.25** For each callback signature in use (R13.5), `runtime` MUST declare a *run function*, named `run_<signature>`. It is an export. Its first parameter is `uint32_t id`, followed by one parameter for each letter of the signature after the first. Its result is given by the first letter.

| Letter | Type |
|---|---|
| `v` | `void` (result only) |
| `i` | `uint32_t` |
| `j` | `uint64_t` |
| `f` | `float` |
| `d` | `double` |

  The names of the parameters after `id` are free. A callback type whose signature has no run function is an error. A run function that no callback type uses is allowed.
- **R4.26** `runtime` MUST NOT declare any other import or export. It MAY declare constants, enums, structs, typedefs and callback types, as any interface does.

*Informative.* App code never calls `take` and never implements a run function. The generated guest binding does both, and the generated host code calls the run functions. Section 13.2 defines how a callback is run.

### 4.8 How names appear in the guest module (informative)
A guest is one WebAssembly module, built against all the IDL files. In that module:
- **An import has a two-part name.** WebAssembly requires this of every import: a first name, which its specification calls the "module name", and a second name within it. The first name is only a label. It does not refer to another Wasm module, and the IDL needs it for nothing else. This specification calls it the *import namespace*, and uses it to group the imports of one interface: the namespace is `cobalt_<interface>`, and the second name is the function's name. So `create` in the interface `player` is the import `create` in the namespace `cobalt_player`.
- **An export has a single name,** made of the same two parts: `cobalt_<interface>_<name>`. So `on_suspend` in the interface `player` is the export `cobalt_player_on_suspend`.

Part III defines this.

## 5. Names

### 5.1 Name forms
- **R5.1** A *lower-case name* is one or more words joined by single underscores. Each word consists of lower-case ASCII letters and digits, and the first word starts with a letter. So a name never starts or ends with an underscore, and never has two in a row. Examples: `message`, `key_id`, `h264_4k`.
- **R5.2** An *upper-case name* follows the same rule with upper-case letters. Example: `KEY_ID_SIZE`.

### 5.2 Required forms
- **R5.3** Each name MUST have the form below. A name needs no prefix or suffix, and does not repeat the name of its interface.

| Declared thing | Form | Example |
|---|---|---|
| interface | lower-case name | `player` |
| struct, enum, typedef, callback type | lower-case name | `info`, `state`, `error_callback` |
| import, export | lower-case name | `create` |
| field, parameter | lower-case name | `position` |
| constant, enumerator | upper-case name | `KEY_ID_SIZE`, `PRESENTING` |

### 5.3 Uniqueness
- **R5.4** The names declared in one interface (structs, enums, typedefs, callback types, constants, imports and exports) MUST all be different.
- **R5.5** An interface other than `runtime` MUST NOT declare a name that `runtime` declares.
- **R5.6** A name declared in an interface MUST NOT be the name of an interface.
- **R5.7** Enumerator names MUST be unique within their enum. Two enums MAY have enumerators with the same name.
- **R5.8** Field names MUST be unique within their struct, and parameter names within their function or callback type. A field or parameter MAY have the same name as a type: `info* info` is allowed.

### 5.4 Using a name
- **R5.9** A name written on its own refers to a declaration of the current interface. If the current interface has none, it refers to a declaration of `runtime`.
- **R5.10** A name of any other interface is written with that interface's name and `::`, as in `player::handle` and `player::KEY_ID_SIZE`. The interface MUST be declared earlier in the same file or in an included file (R4.13).
- **R5.11** The qualified form MUST NOT be used for a name of the current interface or of `runtime`. Each name has one way to be written.
- **R5.12** An enumerator is written with its enum's name and `::`, as in `state::PRESENTING`, or `player::state::PRESENTING` from another interface. Inside its own enum, an earlier enumerator is written on its own.

| Written in the interface `tv` | Refers to |
|---|---|
| `channel` | `channel`, declared in `tv` |
| `size` | `size`, declared in `runtime` |
| `player::handle` | `handle`, declared in `player` |
| `player::state::PRESENTING` | the enumerator `PRESENTING` of the enum `state` in `player` |

### 5.5 Generated names
- **R5.13** In the generated C++ and Rust code, the name of a declaration is built from the name of its interface and its declared name, as this table says. The names of `runtime` are built in the same way.

| Declared thing | Generated name | Example, in the interface `player` |
|---|---|---|
| struct, enum, typedef, callback type | `Cobalt<Interface><Name>` | `info` becomes `CobaltPlayerInfo`; `error_callback` becomes `CobaltPlayerErrorCallback` |
| import, export | `cobalt_<interface>_<name>` | `create` becomes `cobalt_player_create` |
| constant | `COBALT_<INTERFACE>_<NAME>` | `KEY_ID_SIZE` becomes `COBALT_PLAYER_KEY_ID_SIZE` |
| enumerator, in C++ | `COBALT_<INTERFACE>_<ENUM>_<NAME>` | `PRESENTING` of the enum `state` becomes `COBALT_PLAYER_STATE_PRESENTING` |
| enumerator, in Rust | `<Name>`, under the enum's type | `PRESENTING` of the enum `state` becomes `CobaltPlayerState::Presenting` |
| field, parameter | the name as written | `position` |

  The way a name is written in a pattern shows its form: `<interface>` is the name in lower case, `<INTERFACE>` in upper case, and `<Interface>` in CamelCase. CamelCase gives each word a capital first letter, puts its other letters in lower case, and removes the underscores: `key_id` and `KEY_ID` both give `KeyId`. The generated name of an export is also its Wasm export name (R13.1).
- **R5.14** Two declarations MUST NOT have the same generated name, and two enumerators of one enum MUST NOT have the same Rust name. For example:
  - `x` in the interface `a_b` and `b_x` in the interface `a` would both be `cobalt_a_b_x`;
  - the enumerator `NONE` of the enum `state` and a constant `STATE_NONE` in the same interface would both be `COBALT_PLAYER_STATE_NONE`;
  - the types `key_4k` and `key4k` of one interface would both be `CobaltPlayerKey4k`.

  A struct, enum, typedef or callback type MUST NOT be named `exports`: its generated name would be that of the Rust trait for the exports of its interface (R17.22). An enumerator MUST NOT be named `SELF`: its Rust name would be `Self`, which Rust does not accept as the name of a variant.

### 5.6 Names that can't be used
- **R5.15** A field or parameter name MUST NOT be a built-in name (4.6), such as `string`, a C++20 keyword or alternative token (such as `class`, `new`, `this`, `and`), or a Rust keyword, strict or reserved (such as `type`, `match`, `self`, `abstract`). It MUST NOT be `size_t`, `errno`, `stdin`, `stdout`, `stderr`, `linux` or `unix` either. These are no keywords, but a field or a parameter keeps its name in the generated C++ (R5.13): `size_t` is a type that the glue uses, `errno` and the three streams are macros of the C library, and `linux` and `unix` are macros that some compilers define.
- **R5.16** A parameter name MUST NOT be `env`, `base`, `std`, `host`, `raw` or `cobalt`. The generated C++ uses these names. A parameter of an export MUST NOT be named `payload_size` either: the raw function of an export uses that name for the payload size (R16.28).
- **R5.17** If an import has a `string` parameter named `p`, it MUST NOT have a parameter named `p_len`. If it has a variable-length array parameter named `p`, it MUST NOT have one named `p_count`. The raw function of the import uses those names (R16.28). An export or a callback type passes such a parameter in its payload (R13.9), so its raw function has no such names, and the rule does not apply to it.
- **R5.18** The C++ glue builds the names of its local variables from the names of parameters and fields (R16.33 to R16.41). Two local variables of one generated function MUST NOT have the same name. These are the variables of each function:

  | Generated function | Variables that it always has | Variables for a parameter or a field `p` |
  |---|---|---|
  | the raw function of an import | `import_scope_` | `p_`, unless `p` is a scalar without `*` or a callback. For an array whose elements are not plain also `p_wire_` and `p_data_`, and at depth *n* `p_wire<n>_`, `p_data<n>_` and `p<n>_` (R16.35). |
  | the function of an export | `instance_`, `export_scope_`, `payload_`, `header_` | for an array whose elements are not plain: `p_`, and at depth *n* `p<n>_` (R16.38) |
  | the function that a callback runs | those of an export, and `env_`, `id_` | as for an export |
  | `GuestValue` of an indirect struct | `in_` | for a field that is an array whose elements are not plain: as for an import |
  | `ToWire` of an indirect struct | `wire_` | for a field that is an array whose elements are not plain: as for an export |

  A function that has an array whose elements are not plain also has the loop indexes `i0_`, `i1_` and so on, one for each depth.

  *Examples of what this forbids.* `MODULE_IMPORT void f(ARRAY(string) tags, ARRAY(uint8_t) tags_wire);` has two variables `tags_wire_`. `MODULE_IMPORT void f(string import_scope);` has two variables `import_scope_`. `MODULE_EXPORT void g(ARRAY(string) payload);` has two variables `payload_`. `MODULE_IMPORT void f(ARRAY(string) i0);` has a variable and a loop index `i0_`. An export `g(string header, uint32_t instance)` is allowed: neither parameter gets a variable.
- **R5.19** An interface `x` has the Rust modules `x`, `x_raw` and `x_glue` in the binding crate (R17.2). The name of an interface MUST NOT be a Rust keyword. Each of its three modules MUST NOT have the name `lib`, `alloc`, `core` or `std`, or the name of a module of the support code (17.2). Two interfaces MUST NOT have a module of the same name: `foo` and `foo_raw` can't both be interfaces.
- **R5.20** A declared name MUST NOT be a built-in name (4.6). This holds for the name of an interface, a constant, an enum, an enumerator, a struct, a typedef, a callback type, an import and an export; R5.15 says it for fields and parameters.

## 6. Types

### 6.1 Kinds of type
| Term | Types |
|---|---|
| **scalar type** | an integer type, a float type, `bool` or an enum |
| **plain type** | a scalar type, a fixed-size array or a plain struct |
| **indirect type** | `string`, a variable-length array or an indirect struct |

- A plain value is self-contained: it has a fixed size and refers to no other memory.
- An indirect value refers to data stored outside itself.
- A struct is *plain* if every field has a plain type, and *indirect* otherwise.
- A typedef (6.10) has the kind of the type it names.
- A callback type (6.11) is neither plain nor indirect.

### 6.2 Integer and float types
| Type | Meaning |
|---|---|
| `int32_t`, `uint32_t` | 32-bit signed and unsigned integers |
| `int64_t`, `uint64_t` | 64-bit signed and unsigned integers |
| `float`, `double` | 32-bit and 64-bit IEEE 754 numbers |
| `uint8_t` | one byte |

- **R6.1** `uint8_t` MUST be used only as the element type of an array (6.6). It isn't a scalar type: it can't be a parameter, a result or a field.
- **R6.2** The language has no other number types. In particular `char`, `short`, `int`, `long`, `unsigned`, `size_t`, `int8_t`, `int16_t` and `uint16_t` MUST NOT be used.

### 6.3 `bool`
`bool` is false or true. It has two forms:

| Where | Form |
|---|---|
| in memory: a struct field, an array element, or the value of a `bool*` parameter | one byte: 0 for false, 1 for true |
| a parameter or a result | a 32-bit value: 0 for false, 1 for true (Part III) |

- **R6.3** A sender MUST send 0 for false and 1 for true, in both forms.
- **R6.4** What a receiver does depends on the form:
  - For a parameter or a result, it MUST treat 0 as false and any other value as true.
  - In memory, the byte MUST be 0 or 1. Neither side checks it. If it is anything else, the receiver's behaviour is undefined.

*Informative.* This is how C++ and Rust themselves store and pass a `bool`, so a generated struct uses the language's own `bool` type. Both languages only ever write 0 or 1 into a `bool`, so another value can come only from a bug in unsafe code.

### 6.4 Enums
```c
enum state {
  INITIALIZED = 0,
  PREROLLING = 1,
  PRESENTING = 2,
};
```
- **R6.5** An enum declaration consists of `enum`, the enum's name, its enumerators in braces, and `;`. The name is written once. It is then used as a type on its own: the IDL does not write `enum` before it.
- **R6.6** An enum MUST have at least one enumerator. A comma after the last enumerator is allowed.
- **R6.7** Every enumerator MUST have an explicit value: an integer constant expression (6.5) whose value is from 0 to 2³² − 1. Enums have no negative values.
- **R6.8** Two enumerators of one enum MUST NOT have the same value: a value has one name.
- **R6.9** An enum value is a 32-bit unsigned value. Both sides use the declared values as written.
- **R6.10** A sender MUST send only a declared value in a value of enum type. The host does not check received enum values. The guest binding stops the guest (a panic) if it receives an undeclared value as a result or as a scalar argument. It does not check a value inside a struct, an array or a `*` value (R17.35).

**Flags.** A value of an enum type is always exactly one of the enum's enumerators. Enum values have no `|` operator: combining two enumerators gives a number that isn't an enumerator, so the result can't be a value of the enum type. An enum can still name the bits of a set of flags, with one enumerator per bit. The combined value is then passed as a `uint32_t`:
```c
enum info_flag {
  PAUSED = 1 << 0,
  MUTED = 1 << 1,
};

uint32_t flags;   // info_flag bits: PAUSED and MUTED together are 3
```
- **R6.11** A value that holds a combination of enumerators MUST be declared `uint32_t`, not with the enum type. Its comment SHOULD name the enum whose bits it holds.

### 6.5 Constants
```c
const uint32_t KEY_ID_SIZE = 16;
const uint32_t MAX_SAMPLES = 1 << 6;
const double DEFAULT_VOLUME = 1.0;
const double QUIET_VOLUME = DEFAULT_VOLUME * 0.25;
const string KEY_SYSTEM = "com.widevine.alpha";
```
- **R6.12** A constant declaration consists of `const`, a type, an upper-case name, `=`, a constant expression and `;`. A constant MUST NOT be declared twice.
- **R6.13** The type MUST be an integer type, a float type or `string`. An integer type or a float type MAY be written as the name of a typedef (6.10) that names it, directly or through other typedefs: `typedef uint32_t handle;` and then `const handle NO_HANDLE = 0;`. The constant then has the type that the typedef names. The type decides what the constant expression is:

| Type | Constant expression | May contain |
|---|---|---|
| `int32_t`, `uint32_t`, `int64_t`, `uint64_t` | an *integer constant expression* | integer literals; names of earlier integer constants and enumerators; the operators unary `-`, `*`, `+`, `-`, `<<` and `\|`; parentheses |
| `float`, `double` | a *float constant expression* | numbers; names of earlier integer and float constants; the operators unary `-`, `*`, `+` and `-`; parentheses |
| `string` | a string literal | — |

  Operators have their C precedence. There is no division.
- **R6.14** An integer literal is written in decimal, with no suffix. A literal other than `0` MUST NOT start with `0`. There are no hexadecimal literals.
- **R6.15** The value of an integer constant expression is computed exactly, as a mathematical integer. A shift count MUST be from 0 to 63. `|` takes a negative operand in its two's-complement form, with as many bits as the operands need: `-1 | 1` is −1.
- **R6.16** The value of an integer constant MUST fit its declared type.
- **R6.17** A number is written in decimal, with an optional fraction, and no exponent or suffix: `1`, `0.25`. A float constant expression is computed in 64-bit IEEE 754 arithmetic, in the order written. An integer constant used in it is converted first. The result is rounded to the nearest value of the declared type, and that value MUST be finite.
- **R6.18** A string literal is in double quotes and contains printable ASCII characters. It has no escape sequences, so it can't contain `"` or `\`.
- **R6.19** A constant has no presence on the wire. The IDL generator computes its value, and each side gets it as a named constant of its declared type. For a type that is written as a typedef, that is the integer type or the float type that the typedef names: the generated constant is declared with that type, not with the alias. Inside IDL files, an integer constant MAY be used in other integer and float constants, in enumerator values and as the size of a fixed-size array. A float constant MAY be used in other float constants.

### 6.6 Arrays
| Kind | Syntax | Meaning |
|---|---|---|
| variable-length array | `ARRAY(T)` | any number of elements of type `T`; the count travels with the value |
| fixed-size array | `ARRAY(T, N)` | exactly `N` elements of type `T` |

```c
ARRAY(uint8_t) data               // byte data
ARRAY(subsample) subsamples       // any number of structs
ARRAY(uint8_t, 16) key_id         // exactly 16 bytes
ARRAY(float, 12) matrix           // exactly 12 floats
```
- **R6.20** An array type is written as `ARRAY(T)` or `ARRAY(T, N)`, directly where it is used or in a typedef (6.10).
- **R6.21** The element type `T` MUST be one that this table allows for the kind of array:

| Element type | `ARRAY(T, N)` fixed-size | `ARRAY(T)` variable-length |
|---|---|---|
| `uint8_t` | ✓ | ✓ |
| `int32_t`, `uint32_t`, `int64_t`, `uint64_t`, `float`, `double` | ✓ | ✓ |
| `bool`, an enum | ✓ | ✓ |
| a plain struct | ✓ | ✓ |
| a fixed-size array | ✓ | ✓ |
| `string` | — | ✓ |
| a variable-length array | — | ✓ |
| an indirect struct | — | ✓ |
| a callback type, `void` | — | — |

  A typedef counts as the type it names. Byte data is declared as `ARRAY(uint8_t)`. Arrays may be nested, as in `ARRAY(ARRAY(uint8_t))`; R6.43 recommends giving the inner array a name. The `*` form of `ARRAY(T)` allows fewer element types (6.9).

**Why the two kinds differ** *(informative)*
- A fixed-size array is stored inline, as `N` elements back to back. Its elements have to be self-contained, so that the array has a fixed size and can be copied as plain bytes. That rules out strings and anything else that refers to data stored elsewhere.
- A variable-length array already refers to elements stored elsewhere, so those elements can refer onward. That is what allows `ARRAY(string)` and `ARRAY(ARRAY(uint8_t))`.

**Fixed-size arrays**
- **R6.22** The size `N` MUST be an integer constant expression (6.5) with a value of at least 1.
- **R6.23** A fixed-size array is a plain type. It holds its `N` elements in order, with nothing else.

**Variable-length arrays**
- **R6.24** A variable-length array is an indirect type. It is represented as an address and an element count, `{ptr, count}`. What the address refers to depends on where the value appears:

| Where the value appears | What it refers to | Who may change the elements |
|---|---|---|
| an import parameter, or a field of a struct passed to an import | elements in the guest's memory | nobody, except that the host may write to a `*` parameter (6.9) |
| an export or callback parameter, or a field of a struct passed to one | elements the host holds, which are copied into the guest's memory for the call | nobody |

- **R6.25** A value with `count` 0 is empty, whatever its `ptr`. There is no "absent" array distinct from the empty one.

### 6.7 Strings
`string` is text: a sequence of bytes that is valid UTF-8. It has a length in bytes and is not NUL-terminated.
- **R6.26** A `string` is represented and passed as an `ARRAY(uint8_t)` is: an address and a length in bytes, `{ptr, len}`. R6.24 and R6.25 apply to it.
- **R6.27** The sender guarantees that a `string` is valid UTF-8, and the receiver does not check it:
  - **Guest to host:** Rust text is valid UTF-8 by construction, so the guest binding sends it as it is.
  - **Host to guest:** host code MUST pass only valid UTF-8 to an export or a callback. This covers export and callback arguments, and strings inside structs and arrays. The host binding sends the bytes as they are: it does not check them, and does not change them.

  *Informative.* The guest binding builds Rust text from received bytes without checking them (`from_utf8_unchecked`). If host code sent invalid text, the guest's behaviour would be undefined, inside the guest's sandbox only. Text that comes from outside the host's own code, such as a URL, a file name or a message from the platform, is not valid by construction: host code has to check or repair it before it passes it on, or the interface declares it as `ARRAY(uint8_t)` (R6.28). The C++ support code checks every string in builds that have DCHECKs enabled (R16.25).
- **R6.28** Data whose bytes must arrive unchanged, such as ids, tokens and media data, MUST be declared `ARRAY(uint8_t)`, not `string`.

### 6.8 Structs
```c
struct info {
  int64_t position;    // microseconds
  double volume;
  uint32_t flags;      // info_flag bits
};
```
- **R6.29** A struct declaration consists of `struct`, the struct's name, its fields in braces, and `;`. The name is written once. It is then used as a type on its own: the IDL does not write `struct` before it.
- **R6.30** A struct MUST have at least one field. Each field has a type and a name.
- **R6.31** A field's type MUST be a scalar type, `string`, an array type or a struct. A field MUST NOT have a callback type, `uint8_t`, `void` or a `*`.
- **R6.32** A struct's body contains only fields of the form `<type> <name>;`. To use a struct or an enum as a field's type, declare it first, on its own, and then name it. The field's bytes are stored inside the containing struct.
- **R6.33** A struct MUST NOT refer to itself: its name MUST NOT be used inside its own body, not even as the element type of an array. Structs can't refer to each other in a cycle either, because a name must be declared before it is used (R4.13).
- **R6.34** Fields are stored in the order written. Each field starts at the first offset, at or after the end of the field before it, that is a multiple of the field's alignment (6.12). The struct's size is then rounded up to a multiple of the struct's alignment. The bytes that this skips are *padding*.
  ```c
  struct example {
    uint32_t count;      // offset 0
                         // offsets 4 to 7: padding
    int64_t position;    // offset 8
  };                     // size 16
  ```
- **R6.35** Padding is automatic. An author never declares it: the IDL generator works out the layout, and the C++ and Rust structs that it generates have exactly this layout, padding included. Padding bytes carry no information: their values are unspecified, and a receiver MUST ignore them.

### 6.9 The `*` form
A `*` after the type of an import parameter lets the host change the data that the guest passes in that parameter.
```c
MODULE_IMPORT bool get_info(handle player, info* info);
MODULE_IMPORT uint32_t get_name(handle player, ARRAY(uint8_t)* name);
MODULE_IMPORT uint32_t read(handle player, ARRAY(uint8_t)* buffer);
```
- **R6.36** `*` MUST be written only after the type of an import parameter. A field, an array element, a result, a typedef declaration, and a parameter of an export or of a callback type MUST NOT have a `*`.
- **R6.37** The type before the `*` MUST be one that this table allows. The table also says what the parameter is:

| Type before `*` | Takes `*`? | The parameter is |
|---|---|---|
| `int32_t`, `uint32_t`, `int64_t`, `uint64_t`, `float`, `double` | ✓ | a *value* that the host may change (R6.38) |
| `bool` | ✓ | a value that the host may change |
| an enum | ✓ | a value that the host may change |
| a plain struct | ✓ | a value that the host may change |
| `ARRAY(T, N)` | ✓ | a value that the host may change |
| `ARRAY(uint8_t)` | ✓ | a *buffer* that the host may read and change in place (R6.39) |
| `ARRAY(T)` with plain elements: a scalar type, a plain struct or a fixed-size array | ✓ | a buffer that the host may read and change in place |
| `string` | — | |
| `ARRAY(string)` | — | |
| `ARRAY(ARRAY(T))`: a variable-length array inside a variable-length array | — | |
| `ARRAY(S)` where `S` is an indirect struct | — | |
| an indirect struct | — | |
| a callback type | — | |
| `void` | — | |

  A typedef takes `*` as the type it names does.
- **R6.38** *Values.* The host receives the value the guest stored and may change it. The value it has when the function returns replaces the guest's value, whatever the function's result.
- **R6.39** *Buffers.* The guest passes a buffer in its memory: a number of elements, which the guest decides.
  - The host MAY read the buffer's elements, and MAY change them in place.
  - The host can't change the buffer's size, and MUST NOT read or write outside it.
  - How many elements the host wrote, and what happens when the buffer is too small, are up to the function. Usually its result gives a count: the number written, or the number that was needed.

  *Informative.* `string` does not take `*`. A `string` has to be valid UTF-8 over its whole length (6.7), and a buffer that the host has only partly filled can't promise that: the bytes after the new text are left over from before, and the new text can end in the middle of an old character. So text that the host writes is passed as bytes, in an `ARRAY(uint8_t)*` buffer, and the guest turns the bytes that were written into text.
- **R6.40** The guest MUST NOT pass a `*` argument whose memory overlaps another argument of the same call.

### 6.10 Typedefs
```c
typedef uint32_t handle;
typedef int64_t time;                  // microseconds
typedef ARRAY(uint8_t, 16) key_id;
```
- **R6.41** A typedef gives a name to an integer type, a float type, `bool`, an array type, or another typedef. It MUST NOT name `string`, a struct, an enum, a callback type, `uint8_t` or `void`.
- **R6.42** A typedef is an alias. It has the representation of the type it names, and can be used wherever that type can, including with `*` (6.9) and as the type of a constant (R6.13).
- **R6.43** An array type does not need a typedef: it MAY be written directly where it is used, nested to any depth. For readability, the element type of an array SHOULD be written as a name. So an array that is the element of another array SHOULD be given a name with a typedef first:
  ```c
  typedef ARRAY(uint8_t, 16) key_id;

  ARRAY(key_id) key_ids                   // recommended
  ARRAY(ARRAY(uint8_t, 16)) key_ids       // allowed, but harder to read
  ```

### 6.11 Callback types
```c
typedef void error_callback(uint32_t code, string message);
typedef bool ready_callback();
```
A callback type is declared with `typedef`, the result type, the callback type's name, and the parameters in parentheses. It describes a function that the guest provides as a closure. The guest registers the closure and passes it to an import. The host may then call it any number of times, until the guest drops it.
- **R6.44** The result MUST be `void` or a scalar type: an integer type, a float type, `bool` or an enum.
- **R6.45** The parameters follow the rules for export parameters (7.2).
- **R6.46** A callback type MUST be used only as the type of an import parameter. It MUST NOT be a field, an array element, a result, a parameter of an export or of another callback type, or used with `*`.
- **R6.47** A callback argument always refers to a callback the guest has registered. There is no "no callback" value.

*Informative.* Whether a callback type's arguments reach the guest as Wasm values or in the payload follows from its parameters (R13.9). It changes nothing in how the type is declared or used.

### 6.12 Sizes and alignments
| Type | Size in bytes | Alignment |
|---|---|---|
| `int32_t`, `uint32_t`, `float`, enum | 4 | 4 |
| `int64_t`, `uint64_t`, `double` | 8 | 8 |
| `uint8_t`, `bool` | 1 | 1 |
| `string`, `ARRAY(T)` | 8 | 4 |
| `ARRAY(T, N)` | `N` × size of `T` | alignment of `T` |
| struct | the end of its last field, rounded up to a multiple of the struct's alignment (R6.34) | the largest alignment of its fields |
| typedef | as the type it names | as the type it names |

These are sizes in memory. As a parameter or a result, a `bool` is a 32-bit value (6.3).

- **R6.48** The size of a struct or a fixed-size array MUST be less than 2³² bytes.

Part III defines the byte layout that follows from this table.

### 6.13 Types at a glance (informative)
Parts IV and V define these mappings, including the small differences between imports and exports.

| IDL type | Host (C++) | Guest (Rust) |
|---|---|---|
| `int32_t`, `uint32_t`, `int64_t`, `uint64_t`, `float`, `double` | the same type | `i32`, `u32`, `i64`, `u64`, `f32`, `f64` |
| `bool` | `bool` | `bool` |
| enum | a generated enum | a generated enum |
| typedef | a type alias | a type alias |
| `T*` (scalar) | `T*` | `&mut T` |
| `string` | `std::string_view` | `&str` |
| `ARRAY(T)` / `ARRAY(T)*` | `base::span<const T>` / `base::span<T>` | `&[T]` / `&mut [T]` |
| `ARRAY(T, N)` / `ARRAY(T, N)*` | `const std::array<T, N>&` / `std::array<T, N>*` | `&[T; N]` / `&mut [T; N]` |
| plain struct `S` / `S*` | `const S&` / `S*` | `&S` / `&mut S` |
| indirect struct `S` | a generated struct that borrows its data | a generated struct that borrows its data |
| callback type | a `base::RepeatingCallback` | a generated type that wraps the closure |

For byte data, `T` is `uint8_t`: `ARRAY(uint8_t)` is `base::span<const uint8_t>` on the host and `&[u8]` in the guest. A typedef of a variable-length array has no alias on either side: the generated code writes the type that it names (R16.9, R17.8).

## 7. Declarations

### 7.1 Imports
```c
MODULE_IMPORT handle create(string surface_token, error_callback on_error);
MODULE_IMPORT bool get_info(handle player, info* info);
MODULE_IMPORT uint32_t read(handle player, ARRAY(uint8_t)* buffer);
MODULE_IMPORT void destroy(handle player);
```
An import is a function that the guest module imports and the host implements. The guest calls it on the instance's thread, and the host's implementation runs before the call returns.
- **R7.1** An import declaration MUST start with `MODULE_IMPORT`.
- **R7.2** The result MUST be `void` or a scalar type: an integer type, a float type, `bool` or an enum.
- **R7.3** A function with no parameters is declared with empty parentheses, `()`. `(void)` MUST NOT be used.
- **R7.4** Each parameter MUST have one of these forms:

| Form | Type | Meaning |
|---|---|---|
| `T name` | any scalar type | a value |
| `T name` | `string`, an array type or a struct | data the host reads during the call |
| `T name` | a callback type | a callback the guest has registered |
| `T* name` | a type that takes `*` (6.9) | data the host reads and may change |

- **R7.5** A parameter without `*` is read-only: the host can't change the guest's copy.
- **R7.6** A function declaration MUST NOT use `const`, `**`, any other pointer form, a variable number of arguments, or a default value. A function name is declared once: there are no overloads.

*Informative.* When a call to an import is a fault, and on a dead instance, the import returns the zero value of its result type (chapter 15).

### 7.2 Exports
```c
MODULE_EXPORT void on_suspend(bool will_resume);
MODULE_EXPORT bool on_deep_link(string url);
```
An export is a function that the guest module exports: the guest implements it. The host calls it by name, on the instance's thread.
- **R7.7** An export declaration MUST start with `MODULE_EXPORT`.
- **R7.8** The result MUST be `void` or a scalar type: an integer type, a float type, `bool` or an enum.
- **R7.9** A function with no parameters is declared with empty parentheses, `()`. `(void)` MUST NOT be used.
- **R7.10** Each parameter MUST be a scalar type, `string`, an array type or a struct. All parameters are read-only: an export MUST NOT have a `*` parameter or a parameter of a callback type.
- **R7.11** R7.6 applies to exports too.
- **R7.12** A guest module MUST define every export declared in the IDL files it is built from. (See chapter 9.)

### 7.3 Callbacks
A callback type is declared as a type (6.11) and needs no marker. The host calls a callback the way it calls an export, and the same parameter and result rules apply. The functions that carry callback arguments between host and guest, `take` and the run functions, are declared in the `runtime` interface (4.7). Part III defines what they do.

### 7.4 Rules common to all functions
- **R7.13** The receiver of a `string`, array or struct argument MUST NOT use it after the call returns. It copies what it needs to keep.
- **R7.14** Imports, exports and callbacks run on the instance's thread. Section 3.2 says when each may be called.
- **R7.15** While an import is running, the host MUST NOT call an export or run a callback. It does so later, from a task on the instance's thread. So at most one call from host to guest is in progress at any time, and the guest's memory does not change while an import runs.

## 8. Where each type may appear
✓ means allowed; — means not allowed. A typedef may appear wherever the type it names may.

| Type | Import parameter | Import parameter with `*` | Result | Export or callback parameter | Struct field | Element of `ARRAY(T, N)` | Element of `ARRAY(T)` |
|---|---|---|---|---|---|---|---|
| `void` | — | — | ✓ | — | — | — | — |
| integer and float types | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `bool`, enum | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ | ✓ |
| `uint8_t` | — | — | — | — | — | ✓ | ✓ |
| `string` | ✓ | — | — | ✓ | ✓ | — | ✓ |
| `ARRAY(T, N)` | ✓ | ✓ | — | ✓ | ✓ | ✓ | ✓ |
| `ARRAY(T)` | ✓ | ✓ (elements `uint8_t` or plain) | — | ✓ | ✓ | — | ✓ |
| plain struct | ✓ | ✓ | — | ✓ | ✓ | ✓ | ✓ |
| indirect struct | ✓ | — | — | ✓ | ✓ | — | ✓ |
| callback type | ✓ | — | — | — | — | — | — |

- **R8.1** A type MUST NOT be used in a position where this table has —.

**Not part of the language.** These C constructs MUST NOT appear in an IDL file:
- `static`, `extern`, `volatile`, `inline`, and `const` anywhere but in a constant declaration (6.5);
- `#define`, and every other preprocessor line except `#include`;
- pointers other than the `*` form of 6.9, including `**`, `void*` and `char*`;
- a pointer with a separate length parameter, and NUL-terminated strings (use `string` or an array type);
- C array declarators (`name[N]`): use `ARRAY(T, N)`;
- unions, bit-fields, anonymous structs and enums, and forward declarations;
- function pointers (`(*name)(…)`): use a callback type;
- global variables, function bodies and variable-argument lists.

## 9. Versioning and compatibility
*Placeholder.* A later revision will define how interfaces change over time, how a guest finds out what a host supports, which exports a guest may leave out, and how the ABI version that `runtime` declares (R4.21) is used. Until then:
- **R9.1** The host and the guest MUST be built from identical IDL files.

## 10. Example file (informative)
```c
// player.widl
#include "cobalt/wasm/idl/runtime.widl"

interface player {

const uint32_t KEY_ID_SIZE = 16;

// A player. 0 means no player.
typedef uint32_t handle;

typedef ARRAY(uint8_t, KEY_ID_SIZE) key_id;

enum state {
  INITIALIZED = 0,
  PREROLLING = 1,
  PRESENTING = 2,
};

enum info_flag {
  PAUSED = 1 << 0,
  MUTED = 1 << 1,
};

// A plain struct: 8 bytes.
struct subsample {
  uint32_t clear_bytes;
  uint32_t encrypted_bytes;
};

// A plain struct: 24 bytes, of which the last 4 are padding.
struct info {
  int64_t position;    // microseconds
  double volume;
  uint32_t flags;      // info_flag bits
};

// An indirect struct: 40 bytes.
struct sample {
  int64_t timestamp;   // microseconds
  bytes data;
  key_id key_id;
  ARRAY(subsample) subsamples;
};

// Called when the player fails.
typedef void error_callback(uint32_t code, string message);

// Creates a player. Returns 0 on failure.
MODULE_IMPORT handle create(string surface_token, error_callback on_error);
MODULE_IMPORT void destroy(handle player);
MODULE_IMPORT bool write_sample(handle player, sample sample);
MODULE_IMPORT bool get_info(handle player, info* info);
MODULE_IMPORT bool get_video_size(handle player, size* video_size);
MODULE_IMPORT state get_state(handle player);

// Cobalt calls this before it suspends the app.
MODULE_EXPORT void on_suspend(bool will_resume);

}
```

The file includes `runtime.widl`, which is shown in 4.7. `bytes` and `size` are declared there.

---

# Part III. The wire ABI

Part III defines what crosses between host and guest at the WebAssembly level: how values are laid out in the guest's memory, the name and Wasm type of every import and export, and what happens when the guest breaks a rule. The generated bindings (Parts IV and V) implement all of it. Code that uses a binding never deals with it directly.

A Wasm function type is written `[parameters] -> [results]`, as in `[i32 i64] -> [i32]`.

## 11. Data layout

### 11.1 Memory and addresses
- **R11.1** The guest has one linear memory (R14.1). An *address* is an unsigned 32-bit byte offset into that memory.
- **R11.2** A value of more than one byte is stored little-endian.
- **R11.3** An address is *valid for `n` values of type `T`* if both of these hold. The size and alignment of `T` are those of 6.12, and the arithmetic does not wrap around at 2³².
  - The address is a multiple of the alignment of `T`.
  - The `n` × size-of-`T` bytes that start at the address lie inside the memory, as it is when the check is made.

### 11.2 Values in memory
- **R11.4** A value stored in memory has the size and alignment of 6.12, and these bytes:

| Type | Bytes |
|---|---|
| `int32_t`, `uint32_t`, `int64_t`, `uint64_t` | the integer; signed types use two's complement |
| `float`, `double` | the IEEE 754 binary32 or binary64 value |
| `bool` | one byte: 0 or 1 (6.3) |
| enum | a `uint32_t`: the enumerator's value |
| `uint8_t` | one byte |
| `ARRAY(T, N)` | its `N` elements in order, with no bytes between them |
| struct | its fields, at the offsets R6.34 gives |
| `string`, `ARRAY(T)` | a *pair* (11.3) |

### 11.3 Pairs
In memory, a `string` or a variable-length array is a *pair* of two `uint32_t` words. Its bytes or elements, the pair's *data*, are stored elsewhere.

| Offset | Word | Content |
|---|---|---|
| 0 | address | the address of the first byte or element. In a payload, an offset instead (R13.11). |
| 4 | count | the number of bytes (`string`) or elements (`ARRAY(T)`) |

- **R11.5** The data of a pair is its elements in order, with no bytes between them, each laid out as 11.2 says. For a `string` the elements are bytes. An element may itself be, or contain, a pair: data nests to any depth.
- **R11.6** If the count is not 0, the address MUST be valid for `count` values of the element type. In a payload the word holds an offset, and R13.11 gives the rule for it.
- **R11.7** If the count is 0, the address word (in a payload, the offset) carries no information. The sender MAY store any value in it, and the receiver MUST NOT use it.

### 11.4 Values in Wasm calls
- **R11.8** A value passed as a Wasm parameter or result has this Wasm type:

| Value | Wasm type |
|---|---|
| `int32_t`, `uint32_t`, `bool`, enum | `i32` |
| `int64_t`, `uint64_t` | `i64` |
| `float` | `f32` |
| `double` | `f64` |
| an address, a count, a size, a callback id | `i32`, read as unsigned |

- **R11.9** A function whose result is `void` has no Wasm result. Any other function has one Wasm result, of the type R11.8 gives.

## 12. Imports

### 12.1 Names
- **R12.1** Each import declared in an interface is one Wasm function import of the guest module. Its import namespace is `cobalt_<interface>`, where `<interface>` is the name of its interface. Its name is the function's declared name. So `get_info` in the interface `player` is the import `get_info` in the namespace `cobalt_player`, written `cobalt_player.get_info` below. This is how Wasm tools show an import: the namespace, a dot, and the name. The dot is not part of either string.

*Informative.* An import's Wasm name is not the name its function has in the generated C++ and Rust code (R5.13). The generated name is one string that carries the interface name. A Wasm import has two strings, and the same information is split over them. For an export, which has a single string, the Wasm name and the generated name are the same (R13.1).

| Declared | Wasm name | Name in the generated C++ and Rust code |
|---|---|---|
| the import `get_info`, in `player` | `get_info` in the namespace `cobalt_player`, written `cobalt_player.get_info` | `cobalt_player_get_info` |
| the import `take`, in `runtime` | `take` in the namespace `cobalt_runtime`, written `cobalt_runtime.take` | `cobalt_runtime_take` |

### 12.2 Parameters and results
- **R12.2** Each parameter becomes one or two Wasm parameters. They appear in the order of the IDL parameters.

| IDL parameter | Wasm parameters | Meaning |
|---|---|---|
| a scalar type | one value (R11.8) | the value |
| `string` | `i32`, `i32` | the two words of a pair (11.3): address, length in bytes |
| `ARRAY(T)` | `i32`, `i32` | the two words of a pair: address, element count |
| `ARRAY(T, N)` | `i32` | the address of the array |
| a struct | `i32` | the address of the struct |
| a callback type | `i32` | a callback id (13.2) |
| `T*`, a value (R6.38) | `i32` | the address of the value (12.4) |
| `ARRAY(T)*`, a buffer (R6.39) | `i32`, `i32` | the address of the buffer, and its element count (12.4) |

  The table has no row for the `*` forms that R6.37 does not allow: `string`, an indirect struct, a variable-length array whose elements are not plain, and a callback type. These never reach the wire.
- **R12.3** The result follows R11.9.

*Examples, from the interface `player` (chapter 10 and 6.9).*

| Declaration | Import | Wasm type |
|---|---|---|
| `handle create(string surface_token, error_callback on_error)` | `cobalt_player.create` | `[i32 i32 i32] -> [i32]` |
| `void destroy(handle player)` | `cobalt_player.destroy` | `[i32] -> []` |
| `bool write_sample(handle player, sample sample)` | `cobalt_player.write_sample` | `[i32 i32] -> [i32]` |
| `bool get_info(handle player, info* info)` | `cobalt_player.get_info` | `[i32 i32] -> [i32]` |
| `uint32_t get_name(handle player, ARRAY(uint8_t)* name)` | `cobalt_player.get_name` | `[i32 i32 i32] -> [i32]` |

### 12.3 Data passed by address
- **R12.4** Every address the guest passes MUST be valid (R11.3):
  - the address of a struct or of a fixed-size array, for one value of that type;
  - the address of a `string` or `ARRAY(T)` parameter, as R11.6 and R11.7 say for a pair;
  - the address in every pair inside that data whose count is not 0, at every depth (R11.6).
- **R12.5** The guest MUST leave the data in place and unchanged until the import returns.

*Example.* A call to `cobalt_player.write_sample` passes the player's handle and the address of a `sample`, here 0x11000. The struct is 40 bytes:

| Offset | Size | Field | Content |
|---|---|---|---|
| 0 | 8 | `timestamp` | 1000000 |
| 8 | 4 | `data`: address | 0x12000 |
| 12 | 4 | `data`: count | 3000 |
| 16 | 16 | `key_id` | the 16 bytes |
| 32 | 4 | `subsamples`: address | 0x11f00 |
| 36 | 4 | `subsamples`: count | 2 |

The 3000 bytes of media data are at 0x12000. The two `subsample` structs, 16 bytes together, are at 0x11f00.

### 12.4 Modifier `*` on parameters
A parameter with `*` is either a value or a buffer (R6.37). The two are passed differently.

**Values**
- **R12.6** A `*` parameter that is a value (R6.37) is passed as its address, which MUST be valid for one value of the type. The guest stores the value there before the call. When the import returns, the bytes there hold the value the host left (R6.38).

**Buffers**
- **R12.7** A `*` parameter that is a buffer (R6.37) is passed as an `ARRAY(T)` parameter is: the address of the buffer and its element count (R12.2). The address MUST be valid for that many elements, unless the count is 0 (R11.7).
- **R12.8** During the call, the host MAY read and change the buffer's elements. When the import returns, the buffer holds what the host left.

*Example.* The guest calls `cobalt_player.get_name`, declared in the interface `player` as `uint32_t get_name(handle player, ARRAY(uint8_t)* name)`, with a 64-byte buffer. Its Wasm type is `[i32 i32 i32] -> [i32]`.

| Parameter | Value | Meaning |
|---|---|---|
| 1 | 1 | `player`: the handle |
| 2 | 0x3000 | `name`: the address of the buffer |
| 3 | 64 | `name`: the number of bytes in the buffer |

The host writes the 11 bytes of `Living room` at 0x3000 and returns 11. The other 53 bytes of the buffer are not touched, and the guest uses only the first 11. That the result is the number of bytes written is this function's own convention (R6.39).

### 12.5 What the host binding checks
- **R12.9** Before it calls the host's function, the host binding MUST check every address that R12.4, R12.6 and R12.7 require to be valid, including the addresses in pairs at every depth. If a check fails, the call is a fault (chapter 15), and the host's function is not called.
- **R12.10** The host binding does not check:
  - enum and `bool` values (R6.4, R6.10);
  - that a `string` from the guest is valid UTF-8 (R6.27);
  - that `*` arguments don't overlap other arguments (R6.40);
  - padding bytes (R6.35);
  - callback ids (R13.4).

## 13. Exports and callbacks

### 13.1 Named exports
- **R13.1** Each export declared in an interface is one Wasm function export of the guest module. Its name is `cobalt_<interface>_<name>`: the text `cobalt_`, the name of its interface, an underscore, and the function's declared name. Two exports can't have the same name (R5.14). Its Wasm parameters follow 13.3, and its result R11.9.

| Interface | Declaration | Export | Wasm type |
|---|---|---|---|
| `player` | `void on_suspend(bool will_resume)` | `cobalt_player_on_suspend` | `[i32] -> []` |
| `app` | `bool on_deep_link(string url)` | `cobalt_app_on_deep_link` | `[i32] -> [i32]` (the parameter is the payload size) |
| `runtime` | `void run_vi(uint32_t id, uint32_t a0)` | `cobalt_runtime_run_vi` | `[i32 i32] -> []` |

*Informative.* Imports and exports are named differently because WebAssembly stores two strings for an import and only one for an export. An import keeps the interface and the function in separate strings (R12.1). An export has to fit both into its one string, so they are joined. The result is the same text as the function's name in the generated C++ and Rust code (R5.13): `on_suspend` in `player` is `cobalt_player_on_suspend` in the guest module, in C++ and in Rust.

### 13.2 Callbacks
**Callback ids**
- **R13.2** The guest passes a callback to an import as a *callback id*: an `i32` that the guest chooses. A callback id MUST NOT be 0.
- **R13.3** The guest MUST NOT give the same id to two callbacks that are in use at the same time, whatever their callback types.
- **R13.4** The guest decides how long an id stays in use. The host is not told when the guest drops a callback, and can't check an id.

**Signatures and run functions**
- **R13.5** A callback type's *signature* is a string of letters: one for its result, then one for each of its Wasm parameters (13.3) in order, the payload size included.

| Letter | Stands for |
|---|---|
| `v` | no result (first letter only) |
| `i` | `i32` |
| `j` | `i64` |
| `f` | `f32` |
| `d` | `f64` |

- **R13.6** For each signature, the `runtime` interface declares one *run function*, `run_<signature>` (R4.25). It is an export, so the guest module exports it as `cobalt_runtime_run_<signature>` (R13.1). Its Wasm parameters are the callback id, an `i32`, followed by the Wasm parameters of 13.3. Its result follows R11.9. Callback types with the same signature share a run function. A callback type whose parameters are in the payload (R13.9) has a signature of two letters: its result, then `i` for the payload size.

| Callback type | Signature | Run function | Export | Wasm type |
|---|---|---|---|---|
| `void error_callback(uint32_t code, string message)` | `vi` | `run_vi` | `cobalt_runtime_run_vi` | `[i32 i32] -> []` |
| `bool ready_callback()` | `i` | `run_i` | `cobalt_runtime_run_i` | `[i32] -> [i32]` |
| a callback type `void (int64_t position, double volume)` | `vjd` | `run_vjd` | `cobalt_runtime_run_vjd` | `[i32 i64 f64] -> []` |

- **R13.7** To run a callback, the host calls the run function of its type's signature, with the callback's id and arguments.
- **R13.8** If the id is not in use, or is in use for a callback of another signature, the run function MUST do nothing: it does not call `take`, and it returns the zero value (R15.4). This is not a fault.

### 13.3 Parameters and results
- **R13.9** A function passes its parameters in one of two ways:

  | The function | Wasm parameters | Where its parameters are |
  |---|---|---|
  | has only scalar parameters, or none | one value for each parameter (R11.8), in the order of the IDL parameters | in the Wasm values |
  | has a parameter that is a `string`, an array or a struct | one `i32`: the *payload size* in bytes | all in the *payload* (R13.11), the scalar ones too |

  A callback type that has only scalar parameters, and more than `MAX_CALLBACK_PARAMS` of them (R4.22), passes them the second way too. An export with only scalar parameters always passes them the first way.

  A payload is a block of bytes that the host prepares, and that the guest copies into its own memory with `take` (13.4).
- **R13.10** The result follows R11.9.
- **R13.11** A payload is one block of bytes. Its length is the payload size. It has two parts: the *header* at the start, and the *data* after it.

  **The header** holds all of the function's parameters, one after another in the order declared. They are laid out exactly as the fields of a struct would be (R6.34), and the header's size is the size of that struct, trailing padding included. So it MUST be less than 2³² bytes, as the size of a struct (R6.48):

  | Parameter type | In the header |
  |---|---|
  | a scalar type | the value, as it is stored in memory (R11.4) |
  | `string`, `ARRAY(T)` | 8 bytes: an offset and a count. The bytes or elements themselves are in the data part. |
  | `ARRAY(T, N)` | its `N` elements, in place |
  | a plain struct | the struct's bytes, in place. Nothing of it is in the data part. |
  | an indirect struct | the struct's bytes, in place. Each `string` or `ARRAY(T)` field inside it is an offset and a count, with its bytes or elements in the data part. Every other field is in place. |

  **The data** holds the bytes of every string, and the elements of every variable-length array, that the arguments contain. This includes strings and arrays inside a struct or inside another array.

  The host decides where each piece of data sits within the data part. The guest MUST NOT rely on any order. Bytes between pieces, which alignment can require, are padding (R6.35).

  The elements of a variable-length array whose element type is not plain (a `string`, a variable-length array or an indirect struct) MUST NOT overlap any other piece of data in the payload. Strings, and arrays of a plain type, MAY share bytes with one another.

  *Informative.* The elements of such an array hold offsets. After `take`, a guest binding may replace each offset by an address, in place. If two arrays shared elements, the second replacement would start from an address instead of an offset. Text and plain elements hold no offsets and are never changed, so sharing them does no harm. An array with a count of 0 has no elements, so the rule says nothing about it.

  After `take` has copied the payload to `dst` (13.4), the guest finds a string's or array's data at `dst` + offset: an offset counts from the start of the payload. If the count is 0, the offset carries no information (R11.7). Otherwise the bytes or elements MUST lie inside the payload, and the offset MUST be a multiple of the element type's alignment.

  *Example.* For the parameter list `(uint32_t channel, string text, double time, subsample range)`, the header is laid out as this struct would be, though no IDL file declares it:
  ```c
  struct {
    uint32_t channel;    // offset 0
    string text;         // offset 4: offset and count
    double time;         // offset 16
    subsample range;     // offset 24
  };                     // 32 bytes
  ```
  The only Wasm parameter is the payload size.

*Example 1.* A callback of the type `void error_callback(uint32_t code, string message)` is run with the message `decode failed`. Its Wasm parameters are the callback id and the payload size, 25. The header holds both parameters:

| Part | Offset | Size | Content |
|---|---|---|---|
| header | 0 | 4 | `code` |
| header | 4 | 4 | `message`: offset = 12 |
| header | 8 | 4 | `message`: count = 13 |
| data | 12 | 13 | the bytes of `decode failed` |

If the guest calls `take` with `dst` = 0x20000, it finds `code` at 0x20000 and the message's bytes at 0x2000c.

*Example 2.* A parameter list `(ARRAY(string) tags)`, called with the two strings `tv` and `film`. The host puts the array of the two pairs first, and then the text. The payload is 30 bytes:

| Part | Offset | Size | Content |
|---|---|---|---|
| header | 0 | 4 | `tags`: offset = 8 |
| header | 4 | 4 | `tags`: count = 2 |
| data | 8 | 4 | `tags[0]`: offset = 24 |
| data | 12 | 4 | `tags[0]`: count = 2 |
| data | 16 | 4 | `tags[1]`: offset = 26 |
| data | 20 | 4 | `tags[1]`: count = 4 |
| data | 24 | 2 | the bytes of `tv` |
| data | 26 | 4 | the bytes of `film` |

The host could also put the text first, at offset 8, and the pairs after it, at offset 16, with 2 bytes of padding between them. That payload is 32 bytes. Both are valid, because the host decides the order.

*Example 3: an indirect struct.* A parameter list `(sample sample)`, called with 3000 bytes of data and 2 subsamples. The struct is in the header, in place. Its two variable-length arrays have their elements in the data part. The payload is 3056 bytes:

| Part | Offset | Size | Content |
|---|---|---|---|
| header | 0 | 8 | `sample.timestamp` |
| header | 8 | 4 | `sample.data`: offset = 40 |
| header | 12 | 4 | `sample.data`: count = 3000 |
| header | 16 | 16 | `sample.key_id`: the 16 bytes, in place |
| header | 32 | 4 | `sample.subsamples`: offset = 3040 |
| header | 36 | 4 | `sample.subsamples`: count = 2 |
| data | 40 | 3000 | the data bytes |
| data | 3040 | 16 | the 2 `subsample` structs |

*Example 4: padding.* A parameter list `(string name, ARRAY(int64_t) times)`, called with the name `Living room` and 3 times. The `int64_t` values need an offset that is a multiple of 8, so the host leaves 5 bytes unused after the name. The payload is 56 bytes:

| Part | Offset | Size | Content |
|---|---|---|---|
| header | 0 | 4 | `name`: offset = 16 |
| header | 4 | 4 | `name`: count = 11 |
| header | 8 | 4 | `times`: offset = 32 |
| header | 12 | 4 | `times`: count = 3 |
| data | 16 | 11 | the bytes of `Living room` |
| padding | 27 | 5 | unused |
| data | 32 | 24 | the 3 `int64_t` values |

The host could also put the times first, at offset 16, and the name after them, at offset 40. That payload has no padding and is 51 bytes. Both are valid, because the host decides the order.

*Example 5: a callback type with many scalar parameters.* `MAX_CALLBACK_PARAMS` is 5. A callback type `void stats_callback(uint32_t frames, uint32_t dropped, int64_t position, double rate, bool stalled, uint32_t bitrate)` has six parameters, all scalar. That is more than five, so they are passed in the payload (R13.9). The header is laid out as this struct would be, though no IDL file declares it:
```c
struct {
  uint32_t frames;
  uint32_t dropped;
  int64_t position;
  double rate;
  bool stalled;
  uint32_t bitrate;
};                     // a plain struct: 32 bytes
```
Its Wasm parameters are the callback id and the payload size, 32, so its signature is `vi`. The header is the struct, and there is no data:

| Part | Offset | Size | Content |
|---|---|---|---|
| header | 0 | 4 | `frames` |
| header | 4 | 4 | `dropped` |
| header | 8 | 8 | `position` |
| header | 16 | 8 | `rate` |
| header | 24 | 1 | `stalled`: one byte, 0 or 1 |
| padding | 25 | 3 | unused |
| header | 28 | 4 | `bitrate` |

### 13.4 `take`
- **R13.12** `take` is the import that the `runtime` interface declares (R4.24): `bool take(uint32_t dst, uint32_t size)`. In the guest module it is the import `cobalt_runtime.take` (R12.1), with the Wasm type `[i32 i32] -> [i32]`. `dst` is an address, and `size` is a number of bytes.
- **R13.13** The guest calls `take` while it handles a call that has a payload. `dst` MUST be a multiple of 8 and valid for `size` bytes, and `size` MUST be the payload size that the call passed.
- **R13.14** The host then copies the payload to `dst`, unchanged, and returns 1.
- **R13.15** `take` acts on the call from host to guest that is in progress. There is at most one (R7.15). The guest MUST NOT call `take` more than once during that call.
- **R13.16** A call to `take` is a fault (chapter 15) if no call from host to guest is in progress, if that call has no payload, if the payload of that call has already been taken, if `size` is not its payload size, or if `dst` breaks R13.13. The host then copies nothing and returns 0.

## 14. The guest module
- **R14.1** A guest is one WebAssembly module. It MUST define exactly one linear memory, with 32-bit addresses and not shared, and MUST export it under the name `memory`. The memory can grow whenever guest code runs.
- **R14.2** Import namespaces that start with `cobalt_` are reserved for this specification. Each import of the guest module in such a namespace MUST be an import declared in the IDL files (R12.1), with exactly the Wasm type that Part III gives it.
- **R14.3** A guest module need not import every declared import.
- **R14.4** A guest module MUST export every export declared in the IDL files (R7.12, R13.1), with exactly the Wasm type that Part III gives it. This includes the run functions of `runtime` (R13.6).
- **R14.5** Export names that start with `cobalt_` are reserved for this specification. A guest module MUST NOT export such a name, other than those of R14.4.
- **R14.6** The host looks up the guest module's memory and its exports when it instantiates it. Instantiation MUST fail if the memory or a declared export is missing. The host SHOULD also make instantiation fail if the guest module breaks R14.1, R14.2 or R14.4 in another way, such as an import or an export with another Wasm type. The host need not detect a guest module that breaks R14.5.
- **R14.7** A guest module MUST NOT call an import of a `cobalt_` namespace while it is instantiated, which the start function of a module could do. If it does, the import does nothing, as on a dead instance (R15.5), and the instantiation fails.

## 15. Faults and dead instances

### 15.1 Faults
A *fault* is a guest bug that the host detects. There are three:

| Where | The bug |
|---|---|
| a call to an import | an address that is not valid (R12.9) |
| a call to `take` | one of the cases of R13.16 |
| a call from host to guest (an export or a callback) | the guest traps, for example because Rust code panics |

- **R15.1** A fault is unrecoverable. The host shuts the instance down: the instance is *dead* from the moment of the fault, and it stays dead. How the host shuts an instance down is not yet defined in full. What is defined: `Fault()` makes the instance dead, and drops the payload of a call in progress (R16.6, and E4.5 of the engine binding document). Part III of the engine binding document describes the lifetime and the ownership of an instance in Cobalt.
- **R15.2** The call that causes a fault is itself handled as a call on a dead instance (R15.5).
- **R15.3** If the instance dies during a call from host to guest, because the guest traps or because a call it makes is a fault, the host code that made the call receives the zero value, whatever the guest returns.
- **R15.4** The *zero value* is 0 for an integer type, 0.0 for a float type, false for `bool`, and the value 0 for an enum. A function whose result is `void` just returns. For an enum this is the one exception to R6.10: the value 0 is sent whether or not the enum declares it.

### 15.2 Dead instances
An instance is *dead* once the host has shut it down, after a fault or for any other reason.
- **R15.5** On a dead instance, every import, `take` included, does nothing: the host's function is not called, and nothing is written to the guest's memory. If the call returns, it returns the zero value.
- **R15.6** The host MUST NOT call an export or run a callback of a dead instance. Host code that tries to gets the zero value.

### 15.3 Guest bugs that are not faults *(informative)*
The host does not detect these, and they do not end the instance:
- a callback id that is 0, or that the guest never registered (R13.2, R6.47): running it later does nothing (R13.8);
- an enum value that the enum does not declare, or a `bool` other than 0 and 1;
- a `string` that is not valid UTF-8;
- `*` arguments that overlap other arguments.

A host function receives these values as they were sent, which can lead to unexpected results. For a `bool` byte in memory that is not 0 or 1, the receiver's behaviour is undefined (R6.4).

A result of 0 can reach a caller after a fault, on a dead instance, or when the host runs a callback that the guest has dropped.

A guest module can also have an import or an export whose Wasm type is not the one that Part III gives it (R14.2, R14.4). The host and the guest are built from the same IDL files (R9.1), so this is a mistake in the build. A host that does not check the Wasm types when it instantiates the module (R14.6) then passes and receives wrong values in the calls of that function. If it notices the difference during a call, it can shut the instance down (15.2).

---

# Part IV. The C++ host binding

Part IV defines the C++ code that the IDL generator writes for the host, and what host code has to provide. The names, signatures and type mappings in it are normative. Function bodies in the examples of host code only illustrate. Section 16.9 defines what the generated glue does.

## 16. The C++ host binding

### 16.1 Generated files
- **R16.1** For each interface that has declarations (R4.9), the IDL generator writes three files, named after the interface. A file has nothing but its first comment if the interface has nothing for it: an interface with only constants and plain types has such a `_raw.h` and such a `_glue.cc`. `runtime` is the exception: it has no glue file (R16.8). The first comment of a file says which IDL file it is generated from, and what the file is. It can end with a paragraph that tells how the file is made again, such as "To change this file, change the IDL file and run cobalt/wasm/tools/regen.py.", and a file can have a licence comment before it. The C++ examples of this document leave all three out. The examples show the code that the IDL generator writes. Their comments are written for this document, and their lines can be broken in other places than those of a generated file.

| File | Content | Used by |
|---|---|---|
| `<interface>_host.h` | the interface's constants, types and callback types (16.3, 16.6); a declaration of the function of each import, which host code implements (16.4); a declaration of the function of each export, which host code calls (16.7) | host code, the glue |
| `<interface>_raw.h` | a declaration of the raw function of each import and export (16.8); the wire struct of each indirect struct (R16.31) | the glue, the engine binding |
| `<interface>_glue.cc` | the glue (16.9): the definition of the raw function of each import and of the function of each export, and what these need: the function that a callback runs, and the conversions of indirect structs | nothing includes it: it is compiled into the host |

*Informative.* An import and an export each use all three files, in opposite directions:

| | `<interface>_host.h` declares | `<interface>_raw.h` declares | `<interface>_glue.cc` defines |
|---|---|---|---|
| an import | the function that host code implements | its raw function, which the engine's import binding calls | the raw function: it checks the arguments and calls the host's function |
| an export | the function that host code calls | its raw function, which the engine's export binding defines | the export's function: it builds the payload and calls the raw function |
| a callback type | the callback type's alias | nothing: a callback runs through a run function of `runtime` (R13.7) | the function that a callback of the type runs |
| an indirect struct | the struct that host code uses | its wire struct | the conversion between the two |

- **R16.2** The IDL generator also writes the *binding description*, the file `binding_description.json`: a list of every import and export, with its Wasm name (R12.1, R13.1), its Wasm types, and the name of its raw function (16.8). It is the same for every engine. Each engine has an *engine generator*, which reads the description and writes the *engine binding* of that engine, in full: the *import binding*, which calls the raw function of each import (R16.29), and the *export binding*, which defines the raw function of each export (R16.30). The engine binding document defines the binding description and the engine binding.
- **R16.3** Every generated name follows 5.5. Everything generated is in the C++ namespace `cobalt::wasm`, and the raw functions are in `cobalt::wasm::raw`.
- **R16.4** Host code includes the `_host.h` files only. It never uses a raw function.

### 16.2 Support code
The generated code builds on a small amount of hand-written code, which is the same for every interface and for every engine. Appendix B shows it in full.

| File | What it is for |
|---|---|
| `wasm_env.h`, `wasm_env.cc` | `WasmEnv`, one instance of a guest module, and `WasmEnvPtr`, a weak pointer to it. For the glue, they also have what one call needs: the marks that an import or a call to the guest is running, the memory for the temporary arrays of an import, and the builder of a payload. |
| `guest_memory.h`, `guest_memory.cc` | for the glue: checked views of data in the guest's memory (R12.9) |
| `runtime_take.cc` | the raw function of `take` (R16.8) |

Host code uses two names of the support code:

| Name | What it is |
|---|---|
| `WasmEnv` | one instance of a guest module, with its memory. `GetWeakPtr()` gives its `WasmEnvPtr`. `task_runner()` gives the task runner of the instance's thread. |
| `WasmEnvPtr` | a weak pointer to a `WasmEnv`: `base::WeakPtr<WasmEnv>` |

- **R16.5** Every function of 16.4 and 16.7 has `const WasmEnvPtr& env` as its first parameter. It says which instance the call belongs to. A raw function has `WasmEnv& env` instead (R16.27).
- **R16.6** A `WasmEnvPtr` is null once its instance is dead (chapter 15) or gone, and it stays null. Host code that needs the instance later keeps a copy of `env`. It MUST NOT keep a `WasmEnv*` or a `WasmEnv&`.
- **R16.7** A `WasmEnvPtr` MAY be copied, kept and destroyed on any thread. It MUST be dereferenced only on the instance's thread. Passing it to an export's function (16.7) counts as dereferencing it.
- **R16.8** `take` and the run functions are internal to the binding. For `runtime` the IDL generator writes raw functions only (16.8): `runtime_host.h` has the interface's constants and types, with no function of 16.4 or 16.7, and there is no `runtime_glue.cc`. The support code defines the raw function of `take`, and the engine's export binding defines the raw functions of the run functions (R16.2). Host code does not implement `take` and does not call a run function: it runs a callback by calling `Run` on it (16.6). An enum, a struct or a callback type that `runtime` declares (R4.26) is in `runtime_host.h`, and the wire struct of an indirect struct is in `runtime_raw.h` (R16.31), as for any interface. No glue is generated for them in `runtime`: the glue file of each interface that uses the type has what it needs for it (R16.32).

### 16.3 Types
- **R16.9** Each declaration of an interface becomes this in `<interface>_host.h`:

| IDL declaration | C++ |
|---|---|
| constant | `inline constexpr` of the matching type; `std::string_view` for a `string` constant |
| enum | an ordinary enum with `uint32_t` as its underlying type. Its enumerators have the names of 5.5. |
| typedef of a number type, `bool` or `ARRAY(T, N)`, or of another such typedef | a type alias (`using`) |
| typedef of `ARRAY(T)`, or of another such typedef | no type of its own: wherever it is used, the generated code writes the type it names |
| plain struct | a struct with the same fields in the same order |
| indirect struct | a struct with the same fields, whose strings and arrays borrow their data |
| callback type | an alias of `base::RepeatingCallback` (16.6) |

- **R16.10** Inside a struct or an array, each type is written like this:

| IDL type | C++ type of a field or element |
|---|---|
| `int32_t`, `uint32_t`, `int64_t`, `uint64_t`, `float`, `double`, `uint8_t`, `bool` | the same type |
| enum, struct, typedef | its generated type (R16.9) |
| `ARRAY(T, N)` | `std::array<T, N>` |
| `string` | `std::string_view` |
| `ARRAY(T)` | `base::span<const T>` |

- **R16.11** A generated plain struct has exactly the layout of Part III. The header checks this at compile time: the size and alignment of the struct, and the offset of every field. So that this holds on every target, a member whose type is `int64_t`, `uint64_t` or `double`, a typedef of one of them, or a fixed-size array of them, is declared with `alignas(8)`: `alignas(8) int64_t position;`. Part III aligns these types to 8 (6.12), and a C++ compiler for 32-bit x86 aligns them to 4 inside a struct. `alignas(8)` is not a part of the member's type, which is that of R16.10. A member whose type is a struct needs none: the struct has its alignment from its own members. The generated struct of an indirect struct does not have the layout of Part III, and has no `alignas`.
- **R16.12** An enum value received from the guest can be any 32-bit value: the host does not check it (R6.10).

*Example.* The constant and the types of the file in chapter 10, in `player_host.h`. Each plain struct is followed by its layout checks (R16.11):
```cpp
inline constexpr uint32_t COBALT_PLAYER_KEY_ID_SIZE = 16;

using CobaltPlayerHandle = uint32_t;
using CobaltPlayerKeyId = std::array<uint8_t, 16>;

enum CobaltPlayerState : uint32_t {
  COBALT_PLAYER_STATE_INITIALIZED = 0,
  COBALT_PLAYER_STATE_PREROLLING = 1,
  COBALT_PLAYER_STATE_PRESENTING = 2,
};

enum CobaltPlayerInfoFlag : uint32_t {
  COBALT_PLAYER_INFO_FLAG_PAUSED = 1,
  COBALT_PLAYER_INFO_FLAG_MUTED = 2,
};

struct CobaltPlayerSubsample {
  uint32_t clear_bytes;
  uint32_t encrypted_bytes;
};
static_assert(sizeof(CobaltPlayerSubsample) == 8 &&
              alignof(CobaltPlayerSubsample) == 4);
static_assert(offsetof(CobaltPlayerSubsample, clear_bytes) == 0);
static_assert(offsetof(CobaltPlayerSubsample, encrypted_bytes) == 4);

struct CobaltPlayerInfo {
  alignas(8) int64_t position;
  alignas(8) double volume;
  uint32_t flags;
};
static_assert(sizeof(CobaltPlayerInfo) == 24 && alignof(CobaltPlayerInfo) == 8);
static_assert(offsetof(CobaltPlayerInfo, position) == 0);
static_assert(offsetof(CobaltPlayerInfo, volume) == 8);
static_assert(offsetof(CobaltPlayerInfo, flags) == 16);

// An indirect struct: `data` and `subsamples` borrow their data.
struct CobaltPlayerSample {
  int64_t timestamp;
  base::span<const uint8_t> data;
  CobaltPlayerKeyId key_id;
  base::span<const CobaltPlayerSubsample> subsamples;
};
```

### 16.4 Imports: the functions the host implements
- **R16.13** For each import of an interface other than `runtime`, `<interface>_host.h` declares a function with the import's generated name. Its parameters are `const WasmEnvPtr& env`, then one for each IDL parameter, with the same name and this type:

| IDL parameter | C++ parameter |
|---|---|
| a number type | the same type |
| `bool` | `bool` |
| an enum, or a typedef of a scalar type | its generated type |
| `string` | `std::string_view` |
| `ARRAY(T)` | `base::span<const T>` |
| `ARRAY(T, N)` | `const std::array<T, N>&` |
| a struct `S`, plain or indirect | `const S&` |
| a callback type `C` | `C`, by value |
| `T*`, a value (R6.38) | `T*` |
| `ARRAY(T)*`, a buffer (R6.39) | `base::span<T>` |

  A typedef is written as its generated alias, where it has one (R16.9): a parameter of the type `key_id` is `const CobaltPlayerKeyId&`. The result is `void`, or the C++ type of the IDL result.
- **R16.14** The host MUST define each of these functions exactly once.
- **R16.15** The glue calls the function on the instance's thread, with arguments that it has checked (R12.9). `env` is not null when the call starts, so host code uses it without a check, as in `env->task_runner()`. If the host's function shuts the instance down itself, `env` is null from then on. The host's function MUST NOT destroy the env of the instance, or what owns it, before it returns: `env` refers to a member of that env, and the glue can use the env after the function has returned.
- **R16.16** A `std::string_view`, span or reference argument is valid until the host function returns: the guest's memory does not change while an import runs (R7.15). Host code MUST NOT use it after that, and copies what it needs to keep (R7.13). It refers to the guest's memory, or to a temporary that the glue built for the call: an indirect struct, or an array whose elements are strings, variable-length arrays or indirect structs. A callback is different: it is passed by value, and host code MAY store it and run it later (R16.22).

*Example.* The imports of the file in chapter 10, in `player_host.h`:
```cpp
CobaltPlayerHandle cobalt_player_create(const WasmEnvPtr& env,
                                        std::string_view surface_token,
                                        CobaltPlayerErrorCallback on_error);
void cobalt_player_destroy(const WasmEnvPtr& env, CobaltPlayerHandle player);
bool cobalt_player_write_sample(const WasmEnvPtr& env,
                                CobaltPlayerHandle player,
                                const CobaltPlayerSample& sample);
bool cobalt_player_get_info(const WasmEnvPtr& env,
                            CobaltPlayerHandle player,
                            CobaltPlayerInfo* info);
bool cobalt_player_get_video_size(const WasmEnvPtr& env,
                                  CobaltPlayerHandle player,
                                  CobaltRuntimeSize* video_size);
CobaltPlayerState cobalt_player_get_state(const WasmEnvPtr& env,
                                          CobaltPlayerHandle player);
```

### 16.5 Modifier `*` on parameters
A parameter with `*` is either a value or a buffer (R6.37). In both cases the host works directly on the guest's memory.
- **R16.17** A `T*` argument points to the guest's value, in the guest's memory. The host reads and changes it in place (R6.38). The pointer is valid only during the call.
- **R16.18** An `ARRAY(T)*` argument is a `base::span<T>`: the guest's buffer, in place. The host reads and changes its elements (R6.39). The span is valid only during the call.

*Example.*
```cpp
uint32_t cobalt_player_read(const WasmEnvPtr& env, CobaltPlayerHandle player,
                            base::span<uint8_t> buffer) {
  return static_cast<uint32_t>(ReadSomewhere(buffer));   // the number of bytes written
}
```

### 16.6 Callbacks
- **R16.19** For each callback type, `<interface>_host.h` declares a type alias with the type's generated name. It names a `base::RepeatingCallback` whose parameters are those of the callback type, with the types of the table in 16.7, and whose result is the callback type's result. A callback that the glue passes to an import stands for one callback of one instance.
- **R16.20** Host code runs a callback with `Run`. `Run` runs the guest's callback (13.2) and returns what the guest returned. A string that host code passes to `Run` MUST be valid UTF-8, and the data of the arguments MUST stay valid and unchanged until `Run` returns, as for an export (R16.25).
- **R16.21** `Run` does nothing, and returns the zero value (R15.4), if the instance is dead or gone, or if the guest has dropped the callback.

  *Informative.* The last case holds as long as the guest has not given the id of the dropped callback to a later callback. The Rust binding does that only after tens of thousands of other callbacks (R17.40).
- **R16.22** A callback can be copied, and kept for as long as host code wants, also after its instance is gone. It gives no access to the callback's id. The glue never passes a null callback. A callback that host code default-constructs is null, like any `base::RepeatingCallback`, and MUST NOT be run.
- **R16.23** `Run` MUST be called on the instance's thread. It MUST NOT be called while an import of the same instance is running, or while another call from host to guest of that instance is in progress (R7.15). The support code treats a `Run` that breaks this as a fatal error of the host. A callback MAY be copied, moved and destroyed on any thread. Host code on another thread posts a task to the instance's thread, with the task runner of 16.2, which runs the callback.

*Informative: a warning.* A task that runs a callback later has to own the data of its arguments. `base::BindOnce` stores each argument with the type it is given. A `std::string` or a `std::vector` is copied into the task. A `std::string_view` or a span is stored as a view, and can point at freed memory when the task runs. Nothing detects this. It matters most for the views that an import receives, which are valid only during the call (R16.16). The example below binds a `std::string`.

*Informative.* A callback with a result can't be posted this way: a task has no result, so `base::BindOnce` of such a callback is not a task. Host code that needs the result calls `Run` on the instance's thread.

*Example.* A callback type and the import that takes it, from the file in chapter 10:
```c
typedef void error_callback(uint32_t code, string message);
MODULE_IMPORT handle create(string surface_token, error_callback on_error);
```
What `player_host.h` has for them:
```cpp
using CobaltPlayerErrorCallback =
    base::RepeatingCallback<void(uint32_t code, std::string_view message)>;

CobaltPlayerHandle cobalt_player_create(const WasmEnvPtr& env,
                                        std::string_view surface_token,
                                        CobaltPlayerErrorCallback on_error);
```
Host code that keeps the callback, and runs it when another thread reports an error:
```cpp
class Player {
 public:
  // Called from cobalt_player_create(), on the instance's thread.
  static std::unique_ptr<Player> Create(const WasmEnvPtr& env,
                                        std::string_view surface_token,
                                        CobaltPlayerErrorCallback on_error) {
    if (surface_token.empty()) {
      return nullptr;
    }
    return std::make_unique<Player>(env, std::move(on_error));
  }

  Player(const WasmEnvPtr& env, CobaltPlayerErrorCallback on_error)
      : task_runner_(env->task_runner()), on_error_(std::move(on_error)) {}

  // The media pipeline calls this on any thread. The task owns a copy of
  // `message`, and runs the callback on the instance's thread.
  void OnPipelineError(uint32_t code, const std::string& message) {
    task_runner_->PostTask(FROM_HERE,
                           base::BindOnce(on_error_, code, message));
  }

 private:
  const scoped_refptr<base::SingleThreadTaskRunner> task_runner_;
  const CobaltPlayerErrorCallback on_error_;   // kept after the import returns
};
```

### 16.7 Exports: the functions the host calls
- **R16.24** For each export of an interface other than `runtime`, `<interface>_host.h` declares a function with the export's generated name. Its parameters are `const WasmEnvPtr& env`, then one for each IDL parameter, with the same name and this type:

| IDL parameter | C++ parameter |
|---|---|
| a number type | the same type |
| `bool` | `bool` |
| an enum, or a typedef of a scalar type | its generated type |
| `string` | `std::string_view` |
| `ARRAY(T)` | `base::span<const T>` |
| `ARRAY(T, N)` | `const std::array<T, N>&` |
| a struct `S`, plain or indirect | `const S&` |

  A typedef is written as its generated alias, where it has one (R16.9): a parameter of the type `key_id` is `const CobaltPlayerKeyId&`. The result is `void`, or the C++ type of the IDL result.
- **R16.25** The function calls the guest's export and returns its result. It builds the payload (R13.11). Every string that host code passes MUST be valid UTF-8 (R6.27): the function sends its bytes as they are. In a build that has DCHECKs enabled, the support code treats a string that is not valid UTF-8 as a fatal error of the host. The data that the arguments refer to MUST stay valid and unchanged until the function returns: the binding does not copy it until the guest takes the payload. The function MUST be called on the instance's thread. It MUST NOT be called while an import of the same instance is running, or while another call from host to guest of that instance is in progress (R7.15). The support code treats a call that breaks this as a fatal error of the host.
- **R16.26** The function does nothing, and returns the zero value, if `env` is null: the instance is dead (R15.6) or gone. Host code needs no check of its own before the call. The function also returns the zero value if the instance dies during the call (R15.3).

*Informative.* The support code gives every string and every array that is not empty its own place in the data part of the payload (`Payload`, Appendix B), so no two pieces of data overlap, which is more than R13.11 asks.

*Example.* Two exports: the one of the file in chapter 10, and the one that 7.2 shows for an interface `app`:
```c
interface player {
MODULE_EXPORT void on_suspend(bool will_resume);
}

interface app {
MODULE_EXPORT bool on_deep_link(string url);
}
```
What `player_host.h` and `app_host.h` have for them:
```cpp
void cobalt_player_on_suspend(const WasmEnvPtr& env, bool will_resume);
bool cobalt_app_on_deep_link(const WasmEnvPtr& env, std::string_view url);
```
Host code that calls them:
```cpp
class AppEvents {
 public:
  // On the instance's thread, for example in an import.
  explicit AppEvents(const WasmEnvPtr& env) : env_(env) {}

  // Both run on the instance's thread, from a task: no import is running.
  void Suspend(bool will_resume) {
    cobalt_player_on_suspend(env_, will_resume);
  }

  // Returns whether the app handled the link.
  bool OpenLink(const std::string& url) {
    return cobalt_app_on_deep_link(env_, url);
  }

 private:
  const WasmEnvPtr env_;   // a copy, kept (R16.6)
};
```

### 16.8 Raw functions
A raw function has the Wasm values of Part III as its parameters. Raw functions are the boundary between the generated code and the engine. Host code never uses one (R16.4).
- **R16.27** For each import and export, `<interface>_raw.h` declares a raw function with the same name, in the namespace `raw`. Its parameters are `WasmEnv& env`, then the Wasm parameters of Part III (R12.2, R13.9). Its result is the Wasm result (R11.9), or `void` if there is none. They have these C++ types:

| Wasm type | C++ type |
|---|---|
| `i32` | `uint32_t` |
| `i64` | `uint64_t` |
| `f32` | `float` |
| `f64` | `double` |

  This includes `runtime`: `runtime_raw.h` declares the raw functions of `take` and of the run functions.

  A raw function is called only by generated code, on the instance's thread, and for an instance that is not dead. So it takes the `WasmEnv` itself, and has no check of its own for a dead instance.
- **R16.28** A raw parameter has the name of its IDL parameter. Where an IDL parameter `p` becomes two Wasm parameters, they are named:

| IDL parameter | Raw parameters |
|---|---|
| `string p` | `p`, `p_len` |
| `ARRAY(T) p`, `ARRAY(T)* p` | `p`, `p_count` |

  The payload size of an export is named `payload_size`.
- **R16.29** The raw function of an import is what the engine's import binding (R16.2) calls when the guest calls the import, unless the instance is dead (E5.2 of the engine binding document has the steps). The glue defines it (16.9). The raw function of `take` is the exception: the support code defines it (R16.8).
- **R16.30** The raw function of an export calls the guest's export with the same Wasm values, and returns its result. The engine's export binding defines it (R16.2), so a program is built with the binding of one engine. The engine layer looks the export up when the guest module is instantiated (R14.6), and the raw function uses what it found. The raw function returns the zero value if the instance dies during the call (R15.3). E6.2 of the engine binding document has its steps. Only generated code calls it: the function of the export (16.7), or, for a run function, the glue function that a callback runs (16.9).
- **R16.31** For each indirect struct, `<interface>_raw.h` also declares its *wire struct*: a struct with the same name, in the namespace `cobalt::wasm::wire`, with the layout of Part III. A `string` or `ARRAY(T)` field is a `wire::Pair`: an address and a count (11.3). A field that is an indirect struct is that struct's wire struct. Every other field has the type of R16.10, with `alignas(8)` where R16.11 has it. The header checks at compile time the size and the alignment of the wire struct, and the offset of every field, as R16.11 says for a plain struct. A plain struct needs no wire struct: its generated struct already has the layout of Part III (R16.11).

*Informative.* Who defines each raw function, and who calls it:

| Raw function of | Defined in | Called by |
|---|---|---|
| an import | `<interface>_glue.cc` | the engine's import binding, when the guest calls the import |
| `take` | the support code | the engine's import binding, when the guest calls `take` |
| an export | the engine's export binding | the export's function in `<interface>_glue.cc` |
| a run function | the engine's export binding | the glue functions that callbacks run |

*Example.* `player_raw.h` for the file in chapter 10, with the include lines left out:
```cpp
namespace cobalt::wasm {

namespace wire {

struct CobaltPlayerSample {
  alignas(8) int64_t timestamp;
  Pair data;
  CobaltPlayerKeyId key_id;
  Pair subsamples;
};
static_assert(sizeof(CobaltPlayerSample) == 40 &&
              alignof(CobaltPlayerSample) == 8);
static_assert(offsetof(CobaltPlayerSample, timestamp) == 0);
static_assert(offsetof(CobaltPlayerSample, data) == 8);
static_assert(offsetof(CobaltPlayerSample, key_id) == 16);
static_assert(offsetof(CobaltPlayerSample, subsamples) == 32);

}  // namespace wire

namespace raw {

// Imports: the glue defines these.
uint32_t cobalt_player_create(WasmEnv& env,
                              uint32_t surface_token,
                              uint32_t surface_token_len,
                              uint32_t on_error);
void cobalt_player_destroy(WasmEnv& env, uint32_t player);
uint32_t cobalt_player_write_sample(WasmEnv& env,
                                    uint32_t player,
                                    uint32_t sample);
uint32_t cobalt_player_get_info(WasmEnv& env, uint32_t player, uint32_t info);
uint32_t cobalt_player_get_video_size(WasmEnv& env,
                                      uint32_t player,
                                      uint32_t video_size);
uint32_t cobalt_player_get_state(WasmEnv& env, uint32_t player);

// Exports: the engine's export binding defines these.
void cobalt_player_on_suspend(WasmEnv& env, uint32_t will_resume);

}  // namespace raw
}  // namespace cobalt::wasm
```
The wire struct of `sample` has a `wire::Pair` where the host's struct has a span. A `string` is two parameters, `surface_token` and `surface_token_len`. A struct, a `*` value and a callback are one `uint32_t` each: an address or an id. `handle`, `bool` and the enum `state` are `uint32_t` too, because a raw function uses Wasm types only.

`runtime_raw.h`, for a `runtime` interface (4.7) that declares `take` and the run functions `run_i` and `run_vi`:
```cpp
namespace cobalt::wasm::raw {

// Imports: the support code defines this.
uint32_t cobalt_runtime_take(WasmEnv& env, uint32_t dst, uint32_t size);

// Exports: the engine's export binding defines these.
uint32_t cobalt_runtime_run_i(WasmEnv& env, uint32_t id);
void cobalt_runtime_run_vi(WasmEnv& env, uint32_t id, uint32_t a0);

}  // namespace cobalt::wasm::raw
```
An export whose parameters are in the payload has one raw parameter, `payload_size` (R16.28): the export `on_deep_link(string url)` of 7.2 has the raw function `uint32_t cobalt_app_on_deep_link(WasmEnv& env, uint32_t payload_size);`.

### 16.9 The glue
The glue is the generated code between the raw functions (16.8) and the functions that host code implements and calls (16.4, 16.6, 16.7). It is built on the support code of 16.2.

*Informative.* The layers that take part in a call, and who writes each:

| Layer | Written by | Knows the engine |
|---|---|---|
| host code | hand | no |
| glue: raw import functions, export functions, the functions that callbacks run | the IDL generator | no |
| support code | hand, once | no |
| engine binding: import binding functions, raw export functions | the engine generator | yes |
| engine layer: instantiation, the env class | hand, once per engine | yes |

- **R16.32** `<interface>_glue.cc` defines the raw function of each import of the interface, the function of each of its exports (16.7), and, in an unnamed namespace, the function that a callback runs (R16.39), for each callback type that an import of the interface takes, and the conversion functions that these need (R16.36, R16.41). No glue file is generated for `runtime` (R16.8).
- **R16.33** Every local variable of the glue, and every parameter that the glue adds to a function, has a name that ends in an underscore. No IDL name can end in one (R5.1), so none of them clashes with an IDL parameter.

**Imports**

- **R16.34** The raw function of an import is called by the engine's import binding, for an instance that is not dead (R16.2). It does these steps, in this order:
  1. It marks an import as running: `auto import_scope_ = env.EnterImport();`
  2. For each parameter `p`, in order, the code of the table below. A helper that returns false has found an address that is not valid, and has reported the fault (R12.9). The function then returns the zero value: `return 0;`, or a plain `return;` if there is no result.
  3. It calls the host's function, written `cobalt::wasm::<name>`, with `env.GetWeakPtr()` and the arguments of the table.
  4. It returns the result: `r ? 1 : 0` for `bool`, `static_cast<uint32_t>(r)` for an enum, and `r` itself for a number.

  | IDL parameter `p` | Code | Argument |
  |---|---|---|
  | a number type | none | `p` |
  | `bool` | none | `p != 0` |
  | an enum `E` | none | `static_cast<E>(p)` |
  | `string` | `std::string_view p_;` `GuestString(env, p, p_len, &p_)` | `p_` |
  | `ARRAY(T)`, `T` plain | `base::span<const T> p_;` `GuestArray(env, p, p_count, &p_)` | `p_` |
  | `ARRAY(T)`, `T` not plain | the code of R16.35 | `p_` |
  | `ARRAY(T, N)` | `const std::array<T, N>* p_;` `GuestValue(env, p, &p_)` | `*p_` |
  | a plain struct `S` | `const S* p_;` `GuestValue(env, p, &p_)` | `*p_` |
  | an indirect struct `S` | `S p_;` `GuestValue(env, p, &p_)`, the overload of R16.36 | `p_` |
  | a callback type `C` | none | `base::BindRepeating(&RunC, env.GetWeakPtr(), p)` (R16.39) |
  | `T*`, a value | `T* p_;` `GuestValue(env, p, &p_)` | `p_` |
  | `ARRAY(T)*`, a buffer | `base::span<T> p_;` `GuestArray(env, p, p_count, &p_)` | `p_` |

- **R16.35** An `ARRAY(T)` parameter whose elements are not plain is read into a temporary array:
  ```cpp
  base::span<const W> p_wire_;
  if (!GuestArray(env, p, p_count, &p_wire_)) {
    return 0;
  }
  auto* p_data_ = static_cast<V*>(
      env.import_arena().Allocate(p_wire_.size() * sizeof(V)));
  base::span<V> p_ = UNSAFE_BUFFERS(base::span<V>(p_data_, p_wire_.size()));
  for (size_t i0_ = 0; i0_ < p_wire_.size(); ++i0_) {
    // Reads p_wire_[i0_] into p_[i0_].
  }
  ```
  `W` is the element's type in memory: `wire::Pair` for a string or an array, and `wire::S` for an indirect struct `S`. `V` is the element's C++ type (R16.10). The loop reads one element with `GuestString` for a string, `GuestArray` for an array of plain elements, and `GuestValue` (R16.36) for an indirect struct, with the element's address: the array's address plus `i0_ * sizeof(wire::S)`. In a loop over indirect structs the index is a `uint32_t`, because it is used in that address; in the other loops it is a `size_t`. For an array whose elements are again not plain, it has the same code once more, with the depth in the names: at depth *n*, which is 1 for the first inner array, the variables are `p_wire<n>_`, `p_data<n>_`, `p<n>_` and `i<n>_`. After the inner loop, the inner temporary array is stored in the element of the outer one: `p_[i0_] = p1_;`.
- **R16.36** For each indirect struct `S` that an import of the interface receives, directly or inside another type, the glue defines an overload of `GuestValue`: `bool GuestValue(WasmEnv& env, uint32_t address, S* out)`. It first gets the wire struct in place, with the template: `const wire::S* in_;` `GuestValue(env, address, &in_)`. It then fills `*out` field by field, in order, and returns false as soon as a helper does:
  - a plain field is copied: `out->f = in_->f;`
  - a string or an array of plain elements is viewed in place: `GuestString(env, in_->f.address, in_->f.count, &out->f)` or `GuestArray(...)`;
  - an indirect struct is read with its own overload, at its address: `GuestValue(env, address + offsetof(wire::S, f), &out->f)`;
  - an array whose elements are not plain is read as R16.35 says.

  There is no by-value template of `GuestValue`. So a call for an indirect struct whose overload is missing does not compile. A struct inside another struct, or inside an array, is checked again by its own overload, although its container has been checked: that costs one more bounds check.

  A temporary array is in the arena of the env, `env.import_arena()`, and lives until the import ends. The arena gives zeroed memory, and the glue constructs nothing in it: zero bytes are an empty string view, an empty span, and a struct of those.

**Exports and callbacks**

- **R16.37** The function of an export does these steps, in this order:
  1. It gets the instance: `WasmEnv* instance_ = env.get();`. If that is null, the instance is dead or gone, and it returns the zero value (R16.26): `if (!instance_) { return <zero value>; }`
  2. It marks the call as in progress: `auto export_scope_ = instance_->EnterExport();`. That is a fatal error of the host unless the caller is on the instance's thread, and neither an import of the instance nor another call from host to guest is running (R7.15, R16.23, R16.25).
  3. If the parameters are passed in the payload (R13.9), it builds the payload:
     - It declares the header as a local struct, `struct Header_ { … };`, with one member for each parameter, in order. A member has the parameter's name and the type of the table below, with `alignas(8)` where R16.11 has it for a member of a plain struct.
     - `static_assert(sizeof(Header_) == <size> && alignof(Header_) == <alignment>);`, with the numbers that the IDL generator works out from R13.11.
     - `Payload& payload_ = instance_->export_payload();`
     - `auto* header_ = static_cast<Header_*>(payload_.AllocateHeader(sizeof(Header_)));`. This starts the payload. `header_` points at its header, which is zeroed, padding included, and does not move while data is appended.
     - For each parameter `p`, in order: `header_->p = <value>;`, with the value that R16.38 gives.
  4. It calls the export's raw function, which the engine's export binding defines (R16.30), with `*instance_` and then `payload_.size()`. If there is no payload, the arguments after `*instance_` are the parameters: `p ? 1 : 0` for `bool`, `static_cast<uint32_t>(p)` for an enum, and `p` itself for a number.
  5. It returns the result: `r != 0` for `bool`, `static_cast<E>(r)` for an enum `E`, and `r` itself for a number.

  | Parameter | Member of `Header_` |
  |---|---|
  | a scalar type | the C++ type of the parameter (R16.10) |
  | `string`, `ARRAY(T)` | `wire::Pair` |
  | `ARRAY(T, N)` | `std::array<T, N>` |
  | a plain struct `S` | `S` |
  | an indirect struct `S` | `wire::S` |

- **R16.38** A value `v` is put in the payload as the table says. The table gives the expression that is stored in the place of `v`: a member of the header, a member of a wire struct (R16.41), or an element of an array that the glue builds.

  | Type of `v` | Expression |
  |---|---|
  | a scalar, a plain struct, `ARRAY(T, N)` | `v` |
  | `string` | `payload_.AppendString(v)` |
  | `ARRAY(T)`, `T` plain | `payload_.AppendArray(v.data(), v.size(), sizeof(T))` |
  | an indirect struct | `ToWire(payload_, v)` (R16.41) |
  | `ARRAY(T)`, `T` not plain | none: the code below sets the place of `v` |

  For an array whose elements are not plain, the glue builds the array of the elements as they are in memory, in the payload. `W` is the type of such an element: `wire::Pair` for a string or an array, and `wire::S` for an indirect struct `S`. `AllocateArray` sets the place of `v`, which is a `wire::Pair`, and returns the elements for the loop to fill:
  ```cpp
  auto* v_ = static_cast<W*>(
      payload_.AllocateArray(v.size(), sizeof(W), &<the place of v>));
  for (size_t i0_ = 0; i0_ < v.size(); ++i0_) {
    UNSAFE_BUFFERS(v_[i0_]) = <the expression for v[i0_], by this table>;
  }
  ```
  So the array itself comes before the data of its elements in the payload, as in Example 2 of 13.3. A nested array at depth *n* uses `v<n>_` and `i<n>_`, where the `v` of these names is the name of the parameter or of the field that the outermost array is, and its place is an element of the outer array.

- **R16.39** For each callback type `C` that an import of the interface takes, also one that another interface declares, the glue defines a function `RunC`: `Run`, then the type's generated name. A callback type that imports of two interfaces take has a `RunC` in each of the two glue files; each is in an unnamed namespace, and the two are the same code. A callback type that no import takes has none. Its parameters are `const WasmEnvPtr& env_` and `uint32_t id_`, then those of the callback type (R16.19), and its result is the callback type's result. The raw function of an import binds the first two when it makes the callback (R16.34), so `Run` of the callback calls `RunC` with the rest. `RunC` does the steps of R16.37, with `env_` where R16.37 has `env`. In step 4 it calls the raw run function of the type's signature (R13.7), with `id_` as the first argument after `*instance_`.
- **R16.40** The generated code has no layout number of its own. Sizes and alignments are written with `sizeof` and `alignof`, and the address of a nested struct with `offsetof` (R16.36). The numbers that the IDL generator works out appear only in `static_assert`s (R16.11, R16.31, R16.37), which stop the build if the compiler's layout is not the layout of Part III.
- **R16.41** For each indirect struct `S` that an export or a callback type of the interface passes, directly or inside another type, the glue defines `wire::S ToWire(Payload& payload, const S& value)`. It declares `wire::S wire_;`, clears it with `UNSAFE_BUFFERS(memset(&wire_, 0, sizeof(wire_)));`, sets each field `f` with `wire_.f = <value>;` by R16.38, and returns it. It is the counterpart of the `GuestValue` overload of R16.36.
- **R16.42** What the glue passes to `AppendString` and `AppendArray` MUST stay valid, and unchanged, until the payload is cleared: until the guest has taken it, or the call from host to guest has ended. The payload keeps a pointer to it, and copies it only in `CopyTo`. The glue passes nothing but the parameters of its function and the data that they refer to. An export's function and a callback's `Run` return after the call to the guest, so that data is valid for long enough; a callback that is run from a posted task gets its arguments from the task, which owns them until `Run` returns (16.6). The glue MUST NOT pass a temporary that it made itself: what the glue builds goes in the payload's own storage, with `AllocateHeader` and `AllocateArray`.

*Example.* `player_glue.cc`, the whole glue file for the file in chapter 10. It has an import with a string and a callback (`create`), an import with an indirect struct (`write_sample`, with its `GuestValue` overload), two imports with a `*` value, an export with no payload (`on_suspend`), and the function that an `error_callback` runs, which has a payload:
```cpp
#include "base/functional/bind.h"
#include "cobalt/wasm/host/core/guest_memory.h"
#include "cobalt/wasm/host/core/wasm_env.h"
#include "cobalt/wasm/host/gen/player_host.h"
#include "cobalt/wasm/host/gen/player_raw.h"
#include "cobalt/wasm/host/gen/runtime_raw.h"

namespace cobalt::wasm {

namespace {

bool GuestValue(WasmEnv& env, uint32_t address, CobaltPlayerSample* out) {
  const wire::CobaltPlayerSample* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  out->timestamp = in_->timestamp;
  if (!GuestArray(env, in_->data.address, in_->data.count, &out->data)) {
    return false;
  }
  out->key_id = in_->key_id;
  if (!GuestArray(env, in_->subsamples.address, in_->subsamples.count,
                  &out->subsamples)) {
    return false;
  }
  return true;
}

// typedef void error_callback(uint32_t code, string message);
void RunCobaltPlayerErrorCallback(const WasmEnvPtr& env_,
                                  uint32_t id_,
                                  uint32_t code,
                                  std::string_view message) {
  WasmEnv* instance_ = env_.get();
  if (!instance_) {
    return;
  }
  auto export_scope_ = instance_->EnterExport();
  struct Header_ {
    uint32_t code;
    wire::Pair message;
  };
  static_assert(sizeof(Header_) == 12 && alignof(Header_) == 4);
  Payload& payload_ = instance_->export_payload();
  auto* header_ =
      static_cast<Header_*>(payload_.AllocateHeader(sizeof(Header_)));
  header_->code = code;
  header_->message = payload_.AppendString(message);
  raw::cobalt_runtime_run_vi(*instance_, id_, payload_.size());
}

}  // namespace

namespace raw {

uint32_t cobalt_player_create(WasmEnv& env,
                              uint32_t surface_token,
                              uint32_t surface_token_len,
                              uint32_t on_error) {
  auto import_scope_ = env.EnterImport();
  std::string_view surface_token_;
  if (!GuestString(env, surface_token, surface_token_len, &surface_token_)) {
    return 0;
  }
  return cobalt::wasm::cobalt_player_create(
      env.GetWeakPtr(), surface_token_,
      base::BindRepeating(&RunCobaltPlayerErrorCallback, env.GetWeakPtr(),
                          on_error));
}

void cobalt_player_destroy(WasmEnv& env, uint32_t player) {
  auto import_scope_ = env.EnterImport();
  cobalt::wasm::cobalt_player_destroy(env.GetWeakPtr(), player);
}

uint32_t cobalt_player_write_sample(WasmEnv& env,
                                    uint32_t player,
                                    uint32_t sample) {
  auto import_scope_ = env.EnterImport();
  CobaltPlayerSample sample_;
  if (!GuestValue(env, sample, &sample_)) {
    return 0;
  }
  return cobalt::wasm::cobalt_player_write_sample(env.GetWeakPtr(), player,
                                                  sample_)
             ? 1
             : 0;
}

uint32_t cobalt_player_get_info(WasmEnv& env, uint32_t player, uint32_t info) {
  auto import_scope_ = env.EnterImport();
  CobaltPlayerInfo* info_;
  if (!GuestValue(env, info, &info_)) {
    return 0;
  }
  return cobalt::wasm::cobalt_player_get_info(env.GetWeakPtr(), player, info_)
             ? 1
             : 0;
}

uint32_t cobalt_player_get_video_size(WasmEnv& env,
                                      uint32_t player,
                                      uint32_t video_size) {
  auto import_scope_ = env.EnterImport();
  CobaltRuntimeSize* video_size_;
  if (!GuestValue(env, video_size, &video_size_)) {
    return 0;
  }
  return cobalt::wasm::cobalt_player_get_video_size(env.GetWeakPtr(), player,
                                                    video_size_)
             ? 1
             : 0;
}

uint32_t cobalt_player_get_state(WasmEnv& env, uint32_t player) {
  auto import_scope_ = env.EnterImport();
  return static_cast<uint32_t>(
      cobalt::wasm::cobalt_player_get_state(env.GetWeakPtr(), player));
}

}  // namespace raw

void cobalt_player_on_suspend(const WasmEnvPtr& env, bool will_resume) {
  WasmEnv* instance_ = env.get();
  if (!instance_) {
    return;
  }
  auto export_scope_ = instance_->EnterExport();
  raw::cobalt_player_on_suspend(*instance_, will_resume ? 1 : 0);
}

}  // namespace cobalt::wasm
```

Section 16.10 has the glue of an interface with the cases that this file does not have: arrays of strings, nested structs, and callbacks with a result or with many parameters.

### 16.10 Example (informative)
The examples of 16.3 to 16.9 are for the file in chapter 10. This section shows an interface `demo`, made up for the cases that file does not have: a `*` buffer, an array of strings in both directions, a struct that holds an array of strings, a struct that holds that struct and an array of it, indirect structs in a payload, an export with scalars next to a string, a callback with a result, and a callback type with more than five scalar parameters. It uses two types of `player`: `subsample` and `sample`.
```c
interface demo {

struct playlist {
  string name;
  ARRAY(string) urls;
};

struct library {
  string owner;
  playlist favorite;
  ARRAY(playlist) all;
};

typedef bool ready_callback();
typedef void stats_callback(uint32_t frames, uint32_t dropped, int64_t position,
                            double rate, bool stalled, uint32_t bitrate);

MODULE_IMPORT uint32_t get_name(uint32_t item, ARRAY(uint8_t)* name);
MODULE_IMPORT void set_tags(ARRAY(string) tags);
MODULE_IMPORT void set_playlist(playlist playlist);
MODULE_IMPORT void set_library(library library);
MODULE_IMPORT void watch(ready_callback on_ready, stats_callback on_stats);

MODULE_EXPORT bool on_deep_link(string url);
MODULE_EXPORT void on_tags(ARRAY(string) tags);
MODULE_EXPORT uint32_t on_message(uint32_t channel, string text, double time,
                                  player::subsample range);
MODULE_EXPORT void on_sample(player::sample sample);
MODULE_EXPORT void on_library(library library);

}
```
`demo_host.h`, with the include lines left out:
```cpp
namespace cobalt::wasm {

// Indirect structs: the strings and arrays borrow their data.
struct CobaltDemoPlaylist {
  std::string_view name;
  base::span<const std::string_view> urls;
};

struct CobaltDemoLibrary {
  std::string_view owner;
  CobaltDemoPlaylist favorite;
  base::span<const CobaltDemoPlaylist> all;
};

using CobaltDemoReadyCallback = base::RepeatingCallback<bool()>;
using CobaltDemoStatsCallback =
    base::RepeatingCallback<void(uint32_t frames,
                                 uint32_t dropped,
                                 int64_t position,
                                 double rate,
                                 bool stalled,
                                 uint32_t bitrate)>;

// Imports: the host implements these.
uint32_t cobalt_demo_get_name(const WasmEnvPtr& env,
                              uint32_t item,
                              base::span<uint8_t> name);
void cobalt_demo_set_tags(const WasmEnvPtr& env,
                          base::span<const std::string_view> tags);
void cobalt_demo_set_playlist(const WasmEnvPtr& env,
                              const CobaltDemoPlaylist& playlist);
void cobalt_demo_set_library(const WasmEnvPtr& env,
                             const CobaltDemoLibrary& library);
void cobalt_demo_watch(const WasmEnvPtr& env,
                       CobaltDemoReadyCallback on_ready,
                       CobaltDemoStatsCallback on_stats);

// Exports: the host calls these.
bool cobalt_demo_on_deep_link(const WasmEnvPtr& env, std::string_view url);
void cobalt_demo_on_tags(const WasmEnvPtr& env,
                         base::span<const std::string_view> tags);
uint32_t cobalt_demo_on_message(const WasmEnvPtr& env,
                                uint32_t channel,
                                std::string_view text,
                                double time,
                                const CobaltPlayerSubsample& range);
void cobalt_demo_on_sample(const WasmEnvPtr& env,
                           const CobaltPlayerSample& sample);
void cobalt_demo_on_library(const WasmEnvPtr& env,
                            const CobaltDemoLibrary& library);

}  // namespace cobalt::wasm
```
`demo_raw.h`, with the include lines left out. `playlist` and `library` are indirect structs, so each has a wire struct (R16.31). Every export has a payload, so its raw function has one parameter, the payload size:
```cpp
namespace cobalt::wasm {

namespace wire {

struct CobaltDemoPlaylist {
  Pair name;
  Pair urls;
};
static_assert(sizeof(CobaltDemoPlaylist) == 16 &&
              alignof(CobaltDemoPlaylist) == 4);
static_assert(offsetof(CobaltDemoPlaylist, name) == 0);
static_assert(offsetof(CobaltDemoPlaylist, urls) == 8);

struct CobaltDemoLibrary {
  Pair owner;
  CobaltDemoPlaylist favorite;
  Pair all;
};
static_assert(sizeof(CobaltDemoLibrary) == 32 &&
              alignof(CobaltDemoLibrary) == 4);
static_assert(offsetof(CobaltDemoLibrary, owner) == 0);
static_assert(offsetof(CobaltDemoLibrary, favorite) == 8);
static_assert(offsetof(CobaltDemoLibrary, all) == 24);

}  // namespace wire

namespace raw {

// Imports: the glue defines these.
uint32_t cobalt_demo_get_name(WasmEnv& env,
                              uint32_t item,
                              uint32_t name,
                              uint32_t name_count);
void cobalt_demo_set_tags(WasmEnv& env, uint32_t tags, uint32_t tags_count);
void cobalt_demo_set_playlist(WasmEnv& env, uint32_t playlist);
void cobalt_demo_set_library(WasmEnv& env, uint32_t library);
void cobalt_demo_watch(WasmEnv& env, uint32_t on_ready, uint32_t on_stats);

// Exports: the engine's export binding defines these.
uint32_t cobalt_demo_on_deep_link(WasmEnv& env, uint32_t payload_size);
void cobalt_demo_on_tags(WasmEnv& env, uint32_t payload_size);
uint32_t cobalt_demo_on_message(WasmEnv& env, uint32_t payload_size);
void cobalt_demo_on_sample(WasmEnv& env, uint32_t payload_size);
void cobalt_demo_on_library(WasmEnv& env, uint32_t payload_size);

}  // namespace raw
}  // namespace cobalt::wasm
```
`demo_glue.cc`. `sample` is a struct of `player`, and `demo` passes it in an export, so this file has its `ToWire` (R16.41):
```cpp
#include <stddef.h>
#include <string.h>

#include "base/functional/bind.h"
#include "cobalt/wasm/host/core/guest_memory.h"
#include "cobalt/wasm/host/core/wasm_env.h"
#include "cobalt/wasm/host/gen/demo_host.h"
#include "cobalt/wasm/host/gen/demo_raw.h"
#include "cobalt/wasm/host/gen/player_raw.h"
#include "cobalt/wasm/host/gen/runtime_raw.h"

namespace cobalt::wasm {

namespace {

bool GuestValue(WasmEnv& env, uint32_t address, CobaltDemoPlaylist* out) {
  const wire::CobaltDemoPlaylist* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  if (!GuestString(env, in_->name.address, in_->name.count, &out->name)) {
    return false;
  }
  base::span<const wire::Pair> urls_wire_;
  if (!GuestArray(env, in_->urls.address, in_->urls.count, &urls_wire_)) {
    return false;
  }
  auto* urls_data_ = static_cast<std::string_view*>(
      env.import_arena().Allocate(urls_wire_.size() *
                                  sizeof(std::string_view)));
  base::span<std::string_view> urls_ = UNSAFE_BUFFERS(
      base::span<std::string_view>(urls_data_, urls_wire_.size()));
  for (size_t i0_ = 0; i0_ < urls_wire_.size(); ++i0_) {
    if (!GuestString(env, urls_wire_[i0_].address, urls_wire_[i0_].count,
                     &urls_[i0_])) {
      return false;
    }
  }
  out->urls = urls_;
  return true;
}

bool GuestValue(WasmEnv& env, uint32_t address, CobaltDemoLibrary* out) {
  const wire::CobaltDemoLibrary* in_;
  if (!GuestValue(env, address, &in_)) {
    return false;
  }
  if (!GuestString(env, in_->owner.address, in_->owner.count, &out->owner)) {
    return false;
  }
  if (!GuestValue(env, address + offsetof(wire::CobaltDemoLibrary, favorite),
                  &out->favorite)) {
    return false;
  }
  base::span<const wire::CobaltDemoPlaylist> all_wire_;
  if (!GuestArray(env, in_->all.address, in_->all.count, &all_wire_)) {
    return false;
  }
  auto* all_data_ = static_cast<CobaltDemoPlaylist*>(
      env.import_arena().Allocate(all_wire_.size() *
                                  sizeof(CobaltDemoPlaylist)));
  base::span<CobaltDemoPlaylist> all_ = UNSAFE_BUFFERS(
      base::span<CobaltDemoPlaylist>(all_data_, all_wire_.size()));
  for (uint32_t i0_ = 0; i0_ < all_wire_.size(); ++i0_) {
    if (!GuestValue(env,
                    in_->all.address + i0_ * sizeof(wire::CobaltDemoPlaylist),
                    &all_[i0_])) {
      return false;
    }
  }
  out->all = all_;
  return true;
}

wire::CobaltPlayerSample ToWire(Payload& payload,
                                const CobaltPlayerSample& value) {
  wire::CobaltPlayerSample wire_;
  UNSAFE_BUFFERS(memset(&wire_, 0, sizeof(wire_)));
  wire_.timestamp = value.timestamp;
  wire_.data = payload.AppendArray(value.data.data(), value.data.size(),
                                   sizeof(uint8_t));
  wire_.key_id = value.key_id;
  wire_.subsamples = payload.AppendArray(value.subsamples.data(),
                                         value.subsamples.size(),
                                         sizeof(CobaltPlayerSubsample));
  return wire_;
}

wire::CobaltDemoPlaylist ToWire(Payload& payload,
                                const CobaltDemoPlaylist& value) {
  wire::CobaltDemoPlaylist wire_;
  UNSAFE_BUFFERS(memset(&wire_, 0, sizeof(wire_)));
  wire_.name = payload.AppendString(value.name);
  auto* urls_ = static_cast<wire::Pair*>(payload.AllocateArray(
      value.urls.size(), sizeof(wire::Pair), &wire_.urls));
  for (size_t i0_ = 0; i0_ < value.urls.size(); ++i0_) {
    UNSAFE_BUFFERS(urls_[i0_]) = payload.AppendString(value.urls[i0_]);
  }
  return wire_;
}

wire::CobaltDemoLibrary ToWire(Payload& payload,
                               const CobaltDemoLibrary& value) {
  wire::CobaltDemoLibrary wire_;
  UNSAFE_BUFFERS(memset(&wire_, 0, sizeof(wire_)));
  wire_.owner = payload.AppendString(value.owner);
  wire_.favorite = ToWire(payload, value.favorite);
  auto* all_ = static_cast<wire::CobaltDemoPlaylist*>(payload.AllocateArray(
      value.all.size(), sizeof(wire::CobaltDemoPlaylist), &wire_.all));
  for (size_t i0_ = 0; i0_ < value.all.size(); ++i0_) {
    UNSAFE_BUFFERS(all_[i0_]) = ToWire(payload, value.all[i0_]);
  }
  return wire_;
}

// typedef bool ready_callback();
bool RunCobaltDemoReadyCallback(const WasmEnvPtr& env_, uint32_t id_) {
  WasmEnv* instance_ = env_.get();
  if (!instance_) {
    return false;
  }
  auto export_scope_ = instance_->EnterExport();
  return raw::cobalt_runtime_run_i(*instance_, id_) != 0;
}

// typedef void stats_callback(uint32_t frames, uint32_t dropped,
//                             int64_t position, double rate, bool stalled,
//                             uint32_t bitrate);
// Six scalar parameters, more than MAX_CALLBACK_PARAMS: in the payload (R13.9).
void RunCobaltDemoStatsCallback(const WasmEnvPtr& env_,
                                uint32_t id_,
                                uint32_t frames,
                                uint32_t dropped,
                                int64_t position,
                                double rate,
                                bool stalled,
                                uint32_t bitrate) {
  WasmEnv* instance_ = env_.get();
  if (!instance_) {
    return;
  }
  auto export_scope_ = instance_->EnterExport();
  struct Header_ {
    uint32_t frames;
    uint32_t dropped;
    alignas(8) int64_t position;
    alignas(8) double rate;
    bool stalled;
    uint32_t bitrate;
  };
  static_assert(sizeof(Header_) == 32 && alignof(Header_) == 8);
  Payload& payload_ = instance_->export_payload();
  auto* header_ =
      static_cast<Header_*>(payload_.AllocateHeader(sizeof(Header_)));
  header_->frames = frames;
  header_->dropped = dropped;
  header_->position = position;
  header_->rate = rate;
  header_->stalled = stalled;
  header_->bitrate = bitrate;
  raw::cobalt_runtime_run_vi(*instance_, id_, payload_.size());
}

}  // namespace

namespace raw {

// MODULE_IMPORT uint32_t get_name(uint32_t item, ARRAY(uint8_t)* name);
uint32_t cobalt_demo_get_name(WasmEnv& env,
                              uint32_t item,
                              uint32_t name,
                              uint32_t name_count) {
  auto import_scope_ = env.EnterImport();
  base::span<uint8_t> name_;
  if (!GuestArray(env, name, name_count, &name_)) {
    return 0;
  }
  return cobalt::wasm::cobalt_demo_get_name(env.GetWeakPtr(), item, name_);
}

// MODULE_IMPORT void set_tags(ARRAY(string) tags);
void cobalt_demo_set_tags(WasmEnv& env, uint32_t tags, uint32_t tags_count) {
  auto import_scope_ = env.EnterImport();
  base::span<const wire::Pair> tags_wire_;
  if (!GuestArray(env, tags, tags_count, &tags_wire_)) {
    return;
  }
  auto* tags_data_ = static_cast<std::string_view*>(
      env.import_arena().Allocate(tags_wire_.size() *
                                  sizeof(std::string_view)));
  base::span<std::string_view> tags_ = UNSAFE_BUFFERS(
      base::span<std::string_view>(tags_data_, tags_wire_.size()));
  for (size_t i0_ = 0; i0_ < tags_wire_.size(); ++i0_) {
    if (!GuestString(env, tags_wire_[i0_].address, tags_wire_[i0_].count,
                     &tags_[i0_])) {
      return;
    }
  }
  cobalt::wasm::cobalt_demo_set_tags(env.GetWeakPtr(), tags_);
}

// MODULE_IMPORT void set_playlist(playlist playlist);
void cobalt_demo_set_playlist(WasmEnv& env, uint32_t playlist) {
  auto import_scope_ = env.EnterImport();
  CobaltDemoPlaylist playlist_;
  if (!GuestValue(env, playlist, &playlist_)) {
    return;
  }
  cobalt::wasm::cobalt_demo_set_playlist(env.GetWeakPtr(), playlist_);
}

// MODULE_IMPORT void set_library(library library);
void cobalt_demo_set_library(WasmEnv& env, uint32_t library) {
  auto import_scope_ = env.EnterImport();
  CobaltDemoLibrary library_;
  if (!GuestValue(env, library, &library_)) {
    return;
  }
  cobalt::wasm::cobalt_demo_set_library(env.GetWeakPtr(), library_);
}

// MODULE_IMPORT void watch(ready_callback on_ready, stats_callback on_stats);
void cobalt_demo_watch(WasmEnv& env, uint32_t on_ready, uint32_t on_stats) {
  auto import_scope_ = env.EnterImport();
  cobalt::wasm::cobalt_demo_watch(
      env.GetWeakPtr(),
      base::BindRepeating(&RunCobaltDemoReadyCallback, env.GetWeakPtr(),
                          on_ready),
      base::BindRepeating(&RunCobaltDemoStatsCallback, env.GetWeakPtr(),
                          on_stats));
}

}  // namespace raw

// MODULE_EXPORT bool on_deep_link(string url);
bool cobalt_demo_on_deep_link(const WasmEnvPtr& env, std::string_view url) {
  WasmEnv* instance_ = env.get();
  if (!instance_) {
    return false;
  }
  auto export_scope_ = instance_->EnterExport();
  struct Header_ {
    wire::Pair url;
  };
  static_assert(sizeof(Header_) == 8 && alignof(Header_) == 4);
  Payload& payload_ = instance_->export_payload();
  auto* header_ =
      static_cast<Header_*>(payload_.AllocateHeader(sizeof(Header_)));
  header_->url = payload_.AppendString(url);
  return raw::cobalt_demo_on_deep_link(*instance_, payload_.size()) != 0;
}

// MODULE_EXPORT void on_tags(ARRAY(string) tags);
void cobalt_demo_on_tags(const WasmEnvPtr& env,
                         base::span<const std::string_view> tags) {
  WasmEnv* instance_ = env.get();
  if (!instance_) {
    return;
  }
  auto export_scope_ = instance_->EnterExport();
  struct Header_ {
    wire::Pair tags;
  };
  static_assert(sizeof(Header_) == 8 && alignof(Header_) == 4);
  Payload& payload_ = instance_->export_payload();
  auto* header_ =
      static_cast<Header_*>(payload_.AllocateHeader(sizeof(Header_)));
  auto* tags_ = static_cast<wire::Pair*>(payload_.AllocateArray(
      tags.size(), sizeof(wire::Pair), &header_->tags));
  for (size_t i0_ = 0; i0_ < tags.size(); ++i0_) {
    UNSAFE_BUFFERS(tags_[i0_]) = payload_.AppendString(tags[i0_]);
  }
  raw::cobalt_demo_on_tags(*instance_, payload_.size());
}

// MODULE_EXPORT uint32_t on_message(uint32_t channel, string text, double time,
//                                   player::subsample range);
uint32_t cobalt_demo_on_message(const WasmEnvPtr& env,
                                uint32_t channel,
                                std::string_view text,
                                double time,
                                const CobaltPlayerSubsample& range) {
  WasmEnv* instance_ = env.get();
  if (!instance_) {
    return 0;
  }
  auto export_scope_ = instance_->EnterExport();
  struct Header_ {
    uint32_t channel;
    wire::Pair text;
    alignas(8) double time;
    CobaltPlayerSubsample range;
  };
  static_assert(sizeof(Header_) == 32 && alignof(Header_) == 8);
  Payload& payload_ = instance_->export_payload();
  auto* header_ =
      static_cast<Header_*>(payload_.AllocateHeader(sizeof(Header_)));
  header_->channel = channel;
  header_->text = payload_.AppendString(text);
  header_->time = time;
  header_->range = range;
  return raw::cobalt_demo_on_message(*instance_, payload_.size());
}

// MODULE_EXPORT void on_sample(player::sample sample);
void cobalt_demo_on_sample(const WasmEnvPtr& env,
                           const CobaltPlayerSample& sample) {
  WasmEnv* instance_ = env.get();
  if (!instance_) {
    return;
  }
  auto export_scope_ = instance_->EnterExport();
  struct Header_ {
    wire::CobaltPlayerSample sample;
  };
  static_assert(sizeof(Header_) == 40 && alignof(Header_) == 8);
  Payload& payload_ = instance_->export_payload();
  auto* header_ =
      static_cast<Header_*>(payload_.AllocateHeader(sizeof(Header_)));
  header_->sample = ToWire(payload_, sample);
  raw::cobalt_demo_on_sample(*instance_, payload_.size());
}

// MODULE_EXPORT void on_library(library library);
void cobalt_demo_on_library(const WasmEnvPtr& env,
                            const CobaltDemoLibrary& library) {
  WasmEnv* instance_ = env.get();
  if (!instance_) {
    return;
  }
  auto export_scope_ = instance_->EnterExport();
  struct Header_ {
    wire::CobaltDemoLibrary library;
  };
  static_assert(sizeof(Header_) == 32 && alignof(Header_) == 4);
  Payload& payload_ = instance_->export_payload();
  auto* header_ =
      static_cast<Header_*>(payload_.AllocateHeader(sizeof(Header_)));
  header_->library = ToWire(payload_, library);
  raw::cobalt_demo_on_library(*instance_, payload_.size());
}

}  // namespace cobalt::wasm
```

---

# Part V. The Rust guest binding

Part V defines the Rust code that the IDL generator writes for the guest. The names, signatures and type mappings in it are normative. Section 17.8 defines what the generated glue does. Function bodies in the examples of app code only illustrate.

## 17. The Rust guest binding

### 17.1 Generated files
- **R17.1** For each interface that has declarations (R4.9), `runtime` included, the IDL generator writes three Rust source files, named after the interface. A file has nothing but its first comment if the interface has nothing for it. The first comment says which IDL file the file is generated from, and what it is. It can end with a paragraph that tells how the file is made again, such as "To change this file, change the IDL file and run cobalt/wasm/tools/regen.py.", and a file can have a licence comment before it. The examples of this document leave those two out. As in chapter 16, the examples show the generated code, with comments that are written for this document, and their lines can be broken in other places.

| File | Content | Used by |
|---|---|---|
| `<interface>.rs` | the API: the interface's constants, types and callback types (17.3, 17.5); a function for each import (17.4); the trait for the exports (17.6). Every function body is one line, which calls the glue. | app code |
| `<interface>_raw.rs` | the raw ABI (17.7), which is Wasm values and layouts only: the declaration of each Wasm import, the definition of each Wasm export, and the layout checks of every struct and enum | the glue |
| `<interface>_glue.rs` | the glue (17.8): the code between the two | the two other files |

*Informative.* These are the three layers of the C++ files of 16.1. Rust needs no engine binding: the Rust compiler makes the Wasm imports and exports itself. An import, an export, a callback type and a struct each use the files like this:

| | `<interface>.rs` has | `<interface>_raw.rs` has | `<interface>_glue.rs` has |
|---|---|---|---|
| an import | the function that app code calls | the declaration of the Wasm import | the function that turns the arguments into Wasm values and calls the Wasm import |
| an export | the function of the trait, which the app implements | the Wasm export, which the host calls | the function that takes the payload, resolves it and calls the app's function; the macro that connects the app's implementation |
| a callback type | the struct, and its function `new` | nothing: a callback runs through a run function of `runtime` (R13.7) | what `new` does, what dropping the struct does, and what the callback does when the host runs it |
| a struct | the struct | its layout checks | for an indirect struct, the function that resolves one in a payload |

A function has the same name in all three files. They are three modules, so the names do not clash: `player::cobalt_player_create`, `player_glue::cobalt_player_create` and `player_raw::cobalt_player_create`.

- **R17.2** The IDL generator also writes `lib.rs`, the root of the binding crate, once for all IDL files. It has `#![no_std]` and `extern crate alloc;` (R17.6). It declares the support files (17.2) and the three files of every interface that has declarations (R17.1) as modules. Only the `<interface>` modules are public. The support modules have `#[allow(dead_code)]`, because the interfaces of a build need not use all of the support code. The binding crate holds nothing else: app code is in another crate, which uses it. The support files MAY be in another directory than `lib.rs`. `lib.rs` then names each of them with a `#[path]` attribute above its `mod` line, such as `#[path = "../wire.rs"]` above `mod wire;`. The modules keep their names in the crate, so nothing else changes.

*Example.* `lib.rs` for the interfaces `runtime`, `player` and `demo`:
```rust
//! Generated, once for all IDL files. The crate of the guest binding: the
//! support code and the generated files of every interface. It uses `core`
//! and `alloc` only, so it builds with or without the standard library.
#![no_std]

extern crate alloc;

// Support code. App code can't use it (R17.6). The interfaces of a build need
// not use all of it.
#[allow(dead_code)]
mod callbacks;
#[allow(dead_code)]
mod panics;
#[allow(dead_code)]
mod payload;
#[allow(dead_code)]
mod wire;

// Generated, three files for each interface. App code sees `<interface>.rs`
// only: `<interface>_raw.rs` and `<interface>_glue.rs` are private.
pub mod demo;
mod demo_glue;
mod demo_raw;
pub mod player;
mod player_glue;
mod player_raw;
pub mod runtime;
mod runtime_glue;
mod runtime_raw;
```
- **R17.3** Every generated name follows 5.5. Every declaration of 17.3 to 17.6 in `<interface>.rs` is public. The names differ across interfaces (R5.14), so the items of all interfaces can be brought into one scope. The items of `<interface>_raw.rs` and `<interface>_glue.rs` are visible inside the binding crate only, except the macro of R17.23. A generated file has a `use` line for each thing of another file that it uses, and for nothing else.
- **R17.4** No field or parameter name is a Rust keyword (R5.15), so the generated code writes each name as it is, and has no raw identifier.
- **R17.5** App code uses the `<interface>` modules only. It can't use a raw item (17.7), a glue function (17.8) or the support code (17.2).

### 17.2 Support code
The generated code builds on a small amount of hand-written code, which is the same for every interface. Appendix C shows it in full.

| File | What it is for |
|---|---|
| `wire.rs` | `Pair`: a string or a variable-length array as it is in a payload (11.3, R13.11). And the compile-time checks that a `&str` and a `&[T]` are an address and then a count in memory (R17.32). |
| `callbacks.rs` | `Registry`: the callbacks of one signature that are in use (13.2). It gives a callback its id, and runs the callback of an id. Behind the registries is one table for the whole guest module, which gives out the ids and knows which registry each belongs to. |
| `panics.rs` | the panic for an enum value that the enum does not declare, which every enum's `from_raw` calls |
| `payload.rs` | `Payload`: takes the payload of a call from the host (13.4), and resolves its strings and arrays in place (R17.34) |

- **R17.6** The support code provides the callback registry, the handling of payloads, the panic for an undeclared enum value, and the layout check of R17.32. App code uses none of it. It uses the Rust libraries `core` and `alloc` only, so the binding builds with or without the Rust standard library.
- **R17.7** The binding compiles only for 32-bit WebAssembly without threads (R11.1, R14.1). It writes an address as a `u32`, and the support code keeps its state in cells that are correct for one thread only. It is written in the Rust 2024 edition.

### 17.3 Types
- **R17.8** Each declaration of an interface becomes this in `<interface>.rs`:

| IDL declaration | Rust |
|---|---|
| constant | a `pub const` of the matching type; `&str` for a `string` constant |
| enum | a `#[repr(u32)]` enum. Its variants have the names of 5.5. It derives `Clone`, `Copy`, `PartialEq`, `Eq` and `Debug`. |
| typedef of a number type, `bool` or `ARRAY(T, N)`, or of another such typedef | a type alias (`pub type`) |
| typedef of `ARRAY(T)`, or of another such typedef | no type of its own: wherever it is used, the generated code writes the type it names |
| plain struct | a `#[repr(C)]` struct with the same fields in the same order. It derives `Clone`, `Copy` and `Debug`. |
| indirect struct | a `#[repr(C)]` struct with a lifetime, `S<'a>`, with the same fields in the same order. Its strings and arrays are borrowed. It derives `Clone`, `Copy` and `Debug`. |
| callback type | a struct (17.5) |
- **R17.9** Inside a struct or an array, each type is written like this:

| IDL type | Rust type of a field or element |
|---|---|
| `int32_t`, `uint32_t`, `int64_t`, `uint64_t`, `float`, `double`, `uint8_t` | `i32`, `u32`, `i64`, `u64`, `f32`, `f64`, `u8` |
| `bool` | `bool` |
| enum, struct, typedef | its generated type (R17.8) |
| `ARRAY(T, N)` | `[T; N]` |
| `string` | `&'a str` |
| `ARRAY(T)` | `&'a [T]` |

  `'a` is the one lifetime parameter of the struct that has the field.
- **R17.10** A generated struct, plain or indirect, has exactly the layout of Part III. In an indirect struct, a `&'a str` or a `&'a [T]` field is in the place of the pair of 11.3 (R17.32). The generated code checks the layout of every struct at compile time (R17.28).
- **R17.11** No two enumerators of an enum have the same value (R6.8), so every enumerator is a variant of the Rust enum.
- **R17.12** The binding panics if the host sends an enum value that the enum does not declare (R6.10), as the result of an import or as a scalar argument of an export or a callback. It does not check an enum inside a struct, an array or a `*` value that the guest receives (R17.35).

### 17.4 Imports
- **R17.13** For each import of an interface other than `runtime`, `<interface>.rs` has a public function with the import's generated name. It has one parameter for each IDL parameter, with the same name and this type:

| IDL parameter | Rust parameter |
|---|---|
| a number type | `i32`, `u32`, `i64`, `u64`, `f32` or `f64` |
| `bool` | `bool` |
| an enum, or a typedef of a scalar type | its generated type |
| `string` | `&str` |
| `ARRAY(T)` | `&[T]` |
| `ARRAY(T, N)` | `&[T; N]` |
| a plain struct `S` | `&S` |
| an indirect struct `S` | `&S<'_>` |
| a callback type `C` | `&C` |
| `T*`, a value (R6.38) | `&mut T` |
| `ARRAY(T)*`, a buffer (R6.39) | `&mut [T]` |

  A typedef is written as its generated alias, where it has one (R17.8): a parameter of the type `key_id` is `&CobaltPlayerKeyId`. A lifetime is not written in a parameter: `ARRAY(string)` is `&[&str]`, and an array of an indirect struct `S` is `&[S<'_>]`. The result is `()`, or the Rust type of the IDL result.
- **R17.14** The function is safe to call. It passes its arguments as chapter 12 says, and calls the Wasm import (R17.36).
- **R17.15** For an `ARRAY(T)*` parameter, the buffer is the slice that the caller passes. When the import returns, the slice holds what the host left. Its length does not change.
- **R17.16** The Wasm import itself is declared in `<interface>_raw.rs` (R17.26), with the import namespace and name of R12.1. App code can't call it.

### 17.5 Callbacks
- **R17.17** For each callback type, `<interface>.rs` has a public struct with the type's generated name, and a function `new` that makes one from a closure:
  ```rust
  pub fn new(f: impl FnMut(u32, &str) + 'static) -> CobaltPlayerErrorCallback
  ```
  The closure's parameters are those of the callback type, with the types of 17.6, and its result is the callback type's result.
- **R17.18** `new` registers the closure. The callback is *in use* (13.2) from then until the struct is dropped. Dropping the struct drops the closure. If the closure is running (R17.20), it is dropped when its call returns.
- **R17.19** A callback is passed to an import by reference (R17.13). The guest keeps the struct for as long as the host may run the callback.
- **R17.20** The struct can't be cloned. A callback MAY be created or dropped while a callback is running, including the one that is running: its current call still finishes.
- **R17.21** The closure's `&str`, slice, array and struct arguments, and what they refer to, are valid only during the call (R7.13).

*Informative.* The host never runs a callback or calls an export while the guest is inside a call to an import (R7.15). So a closure, or an export function, never starts while other app code is in the middle of its work.

### 17.6 Exports
- **R17.22** For each interface that declares exports, other than `runtime`, `<interface>.rs` has a trait named `Cobalt<Interface>Exports`. It has one function for each export, with the export's generated name and no `self` parameter. Its parameters have the names of the IDL parameters and these types:

| IDL parameter | Rust parameter |
|---|---|
| a number type | `i32`, `u32`, `i64`, `u64`, `f32` or `f64` |
| `bool` | `bool` |
| an enum, or a typedef of a scalar type | its generated type |
| `string` | `&str` |
| `ARRAY(T)` | `&[T]` |
| `ARRAY(T, N)` | `&[T; N]` |
| a plain struct `S` | `&S` |
| an indirect struct `S` | `&S<'_>` |

  A typedef is written as its generated alias, where it has one (R17.8): a parameter of the type `key_id` is `&CobaltPlayerKeyId`. A lifetime is not written in a parameter: `ARRAY(string)` is `&[&str]`, and an array of an indirect struct `S` is `&[S<'_>]`. The result is `()`, or the Rust type of the IDL result.
- **R17.23** For each interface that declares exports, other than `runtime`, `<interface>_glue.rs` defines a macro, `cobalt_<interface>_exports!`, with `#[macro_export]`, and `<interface>.rs` makes it public: `pub use crate::cobalt_<interface>_exports;`. The app implements the trait for a type of its own, and invokes the macro once with that type. The macro connects the trait's functions of that type to the Wasm exports of the interface (R13.1), which are always defined (R17.27, R17.38). The app MUST invoke the macro of every interface in the binding crate that has exports: a guest module in which one is not invoked can't be instantiated.
- **R17.24** The `&str`, slice, array and struct arguments, and what they refer to, are valid only during the call (R7.13).
- **R17.25** `take` and the run functions are internal to the binding. The generated files of `runtime` define the run functions (R17.43), and the support code calls `take` (4.7). App code does neither: `runtime.rs` has the interface's constants and types, and no function.

### 17.7 Raw items
`<interface>_raw.rs` has the raw ABI of the interface (Part III): Wasm values and layouts only.

- **R17.26** For each import, `<interface>_raw.rs` declares the Wasm import: a function in an `unsafe extern "C"` block that has `#[link(wasm_import_module = "cobalt_<interface>")]`, with `#[link_name = "<name>"]`, where `<name>` is the import's declared name (R12.1). The Rust function has the import's generated name. Its parameters are the Wasm parameters of Part III (R12.2), with the names of R16.28, and its result is the Wasm result (R11.9). It is visible in the binding crate only. A Wasm value has this Rust type, here and in every raw item:

| Wasm type | Rust type |
|---|---|
| `i32` | `u32` |
| `i64` | `u64` |
| `f32` | `f32` |
| `f64` | `f64` |

- **R17.27** For each export, and for each run function of `runtime`, `<interface>_raw.rs` defines the Wasm export (R13.1): a `#[unsafe(no_mangle)] pub extern "C"` function with the export's generated name, the Wasm parameters of R13.9, with the names of R16.28, and the Wasm result. Its body is one call of the glue function of the same name (R17.37, R17.43). The Wasm exports are defined whether or not the app invokes the macro of R17.23, so a guest module that has the binding exports every export of the IDL files (R14.4).
- **R17.28** For each struct of the interface, plain or indirect, `<interface>_raw.rs` has an unnamed `const` block that checks, with the numbers that the IDL generator computes from Part III: the size and the alignment of the struct; the offset of each field; and, with `assert_slice_layout::<S>(&[])`, that a `&[S]` is an address and then a count (R17.32). For each enum `E` it has `assert_slice_layout::<E>(&[])`. A check that fails stops the build.

*Informative.* The size and the alignment alone would not find two fields of the same size in the wrong order. The checks add nothing to the guest module: the compiler evaluates them and keeps no code for them.

*Example.* `player_raw.rs` for the file in chapter 10:
```rust
//! Generated from player.widl. The raw ABI of the interface `player`
//! (Part III): Wasm values and layouts only.

use core::mem::offset_of;

use crate::player::{
    CobaltPlayerInfo, CobaltPlayerInfoFlag, CobaltPlayerSample, CobaltPlayerState, CobaltPlayerSubsample,
};
use crate::player_glue;
use crate::wire::assert_slice_layout;

// Layouts of the structs: the size, the alignment, where each field is, and
// that an array of the struct is passed as an address and a count (`wire.rs`).
const _: () = {
    assert!(size_of::<CobaltPlayerSubsample>() == 8 && align_of::<CobaltPlayerSubsample>() == 4);
    assert!(offset_of!(CobaltPlayerSubsample, clear_bytes) == 0);
    assert!(offset_of!(CobaltPlayerSubsample, encrypted_bytes) == 4);
    assert_slice_layout::<CobaltPlayerSubsample>(&[]);
};
const _: () = {
    assert!(size_of::<CobaltPlayerInfo>() == 24 && align_of::<CobaltPlayerInfo>() == 8);
    assert!(offset_of!(CobaltPlayerInfo, position) == 0);
    assert!(offset_of!(CobaltPlayerInfo, volume) == 8);
    assert!(offset_of!(CobaltPlayerInfo, flags) == 16);
    assert_slice_layout::<CobaltPlayerInfo>(&[]);
};
const _: () = {
    assert!(size_of::<CobaltPlayerSample>() == 40 && align_of::<CobaltPlayerSample>() == 8);
    assert!(offset_of!(CobaltPlayerSample, timestamp) == 0);
    assert!(offset_of!(CobaltPlayerSample, data) == 8);
    assert!(offset_of!(CobaltPlayerSample, key_id) == 16);
    assert!(offset_of!(CobaltPlayerSample, subsamples) == 32);
    assert_slice_layout::<CobaltPlayerSample>(&[]);
};

// The enums: an array of the enum is passed as an address and a count too.
const _: () = assert_slice_layout::<CobaltPlayerState>(&[]);
const _: () = assert_slice_layout::<CobaltPlayerInfoFlag>(&[]);

// Imports: the Wasm imports of the guest module.
#[link(wasm_import_module = "cobalt_player")]
unsafe extern "C" {
    #[link_name = "create"]
    pub(crate) fn cobalt_player_create(surface_token: u32, surface_token_len: u32, on_error: u32) -> u32;
    #[link_name = "destroy"]
    pub(crate) fn cobalt_player_destroy(player: u32);
    #[link_name = "write_sample"]
    pub(crate) fn cobalt_player_write_sample(player: u32, sample: u32) -> u32;
    #[link_name = "get_info"]
    pub(crate) fn cobalt_player_get_info(player: u32, info: u32) -> u32;
    #[link_name = "get_video_size"]
    pub(crate) fn cobalt_player_get_video_size(player: u32, video_size: u32) -> u32;
    #[link_name = "get_state"]
    pub(crate) fn cobalt_player_get_state(player: u32) -> u32;
}

// Exports: the Wasm exports of the guest module. They are always defined.
#[unsafe(no_mangle)]
pub extern "C" fn cobalt_player_on_suspend(will_resume: u32) {
    player_glue::cobalt_player_on_suspend(will_resume)
}
```

### 17.8 The glue
The glue is the generated code between the API (17.3 to 17.6) and the raw items (17.7). It is built on the support code of 17.2. The examples of this section name a file and a function; 17.7 and 17.10 show the files whole.

*Informative.* An import, `cobalt_player_create`, where the guest calls the host:

| Step | File | Function |
|---|---|---|
| 1. The app calls the API function. | app code | `cobalt_player_create("token", &on_error)` |
| 2. The API function calls the glue, with the same arguments. | `player.rs` | `player::cobalt_player_create(surface_token: &str, on_error: &CobaltPlayerErrorCallback) -> CobaltPlayerHandle` |
| 3. The glue turns the arguments into Wasm values. | `player_glue.rs` | `player_glue::cobalt_player_create(…)`, with the same parameters |
| 4. It calls the raw import, which is the Wasm import `cobalt_player.create`. | `player_raw.rs` | `player_raw::cobalt_player_create(surface_token: u32, surface_token_len: u32, on_error: u32) -> u32` |

An export, `cobalt_player_on_suspend`, where the host calls the guest:

| Step | File | Function |
|---|---|---|
| 1. The host calls the Wasm export, which is always defined. | `player_raw.rs` | `cobalt_player_on_suspend(will_resume: u32)` |
| 2. It calls the glue, which turns the Wasm values into Rust types. | `player_glue.rs` | `player_glue::cobalt_player_on_suspend(will_resume: u32)` |
| 3. The glue calls the app's function. It is a link symbol, which the glue declares and the macro defines. | `player_glue.rs` | `__cobalt_player_on_suspend(will_resume: bool)` |
| 4. That calls the app's implementation of the trait. | app code | `CobaltPlayerExports::cobalt_player_on_suspend(will_resume: bool)` |

- **R17.29** `<interface>_glue.rs` has: the glue function of each import (R17.36) and of each export (R17.37); for each callback type, the function that makes a callback, and what dropping one does (R17.39); for each indirect struct, its function `resolve` (R17.41); for each enum, its function `from_raw` (R17.42); and the declarations of the app's functions, with the macro that defines them (R17.38).
- **R17.30** The glue uses these names:
  - Everything that the glue adds inside a function has a name that ends in an underscore: `payload_`, `header_`, `at_`, `element_`, `result_`, and `f_` for the closure of a callback (R17.39). No IDL name ends in one (R5.1), so none clashes with a parameter. This is the rule of the C++ glue (R16.33).
  - The glue function of an import or an export has the generated name of the import or export (5.5), as the API function and the raw function have.
  - The glue function that makes a callback is named `new_cobalt_<interface>_<name>`, where `<name>` is the callback type's declared name: `new_cobalt_player_error_callback`. No generated name starts with `new_`.
  - The link symbol of the app's function for an export (R17.38) is `__` and then the export's generated name: `__cobalt_player_on_suspend`. It does not start with `cobalt_`, so R14.5 does not apply to it, and no generated name starts with `__`. App code never writes it.

**How data is passed**

- **R17.31** An import passes every argument where it is. The glue builds nothing and copies nothing: a `&str`, a `&[T]` of any element type, a struct, plain or indirect, a fixed-size array, and a `*` value or buffer are passed by their own address (chapter 12), and the host reads the app's memory. This includes an array of strings, an array of structs, and a struct that has strings and arrays in it. An empty string or array has a count of 0 and an address that carries no information (R11.7).
- **R17.32** In the guest's memory, a `&str` and a `&[T]` MUST be the pair of 11.3: 8 bytes, aligned to 4, the address and then the count. The Rust language does not define the layout of these references, so the binding checks it at compile time: in the support code for a `&str` and for a `&[T]` of each built-in element type, with values, and in the raw files for a `&[T]` of each generated struct and enum (R17.28). With a compiler that lays them out in another way, the binding does not compile.

> **Warning: R17.31 relies on something that Rust does not promise.** The address first, then the count, is what the Rust compiler does today, and, as far as is known, always has; the language does not define it. The check of R17.32 turns a compiler that differs into a build error, so the binding never passes wrong data. There is no fallback: if the check ever fails, the glue has to build the pairs in the guest, in memory of its own, before it calls an import. Only an import relies on the order of the two words. Resolving a payload (R17.34) writes a `&str` as a Rust value, and relies only on its size and alignment.

- **R17.33** When an export or a callback has a payload, the binding gets it with one call to `take` (13.4), into memory of the guest whose address is a multiple of 8 (R13.13). That memory lives until the export or callback returns.

*Informative.* The support code takes a payload of up to 8 KB into a static buffer, and a larger one into a block from the heap, which it frees when the call ends (Appendix C.3). At most one call from host to guest is in progress (R7.15), so one static buffer is enough.

- **R17.34** Before the glue calls the app's function or a callback's closure, it *resolves* the payload. The host writes a string or a variable-length array into a payload as an offset and a count (R13.11). The glue replaces them, where they are in the payload, by the `&str` or the `&[T]` that they stand for: the text or the elements where they are in the same payload.
  - It does that for every string and array of the payload, once: in the header, in a struct, and in the elements of an array, at any depth. It resolves the elements of an array before the array itself.
  - With a count of 0, the result is an empty string or array, and the offset is not used (R11.7).
  - After that, the header is a struct of the Rust types that the app's function takes, and an indirect struct in the payload is the struct of the API (R17.10). Every argument is a view into the payload, also a scalar one: a function with a payload has all of its parameters there (R13.9). Nothing is copied or allocated, whatever the payload holds.

*Informative.* Resolving relies on R13.11: the elements of an array of strings, of arrays or of indirect structs overlap no other piece of data in the payload, so each offset is replaced once.

- **R17.35** The binding trusts the host for what it receives, except for the enum values of R17.12. It builds a `&str` from received bytes without checking them (R6.27). It reads a `bool` byte as a `bool` (R6.4). It does not check an enum inside a struct, an array or a `*` value (R6.10). It uses the offsets and counts of a payload as they are (R13.11). In a build with debug assertions, the support code checks each offset and count against the size of the payload.

*Informative.* In Rust, an `enum` that holds a value it does not declare, like a `bool` that is not 0 or 1 and text that is not UTF-8, is undefined behaviour: the guest does not stop at a defined point, as it does with a panic. So a host that sends an undeclared enum value inside data breaks R6.10 in a way that the guest can't contain. That includes a newer host that has an enumerator which an older guest does not know.

**Imports**

- **R17.36** The function of an import in `<interface>.rs` (R17.13) has one line: it calls the glue function of the same name, with the same arguments. The glue function calls the Wasm import (R17.26) with the raw arguments of this table, and returns the result: `result_ != 0` for `bool`, `E::from_raw(result_)` for an enum `E` (R17.42), `result_ as i32` or `result_ as i64` for a signed number, whose raw type differs, and the number itself otherwise.

| IDL parameter `p` | Raw arguments |
|---|---|
| a number type | `p`, with `as` where the raw type differs: `p as u32` for an `i32` |
| `bool`, an enum | `p as u32` |
| `string` | `p.as_ptr() as u32, p.len() as u32` |
| `ARRAY(T)`, for any `T` | `p.as_ptr() as u32, p.len() as u32` |
| `ARRAY(T, N)` | `p.as_ptr() as u32` |
| a struct `S`, plain or indirect | `p as *const S as u32` |
| a callback type | `p.id` |
| `T*`, a value | `p as *mut T as u32` |
| `ARRAY(T)*`, a buffer | `p.as_mut_ptr() as u32, p.len() as u32` |

*Example.* In `player_glue.rs` (17.10), `cobalt_player_create` passes a string and a callback, `cobalt_player_write_sample` passes an indirect struct at its own address, and `cobalt_player_get_state` checks an enum result. Their API functions are in `player.rs` (17.10), and their Wasm imports in `player_raw.rs` (17.7). In `demo_glue.rs` (17.10), `cobalt_demo_set_tags` passes an array of strings, which the host reads as pairs, and `cobalt_demo_set_library` passes a struct that holds a struct and an array of structs.

**Exports**

- **R17.37** The glue function of an export does these steps:
  1. If the export has a payload (R13.9):
     - it declares the header as a local `#[repr(C)] struct Header_`, with one member for each parameter, and checks its size and alignment at compile time. The struct has a lifetime parameter, `Header_<'a>`, if a member is a string, a variable-length array or an indirect struct;
     - `let mut payload_ = Payload::take(payload_size);`, without `mut` if no parameter has anything to resolve. This is the one call to `take` (R17.33);
     - it resolves the header (R17.34), in one `unsafe` block: `let at_ = payload_.header_ptr::<Header_<'_>>();`, then the code of the table for each parameter, in order, and then `payload_.header::<Header_<'_>>()`, which is the block's value: `header_`. If no parameter has anything to resolve, this is only `let header_ = unsafe { payload_.header::<Header_>() };`.
  2. It calls the app's function, `__<name>(…)` (R17.38), with the arguments of the table.
  3. It returns the result: `result_ as u32` for `bool`, for an enum and for an `i32`, `result_ as u64` for an `i64`, and the number itself otherwise.

  | Parameter `p` | Member of `Header_` | Code that resolves it | Argument |
  |---|---|---|---|
  | a number type, `bool` | the Rust type | none | `header_.p` |
  | an enum `E` | `u32` | none | `E::from_raw(header_.p)` |
  | `string` | `&'a str` | `payload_.resolve_str(&raw mut (*at_).p);` | `header_.p` |
  | `ARRAY(T)`, `T` plain | `&'a [T]` | `payload_.resolve_slice(&raw mut (*at_).p);` | `header_.p` |
  | `ARRAY(T)`, `T` not plain | `&'a [U]`, where `U` is the Rust type of `T` (R17.9) | `payload_.resolve_slice_with(&raw mut (*at_).p, \|payload_, element_\| <code for one element>);` | `header_.p` |
  | `ARRAY(T, N)` | `[T; N]` | none | `&header_.p` |
  | a plain struct `S` | `S` | none | `&header_.p` |
  | an indirect struct `S` | `S<'a>` | `S::resolve(&raw mut (*at_).p, &mut payload_);` | `&header_.p` |

  The *code for one element*, whose address is `element_`, follows the element's type: `payload_.resolve_str(element_)` for a string, `payload_.resolve_slice(element_)` for an array of plain elements, `payload_.resolve_slice_with(element_, …)` for an array whose elements are again not plain, and `S::resolve(element_, payload_)` for an indirect struct.

  Without a payload, the arguments come from the raw parameters: `p != 0` for `bool`, `E::from_raw(p)` for an enum, `p as i32` or `p as i64` for a signed number, and `p` itself for any other number.
- **R17.38** For each export, `<interface>_glue.rs` declares the app's function: `safe fn __<name>(…)`, in an `unsafe extern "Rust"` block, where `<name>` is the export's generated name. It has the parameters and the result of the trait's function (R17.22). The macro `cobalt_<interface>_exports!` (R17.23) defines each of them, with `#[unsafe(no_mangle)]`, as a call of the trait's function of the app's type. It defines them in an unnamed `const` block, with the IDL parameter names and an underscore added. It writes a built-in type by its plain name, such as `u32`, `bool` and `&str`, and a generated type and the trait by their path from the binding crate: `$crate::<interface>::<name>`. The linker then connects the glue to the app's implementation.

*Informative.* The arguments point into the payload, which lives until the glue function returns. The app's function takes them for any lifetime, so the compiler does not let it keep a `&str`, a slice or a struct (R17.24). What the app has to do, and what happens if it does not:

| The app… | Result |
|---|---|
| implements the trait and invokes the macro | the exports call its functions |
| leaves out a function of the trait, or gives it other parameters | compile error |
| invokes the macro twice | compile error: the symbol is already defined |
| does not invoke the macro of an interface | the module is built, with an import `env.__cobalt_<interface>_<name>` for each export of that interface. No host provides it, so the module can't be instantiated. |

The last row holds for every interface in the binding crate that has exports, also one that the app does not otherwise use (R17.23). The app's functions also appear among the exports of the guest module, under their link symbols. The host ignores them, as it ignores any export that it does not know.

*Example.* The export `on_suspend` of `player` has no payload. Its Wasm export is in `player_raw.rs` (17.7). The declaration of the app's function, the glue function and the macro are at the end of `player_glue.rs` (17.10), and the trait is at the end of `player.rs`. The app code at the end of 17.10 implements the trait and invokes the macro. In `demo_glue.rs` (17.10), `cobalt_demo_on_tags` resolves an array of strings, `cobalt_demo_on_library` a struct that holds a struct and an array of structs, and `cobalt_demo_on_message` a string between scalar values.

**Callbacks**

- **R17.39** The struct of a callback type (R17.17) holds the callback's id, in a field that is visible in the binding crate only: `pub(crate) id: u32`. Its function `new` calls the glue function of the callback type (R17.30), which takes the closure as its parameter `f_`, and does this:
  - It wraps the closure in a function `run_`. The one parameter of `run_` is a tuple of the Wasm parameters that the callback type has after the id (13.3): `(payload_size,)` for a callback type with a payload, and `()` for one with no parameters. `run_` does the steps of an export's glue function (R17.37), with `f_` in the place of the app's function. `f_` ends in an underscore, as every name that the glue adds: `run_` binds the scalar parameters of the callback type by their IDL names, and one of them can be named `f`.
  - It registers `run_` in the registry of the callback type's signature (R17.43), which gives the id: `runtime_glue::CALLBACKS_<SIGNATURE>.register(run_)`.

  Dropping the struct takes the callback out of that registry (R17.18): the glue file implements `Drop` for the struct, as a call of `runtime_glue::CALLBACKS_<SIGNATURE>.unregister(self.id)`.
- **R17.40** A callback id is not 0 (R13.2), and no two callbacks that are in use have the same id, whatever their types (R13.3). An id that is not in use in the registry of a signature does nothing there (R13.8): that covers an id of another signature, and the id of a callback that was dropped. The binding gives the id of a dropped callback to a later callback only after at least 65,534 other callbacks have been made and dropped in between. At most 65,536 callbacks can be in use at once.

*Informative.* The support code makes an id from the index of a slot in one table, and the slot's generation, 16 bits each (Appendix C.2). A slot is used again when its callback is dropped, with the next generation, and after generation 65,535 comes 1 again. So if the host still has the id of a dropped callback, and runs it when the same slot is in its 65,535th use after that one, it runs the later callback. If that one has another callback type of the same signature, its glue reads the payload as the wrong header. A correct app does not let that happen: it keeps a callback for as long as the host may run it (R17.19).

*Example.* The callback type `error_callback` of `player` has the signature `vi`. Its struct and `new` are in `player.rs`, and `new_cobalt_player_error_callback` and the `Drop` are in `player_glue.rs` (17.10). In `demo_glue.rs` (17.10), `ready_callback` has no parameters and the signature `i`, and `stats_callback` has six scalar parameters, which are in a payload (R13.9).

**Indirect structs**

- **R17.41** For each indirect struct `S`, `<interface>_glue.rs` gives the struct a function that is visible in the binding crate only: `unsafe fn resolve(at_: *mut Self, payload_: &mut Payload)`. It resolves a struct that is in a payload, in place (R17.34). In one `unsafe` block, it has one line for each field that is a string, a variable-length array or an indirect struct, with the code of the table of R17.37, with `(*at_).<field>` in the place of `(*at_).p`, and `payload_` in the place of `&mut payload_`. After it, the bytes at `at_` are an `S`. It is generated for every indirect struct, also when no export uses it, with `#[allow(dead_code)]`, and the glue of another interface can call it.

*Informative.* One struct serves in both directions, with no wire struct: an import passes the app's struct at its own address (R17.31), and an export or a callback gets the struct in the payload, where the host wrote it. The C++ side needs wire structs (R16.31), because the host can't use the guest's bytes as its own types: a host pointer has 64 bits and a wire address 32.

*Example.* The struct `library` of `demo`: the struct is in `demo.rs`, its layout check in `demo_raw.rs`, and `CobaltDemoLibrary::resolve` in `demo_glue.rs` (17.10). It calls `CobaltDemoPlaylist::resolve`, which resolves an array of strings.

**Enums**

- **R17.42** For each enum, `<interface>_glue.rs` gives the enum a function that is visible in the binding crate only: `from_raw(u32)`. It gives the enumerator. If the enum declares no enumerator with that value, it calls `undeclared_enum_value` of the support code, with the enum's generated name and the value, which panics (R17.12). The `match` has one arm for each enumerator. If nothing in the generated code calls `from_raw`, it has `#[allow(dead_code)]`.

*Informative.* One support function has the panic for every enum, so the text of the message and the code that formats it are in the guest module once, and not once for each enum.

*Example.* `CobaltPlayerState::from_raw`, at the start of `player_glue.rs` (17.10).

**`runtime`**

- **R17.43** `runtime` has the same three files:
  - `runtime.rs` has the constants and types of the interface, and no function (R17.25).
  - `runtime_raw.rs` has the declaration of the Wasm import `take`, which only the support code calls, and the definition of each run function that `runtime` declares (R4.25), as a Wasm export (R17.27). For a struct or an enum that `runtime` declares (R4.26), it also has the layout checks that the raw file of any interface has (R17.28).
  - `runtime_glue.rs` has, for each run function `run_<signature>`, a registry of the callbacks of that signature, `pub(crate) static CALLBACKS_<SIGNATURE>: Registry<A, R>`, and the glue function of the run function. `A` is a tuple of the run function's parameters after the id, and `R` is its result, with the Rust types of R17.26; `R` is `()` if it has none. The glue function is one call of the registry's `run`, with the id and a tuple of the other parameters. If the id is not in use for that signature, `run` does nothing and returns the zero value (R13.8, R17.40). For an enum, an indirect struct or a callback type that `runtime` declares (R4.26), it also has what the glue file of any interface has (R17.29): `from_raw`, `resolve`, and the glue of the callback type.

*Example.* The files of a `runtime` interface (4.7) that declares `take` and the run functions `run_i` and `run_vi`.

**`runtime.rs`: the API.**
```rust
//! Generated from runtime.widl. The API of the interface `runtime`, for app
//! code.

pub const COBALT_RUNTIME_ABI_VERSION_MAJOR: u32 = 1;
pub const COBALT_RUNTIME_ABI_VERSION_MINOR: u32 = 0;
pub const COBALT_RUNTIME_MAX_CALLBACK_PARAMS: u32 = 5;

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CobaltRuntimeSize {
    pub width: u32,
    pub height: u32,
}
```
**`runtime_raw.rs`: the raw ABI.**
```rust
//! Generated from runtime.widl. The raw ABI of the interface `runtime`
//! (Part III): Wasm values and layouts only.

use core::mem::offset_of;

use crate::runtime::CobaltRuntimeSize;
use crate::runtime_glue;
use crate::wire::assert_slice_layout;

// Layouts of the structs: the size, the alignment, where each field is, and
// that an array of the struct is passed as an address and a count (`wire.rs`).
const _: () = {
    assert!(size_of::<CobaltRuntimeSize>() == 8 && align_of::<CobaltRuntimeSize>() == 4);
    assert!(offset_of!(CobaltRuntimeSize, width) == 0);
    assert!(offset_of!(CobaltRuntimeSize, height) == 4);
    assert_slice_layout::<CobaltRuntimeSize>(&[]);
};

// Imports: the Wasm imports of the guest module.
#[link(wasm_import_module = "cobalt_runtime")]
unsafe extern "C" {
    #[link_name = "take"]
    pub(crate) fn cobalt_runtime_take(dst: u32, size: u32) -> u32;
}

// Exports: the Wasm exports of the guest module. These are the run functions
// (R13.6).
#[unsafe(no_mangle)]
pub extern "C" fn cobalt_runtime_run_i(id: u32) -> u32 {
    runtime_glue::cobalt_runtime_run_i(id)
}

#[unsafe(no_mangle)]
pub extern "C" fn cobalt_runtime_run_vi(id: u32, a0: u32) {
    runtime_glue::cobalt_runtime_run_vi(id, a0)
}
```
**`runtime_glue.rs`: the glue.**
```rust
//! Generated from runtime.widl. The glue of the interface `runtime`: the
//! callbacks in use, and what the run functions do.

use crate::callbacks::Registry;

// The callbacks in use, by signature (R13.5). The first type is a tuple of
// the run function's parameters after the id, and the second is its result.
pub(crate) static CALLBACKS_I: Registry<(), u32> = Registry::new();
pub(crate) static CALLBACKS_VI: Registry<(u32,), ()> = Registry::new();

// The run functions (R13.6). An id that is not in use for the signature does
// nothing (R13.8).
pub(crate) fn cobalt_runtime_run_i(id: u32) -> u32 {
    CALLBACKS_I.run(id, ())
}

pub(crate) fn cobalt_runtime_run_vi(id: u32, a0: u32) {
    CALLBACKS_VI.run(id, (a0,))
}
```

### 17.9 Panics
- **R17.44** A panic in guest code ends as a Wasm trap. During a call from the host, that is a fault (chapter 15).
- **R17.45** The binding panics in these cases: an undeclared enum value where it checks one (R17.12); a `take` that returns 0; a second payload while one is in the support code's static buffer, which does not happen when the host keeps R7.15; more callbacks in use at once than R17.40 allows; and callbacks of more than 65,535 signatures, which needs a `MAX_CALLBACK_PARAMS` (R4.22) of 7 or more.

### 17.10 Example (informative)
The generated files for the file in chapter 10, `player`, and for the interface `demo` of 16.10. `player_raw.rs` is in 17.7, and the files of `runtime` are in 17.8. The examples of 17.8 refer to these files.

`player.rs`:
```rust
//! Generated from player.widl. The API of the interface `player`, for app
//! code.

use crate::player_glue;
use crate::runtime::CobaltRuntimeSize;

pub const COBALT_PLAYER_KEY_ID_SIZE: u32 = 16;

pub type CobaltPlayerHandle = u32;
pub type CobaltPlayerKeyId = [u8; 16];

#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum CobaltPlayerState {
    Initialized = 0,
    Prerolling = 1,
    Presenting = 2,
}

#[repr(u32)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum CobaltPlayerInfoFlag {
    Paused = 1,
    Muted = 2,
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CobaltPlayerSubsample {
    pub clear_bytes: u32,
    pub encrypted_bytes: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CobaltPlayerInfo {
    pub position: i64,
    pub volume: f64,
    pub flags: u32,
}

// An indirect struct: `data` and `subsamples` are borrowed.
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CobaltPlayerSample<'a> {
    pub timestamp: i64,
    pub data: &'a [u8],
    pub key_id: CobaltPlayerKeyId,
    pub subsamples: &'a [CobaltPlayerSubsample],
}

// typedef void error_callback(uint32_t code, string message);
pub struct CobaltPlayerErrorCallback {
    pub(crate) id: u32,
}

impl CobaltPlayerErrorCallback {
    pub fn new(f: impl FnMut(u32, &str) + 'static) -> CobaltPlayerErrorCallback {
        player_glue::new_cobalt_player_error_callback(f)
    }
}

// Imports: app code calls these.

// MODULE_IMPORT handle create(string surface_token, error_callback on_error);
pub fn cobalt_player_create(surface_token: &str, on_error: &CobaltPlayerErrorCallback) -> CobaltPlayerHandle {
    player_glue::cobalt_player_create(surface_token, on_error)
}

// MODULE_IMPORT void destroy(handle player);
pub fn cobalt_player_destroy(player: CobaltPlayerHandle) {
    player_glue::cobalt_player_destroy(player)
}

// MODULE_IMPORT bool write_sample(handle player, sample sample);
pub fn cobalt_player_write_sample(player: CobaltPlayerHandle, sample: &CobaltPlayerSample<'_>) -> bool {
    player_glue::cobalt_player_write_sample(player, sample)
}

// MODULE_IMPORT bool get_info(handle player, info* info);
pub fn cobalt_player_get_info(player: CobaltPlayerHandle, info: &mut CobaltPlayerInfo) -> bool {
    player_glue::cobalt_player_get_info(player, info)
}

// MODULE_IMPORT bool get_video_size(handle player, size* video_size);
pub fn cobalt_player_get_video_size(player: CobaltPlayerHandle, video_size: &mut CobaltRuntimeSize) -> bool {
    player_glue::cobalt_player_get_video_size(player, video_size)
}

// MODULE_IMPORT state get_state(handle player);
pub fn cobalt_player_get_state(player: CobaltPlayerHandle) -> CobaltPlayerState {
    player_glue::cobalt_player_get_state(player)
}

// Exports: the app implements this trait for a type of its own, and invokes
// `cobalt_player_exports!` once with that type.
pub trait CobaltPlayerExports {
    // MODULE_EXPORT void on_suspend(bool will_resume);
    fn cobalt_player_on_suspend(will_resume: bool);
}

pub use crate::cobalt_player_exports;
```
`player_glue.rs`:
```rust
//! Generated from player.widl. The glue of the interface `player`: the code
//! between the API (`player.rs`) and the raw ABI (`player_raw.rs`).

use crate::panics::undeclared_enum_value;
use crate::payload::Payload;
use crate::player::{
    CobaltPlayerErrorCallback, CobaltPlayerHandle, CobaltPlayerInfo, CobaltPlayerInfoFlag, CobaltPlayerSample,
    CobaltPlayerState,
};
use crate::player_raw;
use crate::runtime::CobaltRuntimeSize;
use crate::runtime_glue;

// ---- Enums: a value that the host sent (R17.12) ----

impl CobaltPlayerState {
    pub(crate) fn from_raw(value_: u32) -> CobaltPlayerState {
        match value_ {
            0 => CobaltPlayerState::Initialized,
            1 => CobaltPlayerState::Prerolling,
            2 => CobaltPlayerState::Presenting,
            _ => undeclared_enum_value("CobaltPlayerState", value_),
        }
    }
}

impl CobaltPlayerInfoFlag {
    #[allow(dead_code)]
    pub(crate) fn from_raw(value_: u32) -> CobaltPlayerInfoFlag {
        match value_ {
            1 => CobaltPlayerInfoFlag::Paused,
            2 => CobaltPlayerInfoFlag::Muted,
            _ => undeclared_enum_value("CobaltPlayerInfoFlag", value_),
        }
    }
}

// ---- Indirect structs: resolved in a payload ----

impl CobaltPlayerSample<'_> {
    /// Resolves the struct at `at_`, in place.
    ///
    /// # Safety
    /// `at_` is in `payload_`, and holds the struct as the host wrote it
    /// (R13.11): it is not resolved yet.
    #[allow(dead_code)]
    pub(crate) unsafe fn resolve(at_: *mut Self, payload_: &mut Payload) {
        // SAFETY: the caller's condition: each field is in the payload.
        unsafe {
            payload_.resolve_slice(&raw mut (*at_).data);
            payload_.resolve_slice(&raw mut (*at_).subsamples);
        }
    }
}

// ---- Callback types ----

// typedef void error_callback(uint32_t code, string message);
pub(crate) fn new_cobalt_player_error_callback(mut f_: impl FnMut(u32, &str) + 'static) -> CobaltPlayerErrorCallback {
    let run_ = move |(payload_size,): (u32,)| {
        #[repr(C)]
        struct Header_<'a> {
            code: u32,
            message: &'a str,
        }
        const _: () = assert!(size_of::<Header_<'_>>() == 12 && align_of::<Header_<'_>>() == 4);
        let mut payload_ = Payload::take(payload_size);
        // SAFETY: `Header_` is the header of this callback type (R13.11).
        // Each string and array of it is resolved, once, before it is used.
        let header_ = unsafe {
            let at_ = payload_.header_ptr::<Header_<'_>>();
            payload_.resolve_str(&raw mut (*at_).message);
            payload_.header::<Header_<'_>>()
        };
        f_(header_.code, header_.message)
    };
    CobaltPlayerErrorCallback { id: runtime_glue::CALLBACKS_VI.register(run_) }
}

impl Drop for CobaltPlayerErrorCallback {
    fn drop(&mut self) {
        runtime_glue::CALLBACKS_VI.unregister(self.id);
    }
}

// ---- Imports ----

// MODULE_IMPORT handle create(string surface_token, error_callback on_error);
pub(crate) fn cobalt_player_create(surface_token: &str, on_error: &CobaltPlayerErrorCallback) -> CobaltPlayerHandle {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5).
    unsafe {
        player_raw::cobalt_player_create(surface_token.as_ptr() as u32, surface_token.len() as u32, on_error.id)
    }
}

// MODULE_IMPORT void destroy(handle player);
pub(crate) fn cobalt_player_destroy(player: CobaltPlayerHandle) {
    unsafe { player_raw::cobalt_player_destroy(player) }
}

// MODULE_IMPORT bool write_sample(handle player, sample sample);
pub(crate) fn cobalt_player_write_sample(player: CobaltPlayerHandle, sample: &CobaltPlayerSample<'_>) -> bool {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5).
    let result_ =
        unsafe { player_raw::cobalt_player_write_sample(player, sample as *const CobaltPlayerSample<'_> as u32) };
    result_ != 0
}

// MODULE_IMPORT bool get_info(handle player, info* info);
pub(crate) fn cobalt_player_get_info(player: CobaltPlayerHandle, info: &mut CobaltPlayerInfo) -> bool {
    // SAFETY: the addresses are valid for the call (R12.5, R12.6).
    let result_ = unsafe { player_raw::cobalt_player_get_info(player, info as *mut CobaltPlayerInfo as u32) };
    result_ != 0
}

// MODULE_IMPORT bool get_video_size(handle player, size* video_size);
pub(crate) fn cobalt_player_get_video_size(player: CobaltPlayerHandle, video_size: &mut CobaltRuntimeSize) -> bool {
    // SAFETY: the addresses are valid for the call (R12.5, R12.6).
    let result_ =
        unsafe { player_raw::cobalt_player_get_video_size(player, video_size as *mut CobaltRuntimeSize as u32) };
    result_ != 0
}

// MODULE_IMPORT state get_state(handle player);
pub(crate) fn cobalt_player_get_state(player: CobaltPlayerHandle) -> CobaltPlayerState {
    let result_ = unsafe { player_raw::cobalt_player_get_state(player) };
    CobaltPlayerState::from_raw(result_)
}

// ---- Exports ----

// The app's functions, one for each export. `cobalt_player_exports!` defines
// them, with these signatures.
unsafe extern "Rust" {
    safe fn __cobalt_player_on_suspend(will_resume: bool);
}

// MODULE_EXPORT void on_suspend(bool will_resume);
pub(crate) fn cobalt_player_on_suspend(will_resume: u32) {
    __cobalt_player_on_suspend(will_resume != 0)
}

/// Connects the exports of `player` to the app's implementation. The app
/// invokes it once, with the type that implements `CobaltPlayerExports`.
#[macro_export]
macro_rules! cobalt_player_exports {
    ($app:ty) => {
        const _: () = {
            #[unsafe(no_mangle)]
            fn __cobalt_player_on_suspend(will_resume_: bool) {
                <$app as $crate::player::CobaltPlayerExports>::cobalt_player_on_suspend(will_resume_)
            }
        };
    };
}
```
`demo.rs`:
```rust
//! Generated from demo.widl. The API of the interface `demo`, for app code.

use crate::demo_glue;
use crate::player::{CobaltPlayerSample, CobaltPlayerSubsample};

// Indirect structs: the strings and arrays are borrowed.
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CobaltDemoPlaylist<'a> {
    pub name: &'a str,
    pub urls: &'a [&'a str],
}

#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct CobaltDemoLibrary<'a> {
    pub owner: &'a str,
    pub favorite: CobaltDemoPlaylist<'a>,
    pub all: &'a [CobaltDemoPlaylist<'a>],
}

// typedef bool ready_callback();
pub struct CobaltDemoReadyCallback {
    pub(crate) id: u32,
}

impl CobaltDemoReadyCallback {
    pub fn new(f: impl FnMut() -> bool + 'static) -> CobaltDemoReadyCallback {
        demo_glue::new_cobalt_demo_ready_callback(f)
    }
}

// typedef void stats_callback(uint32_t frames, uint32_t dropped, int64_t position,
//                             double rate, bool stalled, uint32_t bitrate);
pub struct CobaltDemoStatsCallback {
    pub(crate) id: u32,
}

impl CobaltDemoStatsCallback {
    pub fn new(f: impl FnMut(u32, u32, i64, f64, bool, u32) + 'static) -> CobaltDemoStatsCallback {
        demo_glue::new_cobalt_demo_stats_callback(f)
    }
}

// Imports: app code calls these.

// MODULE_IMPORT uint32_t get_name(uint32_t item, ARRAY(uint8_t)* name);
pub fn cobalt_demo_get_name(item: u32, name: &mut [u8]) -> u32 {
    demo_glue::cobalt_demo_get_name(item, name)
}

// MODULE_IMPORT void set_tags(ARRAY(string) tags);
pub fn cobalt_demo_set_tags(tags: &[&str]) {
    demo_glue::cobalt_demo_set_tags(tags)
}

// MODULE_IMPORT void set_playlist(playlist playlist);
pub fn cobalt_demo_set_playlist(playlist: &CobaltDemoPlaylist<'_>) {
    demo_glue::cobalt_demo_set_playlist(playlist)
}

// MODULE_IMPORT void set_library(library library);
pub fn cobalt_demo_set_library(library: &CobaltDemoLibrary<'_>) {
    demo_glue::cobalt_demo_set_library(library)
}

// MODULE_IMPORT void watch(ready_callback on_ready, stats_callback on_stats);
pub fn cobalt_demo_watch(on_ready: &CobaltDemoReadyCallback, on_stats: &CobaltDemoStatsCallback) {
    demo_glue::cobalt_demo_watch(on_ready, on_stats)
}

// Exports: the app implements this trait for a type of its own, and invokes
// `cobalt_demo_exports!` once with that type.
pub trait CobaltDemoExports {
    // MODULE_EXPORT bool on_deep_link(string url);
    fn cobalt_demo_on_deep_link(url: &str) -> bool;
    // MODULE_EXPORT void on_tags(ARRAY(string) tags);
    fn cobalt_demo_on_tags(tags: &[&str]);
    // MODULE_EXPORT uint32_t on_message(uint32_t channel, string text, double time,
    //                                   player::subsample range);
    fn cobalt_demo_on_message(channel: u32, text: &str, time: f64, range: &CobaltPlayerSubsample) -> u32;
    // MODULE_EXPORT void on_sample(player::sample sample);
    fn cobalt_demo_on_sample(sample: &CobaltPlayerSample<'_>);
    // MODULE_EXPORT void on_library(library library);
    fn cobalt_demo_on_library(library: &CobaltDemoLibrary<'_>);
}

pub use crate::cobalt_demo_exports;
```
`demo_raw.rs`:
```rust
//! Generated from demo.widl. The raw ABI of the interface `demo` (Part III):
//! Wasm values and layouts only.

use core::mem::offset_of;

use crate::demo::{CobaltDemoLibrary, CobaltDemoPlaylist};
use crate::demo_glue;
use crate::wire::assert_slice_layout;

// Layouts of the structs: the size, the alignment, where each field is, and
// that an array of the struct is passed as an address and a count (`wire.rs`).
const _: () = {
    assert!(size_of::<CobaltDemoPlaylist>() == 16 && align_of::<CobaltDemoPlaylist>() == 4);
    assert!(offset_of!(CobaltDemoPlaylist, name) == 0);
    assert!(offset_of!(CobaltDemoPlaylist, urls) == 8);
    assert_slice_layout::<CobaltDemoPlaylist>(&[]);
};
const _: () = {
    assert!(size_of::<CobaltDemoLibrary>() == 32 && align_of::<CobaltDemoLibrary>() == 4);
    assert!(offset_of!(CobaltDemoLibrary, owner) == 0);
    assert!(offset_of!(CobaltDemoLibrary, favorite) == 8);
    assert!(offset_of!(CobaltDemoLibrary, all) == 24);
    assert_slice_layout::<CobaltDemoLibrary>(&[]);
};

// Imports: the Wasm imports of the guest module.
#[link(wasm_import_module = "cobalt_demo")]
unsafe extern "C" {
    #[link_name = "get_name"]
    pub(crate) fn cobalt_demo_get_name(item: u32, name: u32, name_count: u32) -> u32;
    #[link_name = "set_tags"]
    pub(crate) fn cobalt_demo_set_tags(tags: u32, tags_count: u32);
    #[link_name = "set_playlist"]
    pub(crate) fn cobalt_demo_set_playlist(playlist: u32);
    #[link_name = "set_library"]
    pub(crate) fn cobalt_demo_set_library(library: u32);
    #[link_name = "watch"]
    pub(crate) fn cobalt_demo_watch(on_ready: u32, on_stats: u32);
}

// Exports: the Wasm exports of the guest module. They are always defined.
#[unsafe(no_mangle)]
pub extern "C" fn cobalt_demo_on_deep_link(payload_size: u32) -> u32 {
    demo_glue::cobalt_demo_on_deep_link(payload_size)
}

#[unsafe(no_mangle)]
pub extern "C" fn cobalt_demo_on_tags(payload_size: u32) {
    demo_glue::cobalt_demo_on_tags(payload_size)
}

#[unsafe(no_mangle)]
pub extern "C" fn cobalt_demo_on_message(payload_size: u32) -> u32 {
    demo_glue::cobalt_demo_on_message(payload_size)
}

#[unsafe(no_mangle)]
pub extern "C" fn cobalt_demo_on_sample(payload_size: u32) {
    demo_glue::cobalt_demo_on_sample(payload_size)
}

#[unsafe(no_mangle)]
pub extern "C" fn cobalt_demo_on_library(payload_size: u32) {
    demo_glue::cobalt_demo_on_library(payload_size)
}
```
`demo_glue.rs`:
```rust
//! Generated from demo.widl. The glue of the interface `demo`: the code
//! between the API (`demo.rs`) and the raw ABI (`demo_raw.rs`).

use crate::demo::{CobaltDemoLibrary, CobaltDemoPlaylist, CobaltDemoReadyCallback, CobaltDemoStatsCallback};
use crate::demo_raw;
use crate::payload::Payload;
use crate::player::{CobaltPlayerSample, CobaltPlayerSubsample};
use crate::runtime_glue;

// ---- Indirect structs: resolved in a payload ----

impl CobaltDemoPlaylist<'_> {
    /// Resolves the struct at `at_`, in place.
    ///
    /// # Safety
    /// `at_` is in `payload_`, and holds the struct as the host wrote it
    /// (R13.11): it is not resolved yet.
    #[allow(dead_code)]
    pub(crate) unsafe fn resolve(at_: *mut Self, payload_: &mut Payload) {
        // SAFETY: the caller's condition: each field is in the payload.
        unsafe {
            payload_.resolve_str(&raw mut (*at_).name);
            payload_.resolve_slice_with(&raw mut (*at_).urls, |payload_, element_| payload_.resolve_str(element_));
        }
    }
}

impl CobaltDemoLibrary<'_> {
    /// Resolves the struct at `at_`, in place.
    ///
    /// # Safety
    /// `at_` is in `payload_`, and holds the struct as the host wrote it
    /// (R13.11): it is not resolved yet.
    #[allow(dead_code)]
    pub(crate) unsafe fn resolve(at_: *mut Self, payload_: &mut Payload) {
        // SAFETY: the caller's condition: each field is in the payload.
        unsafe {
            payload_.resolve_str(&raw mut (*at_).owner);
            CobaltDemoPlaylist::resolve(&raw mut (*at_).favorite, payload_);
            payload_.resolve_slice_with(&raw mut (*at_).all, |payload_, element_| {
                CobaltDemoPlaylist::resolve(element_, payload_)
            });
        }
    }
}

// ---- Callback types ----

// typedef bool ready_callback();
pub(crate) fn new_cobalt_demo_ready_callback(mut f_: impl FnMut() -> bool + 'static) -> CobaltDemoReadyCallback {
    let run_ = move |()| -> u32 {
        let result_ = f_();
        result_ as u32
    };
    CobaltDemoReadyCallback { id: runtime_glue::CALLBACKS_I.register(run_) }
}

impl Drop for CobaltDemoReadyCallback {
    fn drop(&mut self) {
        runtime_glue::CALLBACKS_I.unregister(self.id);
    }
}

// typedef void stats_callback(uint32_t frames, uint32_t dropped, int64_t position,
//                             double rate, bool stalled, uint32_t bitrate);
pub(crate) fn new_cobalt_demo_stats_callback(
    mut f_: impl FnMut(u32, u32, i64, f64, bool, u32) + 'static,
) -> CobaltDemoStatsCallback {
    let run_ = move |(payload_size,): (u32,)| {
        #[repr(C)]
        struct Header_ {
            frames: u32,
            dropped: u32,
            position: i64,
            rate: f64,
            stalled: bool,
            bitrate: u32,
        }
        const _: () = assert!(size_of::<Header_>() == 32 && align_of::<Header_>() == 8);
        let payload_ = Payload::take(payload_size);
        // SAFETY: `Header_` is the header of this callback type (R13.11).
        let header_ = unsafe { payload_.header::<Header_>() };
        f_(header_.frames, header_.dropped, header_.position, header_.rate, header_.stalled, header_.bitrate)
    };
    CobaltDemoStatsCallback { id: runtime_glue::CALLBACKS_VI.register(run_) }
}

impl Drop for CobaltDemoStatsCallback {
    fn drop(&mut self) {
        runtime_glue::CALLBACKS_VI.unregister(self.id);
    }
}

// ---- Imports ----

// MODULE_IMPORT uint32_t get_name(uint32_t item, ARRAY(uint8_t)* name);
pub(crate) fn cobalt_demo_get_name(item: u32, name: &mut [u8]) -> u32 {
    // SAFETY: the addresses are valid for the call (R12.5, R12.7).
    unsafe { demo_raw::cobalt_demo_get_name(item, name.as_mut_ptr() as u32, name.len() as u32) }
}

// MODULE_IMPORT void set_tags(ARRAY(string) tags);
pub(crate) fn cobalt_demo_set_tags(tags: &[&str]) {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5).
    unsafe { demo_raw::cobalt_demo_set_tags(tags.as_ptr() as u32, tags.len() as u32) }
}

// MODULE_IMPORT void set_playlist(playlist playlist);
pub(crate) fn cobalt_demo_set_playlist(playlist: &CobaltDemoPlaylist<'_>) {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5).
    unsafe { demo_raw::cobalt_demo_set_playlist(playlist as *const CobaltDemoPlaylist<'_> as u32) }
}

// MODULE_IMPORT void set_library(library library);
pub(crate) fn cobalt_demo_set_library(library: &CobaltDemoLibrary<'_>) {
    // SAFETY: the addresses are valid for the call (R12.4, R12.5).
    unsafe { demo_raw::cobalt_demo_set_library(library as *const CobaltDemoLibrary<'_> as u32) }
}

// MODULE_IMPORT void watch(ready_callback on_ready, stats_callback on_stats);
pub(crate) fn cobalt_demo_watch(on_ready: &CobaltDemoReadyCallback, on_stats: &CobaltDemoStatsCallback) {
    unsafe { demo_raw::cobalt_demo_watch(on_ready.id, on_stats.id) }
}

// ---- Exports ----

// The app's functions, one for each export. `cobalt_demo_exports!` defines
// them, with these signatures.
unsafe extern "Rust" {
    safe fn __cobalt_demo_on_deep_link(url: &str) -> bool;
    safe fn __cobalt_demo_on_tags(tags: &[&str]);
    safe fn __cobalt_demo_on_message(channel: u32, text: &str, time: f64, range: &CobaltPlayerSubsample) -> u32;
    safe fn __cobalt_demo_on_sample(sample: &CobaltPlayerSample<'_>);
    safe fn __cobalt_demo_on_library(library: &CobaltDemoLibrary<'_>);
}

// MODULE_EXPORT bool on_deep_link(string url);
pub(crate) fn cobalt_demo_on_deep_link(payload_size: u32) -> u32 {
    #[repr(C)]
    struct Header_<'a> {
        url: &'a str,
    }
    const _: () = assert!(size_of::<Header_<'_>>() == 8 && align_of::<Header_<'_>>() == 4);
    let mut payload_ = Payload::take(payload_size);
    // SAFETY: `Header_` is the header of this export (R13.11). Each string and
    // array of it is resolved, once, before it is used.
    let header_ = unsafe {
        let at_ = payload_.header_ptr::<Header_<'_>>();
        payload_.resolve_str(&raw mut (*at_).url);
        payload_.header::<Header_<'_>>()
    };
    let result_ = __cobalt_demo_on_deep_link(header_.url);
    result_ as u32
}

// MODULE_EXPORT void on_tags(ARRAY(string) tags);
pub(crate) fn cobalt_demo_on_tags(payload_size: u32) {
    #[repr(C)]
    struct Header_<'a> {
        tags: &'a [&'a str],
    }
    const _: () = assert!(size_of::<Header_<'_>>() == 8 && align_of::<Header_<'_>>() == 4);
    let mut payload_ = Payload::take(payload_size);
    // SAFETY: `Header_` is the header of this export (R13.11). Each string and
    // array of it is resolved, once, before it is used.
    let header_ = unsafe {
        let at_ = payload_.header_ptr::<Header_<'_>>();
        payload_.resolve_slice_with(&raw mut (*at_).tags, |payload_, element_| payload_.resolve_str(element_));
        payload_.header::<Header_<'_>>()
    };
    __cobalt_demo_on_tags(header_.tags)
}

// MODULE_EXPORT uint32_t on_message(uint32_t channel, string text, double time,
//                                   player::subsample range);
pub(crate) fn cobalt_demo_on_message(payload_size: u32) -> u32 {
    #[repr(C)]
    struct Header_<'a> {
        channel: u32,
        text: &'a str,
        time: f64,
        range: CobaltPlayerSubsample,
    }
    const _: () = assert!(size_of::<Header_<'_>>() == 32 && align_of::<Header_<'_>>() == 8);
    let mut payload_ = Payload::take(payload_size);
    // SAFETY: `Header_` is the header of this export (R13.11). Each string and
    // array of it is resolved, once, before it is used.
    let header_ = unsafe {
        let at_ = payload_.header_ptr::<Header_<'_>>();
        payload_.resolve_str(&raw mut (*at_).text);
        payload_.header::<Header_<'_>>()
    };
    __cobalt_demo_on_message(header_.channel, header_.text, header_.time, &header_.range)
}

// MODULE_EXPORT void on_sample(player::sample sample);
pub(crate) fn cobalt_demo_on_sample(payload_size: u32) {
    #[repr(C)]
    struct Header_<'a> {
        sample: CobaltPlayerSample<'a>,
    }
    const _: () = assert!(size_of::<Header_<'_>>() == 40 && align_of::<Header_<'_>>() == 8);
    let mut payload_ = Payload::take(payload_size);
    // SAFETY: `Header_` is the header of this export (R13.11). Each string and
    // array of it is resolved, once, before it is used.
    let header_ = unsafe {
        let at_ = payload_.header_ptr::<Header_<'_>>();
        CobaltPlayerSample::resolve(&raw mut (*at_).sample, &mut payload_);
        payload_.header::<Header_<'_>>()
    };
    __cobalt_demo_on_sample(&header_.sample)
}

// MODULE_EXPORT void on_library(library library);
pub(crate) fn cobalt_demo_on_library(payload_size: u32) {
    #[repr(C)]
    struct Header_<'a> {
        library: CobaltDemoLibrary<'a>,
    }
    const _: () = assert!(size_of::<Header_<'_>>() == 32 && align_of::<Header_<'_>>() == 4);
    let mut payload_ = Payload::take(payload_size);
    // SAFETY: `Header_` is the header of this export (R13.11). Each string and
    // array of it is resolved, once, before it is used.
    let header_ = unsafe {
        let at_ = payload_.header_ptr::<Header_<'_>>();
        CobaltDemoLibrary::resolve(&raw mut (*at_).library, &mut payload_);
        payload_.header::<Header_<'_>>()
    };
    __cobalt_demo_on_library(&header_.library)
}

/// Connects the exports of `demo` to the app's implementation. The app
/// invokes it once, with the type that implements `CobaltDemoExports`.
#[macro_export]
macro_rules! cobalt_demo_exports {
    ($app:ty) => {
        const _: () = {
            #[unsafe(no_mangle)]
            fn __cobalt_demo_on_deep_link(url_: &str) -> bool {
                <$app as $crate::demo::CobaltDemoExports>::cobalt_demo_on_deep_link(url_)
            }

            #[unsafe(no_mangle)]
            fn __cobalt_demo_on_tags(tags_: &[&str]) {
                <$app as $crate::demo::CobaltDemoExports>::cobalt_demo_on_tags(tags_)
            }

            #[unsafe(no_mangle)]
            fn __cobalt_demo_on_message(
                channel_: u32,
                text_: &str,
                time_: f64,
                range_: &$crate::player::CobaltPlayerSubsample,
            ) -> u32 {
                <$app as $crate::demo::CobaltDemoExports>::cobalt_demo_on_message(channel_, text_, time_, range_)
            }

            #[unsafe(no_mangle)]
            fn __cobalt_demo_on_sample(sample_: &$crate::player::CobaltPlayerSample<'_>) {
                <$app as $crate::demo::CobaltDemoExports>::cobalt_demo_on_sample(sample_)
            }

            #[unsafe(no_mangle)]
            fn __cobalt_demo_on_library(library_: &$crate::demo::CobaltDemoLibrary<'_>) {
                <$app as $crate::demo::CobaltDemoExports>::cobalt_demo_on_library(library_)
            }
        };
    };
}
```
And app code that uses `player`. It is in another crate than the binding, and has brought the items of the module `player` into scope:
```rust
struct App;

impl CobaltPlayerExports for App {
    fn cobalt_player_on_suspend(will_resume: bool) {
        // …
    }
}
cobalt_player_exports!(App);

fn start() {
    let on_error = CobaltPlayerErrorCallback::new(|code, message| {
        // `message` is valid only inside this closure.
    });
    let player = cobalt_player_create("token", &on_error);

    let mut info = CobaltPlayerInfo { position: 0, volume: 0.0, flags: 0 };
    if cobalt_player_get_info(player, &mut info) {
        let paused = info.flags & CobaltPlayerInfoFlag::Paused as u32 != 0;
    }
    // `on_error` must be kept for as long as the player may report errors.
}
```

---

# Appendix A. Grammar

The grammar is in EBNF: `{ x }` is zero or more, `[ x ]` is optional, `|` separates alternatives, and quoted text is literal. White space and comments separate tokens and are otherwise ignored, except that an `#include` ends at the end of its line. Chapters 4 to 8 give the rules the grammar doesn't express, such as which type may appear where.

```ebnf
file              = { include } interface { interface } ;

include           = "#include" string-literal end-of-line ;

interface         = "interface" lower-name "{" { declaration } "}" ;

declaration       = constant | enum | struct | typedef | callback-type | import | export ;

(* Constants *)
constant          = "const" const-type upper-name "=" constant-expr ";" ;
const-type        = "int32_t" | "uint32_t" | "int64_t" | "uint64_t" | "float" | "double" | "string"
                  | type-name ;      (* a typedef of an integer type or of a float type *)
constant-expr     = int-expr | float-expr | string-literal ;
int-expr          = shift-expr { "|" shift-expr } ;
shift-expr        = add-expr { "<<" add-expr } ;
add-expr          = mul-expr { ( "+" | "-" ) mul-expr } ;
mul-expr          = unary-expr { "*" unary-expr } ;
unary-expr        = [ "-" ] primary ;
primary           = int-literal | name-ref | "(" int-expr ")" ;
float-expr        = float-term { ( "+" | "-" ) float-term } ;
float-term        = float-unary { "*" float-unary } ;
float-unary       = [ "-" ] float-primary ;
float-primary     = number | constant-ref | "(" float-expr ")" ;

(* Type declarations *)
enum              = "enum" lower-name "{" enumerator { "," enumerator } [ "," ] "}" ";" ;
enumerator        = upper-name "=" int-expr ;

struct            = "struct" lower-name "{" field { field } "}" ";" ;
field             = type lower-name ";" ;

typedef           = "typedef" type lower-name ";" ;

callback-type     = "typedef" result lower-name "(" parameters ")" ";" ;

(* Functions *)
import            = "MODULE_IMPORT" result lower-name "(" import-parameters ")" ";" ;
export            = "MODULE_EXPORT" result lower-name "(" parameters ")" ";" ;

result            = "void" | type ;
parameters        = [ parameter { "," parameter } ] ;
parameter         = type lower-name ;
import-parameters = [ import-parameter { "," import-parameter } ] ;
import-parameter  = type [ "*" ] lower-name ;

(* Type references *)
type              = "int32_t" | "uint32_t" | "int64_t" | "uint64_t" | "float" | "double"
                  | "bool" | "string" | array-type | type-name ;
type-name         = [ lower-name "::" ] lower-name ;
array-type        = "ARRAY" "(" element-type [ "," int-expr ] ")" ;
element-type      = "uint8_t" | type ;

(* References to constants and enumerators *)
constant-ref      = [ lower-name "::" ] upper-name ;
name-ref          = [ lower-name "::" [ lower-name "::" ] ] upper-name ;

(* Tokens *)
lower-name        = lower-letter { lower-letter | digit } { "_" ( lower-letter | digit ) { lower-letter | digit } } ;
upper-name        = upper-letter { upper-letter | digit } { "_" ( upper-letter | digit ) { upper-letter | digit } } ;
int-literal       = decimal ;
decimal           = "0" | nonzero-digit { digit } ;
number            = decimal [ "." digit { digit } ] ;
string-literal    = '"' { string-char } '"' ;
comment           = "//" { any character except end-of-line } ;

lower-letter      = "a" | … | "z" ;
upper-letter      = "A" | … | "Z" ;
digit             = "0" | … | "9" ;
nonzero-digit     = "1" | … | "9" ;
string-char       = any printable ASCII character except '"' and "\" ;
```

After `typedef` come a type, or `void`, and a name. If `(` follows the name, the declaration is a callback type. If `;` follows, it is a typedef.

A constant's declared type decides how its expression is read: as an integer constant expression, a float constant expression or a string literal.

Chapter 5 says what a name refers to. In brief:

| Written | Refers to |
|---|---|
| `handle` | a type of the current interface, or else of `runtime` |
| `player::handle` | a type of the interface `player` |
| `KEY_ID_SIZE` | a constant of the current interface, or else of `runtime`. Inside an enum, it can also be an earlier enumerator of that enum. |
| `player::KEY_ID_SIZE` | a constant of the interface `player` |
| `state::PRESENTING` | an enumerator of the enum `state`, which is in the current interface or else in `runtime` |
| `player::state::PRESENTING` | an enumerator of the enum `state` in the interface `player` |

In `x::NAME`, `x` is an enum if the current interface or `runtime` declares an enum of that name, and an interface otherwise. It can't be both (R5.6).

---

# Appendix B. C++ support code (informative)
This is the support code of 16.2. `wasm_env.h` shows the members of `WasmEnv` that the glue and the support code use. The engine's env adds the rest, and defines `GetMemory()`.

## B.1 `cobalt/wasm/host/core/wasm_env.h`: the members that the glue and the support code use
```cpp
#ifndef COBALT_WASM_HOST_CORE_WASM_ENV_H_
#define COBALT_WASM_HOST_CORE_WASM_ENV_H_

#include <stddef.h>
#include <stdint.h>

#include <string_view>
#include <vector>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/task/single_thread_task_runner.h"

namespace cobalt::wasm {

class WasmEnv;

// A weak pointer to the WasmEnv of an instance. It is null once the instance
// is dead (chapter 15) or gone. It may be copied, kept and destroyed on any
// thread, and is dereferenced only on the instance's thread.
using WasmEnvPtr = base::WeakPtr<WasmEnv>;

namespace wire {

// A string or a variable-length array, as it is stored in memory (11.3).
struct Pair {
  uint32_t address;  // In a payload: an offset from the start of the payload.
  uint32_t count;
};

}  // namespace wire

// Zeroed pieces of memory, aligned to 8, which stay where they are until
// Clear(). A WasmEnv has one, for the temporary arrays that the glue builds
// during an import. A Payload has one, for the arrays that the glue builds
// in the payload. An arena keeps its memory from one Clear() to the next, so
// in the long run it allocates nothing.
//
// An arena and the header of a payload keep their memory in vectors of
// uint64_t. That memory is aligned to 8 because `operator new` aligns to 8 or
// more: on 32-bit x86, alignof(uint64_t) is 4, so the element type alone does
// not say it.
static_assert(__STDCPP_DEFAULT_NEW_ALIGNMENT__ >= 8);
class Arena {
 public:
  Arena();
  Arena(const Arena&) = delete;
  Arena& operator=(const Arena&) = delete;
  ~Arena();

  // `size` zero bytes, which live until Clear(). Null if `size` is 0.
  void* Allocate(size_t size);

  // Ends the life of every piece. Keeps memory for the next ones: as much as
  // the pieces since the last Clear() needed, but not more than
  // kMaxKeptSize bytes.
  void Clear();

  static constexpr size_t kMaxKeptSize = 64 * 1024;

 private:
  // The kept memory, in 8-byte units, so that it is aligned for every type.
  // Allocate() gives out pieces from its start: the first `used_` units are
  // given out. It changes only in Clear(), so a piece never moves.
  std::vector<uint64_t> kept_;
  size_t used_ = 0;
  // One block for each piece that did not fit in `kept_`, and their size in
  // 8-byte units. A block does not move when another is added.
  std::vector<std::vector<uint64_t>> extra_;
  size_t extra_size_ = 0;
};

// Builds the payload of a call from host to guest (R13.11): the header at the
// start, and the data after it. A WasmEnv has one, for the call that is in
// progress.
//
// The payload owns what the glue builds: the header, and the arrays whose
// elements the glue makes (AllocateArray). The glue fills both in place.
// The payload borrows what comes from the host: strings and arrays of plain
// elements (AppendString, AppendArray). It keeps a pointer to them and copies
// nothing until CopyTo(). So what an Append function is given must stay
// valid, and unchanged, until Clear(): until the guest has taken the payload,
// or the call from host to guest has ended.
class Payload {
 public:
  Payload();
  Payload(const Payload&) = delete;
  Payload& operator=(const Payload&) = delete;
  ~Payload();

  // Starts a payload, and returns its header: `header_size` zero bytes,
  // aligned to 8, for the glue to fill. The header stays where it is until
  // Clear(). The payload must be empty: the one before it was taken, or was
  // cleared when its call ended.
  void* AllocateHeader(uint32_t header_size);

  // Adds an array that the glue builds: `count` elements of `element_size`
  // bytes each, at the next offset that is a multiple of 8. Sets `*pair` to
  // refer to it, and returns its elements, zeroed and aligned to 8, for the
  // glue to fill. They stay where they are until Clear(). With a count of 0,
  // returns null.
  void* AllocateArray(size_t count, size_t element_size, wire::Pair* pair);

  // Adds the bytes of `text` to the data, as they are. Borrows them. `text`
  // must be valid UTF-8 (R6.27): the host's code guarantees that, and only a
  // DCHECK looks.
  wire::Pair AppendString(std::string_view text);

  // Adds `count` elements of `element_size` bytes each to the data, at the
  // next offset that is a multiple of 8. Borrows them. No type is aligned to
  // more than 8 (6.12), so that suits every element type.
  wire::Pair AppendArray(const void* elements,
                         size_t count,
                         size_t element_size);

  // The payload size. It is 0 if there is no payload: none was started, or
  // it has been cleared.
  uint32_t size() const { return size_; }

  // Copies the whole payload to `dst`, whose size must be the payload size:
  // the header, and then each segment of data from where it is.
  void CopyTo(base::span<uint8_t> dst) const;

  // Makes the payload empty. After it the payload holds no pointer to the
  // host's data.
  void Clear();

 private:
  // `size` bytes of the payload at `offset`. They are at `bytes`: in the
  // host's data, or in `arena_`.
  struct Segment {
    uint32_t offset;
    uint32_t size;
    const void* bytes;
  };

  // Adds a segment of `size` bytes at the next offset that is a multiple of
  // `alignment`. The caller sets its `bytes`.
  Segment& AddSegment(uint64_t size, size_t alignment);

  // The header is kept in 8-byte units, so that it is aligned for every type.
  // `header_size_` is its size in bytes.
  std::vector<uint64_t> header_;
  uint32_t header_size_ = 0;
  std::vector<Segment> segments_;
  // Holds the arrays of AllocateArray().
  Arena arena_;
  uint32_t size_ = 0;
};

// One instance of a guest module. Only the members that the glue and its
// support code use are shown.
class WasmEnv {
 public:
  // Marks an import of the instance as running, for as long as it exists
  // (R7.15). When it is destroyed, the arena of the env is cleared.
  // EnterImport() makes one.
  class [[nodiscard]] ImportScope {
   public:
    ImportScope(const ImportScope&) = delete;
    ImportScope& operator=(const ImportScope&) = delete;
    ~ImportScope();

   private:
    friend class WasmEnv;
    explicit ImportScope(WasmEnv& env);

    const WasmEnvPtr env_;
  };

  // Marks a call from host to guest as in progress, for as long as it exists:
  // an export or a callback. When it is destroyed, the payload of the env is
  // cleared. EnterExport() makes one.
  class [[nodiscard]] ExportScope {
   public:
    ExportScope(const ExportScope&) = delete;
    ExportScope& operator=(const ExportScope&) = delete;
    ~ExportScope();

   private:
    friend class WasmEnv;
    explicit ExportScope(WasmEnv& env);

    const WasmEnvPtr env_;
  };

  virtual ~WasmEnv();

  // The guest's bytes [address, address + size). If they are not all inside
  // the guest's memory, a span of another size.
  virtual base::span<uint8_t> GetMemory(uint32_t address, uint32_t size) = 0;

  // Reports a fault (chapter 15). The instance is dead from then on: every
  // WasmEnvPtr to it is null.
  void Fault();

  // The task runner of the instance's thread.
  const scoped_refptr<base::SingleThreadTaskRunner>& task_runner() const {
    return task_runner_;
  }

  // Whether the caller is on the instance's thread.
  bool IsOnInstanceThread() const {
    return task_runner_->RunsTasksInCurrentSequence();
  }

  // The WasmEnvPtr of this env. It is the same object each time, so a caller
  // that passes it on copies nothing.
  const WasmEnvPtr& GetWeakPtr() const { return weak_this_; }

  // For the glue of an import: the arena of the import that is running. It is
  // cleared when the import ends. Imports of one instance never nest (R7.15),
  // so one arena is enough.
  Arena& import_arena() { return import_arena_; }

  // For the glue of an export or a callback, and for the raw function of
  // take (13.4): the payload of the call from host to guest that is in
  // progress. It is empty if the call has no payload, once the guest has
  // taken it, and when the call ends. At most one such call is in progress
  // (R7.15), so one payload is enough.
  Payload& export_payload() { return export_payload_; }

  // For the glue of an import: the import is running for as long as the
  // result exists. This is a fatal error of the host if an import of the
  // instance is running already: imports do not nest.
  [[nodiscard]] ImportScope EnterImport();

  // For the glue of an export or a callback: the call from host to guest is
  // in progress for as long as the result exists. This is a fatal error of
  // the host, unless the caller is on the instance's thread, no import of
  // the instance is running (16.6, 16.7), and no other call from host to
  // guest is in progress.
  [[nodiscard]] ExportScope EnterExport();

 protected:
  // `task_runner` runs tasks on the instance's thread.
  explicit WasmEnv(scoped_refptr<base::SingleThreadTaskRunner> task_runner);

 private:
  const scoped_refptr<base::SingleThreadTaskRunner> task_runner_;
  bool is_import_running_ = false;
  bool is_export_running_ = false;
  Arena import_arena_;
  Payload export_payload_;
  WasmEnvPtr weak_this_;
  base::WeakPtrFactory<WasmEnv> weak_factory_{this};
};

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_HOST_CORE_WASM_ENV_H_
```

## B.2 `cobalt/wasm/host/core/wasm_env.cc`
```cpp
#include "cobalt/wasm/host/core/wasm_env.h"

#include <string.h>

#include <algorithm>
#include <limits>
#include <utility>

#include "base/check.h"
#include "base/strings/string_util.h"

namespace cobalt::wasm {

Arena::Arena() = default;
Arena::~Arena() = default;

void* Arena::Allocate(size_t size) {
  if (size == 0) {
    return nullptr;
  }
  // Rounded up to 8-byte units. Written so that no size wraps around.
  const size_t units = (size - 1) / 8 + 1;
  if (units <= kept_.size() - used_) {
    // A piece of the kept memory. It can hold what an earlier piece left.
    base::span<uint64_t> piece = base::span(kept_).subspan(used_, units);
    used_ += units;
    std::ranges::fill(piece, uint64_t{0});
    return piece.data();
  }
  // A block of its own, zeroed.
  extra_.emplace_back(units);
  extra_size_ += units;
  return extra_.back().data();
}

void Arena::Clear() {
  const size_t needed = used_ + extra_size_;
  used_ = 0;
  extra_.clear();
  extra_size_ = 0;
  if (needed > kept_.size() && needed <= kMaxKeptSize / 8) {
    // The pieces did not all fit: keep more for the next ones. At least
    // twice as much as before, so that this happens only a few times, and
    // not more than kMaxKeptSize.
    const size_t units =
        std::min(kMaxKeptSize / 8, std::max(needed, 2 * kept_.size()));
    std::vector<uint64_t>(units).swap(kept_);
  }
}

Payload::Payload() = default;
Payload::~Payload() = default;

void* Payload::AllocateHeader(uint32_t header_size) {
  DCHECK(header_size != 0);
  // The payload before this one was taken, or cleared when its call ended.
  DCHECK(header_.empty());
  DCHECK(segments_.empty());
  header_.assign((size_t{header_size} + 7) / 8, 0);
  header_size_ = header_size;
  size_ = header_size;
  return header_.data();
}

void* Payload::AllocateArray(size_t count,
                             size_t element_size,
                             wire::Pair* pair) {
  if (count == 0) {
    *pair = {0, 0};
    return nullptr;
  }
  DCHECK(element_size != 0);
  DCHECK(count <= std::numeric_limits<uint32_t>::max());
  // In 64 bits, so that the product does not wrap around.
  Segment& segment = AddSegment(uint64_t{count} * element_size, 8);
  void* elements = arena_.Allocate(segment.size);
  segment.bytes = elements;
  *pair = {segment.offset, static_cast<uint32_t>(count)};
  return elements;
}

wire::Pair Payload::AppendString(std::string_view text) {
  // The caller guarantees valid UTF-8 (R6.27). Noncharacters are valid.
  DCHECK(base::IsStringUTF8AllowingNoncharacters(text));
  if (text.empty()) {
    return {0, 0};
  }
  Segment& segment = AddSegment(text.size(), 1);
  segment.bytes = text.data();
  return {segment.offset, segment.size};
}

wire::Pair Payload::AppendArray(const void* elements,
                                size_t count,
                                size_t element_size) {
  if (count == 0) {
    return {0, 0};
  }
  DCHECK(element_size != 0);
  DCHECK(count <= std::numeric_limits<uint32_t>::max());
  // In 64 bits, so that the product does not wrap around.
  Segment& segment = AddSegment(uint64_t{count} * element_size, 8);
  segment.bytes = elements;
  return {segment.offset, static_cast<uint32_t>(count)};
}

Payload::Segment& Payload::AddSegment(uint64_t size, size_t alignment) {
  DCHECK(header_size_ != 0);
  const uint64_t at = (uint64_t{size_} + alignment - 1) / alignment * alignment;
  // A payload is smaller than 4 GB. This check keeps every segment inside
  // the payload size, and so CopyTo() inside its destination.
  const uint64_t max = std::numeric_limits<uint32_t>::max();
  CHECK(at <= max && size <= max - at);
  size_ = static_cast<uint32_t>(at + size);
  segments_.push_back(
      {static_cast<uint32_t>(at), static_cast<uint32_t>(size), nullptr});
  return segments_.back();
}

void Payload::CopyTo(base::span<uint8_t> dst) const {
  DCHECK(dst.size() == size_);
  if (size_ == 0) {
    return;
  }
  UNSAFE_BUFFERS(memcpy(dst.data(), header_.data(), header_size_));
  size_t end = header_size_;
  for (const Segment& segment : segments_) {
    // The bytes between two segments are padding: zero, as in the header.
    if (segment.offset > end) {
      UNSAFE_BUFFERS(memset(dst.data() + end, 0, segment.offset - end));
    }
    UNSAFE_BUFFERS(
        memcpy(dst.data() + segment.offset, segment.bytes, segment.size));
    end = size_t{segment.offset} + segment.size;
  }
}

void Payload::Clear() {
  header_.clear();
  header_size_ = 0;
  segments_.clear();
  arena_.Clear();
  size_ = 0;
}

WasmEnv::WasmEnv(scoped_refptr<base::SingleThreadTaskRunner> task_runner)
    : task_runner_(std::move(task_runner)) {
  weak_this_ = weak_factory_.GetWeakPtr();
}

WasmEnv::~WasmEnv() = default;

void WasmEnv::Fault() {
  // Every WasmEnvPtr is null from now on (R16.6), and `weak_this_` too.
  weak_factory_.InvalidateWeakPtrs();
  // If a call from host to guest is in progress, its payload is not taken
  // any more.
  export_payload_.Clear();
}

WasmEnv::ImportScope::ImportScope(WasmEnv& env) : env_(env.GetWeakPtr()) {
  // Imports of one instance do not nest: the arena holds one import's arrays.
  CHECK(!env.is_import_running_);
  env.is_import_running_ = true;
}

WasmEnv::ImportScope::~ImportScope() {
  if (WasmEnv* env = env_.get()) {
    env->is_import_running_ = false;
    env->import_arena_.Clear();
  }
}

WasmEnv::ExportScope::ExportScope(WasmEnv& env) : env_(env.GetWeakPtr()) {
  CHECK(env.IsOnInstanceThread());
  CHECK(!env.is_import_running_);
  // One call from host to guest at a time (R7.15): the env has one payload.
  CHECK(!env.is_export_running_);
  env.is_export_running_ = true;
}

WasmEnv::ExportScope::~ExportScope() {
  // The WasmEnv can be gone by now: the guest's code has run.
  if (WasmEnv* env = env_.get()) {
    env->is_export_running_ = false;
    env->export_payload_.Clear();
  }
}

WasmEnv::ImportScope WasmEnv::EnterImport() {
  return ImportScope(*this);
}

WasmEnv::ExportScope WasmEnv::EnterExport() {
  return ExportScope(*this);
}

}  // namespace cobalt::wasm
```

## B.3 `cobalt/wasm/host/core/guest_memory.h`
```cpp
#ifndef COBALT_WASM_HOST_CORE_GUEST_MEMORY_H_
#define COBALT_WASM_HOST_CORE_GUEST_MEMORY_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <string_view>
#include <type_traits>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "cobalt/wasm/host/core/wasm_env.h"

// Checked views of data in the guest's memory, for the generated glue of
// imports (`<interface>_glue.cc`). Host code does not use this file.

namespace cobalt::wasm {

// The guest's `size` bytes at `address`. If they are not all inside the
// guest's memory, reports a fault and returns null. `size` is not 0. The
// alignment of the address is not checked here: that depends on the type of
// the data, and GuestValue and GuestArray check it.
uint8_t* GuestBytes(WasmEnv& env, uint32_t address, uint64_t size);

// The alignment of the plain type T in the guest's memory (6.12). It is
// alignof(T), but for a 64-bit number and for an array of them: Part III
// aligns these to 8, and a compiler for 32-bit x86 aligns them to 4. A
// generated struct has the alignment of Part III on every target (R16.11).
template <typename T>
struct GuestAlign {
  static constexpr size_t value =
      std::is_arithmetic_v<T> && sizeof(T) == 8 ? size_t{8} : alignof(T);
};
template <typename T, size_t N>
struct GuestAlign<std::array<T, N>> : GuestAlign<T> {};
template <typename T>
inline constexpr size_t kGuestAlignOf = GuestAlign<std::remove_cv_t<T>>::value;

// Each of the three functions below gives a view of data in the guest's
// memory, in place. If the address is not valid (R11.3), it reports a fault
// (chapter 15) and returns false. Nothing else is checked (R12.10).

// One value of the plain type T.
template <typename T>
[[nodiscard]] bool GuestValue(WasmEnv& env, uint32_t address, T** out) {
  static_assert(std::is_trivially_copyable_v<T>);
  if (address % kGuestAlignOf<T> != 0) {
    env.Fault();
    return false;
  }
  uint8_t* bytes = GuestBytes(env, address, sizeof(T));
  if (!bytes) {
    return false;
  }
  *out = reinterpret_cast<T*>(bytes);
  return true;
}

// `count` values of the plain type T. With a count of 0 the result is empty,
// and the address is not looked at (R11.7).
template <typename T>
[[nodiscard]] bool GuestArray(WasmEnv& env,
                              uint32_t address,
                              uint32_t count,
                              base::span<T>* out) {
  static_assert(std::is_trivially_copyable_v<T>);
  if (count == 0) {
    *out = base::span<T>();
    return true;
  }
  if (address % kGuestAlignOf<T> != 0) {
    env.Fault();
    return false;
  }
  // 64 bits, so that a large count cannot wrap around.
  uint8_t* bytes = GuestBytes(env, address, uint64_t{count} * sizeof(T));
  if (!bytes) {
    return false;
  }
  *out = UNSAFE_BUFFERS(
      base::span<T>(reinterpret_cast<T*>(bytes), size_t{count}));
  return true;
}

// The bytes of a string. They are not checked for UTF-8 (R12.10).
[[nodiscard]] bool GuestString(WasmEnv& env,
                               uint32_t address,
                               uint32_t len,
                               std::string_view* out);

}  // namespace cobalt::wasm

#endif  // COBALT_WASM_HOST_CORE_GUEST_MEMORY_H_
```

## B.4 `cobalt/wasm/host/core/guest_memory.cc`
```cpp
#include "cobalt/wasm/host/core/guest_memory.h"

#include <limits>

namespace cobalt::wasm {

uint8_t* GuestBytes(WasmEnv& env, uint32_t address, uint64_t size) {
  if (size <= std::numeric_limits<uint32_t>::max()) {
    base::span<uint8_t> bytes =
        env.GetMemory(address, static_cast<uint32_t>(size));
    if (bytes.size() == size) {
      return bytes.data();
    }
  }
  env.Fault();
  return nullptr;
}

bool GuestString(WasmEnv& env,
                 uint32_t address,
                 uint32_t len,
                 std::string_view* out) {
  base::span<const char> chars;
  if (!GuestArray(env, address, len, &chars)) {
    return false;
  }
  *out = std::string_view(chars.data(), chars.size());
  return true;
}

}  // namespace cobalt::wasm
```

## B.5 `cobalt/wasm/host/core/runtime_take.cc`
```cpp
#include <stdint.h>

#include "base/containers/span.h"
#include "cobalt/wasm/host/core/guest_memory.h"
#include "cobalt/wasm/host/core/wasm_env.h"
#include "cobalt/wasm/host/gen/runtime_raw.h"

namespace cobalt::wasm::raw {

// The raw function of the import `take` (13.4). `runtime_raw.h` declares it.
uint32_t cobalt_runtime_take(WasmEnv& env, uint32_t dst, uint32_t size) {
  // Its size is 0 if no call from host to guest is in progress, if that call
  // has no payload, or if its payload has already been taken (R13.16).
  Payload& payload = env.export_payload();
  if (payload.size() == 0 || size != payload.size() || dst % 8 != 0) {
    env.Fault();
    return 0;
  }
  base::span<uint8_t> to;
  if (!GuestArray(env, dst, size, &to)) {
    return 0;  // `dst` is not valid: GuestArray has reported the fault.
  }
  payload.CopyTo(to);
  payload.Clear();
  return 1;
}

}  // namespace cobalt::wasm::raw
```

---

# Appendix C. Rust support code (informative)
This is the support code of 17.2: four files of the binding crate. `lib.rs`, which the IDL generator writes, is in 17.1.

## C.1 `wire.rs`
```rust
//! Support code. A string or a variable-length array as it is stored in
//! memory (11.3), and the check that a `&str` and a `&[T]` are stored so.

// An address is a `u32` here, and a pointer is cast to one. That is exact
// only where a pointer has 32 bits, as in a guest module (R11.1). The support
// code also relies on the guest having one thread (R14.1).
#[cfg(not(all(target_arch = "wasm32", not(target_feature = "atomics"))))]
compile_error!("the guest binding is for 32-bit WebAssembly with one thread only");

/// An address and a count, as they are in a payload, where `address` is an
/// offset from the start of the payload (R13.11).
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Pair {
    pub address: u32,
    pub count: u32,
}

// The glue passes a `&str` and a `&[T]` to the host as they are in memory, and
// the host reads each as an address and then a count (11.3). The Rust language
// does not promise that layout: it is what the compiler does. So it is checked
// here, and in the raw files, on values that the compiler lays out. With a
// compiler that differs, the crate does not compile.
#[repr(C)]
#[allow(dead_code)] // Made by `transmute` only.
struct Words {
    address: *const u8,
    count: usize,
}

/// Checks that `text`, a `&str`, is in memory the address of its first byte
/// and then its size in bytes. The compiler evaluates it: it is called from
/// `const` blocks only.
#[allow(dead_code)] // Called only while the crate is compiled.
pub const fn assert_str_layout(text: &str) {
    // Two words of 4 bytes, and nothing else.
    assert!(size_of::<&str>() == 8 && align_of::<&str>() == 4);
    // SAFETY: both types have 8 bytes.
    let words = unsafe { core::mem::transmute::<&str, Words>(text) };
    // The second word is the size. If it were an address, the compiler could
    // not read it as a number, and reports an error.
    assert!(words.count == text.len());
    // The first word is the address of the text.
    // SAFETY: if it is, the two are the same address.
    assert!(unsafe { words.address.offset_from(text.as_ptr()) } == 0);
}

/// Checks that `elements`, a `&[T]`, is in memory the address of its first
/// element and then the count of its elements. The compiler evaluates it: it
/// is called from `const` blocks only. The raw files call it with `&[]` for
/// each struct and each enum.
#[allow(dead_code)] // Called only while the crate is compiled.
pub const fn assert_slice_layout<T>(elements: &[T]) {
    assert!(size_of::<&[T]>() == 8 && align_of::<&[T]>() == 4);
    // SAFETY: both types have 8 bytes.
    let words = unsafe { core::mem::transmute::<&[T], Words>(elements) };
    assert!(words.count == elements.len());
    // SAFETY: if the first word is the address, the two are the same address.
    assert!(unsafe { words.address.offset_from(elements.as_ptr() as *const u8) } == 0);
}

// The types that are not generated: text, the number types, `bool`, an array
// of strings, and an array of arrays. With values, so that a count in bytes
// is found too.
const _: () = {
    assert_str_layout("ab");
    assert_str_layout("");
    assert_slice_layout::<u8>(&[1, 2, 3]);
    assert_slice_layout::<i8>(&[1, 2, 3]);
    assert_slice_layout::<u16>(&[1, 2, 3]);
    assert_slice_layout::<i16>(&[1, 2, 3]);
    assert_slice_layout::<u32>(&[1, 2, 3]);
    assert_slice_layout::<i32>(&[1, 2, 3]);
    assert_slice_layout::<u64>(&[1, 2, 3]);
    assert_slice_layout::<i64>(&[1, 2, 3]);
    assert_slice_layout::<f32>(&[1.0, 2.0, 3.0]);
    assert_slice_layout::<f64>(&[1.0, 2.0, 3.0]);
    assert_slice_layout::<bool>(&[true, false, true]);
    assert_slice_layout::<&str>(&["a", "bc", ""]);
    assert_slice_layout::<&[u32]>(&[&[1, 2], &[], &[3]]);
};
```

## C.2 `callbacks.rs`
```rust
//! Support code. The callbacks of the guest that are in use (13.2), by id.
//!
//! A callback id has two parts: in its low 16 bits the index of a *slot*, and
//! in its high 16 bits the slot's *generation*. A generation is never 0, so
//! no id is 0 (R13.2). One table of slots serves the whole module, so no two
//! callbacks in use have the same id, whatever their types (R13.3). Each
//! signature has a registry of its own, which holds the functions. A slot
//! says which registry its callback is in, and where the registry has it.

use alloc::rc::Rc;
use alloc::vec::Vec;
use core::cell::{Cell, RefCell};

// One slot of the table: 8 bytes.
#[derive(Clone, Copy)]
struct Slot {
    // The generation of the callback that is in the slot or, if the slot is
    // free, of the next one. It goes from 1 to 65,535, and then starts at 1
    // again. The id of an earlier use of the slot has another generation, and
    // finds nothing, until the slot has been used 65,534 more times: its use
    // after those has the same generation again.
    generation: u16,
    // The id of the registry that the callback is in. 0: the slot is free.
    registry: u16,
    // Where that registry has the callback. The registry gives this value
    // when it takes the slot, and gets it back when it asks for the id.
    place: u32,
}

// The generation after `generation`.
fn next_generation(generation: u16) -> u16 {
    if generation == u16::MAX { 1 } else { generation + 1 }
}

// The table of slots.
struct Slots {
    slots: Vec<Slot>,
    // The indexes of the slots that are free.
    free: Vec<u16>,
    // How many registries have an id.
    registries: u16,
}
// A guest module has one thread, so a plain cell is enough.
struct SlotsCell {
    table: RefCell<Slots>,
}
// SAFETY: a guest module has one thread (R14.1: its memory is not shared).
unsafe impl Sync for SlotsCell {}
static SLOTS: SlotsCell =
    SlotsCell { table: RefCell::new(Slots { slots: Vec::new(), free: Vec::new(), registries: 0 }) };

impl SlotsCell {
    // The id of a registry that has none yet. It is not 0.
    fn new_registry(&self) -> u16 {
        let mut table = self.table.borrow_mut();
        assert!(table.registries < u16::MAX, "too many callback registries");
        table.registries += 1;
        table.registries
    }

    // Takes a slot for a callback that `registry` has at `place`, and returns
    // the callback's id.
    fn take(&self, registry: u16, place: u32) -> u32 {
        let mut table = self.table.borrow_mut();
        let index = match table.free.pop() {
            Some(index) => index,
            None => {
                // An index has 16 bits.
                assert!(table.slots.len() <= u16::MAX as usize, "out of callback ids");
                table.slots.push(Slot { generation: 1, registry: 0, place: 0 });
                (table.slots.len() - 1) as u16
            }
        };
        let slot = &mut table.slots[index as usize];
        slot.registry = registry;
        slot.place = place;
        (slot.generation as u32) << 16 | index as u32
    }

    // Where `registry` has the callback `id`, if the id is in use and is one
    // of that registry.
    fn find(&self, id: u32, registry: u16) -> Option<u32> {
        // A registry that has no id yet has no callbacks.
        if registry == 0 {
            return None;
        }
        let table = self.table.borrow();
        // No such slot: the id was never given.
        let slot = table.slots.get((id & 0xFFFF) as usize)?;
        // Another generation: the id is of another use of the slot.
        if slot.generation != (id >> 16) as u16 {
            return None;
        }
        // Free, or the callback of another registry.
        if slot.registry != registry {
            return None;
        }
        Some(slot.place)
    }

    // Like `find`, and the slot is free afterwards.
    fn release(&self, id: u32, registry: u16) -> Option<u32> {
        // A registry that has no id yet has no callbacks.
        if registry == 0 {
            return None;
        }
        let mut table = self.table.borrow_mut();
        // No such slot: the id was never given.
        let index = (id & 0xFFFF) as u16;
        let slot = table.slots.get_mut(index as usize)?;
        // Another generation: the id is of another use of the slot.
        if slot.generation != (id >> 16) as u16 {
            return None;
        }
        // Free, or the callback of another registry.
        if slot.registry != registry {
            return None;
        }
        let place = slot.place;
        // The slot is free, and its next callback has another id.
        slot.registry = 0;
        slot.generation = next_generation(slot.generation);
        table.free.push(index);
        Some(place)
    }
}

// A callback's function. Shared, so that a callback can be taken out of use
// while it runs.
type Function<A, R> = Rc<RefCell<dyn FnMut(A) -> R>>;

// The functions of one registry.
struct Functions<A, R> {
    // `None`: the place is free.
    functions: Vec<Option<Function<A, R>>>,
    // The places in `functions` that are free.
    free: Vec<u32>,
}

/// The callbacks of one signature (R13.5) that are in use. `A` is a tuple of
/// the Wasm parameters that the signature's run function has after the id,
/// and `R` is its result. The generated code of `runtime` has one registry
/// for each signature.
pub struct Registry<A, R> {
    // The id of this registry, which a slot of one of its callbacks holds.
    // 0 until the first callback is registered.
    id: Cell<u16>,
    callbacks: RefCell<Functions<A, R>>,
}

// SAFETY: a guest module has one thread.
unsafe impl<A, R> Sync for Registry<A, R> {}

impl<A, R: Default> Registry<A, R> {
    pub const fn new() -> Registry<A, R> {
        Registry { id: Cell::new(0), callbacks: RefCell::new(Functions { functions: Vec::new(), free: Vec::new() }) }
    }

    /// Takes `callback` into use and returns its id. The id is not 0 (R13.2),
    /// and no other callback in use has it, in any registry (R13.3). An id is
    /// given again only after its slot has been used 65,534 more times.
    pub fn register(&self, callback: impl FnMut(A) -> R + 'static) -> u32 {
        self.register_function(Rc::new(RefCell::new(callback)))
    }

    // The work of `register`. It is not generic over the closure, so it is
    // compiled once for a registry, and not once for each closure.
    fn register_function(&self, function: Function<A, R>) -> u32 {
        if self.id.get() == 0 {
            self.id.set(SLOTS.new_registry());
        }
        let mut callbacks = self.callbacks.borrow_mut();
        let place = match callbacks.free.pop() {
            Some(place) => {
                callbacks.functions[place as usize] = Some(function);
                place
            }
            None => {
                callbacks.functions.push(Some(function));
                (callbacks.functions.len() - 1) as u32
            }
        };
        SLOTS.take(self.id.get(), place)
    }

    /// The callback `id` is no longer in use. Its function is dropped now,
    /// or, if it is running, when its call ends.
    pub fn unregister(&self, id: u32) {
        let Some(place) = SLOTS.release(id, self.id.get()) else { return };
        let function = {
            let mut callbacks = self.callbacks.borrow_mut();
            callbacks.free.push(place);
            callbacks.functions[place as usize].take()
        };
        // Dropped here, when the registry is no longer borrowed: dropping a
        // function can drop other callbacks.
        drop(function);
    }

    /// Runs the callback `id` with `args`, and returns its result. If the id
    /// is not in use in this registry, does nothing and returns the zero
    /// value (R13.8).
    pub fn run(&self, id: u32, args: A) -> R {
        // The registry is not borrowed while the callback runs: the callback
        // can register and unregister callbacks, itself included.
        let function = match SLOTS.find(id, self.id.get()) {
            Some(place) => self.callbacks.borrow().functions[place as usize].clone(),
            None => None,
        };
        match function {
            Some(function) => (function.borrow_mut())(args),
            None => R::default(),
        }
    }
}

impl<A, R: Default> Default for Registry<A, R> {
    fn default() -> Registry<A, R> {
        Registry::new()
    }
}
```

## C.3 `payload.rs`
```rust
//! Support code. The payload of a call from host to guest (13.3), as the
//! guest receives it.

use alloc::boxed::Box;
use core::cell::{Cell, UnsafeCell};
use core::mem::MaybeUninit;

use crate::runtime_raw;
use crate::wire::Pair;

/// A payload of up to this many bytes is taken into the static buffer. A
/// larger one gets a block from the heap, which is freed with the payload.
const STATIC_BUFFER_SIZE: usize = 8 * 1024;

// The static buffer, in 8-byte units, so that its address is a multiple of 8
// (R13.13). At most one call from host to guest is in progress (R7.15), so
// one is enough. A guest module has one thread, so plain cells are enough.
struct StaticBuffer {
    units: UnsafeCell<[MaybeUninit<u64>; STATIC_BUFFER_SIZE / 8]>,
    in_use: Cell<bool>,
}
// SAFETY: a guest module has one thread (R14.1: its memory is not shared).
unsafe impl Sync for StaticBuffer {}
static STATIC_BUFFER: StaticBuffer = StaticBuffer {
    units: UnsafeCell::new([MaybeUninit::uninit(); STATIC_BUFFER_SIZE / 8]),
    in_use: Cell::new(false),
};

// A `&str` takes the place of an offset and a size in a payload.
const _: () = assert!(size_of::<&str>() == size_of::<Pair>() && align_of::<&str>() == align_of::<Pair>());

/// The payload of the call in progress, in memory of the guest. It lives
/// until the export or the callback returns (R17.33).
///
/// The host writes a string or an array into a payload as an offset and a
/// count (R13.11). The glue *resolves* each of them, once, before it uses the
/// payload: it replaces the offset and the count, in place, by the `&str` or
/// `&[T]` for them. After that the header and the structs in the payload are
/// the Rust types that app code gets, and nothing is copied.
pub struct Payload {
    // The payload's first byte. Its address is a multiple of 8 (R13.13).
    base: *mut u8,
    // The payload's size in bytes.
    size: usize,
    // The payload's block from the heap, if it did not fit in the static
    // buffer.
    heap_block: Option<*mut [MaybeUninit<u64>]>,
}

impl Payload {
    /// Takes the payload of the call in progress: one call to `take` (13.4).
    /// `size` is the payload size that the host passed. Panics if `take`
    /// fails (R17.45), or if a payload in the static buffer is in use already,
    /// which the glue never does.
    pub fn take(size: u32) -> Payload {
        let size = size as usize;
        // The memory is not filled first: the host writes every byte of the
        // payload (R13.14).
        let (base, heap_block) = if size <= STATIC_BUFFER_SIZE {
            // Two payloads would have the same memory.
            assert!(!STATIC_BUFFER.in_use.replace(true), "payload: one is in use already");
            (STATIC_BUFFER.units.get() as *mut u8, None)
        } else {
            let block = Box::into_raw(Box::<[u64]>::new_uninit_slice(size.div_ceil(8)));
            (block as *mut u8, Some(block))
        };
        let payload = Payload { base, size, heap_block };
        // SAFETY: `base` is valid for `size` bytes, and a multiple of 8.
        let taken = unsafe { runtime_raw::cobalt_runtime_take(base as u32, size as u32) };
        assert!(taken != 0, "cobalt_runtime.take failed");
        payload
    }

    /// The address of the header: the payload's first bytes, as the struct
    /// `H`. For the `resolve` functions.
    pub fn header_ptr<H>(&mut self) -> *mut H {
        const { assert!(align_of::<H>() <= 8) };
        debug_assert!(size_of::<H>() <= self.size);
        self.base as *mut H
    }

    /// The header, after its strings and arrays are resolved.
    ///
    /// # Safety
    /// `H` is the header that the host built for this call (R13.11), and each
    /// string and array of it is resolved. The lifetimes in `H` are not tied
    /// to the payload: the caller gives the header's values only to functions
    /// that take them for any lifetime, so nothing keeps them after the call.
    pub unsafe fn header<H>(&self) -> &H {
        const { assert!(align_of::<H>() <= 8) };
        debug_assert!(size_of::<H>() <= self.size);
        // SAFETY: the caller's condition.
        unsafe { &*(self.base as *const H) }
    }

    /// Resolves a string: replaces the offset and the size at `at` by the
    /// `&str` for them, which is the text where it is in the payload. The
    /// text is not checked for UTF-8 (R17.35).
    ///
    /// # Safety
    /// `at` is in this payload, and holds a string as the host wrote it
    /// (R13.11): it is not resolved yet.
    pub unsafe fn resolve_str(&mut self, at: *mut &str) {
        // SAFETY: the caller's condition, and the host sends valid UTF-8
        // (R6.27).
        unsafe {
            let bytes = self.elements::<u8>(at as *const Pair);
            at.write(core::str::from_utf8_unchecked(&*bytes));
        }
    }

    /// Resolves an array of a plain type: replaces the offset and the count
    /// at `at` by the `&[T]` for them, which is the elements where they are
    /// in the payload.
    ///
    /// # Safety
    /// `at` is in this payload, and holds an array as the host wrote it
    /// (R13.11): it is not resolved yet. Its elements have the layout of `T`.
    pub unsafe fn resolve_slice<T>(&mut self, at: *mut &[T]) {
        // SAFETY: the caller's condition.
        unsafe {
            let elements = self.elements::<T>(at as *const Pair);
            at.write(&*elements);
        }
    }

    /// Resolves an array whose elements are not plain: first each element,
    /// with `resolve_element(payload, address of the element)`, then the
    /// array itself, as `resolve_slice` does.
    ///
    /// # Safety
    /// As for `resolve_slice`. No other string or array of the payload uses
    /// the elements (R13.11), and `resolve_element` resolves one element.
    pub unsafe fn resolve_slice_with<T>(&mut self, at: *mut &[T], mut resolve_element: impl FnMut(&mut Payload, *mut T)) {
        // SAFETY: the caller's condition.
        unsafe {
            let elements = self.elements::<T>(at as *const Pair);
            for i in 0..elements.len() {
                resolve_element(self, (elements as *mut T).add(i));
            }
            // After the elements: they do not change once there is a
            // reference to them.
            at.write(&*elements);
        }
    }

    // The bytes or elements that the offset and the count at `pair` stand
    // for.
    unsafe fn elements<T>(&mut self, pair: *const Pair) -> *mut [T] {
        // A `&[T]` takes the place of the pair. The payload is aligned to 8,
        // and no type of the binding is aligned to more.
        const { assert!(size_of::<&[T]>() == size_of::<Pair>() && align_of::<&[T]>() == align_of::<Pair>()) };
        const { assert!(align_of::<T>() <= 8) };
        debug_assert!({
            let at = pair as usize - self.base as usize;
            at % 4 == 0 && at + 8 <= self.size
        });
        // SAFETY: the caller's condition: an offset and a count are at `pair`.
        let pair = unsafe { pair.read() };
        if pair.count == 0 {
            // The offset carries no information (R11.7).
            return core::ptr::slice_from_raw_parts_mut(core::ptr::NonNull::<T>::dangling().as_ptr(), 0);
        }
        debug_assert!(
            pair.address as usize % align_of::<T>() == 0
                && pair.address as usize + pair.count as usize * size_of::<T>() <= self.size
        );
        // SAFETY: the host put `count` elements at this offset of the payload
        // (R13.11).
        let first = unsafe { self.base.add(pair.address as usize) as *mut T };
        core::ptr::slice_from_raw_parts_mut(first, pair.count as usize)
    }
}

impl Drop for Payload {
    fn drop(&mut self) {
        match self.heap_block {
            // SAFETY: `block` came from Box::into_raw, and is freed once.
            Some(block) => drop(unsafe { Box::from_raw(block) }),
            None => STATIC_BUFFER.in_use.set(false),
        }
    }
}
```

## C.4 `panics.rs`
```rust
//! Support code. The panic of the generated code that is the same for every
//! type, so that its text and its code are in the guest module once.

/// Panics: the host sent `value` for the enum `name`, which does not declare
/// it (R17.12). Each enum's `from_raw` calls it.
#[cold]
#[inline(never)]
pub fn undeclared_enum_value(name: &'static str, value: u32) -> ! {
    panic!("{}: undeclared value {}", name, value)
}
```

---
