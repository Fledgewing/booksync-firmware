"""Verify measurement concurrency, actual byte counts and the disabled footprint."""
import os
import runpy
import subprocess
import tempfile
from pathlib import Path
from unittest.mock import patch

root = Path(__file__).resolve().parents[3]
program = r'''
#include "HalTransferMetrics.h"
#include "RefreshLedger.h"
#include <cassert>
#include <thread>
using namespace hal_transfer_metrics;
int main() {
  booksync::server::RefreshLedger ledger;
  ledger.begin(); ledger.phase(1); ledger.phase(1);
  const auto before = snapshot();
  auto work = [] {
    for (unsigned i=0;i<10000;++i) {
      Call read(Kind::Read); read.bytes(7);
      Call write(Kind::Write); write.bytes(3); write.finish(); write.finish();
    }
  };
  std::thread a(work), b(work); a.join(); b.join();
  { Call shortRead(Kind::Read); shortRead.bytes(0); }
  { Call deniedOpen(Kind::Open); }
  { Call request(Kind::Http); request.bytes(11); request.bytes(5); connections(1, 1); }
  const auto after = snapshot();
  ledger.phase(2); ledger.finish();
#if BOOKSYNC_REFRESH_PROFILE
  static_assert(sizeof(ledger)<=144);
  assert(after.calls[unsigned(Kind::Read)]-before.calls[unsigned(Kind::Read)]==20001);
  assert(after.readBytes-before.readBytes==140000);
  assert(after.calls[unsigned(Kind::Write)]-before.calls[unsigned(Kind::Write)]==20000);
  assert(after.writeBytes-before.writeBytes==60000);
  assert(after.calls[unsigned(Kind::Open)]-before.calls[unsigned(Kind::Open)]==1);
  assert(after.calls[unsigned(Kind::Http)]-before.calls[unsigned(Kind::Http)]==1);
  assert(after.receivedBytes-before.receivedBytes==16);
  assert(after.connections-before.connections==1);
  assert(after.handshakes-before.handshakes==1);
  assert(after.storageUs>=before.storageUs && after.httpUs>=before.httpUs);
#else
  static_assert(sizeof(Call)==1);
  static_assert(sizeof(ledger)==1);
  assert(after.readBytes==0 && after.receivedBytes==0 && after.storageUs==0);
#endif
}
'''
with tempfile.TemporaryDirectory(prefix="booksync-metrics-") as temporary:
    path = Path(temporary)
    (path / "Logging.h").write_text(r'''
#pragma once
#include <cstdio>
#include <cstdarg>
#include <cassert>
inline void profileLog(const char*, const char* format, ...) __attribute__((format(printf,2,3)));
inline void profileLog(const char*, const char* format, ...) {
  char buffer[256];
  const int prefix=std::snprintf(buffer,sizeof(buffer),"[4294967295] [INF] [BSS] ");
  va_list args; va_start(args,format);
  const int size=std::vsnprintf(buffer+prefix,sizeof(buffer)-prefix,format,args);
  va_end(args); assert(size>=0 && size<int(sizeof(buffer))-prefix);
  std::puts(buffer);
}
#define LOG_INF(...) profileLog(__VA_ARGS__)
''')
    (path / "test.cpp").write_text(program)
    for enabled in (0, 1):
        binary = path / ("metrics-" + str(enabled))
        subprocess.run(["c++", "-std=c++17", "-pthread", "-Werror=format", "-I" + str(root / "lib/hal"),
                        "-I" + str(root / "src/booksync/server/bookorbit"), "-I" + str(path),
                        "-DBOOKSYNC_REFRESH_PROFILE=" + str(enabled), str(path / "test.cpp"),
                        "-o", str(binary)], check=True)
        completed = subprocess.run([str(binary)], check=True, capture_output=True, text=True)
        assert len(completed.stdout.splitlines()) == (12 if enabled else 0)

class Environment:
    def __init__(self):
        self.values = {}

    def Append(self, **values):
        self.values.update(values)

for value in ('0', '1', 'invalid', None):
    environment = Environment()
    with patch.dict(os.environ):
        if value is None:
            os.environ.pop('BOOKSYNC_REFRESH_PROFILE', None)
        else:
            os.environ['BOOKSYNC_REFRESH_PROFILE'] = value
        try:
            runpy.run_path(str(root / 'scripts/booksync_refresh_profile.py'),
                           init_globals={'Import': lambda _: None, 'env': environment})
            assert value != 'invalid'
        except ValueError:
            assert value == 'invalid'
    assert bool(environment.values) == (value in ('1', None))
print("Refresh metric counters and disabled footprint pass")
