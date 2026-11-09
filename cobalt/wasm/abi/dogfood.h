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

// The "cobalt_dogfood" import module: a second sample ABI, so that the binding
// is exercised with more than one import module.

#ifndef COBALT_WASM_ABI_DOGFOOD_H_
#define COBALT_WASM_ABI_DOGFOOD_H_

#include <stdint.h>

#include "cobalt/wasm/abi/common.h"

// The value cobalt_dogfood_woo() returns.
#define COBALT_DOGFOOD_WOO_VALUE 42

#ifdef __cplusplus
extern "C" {
#endif

// Returns COBALT_DOGFOOD_WOO_VALUE.
int32_t cobalt_dogfood_woo(void);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // COBALT_WASM_ABI_DOGFOOD_H_
