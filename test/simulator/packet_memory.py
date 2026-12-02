#!/usr/bin/env python3
"""D1 connected-load evidence using the pinned simulator capability allocator.

Builds the real packet policy and its original default-malloc storage domains
against the same simulator header. No emulator checkout edits or heap credits.
"""
from pathlib import Path
import argparse
import json
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = r'''
#include <esp_heap_caps.h>
#include <cstdio>
#include <cstdint>
void tailnet_log_emit(const char*, ...) {}
#if FIXED_POLICY
#include "TailnetPacketMemory.c"
#else
void* tailnet_packet_malloc(size_t n) { return simulator_heap::allocateDefaultMalloc(n, alignof(std::max_align_t)); }
void* __wrap_mem_malloc(size_t n) { return simulator_heap::allocateDefaultMalloc(n, alignof(std::max_align_t)); }
#endif
int main(int argc, char**) {
  const bool unavailable = argc > 1;
  const auto before = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  if (before != 16936 || heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) != 7156) return 2;
  if (unavailable) {
    void* p = tailnet_packet_malloc(1344);
    const bool safe = !p && heap_caps_get_free_size(MALLOC_CAP_INTERNAL) == before;
    heap_caps_free(p);
    return safe ? 0 : 9;
  }
  void* held[10]{};
  for (int n = 0; n < 4; ++n) held[n] = __wrap_mem_malloc(1536);
  held[4] = tailnet_packet_malloc(1344);
  held[5] = tailnet_packet_malloc(1344);
  held[6] = tailnet_packet_malloc(1436);
  held[7] = heap_caps_malloc(2196, MALLOC_CAP_INTERNAL);
  // Preserve #308's fragmentation cap as well as its total-free envelope.
  // Split the remaining internal ranges at the observed worst 2292-byte block.
  {
    std::lock_guard<std::mutex> lock(simulator_heap::mutex);
    auto& pool = simulator_heap::internal;
    std::vector<simulator_heap::Range> fragmented;
    for (auto range : pool.freeRanges) {
      while (range.size) {
        const size_t n = std::min(range.size, size_t(2292));
        fragmented.push_back({range.start, n});
        range.start += n;
        range.size -= n;
      }
    }
    pool.freeRanges = std::move(fragmented);
    simulator_heap::recomputeLargest(pool);
  }
  held[8] = heap_caps_malloc(2048, MALLOC_CAP_INTERNAL);
  held[9] = heap_caps_malloc(2048, MALLOC_CAP_INTERNAL);
  const auto floor = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  const auto block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  void* transient = heap_caps_malloc(1024, MALLOC_CAP_INTERNAL);
  const auto minimum = simulator_heap::internal.minimumFree;
  bool complete = transient;
  for (auto* p : held) complete = complete && p;
  std::printf("SIMNETWORK policy=%s transfer_floor=%zu largest=%zu minimum=%zu complete=%d\n",
      FIXED_POLICY ? "external" : "original", floor, block, minimum, complete);
  heap_caps_free(transient);
  for (auto* p : held) heap_caps_free(p);
  if (heap_caps_get_free_size(MALLOC_CAP_INTERNAL) != before) return 3;
  return complete && floor >= 8192 && minimum >= 8192 ? 0 : 9;
}
'''

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--simulator-headers', type=Path,
                        default=ROOT / '.pio/libdeps/x4-pro-simulator/simulator/src')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    env = dict(os.environ, CROSSINK_SIMULATOR_INTERNAL_TOTAL='327680',
               CROSSINK_SIMULATOR_INTERNAL_FREE='16936', CROSSINK_SIMULATOR_INTERNAL_LARGEST='7156',
               CROSSINK_SIMULATOR_PSRAM_TOTAL='8388608', CROSSINK_SIMULATOR_PSRAM_FREE='7663980',
               CROSSINK_SIMULATOR_PSRAM_LARGEST='7602164', CROSSINK_SIMULATOR_RESOURCE_MODE='on',
               CROSSINK_SIMULATOR_DEFAULT_PSRAM_THRESHOLD='4096')
    rows = []
    with tempfile.TemporaryDirectory(prefix='booksync-connected-heap-') as directory:
        source = Path(directory) / 'connected.cpp'
        source.write_text(SOURCE)
        for fixed in (0, 1):
            program = Path(directory) / f'policy-{fixed}'
            subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-pthread',
                            f'-DFIXED_POLICY={fixed}', '-DFREEINK_FB_PSRAM=1',
                            '-I' + str(args.simulator_headers.resolve()),
                            '-I' + str(ROOT / 'tailnet/shim'), str(source), '-o', str(program)], check=True)
            for no_psram in (False, True):
                run_env = dict(env)
                if no_psram:
                    run_env['CROSSINK_SIMULATOR_PSRAM_TOTAL'] = '0'
                run = subprocess.run([str(program), *(['unavailable'] if no_psram else [])],
                                     env=run_env, capture_output=True, text=True)
                expected = 0 if fixed else 9
                if run.returncode != expected:
                    raise SystemExit(f'policy {fixed}, unavailable={no_psram}: {run.returncode}\n{run.stdout}{run.stderr}')
                rows.append(dict(fixed=bool(fixed), psram_unavailable=no_psram,
                                 exit_code=run.returncode, evidence=run.stdout.strip()))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(rows, indent=2) + '\n')
    for row in rows:
        if row['evidence']:
            print(row['evidence'])
    print('Packet simulator: original policy fails reserve; fixed policy and strict PSRAM failure PASS')

if __name__ == '__main__':
    main()
