"""Exercise the pinned FAT implementation and independently count sector reads."""
import configparser
import importlib.util
import os
import re
import subprocess
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent
root = here.parents[2]
config = configparser.ConfigParser(interpolation=None)
config.read(root / 'platformio.ini')
match = re.search(r'^\s*-DMAINTAIN_FREE_CLUSTER_COUNT=(\d+)\s*$', config['base']['build_flags'], re.MULTILINE)
maintain = int(match[1]) if match else 0
for target in ('default', 'x4-pro'):
    assert '${base.build_flags}' in config['env:' + target]['build_flags'], 'shared SdFat ABI flag lost'
sources = sorted((root / '.pio/libdeps').glob('*/SdFat/src'))
assert sources, 'install pinned PlatformIO dependencies first'
spec = importlib.util.spec_from_file_location('host_sdfat_patches', root / 'scripts/patch_sdfat.py')
patches = importlib.util.module_from_spec(spec)
spec.loader.exec_module(patches)
patches.apply_patches(root, sources[0].parent)
with tempfile.TemporaryDirectory(prefix='booksync-fat-count-') as directory:
    binary = Path(directory) / 'free-count'
    command = [os.environ.get('CXX', 'c++'), '-std=c++17', '-O2',
               '-DENABLE_ARDUINO_FEATURES=0', '-DENABLE_ARDUINO_SERIAL=0', '-DENABLE_ARDUINO_STRING=0',
               '-DUSE_BLOCK_DEVICE_INTERFACE=1', '-DSPI_DRIVER_SELECT=3', '-DUSE_SEPARATE_FAT_CACHE=1',
               '-DUSE_UTF8_LONG_NAMES=1', '-DMAINTAIN_FREE_CLUSTER_COUNT=' + str(maintain),
               '-include', str(here / 'sdfat_stubs/Host.h'), '-I' + str(sources[0]),
               str(here / 'fat_free_count_test.cpp')]
    command += [str(p) for folder in ('FatLib', 'common') for p in sorted((sources[0] / folder).glob('*.cpp'))]
    subprocess.run([*command, '-o', str(binary)], check=True, capture_output=True)
    result = subprocess.run([str(binary)], check=True, capture_output=True, text=True)
    print(result.stdout, end='')
    rows = re.findall(r'type=(\d+) maintained=(\d+) queries=1500 querySectorReads=(\d+) CPU=([\d.]+)s', result.stdout)
    assert {int(row[0]) for row in rows} == {16, 32}, 'both FAT geometries must run'
    assert all(int(row[2]) <= 4 and float(row[3]) < 10 for row in rows), 'free-space queries rescanned FAT'
