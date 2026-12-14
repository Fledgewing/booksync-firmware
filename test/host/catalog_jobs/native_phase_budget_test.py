"""Compile production native phase admission and lifetime boundaries."""

from pathlib import Path
import subprocess, tempfile

root = Path(__file__).resolve().parents[3]
source = (root / "src/booksync/server/bookorbit/LiveSync.cpp").read_text()
start = source.index("bool LiveSync::nativeWorkspace() {")
end = source.index("bool LiveSync::catalog() {", start)
methods = source[start:end]
start = source.index("bool LiveSync::drain(bool inspection) {")
end = source.index("  // Bounded reused metadata", start)
drain = source[start:end] + "  ++drains; return true;\n}\n"
start = source.index("bool LiveSync::catalog() {")
end = source.index("  auto* frame = catalogFrame_.get();", start)
release = (
    source[start:end].replace(
        "bool LiveSync::catalog()", "void LiveSync::catalogBoundary()"
    )
    + "}\n"
)
code = (
    r"""
#include <cassert>
#include <array>
#include "booksync/server/bookorbit/CopyWorkspace.h"
using booksync::server::CopyWorkspace;
#define LOG_ERR(...) ((void)0)
struct Journal { unsigned pending_=0; unsigned pending(){return pending_;} };
struct Scope { int scopeTokens(){return 0;} };
struct NativeDelivery {
 static inline unsigned created=0, live=0;
 NativeDelivery(int,Journal&,int&,bool(*)(void*),void*){++created;++live;}
 ~NativeDelivery(){--live;}
 bool run(bool(*callback)(void*)){return callback(context);}
 static inline void* context=nullptr;
};
struct LiveSync {
 Scope scope_; Journal journal; Journal* journal_=&journal; int pages_=0;
 CopyWorkspace<std::array<char,5504>> statusScratch_, output_;
 std::unique_ptr<NativeDelivery> delivery_;
 bool memoryFailed_=false,nativeRecords_=false,allowed=true; unsigned drains=0;
 static bool workerPermitted(void* p){return static_cast<LiveSync*>(p)->allowed;}
 bool nativeWorkspace(); bool deliverNative(); bool drain(bool inspection=false); void catalogBoundary();
};
"""
    + methods
    + drain
    + release
    + r"""
int main(){
 LiveSync work; NativeDelivery::context=&work;
 assert(work.drain() && work.deliverNative());
 assert(!NativeDelivery::created && !work.statusScratch_ && !work.output_);
 work.journal.pending_=1; work.nativeRecords_=true;
 assert(work.drain() && work.deliverNative() && work.drains==2);
 assert(NativeDelivery::created==1 && NativeDelivery::live==1);
 auto* scratch=work.statusScratch_.get();
 assert(work.drain() && work.statusScratch_.get()==scratch && NativeDelivery::created==1);
 work.catalogBoundary(); assert(!work.statusScratch_ && !work.output_ && !NativeDelivery::live);
 assert(work.journal.pending_==1); // Returning scratch cannot retire queued evidence.
 assert(work.drain() && NativeDelivery::created==2);
 work.catalogBoundary(); work.allowed=false;
 assert(!work.drain() && !work.statusScratch_ && !work.output_ && !NativeDelivery::live);
}
"""
)
with tempfile.TemporaryDirectory(prefix="emu012-native-phase-") as directory:
    p = Path(directory)
    (p / "test.cpp").write_text(code)
    subprocess.run(
        [
            "c++",
            "-std=c++20",
            "-Wno-unused-parameter",
            "-I" + str(root / "src"),
            "-I" + str(root / "lib/Memory"),
            str(p / "test.cpp"),
            "-o",
            str(p / "test"),
        ],
        check=True,
    )
    subprocess.run([str(p / "test")], check=True)
print(
    "Production native phase: empty/canceled skip owners, queued work reuses buffers, catalog returns scratch: PASS"
)
