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
"""Tests for gen_wasm_abi.py.

Run: python3 cobalt/wasm/tools/gen_wasm_abi_test.py
"""

import contextlib
import io
import json
import os
import sys
import tempfile
import textwrap
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_wasm_abi  # pylint: disable=wrong-import-position

_FOO = textwrap.dedent("""\
    // License.

    #include "cobalt/wasm/abi/common.h"

    #ifdef __cplusplus
    extern "C" {
    #endif

    // Does nothing.
    void cobalt_foo_foo(void);

    // Adds.
    // Wraps.
    int32_t cobalt_foo_boo(int32_t a,
                           int32_t b);

    uint64_t cobalt_foo_big(int64_t x, uint32_t y, float f, double d);

    #ifdef __cplusplus
    }  // extern "C"
    #endif
    """)


class ParseTest(unittest.TestCase):

  def test_parses_imports(self):
    abi = gen_wasm_abi.parse_abi(_FOO, 'cobalt/wasm/abi/foo.h')
    self.assertEqual(abi.module, 'cobalt_foo')
    self.assertEqual(abi.stem, 'foo')
    self.assertEqual([i.name for i in abi.imports], ['foo', 'boo', 'big'])
    foo, boo, big = abi.imports
    self.assertEqual(foo.comment, ['Does nothing.'])
    self.assertEqual(foo.params, [])
    self.assertEqual(foo.wasm_signature, '[] -> []')
    self.assertEqual(boo.comment, ['Adds.', 'Wraps.'])
    self.assertEqual(boo.wasm_signature, '[i32 i32] -> [i32]')
    self.assertEqual(big.comment, [])
    self.assertEqual(big.wasm_signature, '[i64 i32 f32 f64] -> [i64]')

  def test_parses_version(self):
    version = gen_wasm_abi.parse_version(
        '#define COBALT_WASM_ABI_VERSION_MAJOR 3\n'
        '#define COBALT_WASM_ABI_VERSION_MINOR 14\n', 'common.h')
    self.assertEqual((version.major, version.minor), (3, 14))

  def test_rejects_missing_version(self):
    with self.assertRaisesRegex(gen_wasm_abi.AbiError, 'MAJOR'):
      gen_wasm_abi.parse_version('#define COBALT_WASM_ABI_VERSION_MINOR 1',
                                 'common.h')

  def assert_rejected(self, declaration, message, header='foo.h'):
    with self.assertRaisesRegex(gen_wasm_abi.AbiError, message):
      gen_wasm_abi.parse_abi(f'{declaration}\n', header)

  def test_rejects_wrong_c_name(self):
    self.assert_rejected('int32_t boo(int32_t a);', 'must be named')
    self.assert_rejected('int32_t cobalt_foo_(int32_t a);', 'bad import name')
    self.assert_rejected('int32_t cobalt_foo_Boo(int32_t a);',
                         'bad import name')

  def test_rejects_unknown_types(self):
    self.assert_rejected('bool cobalt_foo_boo(int32_t a);', 'result type')
    self.assertRaises(gen_wasm_abi.AbiError, gen_wasm_abi.parse_abi,
                      'int32_t cobalt_foo_boo(char* a);\n', 'foo.h')
    self.assert_rejected('int32_t cobalt_foo_boo(void a);', 'parameter type')

  def test_rejects_empty_parameter_list(self):
    self.assert_rejected('int32_t cobalt_foo_boo();', r'\(void\)')

  def test_rejects_env_parameter(self):
    self.assert_rejected('int32_t cobalt_foo_boo(int32_t env);',
                         'bad parameter name')

  def test_rejects_module_not_matching_header(self):
    self.assert_rejected('int32_t cobalt_foo_boo(int32_t a);',
                         'must be named cobalt_bar_<name>',
                         header='bar.h')

  def test_rejects_duplicates(self):
    with self.assertRaisesRegex(gen_wasm_abi.AbiError, 'duplicate import'):
      gen_wasm_abi.parse_abi(
          'void cobalt_foo_boo(void);\n'
          'void cobalt_foo_boo(void);\n', 'foo.h')
    self.assert_rejected('int32_t cobalt_foo_boo(int32_t a, int32_t a);',
                         'duplicate parameter')

  def test_rejects_anything_but_declarations(self):
    self.assert_rejected('static const int kValue = 1;', 'expected a declaration')
    self.assert_rejected('struct Foo { int a; };', 'expected a declaration')

  def test_comment_separated_by_blank_line_isnt_a_doc(self):
    abi = gen_wasm_abi.parse_abi(
        '// License.\n\n// Doc.\nvoid cobalt_foo_foo(void);\n', 'foo.h')
    self.assertEqual(abi.imports[0].comment, ['Doc.'])

  def test_rejects_header_without_imports(self):
    with self.assertRaisesRegex(gen_wasm_abi.AbiError, 'no imports'):
      gen_wasm_abi.parse_abi('// Nothing.\n', 'foo.h')


class GenerateTest(unittest.TestCase):

  def setUp(self):
    super().setUp()
    self.abi = gen_wasm_abi.parse_abi(_FOO, 'cobalt/wasm/abi/foo.h')
    self.version = gen_wasm_abi.Version(1, 2)

  def test_host_header_declares_env_first(self):
    header = gen_wasm_abi.generate_host_header([self.abi], self.version)
    self.assertIn('void cobalt_foo_foo(WasmEnv& env);', header)
    self.assertIn(
        'int32_t cobalt_foo_boo(WasmEnv& env, int32_t a, int32_t b);',
        header)
    self.assertIn('// cobalt_foo.boo: [i32 i32] -> [i32].\n// Adds.\n// Wraps.',
                  header)
    self.assertIn('namespace host {', header)
    self.assertIn('Cobalt Wasm ABI 1.2', header)

  def test_import_table_binds_every_import_with_the_backend(self):
    table = gen_wasm_abi.generate_import_table([self.abi], self.version,
                                               'path/to/bind.h', 'some::ns')
    for name in ('foo', 'boo', 'big'):
      self.assertIn(
          f'COBALT_WASM_BIND("cobalt_foo", "{name}",\n'
          f'                       ::cobalt::wasm::host::cobalt_foo_{name})',
          table)
    self.assertIn('#include "path/to/bind.h"', table)
    self.assertIn('#include "cobalt/wasm/host_imports.h"', table)
    self.assertIn('namespace some::ns {', table)
    self.assertIn('base::span<const WasmImport> GetCobaltWasmImports() {',
                  table)
    self.assertIn('static const WasmImport kImports[] = {', table)
    # The table knows nothing about any backend beyond its bind header.
    self.assertNotIn('v8', table)

  def test_main_requires_the_backend_for_an_import_table(self):
    abi_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                           os.pardir, 'abi')
    with tempfile.TemporaryDirectory() as out:
      with self.assertRaises(SystemExit):
        with contextlib.redirect_stderr(io.StringIO()):
          gen_wasm_abi.main([
              '--common',
              os.path.join(abi_dir, 'common.h'), '--import-table-out',
              os.path.join(out, 'table.cc'),
              os.path.join(abi_dir, 'foo.h')
          ])

  def test_rust_module(self):
    rust = gen_wasm_abi.generate_rust_module(self.abi, self.version)
    self.assertIn('#[link(wasm_import_module = "cobalt_foo")]', rust)
    self.assertIn(
        '    /// Adds.\n    /// Wraps.\n    #[link_name = "boo"]\n'
        '    pub fn cobalt_foo_boo(a: i32, b: i32) -> i32;', rust)
    self.assertIn('pub fn cobalt_foo_foo();', rust)
    self.assertIn(
        'pub fn cobalt_foo_big(x: i64, y: u32, f: f32, d: f64) -> u64;', rust)
    self.assertIn('#[cfg(not(target_family = "wasm"))]', rust)

  def test_rust_lib(self):
    lib = gen_wasm_abi.generate_rust_lib([self.abi], self.version)
    self.assertIn('pub const ABI_VERSION_MAJOR: u32 = 1;', lib)
    self.assertIn('pub const ABI_VERSION_MINOR: u32 = 2;', lib)
    self.assertIn('pub mod foo;', lib)

  def test_manifest(self):
    manifest = json.loads(
        gen_wasm_abi.generate_manifest([self.abi], self.version))
    self.assertEqual(manifest['abi_version'], {'major': 1, 'minor': 2})
    self.assertEqual(manifest['imports'][1], {
        'module': 'cobalt_foo',
        'name': 'boo',
        'params': ['i32', 'i32'],
        'results': ['i32']
    })


class RepositoryAbiTest(unittest.TestCase):
  """The checked-in ABI headers follow the grammar."""

  def test_checked_in_headers(self):
    abi_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                           os.pardir, 'abi')
    headers = sorted(
        os.path.join(abi_dir, f)
        for f in os.listdir(abi_dir)
        if f.endswith('.h') and f != 'common.h')
    version, abis = gen_wasm_abi.load(os.path.join(abi_dir, 'common.h'),
                                      headers, abi_dir)
    self.assertGreaterEqual(version.major, 1)
    self.assertIn('cobalt_foo', [abi.module for abi in abis])

  def test_gni_lists_every_header(self):
    # GN can't glob, so abi.gni lists the headers; copy_abi_to_google3.sh
    # globs them. Both must see the same ABI.
    abi_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                           os.pardir, 'abi')
    with open(os.path.join(abi_dir, 'abi.gni'), encoding='utf-8') as f:
      gni = f.read()
    listed = sorted(
        line.strip().strip('",').rsplit('/', 1)[-1]
        for line in gni.splitlines()
        if line.strip().startswith('"//cobalt/wasm/abi/'))
    on_disk = sorted(
        f for f in os.listdir(abi_dir) if f.endswith('.h') and f != 'common.h')
    self.assertEqual(listed, on_disk)

  def test_main_writes_outputs(self):
    abi_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                           os.pardir, 'abi')
    with tempfile.TemporaryDirectory() as out:
      result = gen_wasm_abi.main([
          '--common',
          os.path.join(abi_dir, 'common.h'), '--host-header-out',
          os.path.join(out, 'host_imports.h'), '--import-table-out',
          os.path.join(out, 'import_table.cc'), '--bind-header',
          'path/to/bind.h', '--bind-namespace', 'blink', '--rust-out-dir',
          os.path.join(out, 'rust'), '--manifest-out',
          os.path.join(out, 'expected_imports.json'),
          os.path.join(abi_dir, 'foo.h'),
          os.path.join(abi_dir, 'dogfood.h')
      ])
      self.assertEqual(result, 0)
      for path in ('host_imports.h', 'import_table.cc', 'rust/foo.rs',
                   'rust/dogfood.rs', 'rust/lib.rs', 'expected_imports.json'):
        self.assertTrue(os.path.exists(os.path.join(out, path)), path)


if __name__ == '__main__':
  unittest.main()
