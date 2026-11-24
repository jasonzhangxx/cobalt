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
"""Direct unit tests for `widl.analyzer` and `widl.model`."""

import os
import struct
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True

_TESTS_DIR = os.path.dirname(os.path.abspath(__file__))
_TOOLS_DIR = os.path.dirname(os.path.dirname(_TESTS_DIR))
for _p in (_TOOLS_DIR, _TESTS_DIR):
  if _p not in sys.path:
    sys.path.insert(0, _p)

# Reason: sys.path must be configured before importing local test/widl modules.
# pylint: disable=wrong-import-position
import testing_util
from widl import analyzer
from widl import model as m
from widl.diagnostics import Reporter
# pylint: enable=wrong-import-position


class IncludeOrderAndFilesTest(unittest.TestCase):
  """G4.2 to G4.6: file loading, include postorder, symlinks, `--interfaces`."""

  def test_include_postorder_and_interface_order_g4_5(self):
    files = {
        'runtime.widl':
            testing_util.runtime_text(),
        'a.widl': ('#include "runtime.widl"\n'
                   'interface a1 { const uint32_t X = 1; }\n'
                   'interface a2 { const uint32_t Y = 2; }\n'),
        'b.widl': ('#include "runtime.widl"\n'
                   'interface b { const uint32_t X = 3; }\n'),
        'top.widl': ('#include "b.widl"\n'
                     '#include "a.widl"\n'
                     'interface top { const uint32_t Z = a1::X + b::X; }\n'),
    }
    # Even when `top.widl` is given first, its `#include` lines visit `b`
    # (which visits `runtime`) and then `a`, before `top` itself.
    mod, rep = testing_util.analyze_files(
        files, order=['top.widl', 'a.widl', 'b.widl', 'runtime.widl'])
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    self.assertEqual([os.path.basename(f.name) for f in mod.files],
                     ['runtime.widl', 'b.widl', 'a.widl', 'top.widl'])
    self.assertEqual([i.name for i in mod.interfaces],
                     ['runtime', 'b', 'a1', 'a2', 'top'])

  def test_duplicate_cli_paths_and_symlinks_r4_12(self):
    with tempfile.TemporaryDirectory() as tmp:
      real_rt = os.path.join(tmp, 'actual_runtime_target.widl')
      real_dm = os.path.join(tmp, 'actual_demo_target.widl')
      with open(real_rt, 'w', encoding='utf-8') as f:
        f.write(testing_util.runtime_text())
      with open(real_dm, 'w', encoding='utf-8') as f:
        f.write('#include "runtime.widl"\n'
                'interface demo { const uint32_t X = 1; }\n')
      link_rt = os.path.join(tmp, 'runtime.widl')
      link_dm = os.path.join(tmp, 'demo.widl')
      os.symlink(real_rt, link_rt)
      os.symlink(real_dm, link_dm)

      rep = Reporter()
      # Passing `link_dm` and `real_dm` together reads the real file once, and
      # R4.12 checks the given symlink basename (`demo.widl`), emitting no
      # warning.
      mod = analyzer.analyze([link_rt, link_dm, real_dm], tmp, rep)
      self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
      self.assertEqual(rep.diagnostics, [])
      self.assertEqual([i.name for i in mod.interfaces], ['runtime', 'demo'])

  def test_deep_include_chain_does_not_hit_recursion_error(self):
    files = {'runtime.widl': testing_util.runtime_text()}
    n = 1050
    order = ['runtime.widl']
    for i in range(n):
      fn = f'f{i}.widl'
      inc = f'#include "f{i + 1}.widl"\n' if i + 1 < n else ''
      files[fn] = f'{inc}interface f{i} {{}}\n'
      order.append(fn)
    mod, rep = testing_util.analyze_files(files, order=order)
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    self.assertEqual(len(mod.interfaces), n + 1)

  def test_expected_interfaces_check_g4_6(self):
    files = {
        'runtime.widl': testing_util.runtime_text(),
        'empty.widl': 'interface empty {}\n',
        'demo.widl': 'interface demo { const uint32_t X = 1; }\n',
    }
    # Empty interfaces have `is_declared == False`, so G4.6 ignores them.
    mod, rep = testing_util.analyze_files(
        files, expected_interfaces=['runtime', 'demo'])
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])

    mod_missing, rep_missing = testing_util.analyze_files(
        files, expected_interfaces=['runtime', 'demo', 'other'])
    self.assertIsNone(mod_missing)
    self.assertEqual([d.rule for d in rep_missing.diagnostics], ['G4.6'])

    mod_extra, rep_extra = testing_util.analyze_files(
        files, expected_interfaces=['runtime'])
    self.assertIsNone(mod_extra)
    self.assertEqual([d.rule for d in rep_extra.diagnostics], ['G4.6'])


class ConstantExpressionTests(unittest.TestCase):
  """R6.12 to R6.19: precedence, exact integers, shifts, float rounding."""

  def test_operator_precedence_and_associativity(self):
    idl = ('#include "runtime.widl"\n'
           'interface demo {\n'
           'const int32_t UNARY_MUL = -2 * 3;\n'
           'const int32_t MUL_RHS_UNARY = 2 * -3;\n'
           'const int32_t ADD_MUL = 2 + 3 * 4;\n'
           'const int32_t SUB_LEFT_ASSOC = 10 - 3 - 2;\n'
           'const int32_t SUB_ADD_LEFT = 10 - 3 + 2;\n'
           'const int32_t SHIFT_ADD = 1 << 2 + 1;\n'
           'const int32_t SHIFT_LEFT_ASSOC = 1 << 2 << 3;\n'
           'const int32_t OR_SHIFT = 1 | 1 << 3;\n'
           'const int32_t OR_LEFT_ASSOC = 1 | 2 | 4;\n'
           'const int32_t PARENS = (2 + 3) * -(1 + 3);\n'
           'const double FLOAT_PREC = 1.5 + 2.0 * 3.0 - 0.5;\n'
           '}\n')
    mod, rep = testing_util.analyze_idl(idl)
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    vals = {d.name: d.value for d in mod.interface('demo').of_kind('constant')}
    self.assertEqual(vals['UNARY_MUL'], -6)
    self.assertEqual(vals['MUL_RHS_UNARY'], -6)
    self.assertEqual(vals['ADD_MUL'], 14)
    self.assertEqual(vals['SUB_LEFT_ASSOC'], 5)
    self.assertEqual(vals['SUB_ADD_LEFT'], 9)
    self.assertEqual(vals['SHIFT_ADD'], 8)
    self.assertEqual(vals['SHIFT_LEFT_ASSOC'], 32)
    self.assertEqual(vals['OR_SHIFT'], 9)
    self.assertEqual(vals['OR_LEFT_ASSOC'], 7)
    self.assertEqual(vals['PARENS'], -20)
    self.assertEqual(vals['FLOAT_PREC'], 7.0)

  def test_exact_mathematical_integer_intermediate_values_and_shifts(self):
    idl = ('interface demo {\n'
           'const uint32_t SHIFT_ZERO = 7 << 0;\n'
           'const int64_t SHIFT_MAX_NEG = -1 << 63;\n'
           'const uint64_t SHIFT_63 = 1 << 63;\n'
           'const uint32_t EXACT_HUGE = '
           '(1 << 63) * 1000 - (1 << 63) * 1000 + 42;\n'
           '}\n')
    mod, rep = testing_util.analyze_idl(idl)
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    vals = {d.name: d.value for d in mod.interface('demo').of_kind('constant')}
    self.assertEqual(vals['SHIFT_ZERO'], 7)
    self.assertEqual(vals['SHIFT_MAX_NEG'], -(2**63))
    self.assertEqual(vals['SHIFT_63'], 2**63)
    self.assertEqual(vals['EXACT_HUGE'], 42)

  def test_integer_range_boundaries(self):
    idl = ('interface demo {\n'
           'const int32_t I32_MIN = -(1 << 31);\n'
           'const int32_t I32_MAX = (1 << 31) - 1;\n'
           'const uint32_t U32_MIN = 0;\n'
           'const uint32_t U32_MAX = (1 << 32) - 1;\n'
           'const int64_t I64_MIN = -(1 << 63);\n'
           'const int64_t I64_MAX = (1 << 63) - 1;\n'
           'const uint64_t U64_MIN = 0;\n'
           'const uint64_t U64_MAX = (1 << 63) | ((1 << 63) - 1);\n'
           '}\n')
    mod, rep = testing_util.analyze_idl(idl)
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    vals = {d.name: d.value for d in mod.interface('demo').of_kind('constant')}
    self.assertEqual(vals['I32_MIN'], -(2**31))
    self.assertEqual(vals['I32_MAX'], 2**31 - 1)
    self.assertEqual(vals['U32_MIN'], 0)
    self.assertEqual(vals['U32_MAX'], 2**32 - 1)
    self.assertEqual(vals['I64_MIN'], -(2**63))
    self.assertEqual(vals['I64_MAX'], 2**63 - 1)
    self.assertEqual(vals['U64_MIN'], 0)
    self.assertEqual(vals['U64_MAX'], 2**64 - 1)

    out_of_range = [
        ('int32_t', '-(1 << 31) - 1'),
        ('int32_t', '1 << 31'),
        ('uint32_t', '-1'),
        ('uint32_t', '1 << 32'),
        ('int64_t', '-(1 << 63) - 1'),
        ('int64_t', '1 << 63'),
        ('uint64_t', '-1'),
        ('uint64_t', '(1 << 63) * 2'),
    ]
    for type_name, expr in out_of_range:
      with self.subTest(type_name=type_name, expr=expr):
        bad = f'interface demo {{ const {type_name} BAD = {expr}; }}\n'
        mod2, rep2 = testing_util.analyze_idl(bad)
        self.assertIsNone(mod2)
        self.assertEqual([d.rule for d in rep2.diagnostics], ['R6.16'])

  def test_float_rounding_and_evaluation_order(self):
    idl = ('interface demo {\n'
           'const int64_t BIG_INT = 9007199254740993;\n'
           'const double CONV_FIRST = BIG_INT - 9007199254740992.0;\n'
           'const double ORDER_LOSS = '
           '10000000000000000.0 + 1.0 - 10000000000000000.0;\n'
           'const double ORDER_KEEP = '
           '10000000000000000.0 - 10000000000000000.0 + 1.0;\n'
           'const float TENTH_F32 = 0.1;\n'
           'const double TENTH_F64 = 0.1;\n'
           'const double FROM_F32 = TENTH_F32;\n'
           '}\n')
    mod, rep = testing_util.analyze_idl(idl)
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    vals = {d.name: d.value for d in mod.interface('demo').of_kind('constant')}
    expected_f32 = struct.unpack('<f', struct.pack('<f', 0.1))[0]
    self.assertEqual(vals['CONV_FIRST'], 0.0)
    self.assertEqual(vals['ORDER_LOSS'], 0.0)
    self.assertEqual(vals['ORDER_KEEP'], 1.0)
    self.assertEqual(vals['TENTH_F32'], expected_f32)
    self.assertNotEqual(vals['TENTH_F32'], vals['TENTH_F64'])
    self.assertEqual(vals['TENTH_F64'], 0.1)
    self.assertEqual(vals['FROM_F32'], expected_f32)

  def test_large_number_message_formatting_threshold_40_digits(self):
    exact_40 = '9' * 40
    over_40 = '9' * 45
    neg_40_digits = '-' + ('1' + '0' * 39)
    idl = ('interface demo {\n'
           f'const uint32_t A = {exact_40};\n'
           f'const uint32_t B = {over_40};\n'
           f'const int32_t C = {neg_40_digits};\n'
           '}\n')
    mod, rep = testing_util.analyze_idl(idl)
    self.assertIsNone(mod)
    msgs = [d.message for d in rep.diagnostics]
    self.assertEqual(len(msgs), 3)
    self.assertIn(exact_40, msgs[0])
    self.assertIn('a number of 45 digits', msgs[1])
    self.assertNotIn(over_40, msgs[1])
    self.assertIn('a number of 40 digits', msgs[2])

  def test_const_of_typedef_chains_cross_interface_and_uses_r6_13(self):
    other = ('#include "runtime.widl"\n'
             'interface other {\n'
             'typedef uint32_t handle;\n'
             'typedef handle player_handle;\n'
             'typedef int64_t ticks;\n'
             'typedef double seconds;\n'
             'typedef float ratio;\n'
             'typedef bool flag;\n'
             'enum kind { ONE = 1 };\n'
             'const handle OTHER_BASE = 2;\n'
             '}\n')
    demo = ('#include "other.widl"\n'
            'interface demo {\n'
            'typedef other::player_handle local_handle;\n'
            'typedef local_handle deep_handle;\n'
            'typedef other::seconds duration;\n'
            'typedef other::ratio scale;\n'
            'const other::handle CROSS_U32 = other::OTHER_BASE + 1;\n'
            'const deep_handle CHAIN_U32 = CROSS_U32 * 2;\n'
            'const other::ticks NEG_I64 = -1;\n'
            'const duration FLOAT_D = CHAIN_U32 + 0.5;\n'
            'const scale FLOAT_F = 0.1;\n'
            'const uint32_t FROM_TYPEDEF_CONST = CHAIN_U32 + 1;\n'
            'const double FLOAT_FROM_TYPEDEF = FLOAT_D + FLOAT_F;\n'
            'enum slot { SLOT_A = CROSS_U32, SLOT_B = CHAIN_U32 };\n'
            'typedef ARRAY(uint8_t, CROSS_U32) small_buf;\n'
            'struct box { ARRAY(uint32_t, CHAIN_U32) items; };\n'
            '}\n')
    mod, rep = testing_util.analyze_idl(demo, extra_files={'other.widl': other})
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])

    expected_f32 = struct.unpack('<f', struct.pack('<f', 0.1))[0]
    other_base = mod.interface('other').symbols['OTHER_BASE']
    self.assertEqual((other_base.type_name, other_base.value), ('uint32_t', 2))

    demo_iface = mod.interface('demo')
    consts = {
        d.name: (d.type_name, d.value) for d in demo_iface.of_kind('constant')
    }
    self.assertEqual(
        consts, {
            'CROSS_U32': ('uint32_t', 3),
            'CHAIN_U32': ('uint32_t', 6),
            'NEG_I64': ('int64_t', -1),
            'FLOAT_D': ('double', 6.5),
            'FLOAT_F': ('float', expected_f32),
            'FROM_TYPEDEF_CONST': ('uint32_t', 7),
            'FLOAT_FROM_TYPEDEF': ('double', 6.5 + expected_f32),
        })
    slot = demo_iface.symbols['slot']
    self.assertEqual([(e.name, e.value) for e in slot.enumerators],
                     [('SLOT_A', 3), ('SLOT_B', 6)])
    self.assertEqual(demo_iface.symbols['small_buf'].type.count, 3)
    self.assertEqual(demo_iface.symbols['box'].fields[0].type.count, 6)
    self.assertEqual(demo_iface.symbols['box'].size, 24)

    bad_cases = [
        ('const other::flag BAD = 1;', 'R6.13'),
        ('const other::kind BAD = 1;', 'R6.13'),
        ('const other::OTHER_BASE BAD = 1;', 'R6.13'),
        ('const uint8_t BAD = 1;', 'R6.13'),
        ('const other::handle BAD = -1;', 'R6.16'),
        ('const other::ratio BAD = 1' + '0' * 40 + '.0;', 'R6.17'),
    ]
    for line, expected_rule in bad_cases:
      with self.subTest(line=line):
        bad_demo = f'#include "other.widl"\ninterface demo {{ {line} }}\n'
        mod2, rep2 = testing_util.analyze_idl(
            bad_demo, extra_files={'other.widl': other})
        self.assertIsNone(mod2)
        self.assertEqual([d.rule for d in rep2.diagnostics], [expected_rule])


class LayoutAndSignatureTests(unittest.TestCase):
  """6.12, R6.34, R12.2, R13.5, R13.9, R13.11: layouts and Wasm signatures."""

  def test_struct_and_payload_header_layouts(self):
    idl = ('#include "runtime.widl"\n'
           'interface demo {\n'
           'struct pair_u32 { uint32_t clear_bytes; uint32_t cipher_bytes; };\n'
           'struct info_box { int64_t pos; double vol; uint32_t flags; };\n'
           'struct frame_packet {\n'
           '  int64_t pts;\n'
           '  bytes data;\n'
           '  ARRAY(uint8_t, 16) key_id;\n'
           '  ARRAY(pair_u32) pairs;\n'
           '};\n'
           'struct list_view { string title; ARRAY(string) items; };\n'
           'struct catalog_view {\n'
           '  string owner;\n'
           '  list_view featured;\n'
           '  ARRAY(list_view) others;\n'
           '};\n'
           'typedef void err_cb(uint32_t code, string message);\n'
           'typedef void stats_cb(\n'
           '    uint32_t a, uint32_t b, int64_t c,\n'
           '    double d, uint32_t e, bool f);\n'
           'MODULE_IMPORT void register_cbs(err_cb e, stats_cb s);\n'
           'MODULE_EXPORT void on_msg(\n'
           '    uint32_t level, string text, double stamp, pair_u32 span);\n'
           'MODULE_EXPORT void on_tags(ARRAY(string) tags);\n'
           '}\n')
    mod, rep = testing_util.analyze_idl(idl)
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])

    rt_size = mod.interface('runtime').symbols['size']
    self.assertEqual((rt_size.size, rt_size.align, rt_size.is_plain),
                     (8, 4, True))
    self.assertEqual([f.offset for f in rt_size.fields], [0, 4])

    demo = mod.interface('demo')
    pair_u32 = demo.symbols['pair_u32']
    self.assertEqual((pair_u32.size, pair_u32.align, pair_u32.is_plain),
                     (8, 4, True))
    self.assertEqual([f.offset for f in pair_u32.fields], [0, 4])

    info_box = demo.symbols['info_box']
    self.assertEqual((info_box.size, info_box.align, info_box.is_plain),
                     (24, 8, True))
    self.assertEqual([f.offset for f in info_box.fields], [0, 8, 16])

    pkt = demo.symbols['frame_packet']
    self.assertEqual((pkt.size, pkt.align, pkt.is_plain), (40, 8, False))
    self.assertEqual([f.offset for f in pkt.fields], [0, 8, 16, 32])

    lv = demo.symbols['list_view']
    self.assertEqual((lv.size, lv.align, lv.is_plain), (16, 4, False))
    self.assertEqual([f.offset for f in lv.fields], [0, 8])

    cv = demo.symbols['catalog_view']
    self.assertEqual((cv.size, cv.align, cv.is_plain), (32, 4, False))
    self.assertEqual([f.offset for f in cv.fields], [0, 8, 24])

    on_msg = demo.symbols['on_msg']
    self.assertTrue(on_msg.has_payload)
    self.assertEqual((on_msg.header_size, on_msg.header_align), (32, 8))
    self.assertEqual(on_msg.header_offsets, [0, 4, 16, 24])

    err_cb = demo.symbols['err_cb']
    self.assertTrue(err_cb.has_payload)
    self.assertEqual((err_cb.header_size, err_cb.header_align), (12, 4))
    self.assertEqual(err_cb.header_offsets, [0, 4])

    on_tags = demo.symbols['on_tags']
    self.assertTrue(on_tags.has_payload)
    self.assertEqual((on_tags.header_size, on_tags.header_align), (8, 4))
    self.assertEqual(on_tags.header_offsets, [0])

    stats_cb = demo.symbols['stats_cb']
    self.assertTrue(stats_cb.has_payload)
    self.assertEqual((stats_cb.header_size, stats_cb.header_align), (32, 8))
    self.assertEqual(stats_cb.header_offsets, [0, 4, 8, 16, 24, 28])

  def test_zoo_and_wide_layouts(self):
    zoo_mod, zoo_rep = testing_util.analyze_zoo()
    self.assertIsNotNone(zoo_mod, [d.format() for d in zoo_rep.diagnostics])
    cage = zoo_mod.interface('zoo').symbols['cage']
    self.assertTrue(cage.is_plain)
    self.assertEqual(cage.align, 8)
    herd = zoo_mod.interface('zoo').symbols['herd']
    self.assertFalse(herd.is_plain)
    self.assertEqual(herd.align, 8)

    wide_mod, wide_rep = testing_util.analyze_wide()
    self.assertIsNotNone(wide_mod, [d.format() for d in wide_rep.diagnostics])
    self.assertEqual(wide_rep.diagnostics, [])
    wide = wide_mod.interface('wide')
    self.assertEqual((wide.symbols['note'].size, wide.symbols['note'].align),
                     (12, 4))
    self.assertEqual(wide.symbols['plain'].align, 8)
    self.assertEqual(wide.symbols['plain'].size % 8, 0)
    self.assertEqual(wide.symbols['outer'].align, 8)
    self.assertEqual(wide.symbols['record'].align, 8)
    self.assertEqual(wide.symbols['outer_record'].align, 8)

  def test_bool_array_and_padding_layouts(self):
    idl = ('interface demo {\n'
           'struct single_bool { bool flag; };\n'
           'struct padded {\n'
           '  bool a;\n'
           '  int64_t b;\n'
           '  ARRAY(uint8_t, 3) c;\n'
           '  uint32_t d;\n'
           '  bool e;\n'
           '};\n'
           'MODULE_EXPORT void ex4(string name, ARRAY(int64_t) times);\n'
           '}\n')
    mod, rep = testing_util.analyze_idl(idl)
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    demo = mod.interface('demo')

    sb = demo.symbols['single_bool']
    self.assertEqual((sb.size, sb.align), (1, 1))
    self.assertEqual([f.offset for f in sb.fields], [0])

    padded = demo.symbols['padded']
    self.assertEqual([f.offset for f in padded.fields], [0, 8, 16, 20, 24])
    self.assertEqual((padded.size, padded.align), (32, 8))

    ex4 = demo.symbols['ex4']
    self.assertEqual((ex4.header_size, ex4.header_align), (16, 4))
    self.assertEqual(ex4.header_offsets, [0, 8])

  def test_import_wasm_signatures_r12_2(self):
    idl = ('#include "runtime.widl"\n'
           'interface demo {\n'
           'enum mode { FAST = 0 };\n'
           'typedef ARRAY(uint8_t, 16) key;\n'
           'struct plain { uint32_t a; };\n'
           'struct ind { string a; };\n'
           'typedef void cb();\n'
           'MODULE_IMPORT mode all_forms(\n'
           '    int32_t i32v, uint64_t u64v, float f32v, double f64v,\n'
           '    bool bv, mode ev,\n'
           '    string text, ARRAY(uint32_t) arr, key fixed_arr,\n'
           '    plain ps, ind is, cb on_cb,\n'
           '    int64_t* out_val, plain* out_ps, key* out_fixed,\n'
           '    bytes* out_bytes, ARRAY(plain)* out_buf);\n'
           '}\n')
    rt = testing_util.runtime_text('MODULE_EXPORT void run_v(uint32_t id);\n')
    mod, rep = testing_util.analyze_idl(idl, runtime_idl=rt)
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    fn = mod.interface('demo').symbols['all_forms']
    self.assertEqual(fn.wasm_results, ['i32'])
    self.assertEqual(fn.wasm_params, [
        ('i32', 'i32v'),
        ('i64', 'u64v'),
        ('f32', 'f32v'),
        ('f64', 'f64v'),
        ('i32', 'bv'),
        ('i32', 'ev'),
        ('i32', 'text'),
        ('i32', 'text_len'),
        ('i32', 'arr'),
        ('i32', 'arr_count'),
        ('i32', 'fixed_arr'),
        ('i32', 'ps'),
        ('i32', 'is'),
        ('i32', 'on_cb'),
        ('i32', 'out_val'),
        ('i32', 'out_ps'),
        ('i32', 'out_fixed'),
        ('i32', 'out_bytes'),
        ('i32', 'out_bytes_count'),
        ('i32', 'out_buf'),
        ('i32', 'out_buf_count'),
    ])

  def test_export_and_callback_payload_decisions_and_signatures(self):
    rt = testing_util.runtime_text(
        'MODULE_EXPORT void run_v(uint32_t id);\n'
        'MODULE_EXPORT void run_vjf(uint32_t id, uint64_t a0, float a1);\n'
        'MODULE_EXPORT uint64_t run_ji(uint32_t id, uint32_t a0);\n'
        'MODULE_EXPORT double run_dd(uint32_t id, double a0);\n',
        max_cb=2,
    )
    idl = (
        '#include "runtime.widl"\n'
        'interface demo {\n'
        'typedef void cb_empty();\n'
        'typedef void cb_at_limit(int64_t a, float b);\n'
        'typedef int64_t cb_over_limit(uint32_t a, uint32_t b, uint32_t c);\n'
        'typedef int64_t cb_string(string s);\n'
        'typedef double cb_double(double x);\n'
        'MODULE_EXPORT void exp_many_scalars(\n'
        '    uint32_t a, uint32_t b, uint32_t c,\n'
        '    int64_t d, float e, double f);\n'
        'MODULE_EXPORT bool exp_plain_struct(size s);\n'
        'MODULE_EXPORT void exp_fixed_array(ARRAY(uint8_t, 4) k);\n'
        '}\n')
    mod, rep = testing_util.analyze_idl(idl, runtime_idl=rt)
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    demo = mod.interface('demo')

    self.assertFalse(demo.symbols['cb_empty'].has_payload)
    self.assertEqual(demo.symbols['cb_empty'].signature, 'v')

    self.assertFalse(demo.symbols['cb_at_limit'].has_payload)
    self.assertEqual(demo.symbols['cb_at_limit'].signature, 'vjf')

    cb_over = demo.symbols['cb_over_limit']
    self.assertTrue(cb_over.has_payload)
    self.assertEqual(cb_over.signature, 'ji')
    self.assertEqual(cb_over.wasm_params, [('i32', 'payload_size')])

    self.assertTrue(demo.symbols['cb_string'].has_payload)
    self.assertEqual(demo.symbols['cb_string'].signature, 'ji')

    self.assertFalse(demo.symbols['cb_double'].has_payload)
    self.assertEqual(demo.symbols['cb_double'].signature, 'dd')

    exp_scalars = demo.symbols['exp_many_scalars']
    self.assertFalse(exp_scalars.has_payload)
    self.assertEqual(len(exp_scalars.wasm_params), 6)

    self.assertTrue(demo.symbols['exp_plain_struct'].has_payload)
    self.assertTrue(demo.symbols['exp_fixed_array'].has_payload)

  def test_usage_collection_received_passed_taken_and_checked_enums(self):
    other = ('#include "runtime.widl"\n'
             'interface other {\n'
             'enum unused_e { A = 0 };\n'
             'enum checked_by_res { B = 0 };\n'
             'enum checked_by_cb { C = 0 };\n'
             'struct s_in { string tag; };\n'
             'struct s_cb { string msg; };\n'
             'typedef void remote_cb(checked_by_cb e, s_cb payload);\n'
             '}\n')
    demo = ('#include "other.widl"\n'
            'interface demo {\n'
            'enum only_import_param { D = 0 };\n'
            'enum checked_by_exp { E = 0 };\n'
            'typedef void unused_cb(uint32_t a);\n'
            'MODULE_IMPORT other::checked_by_res call(\n'
            '    only_import_param p, other::s_in x, other::remote_cb cb);\n'
            'MODULE_EXPORT void notify(checked_by_exp e);\n'
            '}\n')
    mod, rep = testing_util.analyze_idl(demo, extra_files={'other.widl': other})
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    other_if = mod.interface('other')
    demo_if = mod.interface('demo')

    self.assertFalse(other_if.symbols['unused_e'].is_checked)
    self.assertTrue(other_if.symbols['checked_by_res'].is_checked)
    self.assertTrue(other_if.symbols['checked_by_cb'].is_checked)
    self.assertFalse(demo_if.symbols['only_import_param'].is_checked)
    self.assertTrue(demo_if.symbols['checked_by_exp'].is_checked)

    self.assertEqual([d.name for d in demo_if.received_structs], ['s_in'])
    self.assertEqual([d.name for d in demo_if.taken_callbacks], ['remote_cb'])
    # `s_cb` is passed to guest via `remote_cb`, which `demo::call` takes.
    self.assertEqual([d.name for d in demo_if.passed_structs], ['s_cb'])


class NameResolutionAndRulesTest(unittest.TestCase):
  """5.4, 5.5, G5.4, R5.18, R5.19: names, local collisions, give-up cascade."""

  def test_enum_scope_and_cross_interface_resolution(self):
    rt = ('interface runtime {\n'
          'const uint32_t ABI_VERSION_MAJOR = 1;\n'
          'const uint32_t ABI_VERSION_MINOR = 0;\n'
          'const uint32_t MAX_CALLBACK_PARAMS = 5;\n'
          'const uint32_t SHARED = 100;\n'
          'enum rt_kind { BASE = 7 };\n'
          'MODULE_IMPORT bool take(uint32_t dst, uint32_t size);\n'
          '}\n')
    other = ('#include "runtime.widl"\n'
             'interface other {\n'
             'const uint32_t VAL = 5;\n'
             'enum color { RED = 3 };\n'
             '}\n')
    demo = ('#include "other.widl"\n'
            'interface demo {\n'
            'const uint32_t ALPHA = 10;\n'
            'const uint32_t LATER = 50;\n'
            'enum test_enum {\n'
            '  USES_CONST_BEFORE_ENUMERATOR = LATER,\n'
            '  ALPHA = 2,\n'
            '  USES_EARLIER_ENUMERATOR = ALPHA + 1,\n'
            '  LATER = 99,\n'
            '  USES_RT = SHARED + rt_kind::BASE,\n'
            '  USES_OTHER = other::VAL + other::color::RED,\n'
            '};\n'
            '}\n')
    mod, rep = testing_util.analyze_idl(
        demo, runtime_idl=rt, extra_files={'other.widl': other})
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    en = mod.interface('demo').symbols['test_enum']
    by_name = {e.name: e.value for e in en.enumerators}
    self.assertEqual(by_name['USES_CONST_BEFORE_ENUMERATOR'], 50)
    self.assertEqual(by_name['ALPHA'], 2)
    self.assertEqual(by_name['USES_EARLIER_ENUMERATOR'], 3)
    self.assertEqual(by_name['LATER'], 99)
    self.assertEqual(by_name['USES_RT'], 107)
    self.assertEqual(by_name['USES_OTHER'], 8)

  def test_generated_names_5_5(self):
    self.assertEqual(m.camel('key_id'), 'KeyId')
    self.assertEqual(m.camel('KEY_ID'), 'KeyId')
    self.assertEqual(m.camel('h264_4k'), 'H2644k')
    self.assertEqual(m.camel('H264_4K'), 'H2644k')
    self.assertEqual(m.camel('player'), 'Player')

    idl = ('interface video_player {\n'
           'const uint32_t KEY_ID_SIZE = 16;\n'
           'enum stream_state { H264_4K = 1 };\n'
           'struct frame_info { uint32_t key_id; };\n'
           'MODULE_IMPORT void get_info();\n'
           'MODULE_EXPORT void on_ready();\n'
           '}\n')
    mod, rep = testing_util.analyze_files({
        'runtime.widl': testing_util.runtime_text(),
        'video_player.widl': idl,
    })
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    iface = mod.interface('video_player')
    self.assertEqual(
        m.const_name(iface.symbols['KEY_ID_SIZE']),
        'COBALT_VIDEO_PLAYER_KEY_ID_SIZE')
    enum_decl = iface.symbols['stream_state']
    self.assertEqual(m.type_name(enum_decl), 'CobaltVideoPlayerStreamState')
    self.assertEqual(
        m.enumerator_name(enum_decl, enum_decl.enumerators[0]),
        'COBALT_VIDEO_PLAYER_STREAM_STATE_H264_4K')
    self.assertEqual(m.variant_name(enum_decl.enumerators[0]), 'H2644k')
    self.assertEqual(
        m.type_name(iface.symbols['frame_info']), 'CobaltVideoPlayerFrameInfo')
    self.assertEqual(
        m.function_name(iface.symbols['get_info']),
        'cobalt_video_player_get_info')
    self.assertEqual(m.exports_trait_name(iface), 'CobaltVideoPlayerExports')

  def test_rust_module_name_collisions_r5_19(self):
    for bad_name, support in (
        ('type', ('wire',)),
        ('lib', ('wire',)),
        ('alloc', ('wire',)),
        ('custom_sup', ('custom_sup',)),
    ):
      with self.subTest(bad_name=bad_name):
        mod, rep = testing_util.analyze_files(
            {
                'runtime.widl': testing_util.runtime_text(),
                f'{bad_name}.widl': f'interface {bad_name} {{}}\n',
            },
            support_modules=support)
        self.assertIsNone(mod)
        self.assertEqual([d.rule for d in rep.diagnostics], ['R5.19'])

    mod2, rep2 = testing_util.analyze_files({
        'runtime.widl': testing_util.runtime_text(),
        'foo.widl': 'interface foo {}\n',
        'foo_raw.widl': 'interface foo_raw {}\n',
    })
    self.assertIsNone(mod2)
    self.assertEqual([d.rule for d in rep2.diagnostics], ['R5.19'])

  def test_r5_18_rejects_colliding_cpp_glue_locals(self):
    bad_idl = (
        '#include "runtime.widl"\n'
        'interface demo {\n'
        'struct bad_wire { ARRAY(string) wire; };\n'
        'typedef void bad_cb(ARRAY(string) id);\n'
        'MODULE_IMPORT void imp_scope(string import_scope);\n'
        'MODULE_IMPORT void imp_wire(ARRAY(string) p, uint32_t* p_wire);\n'
        'MODULE_EXPORT void exp_payload(ARRAY(string) payload);\n'
        'MODULE_IMPORT void imp_idx(ARRAY(string) i0);\n'
        '}\n')
    mod, rep = testing_util.analyze_idl(bad_idl)
    self.assertIsNone(mod)
    self.assertEqual([d.rule for d in rep.diagnostics], ['R5.18'] * 6)

  def test_give_up_and_no_cascade_on_dependent_declarations_g5_4(self):
    other = ('#include "runtime.widl"\n'
             'interface other {\n'
             'const uint32_t BAD_C = -1;\n'
             'enum bad_e { DUP = 0, DUP2 = 0 };\n'
             'struct bad_s { void x; };\n'
             '}\n')
    demo = ('#include "other.widl"\n'
            'interface demo {\n'
            'const uint32_t USES_BAD_C = other::BAD_C + 1;\n'
            'const uint32_t USES_BAD_E = other::bad_e::DUP;\n'
            'typedef ARRAY(uint32_t, USES_BAD_C) dep_arr;\n'
            'struct dep_s { other::bad_s inner; };\n'
            'typedef void dep_cb(dep_s s);\n'
            'MODULE_IMPORT void dep_imp(dep_arr a, dep_cb cb);\n'
            'MODULE_EXPORT void dep_exp(other::bad_e e);\n'
            'const uint32_t INDEPENDENT_OK = 7;\n'
            'const uint32_t INDEPENDENT_BAD = -5;\n'
            '}\n')
    mod, rep = testing_util.analyze_idl(demo, extra_files={'other.widl': other})
    self.assertIsNone(mod)
    # Only the 3 root errors in `other` and the 1 independent error in `demo`
    # are reported; all 7 dependent declarations in `demo` are silently given
    # up without cascade diagnostics.
    self.assertEqual([(d.rule, os.path.basename(d.pos.source.name), d.pos.line)
                      for d in rep.diagnostics], [
                          ('R6.16', 'other.widl', 3),
                          ('R6.8', 'other.widl', 4),
                          ('R6.31', 'other.widl', 5),
                          ('R6.16', 'demo.widl', 11),
                      ])

  def test_deep_indirect_struct_chain_dag_and_typedefs_do_not_recurse(self):
    lines = [
        '#include "runtime.widl"',
        'interface demo {',
        'struct s0 { string x; };',
        'struct d0 { string x; };',
        'typedef uint32_t t0;',
        'typedef ARRAY(uint8_t) v0;',
    ]
    for i in range(1, 1050):
      lines.append(f'struct s{i} {{ s{i - 1} a; }};')
      lines.append(f'typedef t{i - 1} t{i};')
      lines.append(f'typedef v{i - 1} v{i};')
    for i in range(1, 29):
      lines.append(f'struct d{i} {{ d{i - 1} a; d{i - 1} b; }};')
    lines.append('MODULE_IMPORT t1049 f(s1049 p, d28 q, v1049 r, v1049* out);')
    lines.append('MODULE_EXPORT void g(d28 q, v1049 r);')
    lines.append('}')
    mod, rep = testing_util.analyze_idl('\n'.join(lines) + '\n')
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    demo = mod.interface('demo')
    self.assertEqual(len(demo.received_structs), 1050 + 29)
    self.assertEqual(len(demo.passed_structs), 29)


class ModelCommentsAndEncodingTests(unittest.TestCase):
  """Comments carried to `model`, CRLF/tabs, EOF column, bare CR rejection."""

  def test_doc_and_trailing_comments_carried_to_model(self):
    idl = ('#include "runtime.widl"\n'
           '// Detached file comment.\n'
           '\n'
           '// Interface line 1.\n'
           '// Interface line 2.\n'
           'interface demo {\n'
           '\n'
           '// Detached before blank line.\n'
           '\n'
           '// Constant doc.\n'
           'const uint32_t LIMIT = 8; // max items\n'
           '// Enum doc.\n'
           'enum mode {\n'
           '  // Enumerator doc.\n'
           '  IDLE = 0, // at rest\n'
           '  BUSY = 1  // running\n'
           '};\n'
           '// Struct doc.\n'
           'struct packet {\n'
           '  // Field doc.\n'
           '  uint32_t seq; // sequence number\n'
           '};\n'
           '}\n')
    mod, rep = testing_util.analyze_idl(idl)
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    demo = mod.interface('demo')
    self.assertEqual(demo.doc, ['Interface line 1.', 'Interface line 2.'])
    self.assertEqual(demo.symbols['LIMIT'].doc, ['Constant doc.'])
    self.assertEqual(demo.symbols['LIMIT'].trailing, 'max items')
    mode = demo.symbols['mode']
    self.assertEqual(mode.doc, ['Enum doc.'])
    self.assertEqual(mode.enumerators[0].doc, ['Enumerator doc.'])
    self.assertEqual(mode.enumerators[0].trailing, 'at rest')
    self.assertEqual(mode.enumerators[1].trailing, 'running')
    pkt = demo.symbols['packet']
    self.assertEqual(pkt.doc, ['Struct doc.'])
    self.assertEqual(pkt.fields[0].doc, ['Field doc.'])
    self.assertEqual(pkt.fields[0].trailing, 'sequence number')

  def test_crlf_tabs_and_no_trailing_newline_valid_inputs(self):
    idl = ('#include "runtime.widl"\r\n'
           'interface\tdemo\t{\r\n'
           '\tconst\tuint32_t\tVAL\t=\t123;\t// trailing\r\n'
           '}')
    mod, rep = testing_util.analyze_idl(idl)
    self.assertIsNotNone(mod, [d.format() for d in rep.diagnostics])
    self.assertEqual(mod.interface('demo').symbols['VAL'].value, 123)

  def test_eof_column_without_trailing_newline_and_bare_cr_rejected(self):
    idl = 'interface demo { const uint32_t X = a::'
    mod, rep = testing_util.analyze_idl(idl)
    self.assertIsNone(mod)
    self.assertEqual(len(rep.diagnostics), 1)
    self.assertEqual(rep.diagnostics[0].pos.col, len(idl) + 1)

    cr_idl = ('#include "runtime.widl"\n'
              '// harmless\rinjected_code();\n'
              'interface demo { const uint32_t X = 1; }\n')
    mod_cr, rep_cr = testing_util.analyze_idl(cr_idl)
    self.assertIsNone(mod_cr)
    self.assertEqual([d.rule for d in rep_cr.diagnostics], ['R4.1'])


if __name__ == '__main__':
  unittest.main()
