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
