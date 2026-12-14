#!/usr/bin/env python3
"""Run the production catalog join with Orbify fix308-1010's SD latency model.

--join-source accepts a saved LiveSync.cpp for an actual pre-fix negative control.
The catalog pass excludes lifecycle delivery, local file hashing and networking
latency; report those limits rather than treating it as hardware/full-sync timing.
"""
from pathlib import Path
import argparse
import subprocess
import tempfile
import os
import sys

ROOT = Path(__file__).resolve().parents[3]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--join-source', type=Path, default=ROOT / 'src/booksync/server/bookorbit/LiveSync.cpp')
p.add_argument('--books', type=int, default=10020)
a = p.parse_args()
# The resumable path also exercises the production receipt resolver. Keep the
# legacy --join-source harness below for saved r3 negative controls.
if a.join_source.resolve() == (ROOT / 'src/booksync/server/bookorbit/LiveSync.cpp').resolve():
    subprocess.run([__import__('sys').executable,str(Path(__file__).with_name('refresh_round4_benchmark.py')),
                    '--books',str(a.books)],check=True)
    raise SystemExit(0)
source = a.join_source.read_text()
start = source.index('struct ' + ('LiveSync::CatalogFrame' if 'struct LiveSync::CatalogFrame' in source else 'CatalogFrame') + ' {')
end = source.index('\n};', start) + 3
frame = source[start:end].replace('struct LiveSync::CatalogFrame', 'struct CatalogFrame')
code = r'''
#include <algorithm>
#include <Logging.h>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include "booksync/server/bookorbit/Catalog.h"
#include "booksync/server/bookorbit/DeltaRefresh.h"
#include "booksync/storage/ProjectionStore.h"
using namespace booksync;
using server::DeltaWorkspace;
FRAME
struct Reply : server::CatalogTransport {
  unsigned total, requests=0;
  size_t pos=0;
  uint64_t bytes=0;
  std::string body;
  explicit Reply(unsigned n):total(n){}
  int open(std::string_view request) override {
    ++requests;
    pos=0;
    std::string path(request);
    if(path.find("dashboard")!=path.npos) {
      body="{}"; return 200; // Optional totals unavailable: no invented counts.
    }
    const bool manifest=path.find("manifest")!=path.npos;
    auto param=[&](const char* key,unsigned fallback) {
      const auto at=path.find(key);
      return at==path.npos?fallback:unsigned(strtoul(path.c_str()+at+strlen(key),nullptr,10));
    };
    const unsigned size=param("size=",100), offset=manifest?param("cursor=",0):(param("page=",1)-1)*size;
    body="{\"items\":[";
    for(unsigned i=offset;i<std::min(offset+size,total);++i) {
      if(i!=offset)body+=',';
      const auto id=std::to_string(manifest?i+1:total-i);
      body+="{\"id\":"+id+",\"title\":\"Synthetic book "+id+"\",\"authors\":[\"Synthetic author\"],\"formats\":[\"epub\"],\"padding\":\""+std::string(250,'x')+"\"";
      if(manifest)body+=",\"files\":[{\"id\":"+id+",\"format\":\"epub\",\"sizeBytes\":123}]";
      body+='}';
    }
    body+="],\"total\":"+std::to_string(total)+",\"hasNext\":"+(offset+size<total?"true":"false")+",\"nextCursor\":";
    body+=offset+size<total?"\""+std::to_string(offset+size)+"\"":"null";
    body+="}";
    bytes+=body.size();
    return 200;
  }
  int read(char* out,size_t n) override {
    n=std::min(n,body.size()-pos); memcpy(out,body.data()+pos,n);pos+=n;return int(n);
  }
  int finish() override{return 200;}
  void close() override{}
};
int main(int argc,char** argv) {
  const unsigned total=unsigned(strtoul(argv[1],nullptr,10));
  card={}; card.recordEvents=false;
  Reply reply(total);
  server::Catalog catalog(reply);
  CatalogFrame frame({7,1},{"fixture-server-token","fixture-account-token"});
  auto began=std::chrono::steady_clock::now();
  assert(frame.inventory.begin()); assert(catalog.start({}));
  unsigned saved=0; CatalogStep step;
  while((step=catalog.next(frame.row))==CatalogStep::Record) {
    frame.record={};frame.record.title=frame.row.title;
    assert(frame.inventory.append(frame.row,frame.record)); ++saved;
  }
  assert(step==CatalogStep::End && saved==total && frame.inventory.commit());
  const auto beforeBytes=card.bytesRead;
  assert(frame.store.begin()); assert(catalog.start({{}, {},server::CatalogFeed::Metadata}));
  saved=0;
  while((step=catalog.next(frame.row))==CatalogStep::Record) {
    assert(frame.files()); assert(frame.row.fileCount==1);
    assert(!strcmp(frame.row.alias.data(),frame.row.files[0].alias.data()));
    frame.record={};frame.record.title=frame.row.title;
    assert(frame.store.append(frame.row,frame.record)); ++saved;
  }
  assert(step==CatalogStep::End && saved==total && frame.store.commit(catalog.totals()));
  const auto joinBytes=card.bytesRead-beforeBytes;
  assert(frame.store.index().count()==total);
  assert(frame.store.recover());
  assert(frame.store.read({frame.store.index().provenance(),total-1},frame.row));
  const double cpu=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
  // Same costs as Orbify: 20ms durable barrier, 2ms open, 512 KiB/s,
  // and response SD spool write/read (SDK/HAL are represented by this charge).
  const double sd=card.syncs*.020+card.opens*.002+(card.bytesRead+card.bytesWritten+2*reply.bytes)/512000.0+reply.requests*.020;
  printf("books=%u requests=%u opens=%llu barriers=%llu readBytes=%llu writtenBytes=%llu joinReadBytes=%llu cpuSeconds=%.3f sdModelSeconds=%.3f totalModelSeconds=%.3f\n",
    total,reply.requests,(unsigned long long)card.opens,(unsigned long long)card.syncs,
    (unsigned long long)card.bytesRead,(unsigned long long)card.bytesWritten,(unsigned long long)joinBytes,cpu,sd,cpu+sd);
  // 64-byte probes plus one checked full row per lookup, never log(N) full rows.
  if(joinBytes>uint64_t(total)*12000)return 1;
}
'''.replace('FRAME', frame)
with tempfile.TemporaryDirectory(prefix='refresh-sd-model-') as temp:
    temp = Path(temp)
    (temp/'probe.cpp').write_text(code)
    sources = [ROOT/'src/booksync'/s for s in (
        'server/bookorbit/Catalog.cpp', 'storage/ProjectionStore.cpp',
        'storage/Index.cpp', 'storage/Identity.cpp', 'storage/FilePublish.cpp')]
    subprocess.run([os.environ.get('CXX','c++'), '-std=c++20', '-O2', '-I'+str(ROOT/'test/host/file_publish/stubs'),
                    '-I'+str(ROOT/'src'), str(temp/'probe.cpp'), *map(str,sources),
                    '-o',str(temp/'probe'),*([ ] if sys.platform=='darwin' else ['-lcrypto'])],check=True)
    subprocess.run([str(temp/'probe'),str(a.books)],check=True)
