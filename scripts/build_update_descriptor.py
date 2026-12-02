"""Embed authenticated-by-image metadata; creates no key, signature or release."""
from pathlib import Path
from collections.abc import Mapping, Sequence
import importlib.util
import json
import os
import sys

Import('env')
root = Path(env['PROJECT_DIR'])
spec = importlib.util.spec_from_file_location('booksync_descriptor', root/'scripts/booksync_update_descriptor.py')
codec = importlib.util.module_from_spec(spec)
spec.loader.exec_module(codec)
sys.path.insert(0, str(root/'tools/version'))
from identity import identity
manifest = os.environ.get('BOOKSYNC_VERSION_FILE')
product, _ = identity(Path(manifest) if manifest else None, os.environ.get('BOOKSYNC_RELEASE_TAG', ''),
                      os.environ.get('BOOKSYNC_TEST_RUN', '1'))
profile = str(env['PIOENV'])
board = (1 if profile.startswith('x4-pro') else 2 if profile.startswith('x4-classic') else
         3 if profile in ('default', 'debug', 'simulator', 'simulator-X3') else 0)
# Version/provenance labels do not assert compatibility. The separately signed
# return hash is an explicit current-data compatibility attestation by release
# authority. No environment value can change the immutable verification root.
labels = {'BOOKSYNC_VERSION', 'BOOKSYNC_SOURCE_COMMIT', 'BOOKSYNC_RELEASE_TAG',
          'CROSSINK_VERSION', 'CROSSINK_SOURCE_COMMIT', 'CROSSINK_GIT_COMMIT'}
def stable(value):
    if callable(value):
        return {'generator': getattr(value, '__qualname__', type(value).__qualname__)}
    if isinstance(value, Mapping):
        return {str(k): stable(v) for k, v in sorted(value.items())}
    if isinstance(value, Sequence) and not isinstance(value, str):
        return [stable(x) for x in value if not (isinstance(x, (list, tuple)) and x and x[0] in labels)]
    if isinstance(value, (str, int, bool)):
        return str(value).replace(str(root), '$PROJECT')
    raise ValueError('unsupported build flag representation')
try:
    flags = json.dumps({name: stable(env.get(name, [])) for name in ('CPPDEFINES','CCFLAGS','CXXFLAGS')},
                       sort_keys=True, separators=(',', ':')).encode()
except ValueError:
    flags = None  # Unknown effective flags cannot authorize a return.
previous = os.environ.get('BOOKSYNC_UPDATE_RETURN_SHA256', '')
if previous and (len(previous) != 64 or any(c not in '0123456789abcdefABCDEF' for c in previous)):
    raise ValueError('invalid previous-artifact compatibility attestation')
record = (codec.encode(board, codec.hashlib.sha256(codec.partition_bytes(root/'partitions.csv')).digest(),
                       codec.code_identity(root, flags) if flags is not None else bytes(32), product, bytes.fromhex(previous) if previous else bytes(32))
          if board else bytes(168))
generated = Path(env.subst('$BUILD_DIR'))/'update-descriptor'
generated.mkdir(parents=True, exist_ok=True)
header = generated/'UpdateDescriptorBytes.h'
text = '#define BOOKSYNC_UPDATE_DESCRIPTOR_BYTES '+','.join('0x%02x' % x for x in record)+'\n'
if not header.exists() or header.read_text() != text:
    header.write_text(text)
def attach(node_env, node):
    build = node_env.Clone()
    build.Append(CPPPATH=[str(generated)], CPPDEFINES=['BOOKSYNC_UPDATE_DESCRIPTOR_BUILD'])
    return build.Object(node)
env.AddBuildMiddleware(attach, '*src/booksync/system/UpdateEmbedded.cpp')
if 'simulator' not in profile:
    env.Append(LINKFLAGS=['-Wl,--require-defined=booksync_update_descriptor'])
