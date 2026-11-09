#!/usr/bin/env python3
# Copyright 2026 The Cobalt Authors. All Rights Reserved.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
"""Generates the Cobalt Wasm ABI's bindings from cobalt/wasm/abi/*.h.

The ABI headers are the single source of truth (see abi/common.h for their
grammar). From them, this generates:

  * the host's C++ declarations (--host-header-out): each import's
    implementation, which takes the instance's WasmEnv first;
  * a binding backend's import table (--import-table-out, with --bind-header
    and --bind-namespace): GetCobaltWasmImports(), which lists every import
    as COBALT_WASM_BIND(module, name, implementation). The backend's bind
    header provides WasmImport, COBALT_WASM_BIND and the declaration of
    GetCobaltWasmImports() in that namespace, and generates the entry points;
  * the Rust bindings for Wasm guests (--rust-out-dir): one module per header
    and a lib.rs, copied to google3 by copy_abi_to_google3.sh;
  * an expected-imports manifest (--manifest-out), JSON, for google3's import
    check of built guest modules.
"""

import argparse
import dataclasses
import json
import os
import re
import sys
from typing import Dict, List, Optional, Sequence, Tuple

# C type -> (Wasm type, Rust type). void is a return type only.
TYPES: Dict[str, Tuple[Optional[str], str]] = {
    'void': (None, '()'),
    'int32_t': ('i32', 'i32'),
    'uint32_t': ('i32', 'u32'),
    'int64_t': ('i64', 'i64'),
    'uint64_t': ('i64', 'u64'),
    'float': ('f32', 'f32'),
    'double': ('f64', 'f64'),
}

MODULE_PREFIX = 'cobalt_'

_IDENTIFIER = re.compile(r'^[a-z][a-z0-9_]*$')
# Lines of the extern "C" block, which the grammar allows around the
# declarations.
_EXTERN_C_LINES = ('extern "C" {', '}  // extern "C"', '}')
_DECLARATION = re.compile(r'^\s*(?P<result>\w+)\s+(?P<c_name>\w+)\s*'
                          r'\((?P<params>[^()]*)\)\s*;\s*$')
_PARAM = re.compile(r'^\s*(?P<type>\w+)\s+(?P<name>\w+)\s*$')
_VERSION = re.compile(
    r'^\s*#define\s+COBALT_WASM_ABI_VERSION_(?P<part>MAJOR|MINOR)\s+'
    r'(?P<value>\d+)\s*$')


class AbiError(Exception):
  """A header that doesn't follow the ABI grammar."""


@dataclasses.dataclass
class Param:
  c_type: str
  name: str


@dataclasses.dataclass
class Import:
  module: str
  name: str
  c_name: str
  result: str
  params: List[Param]
  comment: List[str]
  header: str  # Display path, e.g. cobalt/wasm/abi/foo.h.

  @property
  def wasm_params(self) -> List[str]:
    return [TYPES[p.c_type][0] for p in self.params]

  @property
  def wasm_results(self) -> List[str]:
    wasm_type = TYPES[self.result][0]
    return [wasm_type] if wasm_type else []

  @property
  def wasm_signature(self) -> str:
    return '[{}] -> [{}]'.format(' '.join(self.wasm_params),
                                 ' '.join(self.wasm_results))


@dataclasses.dataclass
class Abi:
  """One ABI header: one import module."""
  header: str
  stem: str
  module: str
  imports: List[Import]


@dataclasses.dataclass
class Version:
  major: int
  minor: int


def parse_version(text: str, path: str) -> Version:
  parts = {}
  for line in text.splitlines():
    match = _VERSION.match(line)
    if match:
      parts[match.group('part')] = int(match.group('value'))
  if set(parts) != {'MAJOR', 'MINOR'}:
    raise AbiError(f'{path}: expected COBALT_WASM_ABI_VERSION_MAJOR and '
                   '_MINOR')
  return Version(parts['MAJOR'], parts['MINOR'])


def _parse_params(params: str, where: str) -> List[Param]:
  params = params.strip()
  if params == 'void':
    return []
  if not params:
    raise AbiError(f'{where}: write an empty parameter list as (void)')
  result = []
  for param in params.split(','):
    match = _PARAM.match(param)
    if not match:
      raise AbiError(f'{where}: expected "<type> <name>", got "{param}"')
    c_type, name = match.group('type'), match.group('name')
    if c_type not in TYPES or c_type == 'void':
      raise AbiError(f'{where}: parameter type {c_type} is not one of '
                     f'{", ".join(t for t in TYPES if t != "void")}')
    if not _IDENTIFIER.match(name) or name == 'env':
      raise AbiError(f'{where}: bad parameter name "{name}"')
    if any(p.name == name for p in result):
      raise AbiError(f'{where}: duplicate parameter name "{name}"')
    result.append(Param(c_type, name))
  return result


def parse_abi(text: str, header: str) -> Abi:
  """Parses one ABI header. `header` is its display path.

  The header <abi>.h declares the import module "cobalt_<abi>": each function
  declaration "<type> cobalt_<abi>_<name>(<params>);" is the import
  "cobalt_<abi>"."<name>", documented by the comment lines right above it.
  """
  stem = os.path.splitext(os.path.basename(header))[0]
  module = MODULE_PREFIX + stem
  lines = text.splitlines()
  imports: List[Import] = []
  comment: List[str] = []
  i = 0
  while i < len(lines):
    stripped = lines[i].strip()
    if stripped.startswith('//'):
      comment.append(stripped[2:].strip())
      i += 1
      continue
    if (not stripped or stripped.startswith('#') or
        stripped in _EXTERN_C_LINES):
      comment = []
      i += 1
      continue

    where = f'{header}:{i + 1}'
    # A declaration may span lines up to its ';'.
    declaration = []
    while i < len(lines):
      declaration.append(lines[i].strip())
      i += 1
      if declaration[-1].endswith(';'):
        break
    match = _DECLARATION.match(' '.join(declaration))
    if not match:
      raise AbiError(f'{where}: expected a declaration '
                     f'"<type> {module}_<name>(<params>);", got '
                     f'"{" ".join(declaration)}"')
    c_name = match.group('c_name')
    if not c_name.startswith(module + '_'):
      raise AbiError(f'{where}: {c_name} must be named {module}_<name>, '
                     f'because the header is {stem}.h')
    name = c_name[len(module) + 1:]
    if not _IDENTIFIER.match(name):
      raise AbiError(f'{where}: bad import name "{name}"')
    result = match.group('result')
    if result not in TYPES:
      raise AbiError(f'{where}: result type {result} is not one of '
                     f'{", ".join(TYPES)}')
    if any(existing.name == name for existing in imports):
      raise AbiError(f'{where}: duplicate import {module}.{name}')
    imports.append(
        Import(module=module,
               name=name,
               c_name=c_name,
               result=result,
               params=_parse_params(match.group('params'), where),
               comment=comment,
               header=header))
    comment = []
  if not imports:
    raise AbiError(f'{header}: declares no imports')
  return Abi(header=header, stem=stem, module=module, imports=imports)


# Generated file headers.

_CPP_LICENSE = """\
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
"""

_RUST_LICENSE = _CPP_LICENSE


def _generated_by(sources: str, version: Version) -> str:
  return (f'// @generated by cobalt/wasm/tools/gen_wasm_abi.py from {sources}\n'
          f'// (Cobalt Wasm ABI {version.major}.{version.minor}). '
          'Do not edit.\n')


def _comment_lines(comment: List[str], prefix: str) -> str:
  return ''.join(f'{prefix} {line}'.rstrip() + '\n' for line in comment)


def _c_signature(imp: Import, with_env: bool) -> str:
  params = [f'{p.c_type} {p.name}' for p in imp.params]
  if with_env:
    params.insert(0, 'WasmEnv& env')
  return f'{imp.result} {imp.c_name}({", ".join(params)})'


def generate_host_header(abis: Sequence[Abi], version: Version) -> str:
  out = [_CPP_LICENSE, '\n', _generated_by('cobalt/wasm/abi/*.h', version)]
  out.append("""
// The host implementation of every Cobalt Wasm import: the ABI header's
// declaration, with the instance's WasmEnv (cobalt/wasm/wasm_env.h) first.
// Implement each one in cobalt/wasm/host/<abi>/; a missing implementation
// fails to link.

#ifndef COBALT_WASM_HOST_IMPORTS_H_
#define COBALT_WASM_HOST_IMPORTS_H_

#include <stdint.h>

namespace cobalt {
namespace wasm {

class WasmEnv;

namespace host {
""")
  for abi in abis:
    out.append(f'\n// {abi.module} ({abi.header})\n')
    for imp in abi.imports:
      out.append(f'\n// {imp.module}.{imp.name}: {imp.wasm_signature}.\n')
      out.append(_comment_lines(imp.comment, '//'))
      out.append(_c_signature(imp, with_env=True) + ';\n')
  out.append("""
}  // namespace host
}  // namespace wasm
}  // namespace cobalt

#endif  // COBALT_WASM_HOST_IMPORTS_H_
""")
  return ''.join(out)


def generate_import_table(abis: Sequence[Abi], version: Version,
                          bind_header: str, bind_namespace: str) -> str:
  """Generates a binding backend's import table.

  `bind_header` is the backend's bind header (an include path), and
  `bind_namespace` the C++ namespace it declares GetCobaltWasmImports() in.
  """
  out = [_CPP_LICENSE, '\n', _generated_by('cobalt/wasm/abi/*.h', version)]
  out.append(f"""
// Every Cobalt Wasm import, bound by the backend whose bind header this
// includes. See cobalt/wasm/import_table.gni.

#include "{bind_header}"

#include "base/containers/span.h"
#include "cobalt/wasm/host_imports.h"

namespace {bind_namespace} {{

base::span<const WasmImport> GetCobaltWasmImports() {{
  static const WasmImport kImports[] = {{
""")
  for abi in abis:
    out.append(f'      // {abi.header}\n')
    for imp in abi.imports:
      out.append(f'      COBALT_WASM_BIND("{imp.module}", "{imp.name}",\n'
                 f'                       ::cobalt::wasm::host::{imp.c_name}),\n')
  out.append(f"""  }};
  return kImports;
}}

}}  // namespace {bind_namespace}
""")
  return ''.join(out)


def _rust_signature(imp: Import) -> str:
  params = ', '.join(f'{p.name}: {TYPES[p.c_type][1]}' for p in imp.params)
  result = '' if imp.result == 'void' else f' -> {TYPES[imp.result][1]}'
  return f'pub fn {imp.c_name}({params}){result};'


def generate_rust_module(abi: Abi, version: Version) -> str:
  out = [
      _RUST_LICENSE, '\n',
      _generated_by(abi.header, version), '\n',
      f'//! Raw imports of the `{abi.module}` module ({abi.header}).\n'
  ]
  out.append('\n#[cfg(target_family = "wasm")]\n')
  out.append(f'#[link(wasm_import_module = "{abi.module}")]\n')
  out.append('extern "C" {\n')
  for index, imp in enumerate(abi.imports):
    if index:
      out.append('\n')
    out.append(_comment_lines(imp.comment, '    ///'))
    out.append(f'    #[link_name = "{imp.name}"]\n')
    out.append(f'    {_rust_signature(imp)}\n')
  out.append('}\n')
  out.append('\n// Off target (native tests), a fake host defines these.\n')
  out.append('#[cfg(not(target_family = "wasm"))]\n')
  out.append('extern "C" {\n')
  for index, imp in enumerate(abi.imports):
    if index:
      out.append('\n')
    out.append(_comment_lines(imp.comment, '    ///'))
    out.append(f'    {_rust_signature(imp)}\n')
  out.append('}\n')
  return ''.join(out)


def generate_rust_lib(abis: Sequence[Abi], version: Version) -> str:
  out = [
      _RUST_LICENSE, '\n',
      _generated_by('cobalt/wasm/abi/*.h', version), '\n',
      '//! Raw bindings to the Cobalt Wasm ABI, for the Cobalt Wasm runtime\n',
      '//! framework only: apps use the framework.\n', '\n',
      '/// The ABI version these bindings were generated from.\n',
      f'pub const ABI_VERSION_MAJOR: u32 = {version.major};\n',
      f'pub const ABI_VERSION_MINOR: u32 = {version.minor};\n', '\n'
  ]
  for abi in sorted(abis, key=lambda a: a.stem):
    out.append(f'pub mod {abi.stem};\n')
  return ''.join(out)


def generate_manifest(abis: Sequence[Abi], version: Version) -> str:
  manifest = {
      'abi_version': {
          'major': version.major,
          'minor': version.minor
      },
      'imports': [{
          'module': imp.module,
          'name': imp.name,
          'params': imp.wasm_params,
          'results': imp.wasm_results,
      } for abi in abis for imp in abi.imports],
  }
  return json.dumps(manifest, indent=2) + '\n'


def load(common: str, headers: Sequence[str],
         source_root: str) -> Tuple[Version, List[Abi]]:
  """Reads and validates the ABI."""

  def display(path: str) -> str:
    return os.path.relpath(os.path.abspath(path),
                           os.path.abspath(source_root)).replace(os.sep, '/')

  with open(common, encoding='utf-8') as f:
    version = parse_version(f.read(), display(common))
  abis = []
  for header in headers:
    with open(header, encoding='utf-8') as f:
      abis.append(parse_abi(f.read(), display(header)))
  modules = [abi.module for abi in abis]
  duplicates = sorted({m for m in modules if modules.count(m) > 1})
  if duplicates:
    raise AbiError(f'duplicate modules: {", ".join(duplicates)}')
  return version, abis


def _write(path: str, content: str) -> None:
  os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
  # Leave an unchanged file alone, so that dependents don't rebuild.
  if os.path.exists(path):
    with open(path, encoding='utf-8') as f:
      if f.read() == content:
        return
  with open(path, 'w', encoding='utf-8', newline='\n') as f:
    f.write(content)


def main(argv: Sequence[str]) -> int:
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument('--common', required=True, help='abi/common.h')
  parser.add_argument('--source-root',
                      default='.',
                      help='Source root, for paths in generated comments')
  parser.add_argument('--host-header-out')
  parser.add_argument('--import-table-out')
  parser.add_argument('--bind-header',
                      help='The backend\'s bind header, for --import-table-out')
  parser.add_argument('--bind-namespace',
                      help='Its C++ namespace, for --import-table-out')
  parser.add_argument('--rust-out-dir')
  parser.add_argument('--manifest-out')
  parser.add_argument('headers', nargs='+', help='abi/<abi>.h files')
  args = parser.parse_args(argv)
  if args.import_table_out and not (args.bind_header and args.bind_namespace):
    parser.error('--import-table-out needs --bind-header and --bind-namespace')

  try:
    version, abis = load(args.common, args.headers, args.source_root)
  except AbiError as e:
    print(f'gen_wasm_abi.py: error: {e}', file=sys.stderr)
    return 1

  if args.host_header_out:
    _write(args.host_header_out, generate_host_header(abis, version))
  if args.import_table_out:
    _write(
        args.import_table_out,
        generate_import_table(abis, version, args.bind_header,
                              args.bind_namespace))
  if args.rust_out_dir:
    for abi in abis:
      _write(os.path.join(args.rust_out_dir, f'{abi.stem}.rs'),
             generate_rust_module(abi, version))
    _write(os.path.join(args.rust_out_dir, 'lib.rs'),
           generate_rust_lib(abis, version))
  if args.manifest_out:
    _write(args.manifest_out, generate_manifest(abis, version))
  return 0


if __name__ == '__main__':
  sys.exit(main(sys.argv[1:]))
