// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <cstdlib>
#include <cstring>

#include "booksync/services/DownloadJobs.h"
#include "booksync/storage/SourceFile.h"
namespace acquisitionSourceScenario {
using namespace booksync;
inline void require(bool okay) {
  if (!okay) {
    LOG_ERR("BSDU", "Acquisition source scenario failed");
    std::fflush(nullptr);
    std::_Exit(22);
  }
}
struct Source final : DownloadSource {
  size_t offset = 0;
  bool open(const DownloadSpec& spec, uint64_t start, const char*, DownloadReply& reply) override {
    offset = start;
    reply = {};
    reply.identity = spec.identity;
    reply.offset = start;
    reply.bytes = 3;
    reply.sizeKnown = true;
    std::strcpy(reply.validator.data(), "synthetic-revision");
    return true;
  }
  int read(void* bytes, size_t capacity) override {
    if (!capacity || offset == 3) return 0;
    *static_cast<char*>(bytes) = "abc"[offset++];
    return 1;
  }
  bool finish() override { return true; }
  void close() override {}
};
inline void run() {
  if (!std::getenv("BOOKSYNC_ACQUISITION_SOURCE_PROBE")) return;
  struct Fixture {
    unsigned acquired = 0;
    Admission admission{{nullptr, [](void*) { return MemorySnapshot{128 * 1024, 64 * 1024, 0}; },
                         [](void*) { return true; }, [](void*) { return true; }, [](void*) { return true; }},
                        true};
    Source source;
    DownloadSpec spec{};
  };
  static Fixture f;
  f.admission.setReading(false);
  std::strcpy(f.spec.server.data(), "synthetic-origin");
  std::strcpy(f.spec.account.data(), "synthetic-account");
  std::strcpy(f.spec.book.data(), "opaque-book");
  std::strcpy(f.spec.file.data(), "opaque-file");
  std::strcpy(f.spec.variant.data(), "selected");
  std::strcpy(f.spec.path.data(), "/acquisition/book.epub");
  f.spec.identity.book.bytes[0] = 1;
  f.spec.identity.edition.bytes[0] = 2;
  static constexpr uint8_t digest[] = {0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40,
                                       0xde, 0x5d, 0xae, 0x22, 0x23, 0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17,
                                       0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad};
  std::memcpy(f.spec.identity.revision.bytes.data(), digest, 32);
  f.spec.bytes = 3;
  f.spec.sizeKnown = true;
  const storage::PublishPaths paths{"/acquisition.job", "/acquisition.job.tmp", "/acquisition.job.bak"};
  DownloadPorts ports{&f,
                      [](void*) { return DownloadJobs::Headroom + 10000; },
                      [](void*, const DownloadSpec&) { return true; },
                      nullptr,
                      [](void* c, const DownloadSpec&) { ++static_cast<Fixture*>(c)->acquired; },
                      &f};
  constexpr DeliveryTicket owner{7, 1};
  {
    DownloadJobs job(paths, f.admission, ports);
    require(job.recover({"synthetic-origin", "synthetic-account"}, owner));
    require(job.start(f.spec, f.source, owner) != 0);
    for (unsigned ticks = 0; ticks < 30 && job.busy(); ++ticks) job.tick(owner);
    require(job.status(owner).state == DownloadState::Complete && f.acquired == 1);
  }
  {
    DownloadJobs recovered(paths, f.admission, ports);
    require(recovered.recover({"synthetic-origin", "synthetic-account"}, owner));
    require(recovered.resume(recovered.status(owner).id, f.source, owner));
    for (unsigned ticks = 0; ticks < 30 && recovered.busy(); ++ticks) recovered.tick(owner);
    require(recovered.status(owner).state == DownloadState::Complete && f.acquired == 1);
  }
  static storage::SourceFile proof(
      {{"synthetic-origin", "synthetic-account"}, {}, "/acquisition/book.epub", f.spec.identity},
      [](void*) { return true; }, nullptr);
  require(proof.begin(f.spec.identity, "/acquisition/book.epub"));
  require(proof.step(1) == storage::SourceFile::Step::Working);
  require(proof.step(1) == storage::SourceFile::Step::Working);
  require(proof.step(1) == storage::SourceFile::Step::Verified);
  LOG_INF("BSDU", "BookSync acquisition source PASS: verified publication, replay refusal, bounded source proof");
  std::fflush(nullptr);
  std::_Exit(0);
}
}  // namespace acquisitionSourceScenario
