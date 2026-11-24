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
