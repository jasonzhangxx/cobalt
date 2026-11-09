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

// The "cobalt_foo" import module: a sample ABI that exercises the binding
// with no arguments and with i32 arguments and a result.

#ifndef COBALT_WASM_ABI_FOO_H_
#define COBALT_WASM_ABI_FOO_H_

#include <stdint.h>

#include "cobalt/wasm/abi/common.h"

#ifdef __cplusplus
extern "C" {
#endif

// Does nothing observable to the guest.
void cobalt_foo_foo(void);

// Returns a + b, wrapping on overflow.
int32_t cobalt_foo_boo(int32_t a, int32_t b);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // COBALT_WASM_ABI_FOO_H_
