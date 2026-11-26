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
"""Copies the guest side of the Cobalt Wasm IDL to google3.

  cobalt/wasm/tools/upload_guest_idl.py \\
      /google/src/cloud/$USER/<client>/google3/third_party/cobalt/wasm

The argument is the directory third_party/cobalt/wasm of a google3 client. It
has to exist: the change that adds the directory to google3 makes it. The
script writes there:

  idl/        the IDL files of cobalt/wasm/idl/, to read: google3 builds
              nothing from them
  guest/      the Rust support files of cobalt/wasm/guest/
  guest/gen/  the generated Rust guest binding, with a lib.rs that names the
              support files one directory up, binding_description.json, and
              exports.bzl (COBALT_WASM_EXPORTS)

idl/ and guest/gen/ have copied files only, and each is replaced as a whole.
In guest/ the script replaces the `*.rs` files and leaves the others, such as
BUILD. It changes nothing else of the destination.

The script runs the IDL generator (widl/widl_gen.py) twice, as regen.py runs
it. The first run checks the tree: what it writes has to be the same as the
generated files that are checked in, so that the guest binding in google3 fits
the host binding of this tree. If a file differs, the script stops, and
regen.py has to run first. The second run writes the files for google3, and
exports.bzl from binding_description.json. The generator's files differ from
those of the tree in lib.rs only, which names the support files in another
directory.

At the end the script says which commit the files are from. The METADATA file
of the destination names that commit: update it by hand.

Exit status: 0 if the files are written, 1 if there is no IDL file, an IDL
file breaks a rule or the generated files of the tree are out of date, 2 if
the destination is not a directory third_party/cobalt/wasm, the generator
can't run or a file can't be read or written.
"""

import argparse
import filecmp
import glob
import json
import os
import shutil
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True

_TOOLS_DIR = os.path.dirname(os.path.realpath(__file__))
# The root of the source tree: this file is
# cobalt/wasm/tools/upload_guest_idl.py.
_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(_TOOLS_DIR)))
if _TOOLS_DIR not in sys.path:
  sys.path.insert(0, _TOOLS_DIR)

# Reason: sys.path must be configured before importing the sibling modules.
# pylint: disable=wrong-import-position
import regen
from widl import emit_common
# pylint: enable=wrong-import-position

_NAME = 'upload_guest_idl'
_WIDL_GEN = os.path.join(_TOOLS_DIR, 'widl', 'widl_gen.py')

# The Rust support files, as a path from the root of the source tree.
SUPPORT_DIR = 'cobalt/wasm/guest'

# The directory of google3 that the files go to, and the paths in it.
GOOGLE3_DIR = 'third_party/cobalt/wasm'
IDL_OUT_DIR = 'idl'
SUPPORT_OUT_DIR = 'guest'
GEN_OUT_DIR = 'guest/gen'

_DESCRIPTION = 'binding_description.json'
_EXPORTS_BZL = 'exports.bzl'


def _error(message):
  print(f'{_NAME}: error: {message}', file=sys.stderr)


def _warning(message):
  print(f'{_NAME}: warning: {message}', file=sys.stderr)


def _rust_files(directory):
  return sorted(
      name for name in os.listdir(directory)
      if name.endswith('.rs') and os.path.isfile(os.path.join(directory, name)))


def _generate(root, idl_files, rustfmt, out_dir, rust_support_dir):
  """Writes the Rust guest binding and the binding description to `out_dir`,
    as regen.py runs the IDL generator, without the C++ host binding.
    `rust_support_dir` is the path of the support files from `out_dir`.
    Returns the exit status of the generator: 1 if an IDL file breaks a rule,
    2 if it can't run."""
  return subprocess.run(
      [
          sys.executable,
          '-B',
          _WIDL_GEN,
          '--include-root=.',
          # The binding description names this directory.
          '--gen-include-dir=' + regen.HOST_GEN_DIR,
          '--description-out=' + os.path.join(out_dir, _DESCRIPTION),
          '--guest-out-dir=' + out_dir,
          '--rust-support-dir=' + rust_support_dir,
          '--rustfmt=' + rustfmt,
          '--rustfmt-config=.rustfmt.toml',
      ] + idl_files,
      cwd=root,
      check=False).returncode


def _stale_files(root, fresh_dir):
  """The generated files of the tree at `root` that are out of date.
    `fresh_dir` has what the generator has just written from the IDL files of
    the tree, with the options of the tree. Returns their names."""
  guest_gen_dir = os.path.join(root, regen.GUEST_GEN_DIR)
  fresh = set(os.listdir(fresh_dir))
  stale = set()
  for name in fresh:
    directory = regen.HOST_GEN_DIR if name == _DESCRIPTION else (
        regen.GUEST_GEN_DIR)
    checked_in = os.path.join(root, directory, name)
    if not (os.path.isfile(checked_in) and filecmp.cmp(
        os.path.join(fresh_dir, name), checked_in, shallow=False)):
      stale.add(name)
  # A file that is no longer generated.
  if os.path.isdir(guest_gen_dir):
    stale.update(set(os.listdir(guest_gen_dir)) - (fresh - {_DESCRIPTION}))
  return sorted(stale)


def _write_exports_bzl(gen_dir):
  """Writes `exports.bzl` in `gen_dir` from `binding_description.json`:
    `COBALT_WASM_EXPORTS`, the Wasm exports of a guest module (R14.4)."""
  with open(os.path.join(gen_dir, _DESCRIPTION), encoding='utf-8') as f:
    data = json.load(f)
  exports = [
      export['name']
      for interface in data['interfaces']
      for export in interface['exports']
  ]
  lines = emit_common.license_lines('#')
  lines += [
      '"""Generated by cobalt/wasm/tools/upload_guest_idl.py. Do not edit.',
      '',
      'The Wasm exports of a guest module of the Cobalt Wasm IDL (R14.4).',
      '"""',
      '',
      'visibility("private")',
      '',
  ]
  if not exports:
    lines.append('COBALT_WASM_EXPORTS = []')
  else:
    lines.append('COBALT_WASM_EXPORTS = [')
    lines += [f'    {json.dumps(name)},' for name in exports]
    lines.append(']')
  with open(
      os.path.join(gen_dir, _EXPORTS_BZL), 'w', encoding='utf-8',
      newline='\n') as f:
    f.write('\n'.join(lines) + '\n')


def _replace_directory(target, source, names):
  """Makes `target` a directory with nothing but the files `names` of
    `source`."""
  if os.path.islink(target) or os.path.isfile(target):
    os.remove(target)
  elif os.path.isdir(target):
    shutil.rmtree(target)
  os.makedirs(target)
  for name in names:
    shutil.copyfile(os.path.join(source, name), os.path.join(target, name))


def _install(root, idl_files, gen_dir, destination):
  """Puts the files in place in `destination`: `idl_files` and the support
    files of the tree at `root`, and the generated files of `gen_dir`."""
  # The Rust files of guest/ are the support files: one that the tree no
  # longer has goes away. The other files of guest/ are written in google3.
  source = os.path.join(root, SUPPORT_DIR)
  target = os.path.join(destination, SUPPORT_OUT_DIR)
  os.makedirs(target, exist_ok=True)
  names = _rust_files(source)
  for name in names:
    shutil.copyfile(os.path.join(source, name), os.path.join(target, name))
  for name in _rust_files(target):
    if name not in names:
      os.remove(os.path.join(target, name))
  _replace_directory(
      os.path.join(destination, IDL_OUT_DIR), os.path.join(root, regen.IDL_DIR),
      [os.path.basename(path) for path in idl_files])
  _replace_directory(
      os.path.join(destination, GEN_OUT_DIR), gen_dir,
      sorted(os.listdir(gen_dir)))


def _git(root, *args):
  """The output of a git command in the tree at `root`, or None if it
    fails."""
  try:
    result = subprocess.run(
        ['git', '-C', root] + list(args),
        capture_output=True,
        text=True,
        check=False)
  except OSError:
    return None
  return result.stdout.strip() if result.returncode == 0 else None


def _print_commit(root):
  """Says which commit the copied files are from, and warns if the files are
    not exactly those of a commit that others can get."""
  commit = _git(root, 'rev-parse', 'HEAD')
  if not commit:
    _warning("can't tell the commit of the source tree")
    return
  print(f'{_NAME}: the files are from commit {commit}')
  if _git(root, 'status', '--porcelain', '--', regen.IDL_DIR, SUPPORT_DIR,
          regen.GUEST_GEN_DIR, regen.HOST_GEN_DIR + '/' + _DESCRIPTION,
          'cobalt/wasm/tools/upload_guest_idl.py'):
    _warning('the copied files have changes that are not committed: they are '
             'not those of that commit')
  if not _git(root, 'branch', '--remotes', '--contains', commit):
    _warning('no remote branch has that commit')


def copy_guest(root, destination, rustfmt):
  """Copies the guest side of the source tree at `root` to `destination`, the
    directory third_party/cobalt/wasm of a google3 client. `rustfmt` is a path
    from `root`. Returns the exit status."""
  google3_dir = os.path.realpath(destination).replace(os.sep, '/')
  if not (os.path.isdir(destination) and
          google3_dir.endswith('/' + GOOGLE3_DIR)):
    _error(f"'{destination}' is not a directory {GOOGLE3_DIR} of a google3 "
           'client')
    return 2
  idl_files = sorted(
      os.path.relpath(path, root).replace(os.sep, '/')
      for path in glob.glob(os.path.join(root, regen.IDL_DIR, '*.widl'))
      if os.path.isfile(path))
  if not idl_files:
    _error(f'no IDL files in {regen.IDL_DIR}')
    return 1
  if not os.path.exists(os.path.join(root, rustfmt)):
    _error(f"'{rustfmt}' does not exist")
    return 2

  with tempfile.TemporaryDirectory() as staging:
    # The first run is for the check, with the support files where the tree
    # has them. The second run is for google3, where they are one directory
    # up from the generated files.
    fresh_dir = os.path.join(staging, 'tree')
    status = _generate(
        root, idl_files, rustfmt, fresh_dir,
        os.path.relpath(SUPPORT_DIR, regen.GUEST_GEN_DIR).replace(os.sep, '/'))
    if status != 0:
      return status
    try:
      stale = _stale_files(root, fresh_dir)
      if stale:
        _error('the generated files of the tree are out of date '
               f"({', '.join(stale)}): run cobalt/wasm/tools/regen.py first")
        return 1
      gen_dir = os.path.join(staging, 'google3')
      status = _generate(
          root, idl_files, rustfmt, gen_dir,
          os.path.relpath(SUPPORT_OUT_DIR, GEN_OUT_DIR).replace(os.sep, '/'))
      if status != 0:
        return status
      _write_exports_bzl(gen_dir)
      _install(root, idl_files, gen_dir, destination)
    except OSError as e:
      _error(f"can't copy the files: {e}")
      return 2
  for directory, count in (
      (IDL_OUT_DIR, len(idl_files)),
      (SUPPORT_OUT_DIR,
       len(_rust_files(os.path.join(destination, SUPPORT_OUT_DIR)))),
      (GEN_OUT_DIR, len(os.listdir(os.path.join(destination, GEN_OUT_DIR)))),
  ):
    print(f'{_NAME}: {GOOGLE3_DIR}/{directory}: {count} files')
  _print_commit(root)
  return 0


def main(argv):
  parser = argparse.ArgumentParser(
      description='Copies the guest side of the Cobalt Wasm IDL to google3: '
      'the IDL files, the Rust support files and the generated Rust guest '
      'binding.')
  parser.add_argument(
      'destination',
      metavar='DIR',
      help=f'the directory {GOOGLE3_DIR} of a google3 client, which exists')
  args = parser.parse_args(argv)
  return copy_guest(_ROOT, args.destination, regen.tree_formatters()[1])


if __name__ == '__main__':
  sys.exit(main(sys.argv[1:]))
