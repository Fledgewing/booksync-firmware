"""Execute production cold-worker admission against explicit PSRAM heap faults."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]


def method(path, signature):
    source = path.read_text()
    start = source.index(signature)
    brace = source.index("{", start)
    end, depth = brace + 1, 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


code = r'''
#include <cassert>
#include <Memory.h>
#include <Logging.h>
#include "booksync/services/DeviceIndex.h"
#include "booksync/services/ProgressView.h"
using namespace booksync;
unsigned indexBegins=0;
namespace booksync::storage {
Index::~Index()=default;
bool Index::begin(Provenance p){++indexBegins;provenance_=p;ready_=true;return true;}
bool Index::read(BookKey,IndexRecord&){return false;}
}
namespace booksync {
void ProgressView::apply(storage::ScopeView,const storage::SourceIdentity&,std::string_view,BookRow&,uint64_t){}
bool ReadModel::materialize(WindowRequest){window_.availability=Availability::Ready;return true;}
'''
code += method(ROOT / "src/booksync/services/ReadModel.cpp", "uint64_t pathHash(") + "\n"
code += method(ROOT / "src/booksync/services/ReadModel.cpp", "bool ReadModel::beginHistory(") + "\n"
code += method(ROOT / "src/booksync/services/DeviceIndex.cpp", "bool DeviceIndex::start(") + "\n}\n"
code += r'''
int main(){
 fakeheap::reset();
 {
  storage::Index index{{"/a","/b","/c"},"/d","/e"};ReadModel model(index);
  assert(model.materialize({}));
  HistorySource source{[](void*,ReadingVisit&){return HistoryStep::End;},nullptr,index.provenance().owner,index.provenance().accountEpoch};
  assert(fakeheap::live.empty());
  fakeheap::external.fail=1;
  assert(!model.beginHistory(source));assert(!model.historyBusy());
  assert(fakeheap::live.empty()&&fakeheap::internal.attempts==0);
  assert(model.beginHistory(source));
  assert(fakeheap::live.size()==1&&fakeheap::live.begin()->second.external);
  assert(fakeheap::live.begin()->second.bytes<4096);
  const auto attempts=fakeheap::external.attempts;
  assert(model.beginHistory(source));assert(fakeheap::external.attempts==attempts);
  assert(fakeheap::internal.attempts==0);
 }
 assert(fakeheap::live.empty());
 fakeheap::reset();
 {
  storage::Index index{{"/a","/b","/c"},"/d","/e"};ReadModel model(index);DeviceIndex worker(index,model);
  IndexSource source{[](void*,storage::IndexRecord&){return ScanStep::End;}};
  assert(fakeheap::live.empty());
  fakeheap::external.fail=1;
  assert(!worker.start(source,{}));assert(!worker.busy()&&indexBegins==0);
  assert(fakeheap::live.empty()&&fakeheap::internal.attempts==0);
  assert(worker.start(source,{}));assert(worker.busy()&&indexBegins==1);
  assert(fakeheap::live.size()==1&&fakeheap::live.begin()->second.external);
  assert(fakeheap::live.begin()->second.bytes<4096);
  assert(fakeheap::internal.attempts==0);
 }
 assert(fakeheap::live.empty());
}
'''
with tempfile.TemporaryDirectory(prefix="booksync-home-pools-") as directory:
    folder = Path(directory)
    # macOS has an unrelated system Memory.h; do not let it mask a dependency
    # absent on Linux. Portable consumers need only the standard smart pointer.
    (folder / "Memory.h").write_text('#error "Portable domain headers must not require embedded Memory.h"\n')
    (folder / "portable.cpp").write_text('#include "booksync/services/DeviceIndex.h"\n')
    subprocess.run(["c++", "-std=c++20", "-I" + str(folder),
                    "-I" + str(ROOT / "test/host/file_publish/stubs"), "-I" + str(ROOT / "src"),
                    "-fsyntax-only", str(folder / "portable.cpp")], check=True)
    (folder / "test.cpp").write_text(code)
    subprocess.run(["c++", "-std=c++20", "-DARDUINO_ARCH_ESP32=1", "-DFREEINK_FB_PSRAM=1",
                    "-DCROSSINK_MEMORY_TEST=1", "-I" + str(ROOT / "test/host/file_publish/stubs"),
                    "-I" + str(ROOT / "test/memory_policy/stubs"), "-I" + str(ROOT / "lib/Memory"),
                    "-I" + str(ROOT / "src"), str(folder / "test.cpp"), "-o", str(folder / "test")], check=True)
    subprocess.run([str(folder / "test")], check=True)
print("PASS cold S3 scan/history owners use PSRAM, fail closed and reuse their workspace")
