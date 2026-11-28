// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <AppCapabilities.h>
#include <Logging.h>

#include <cstdlib>
#include <cstring>

#include "AcquisitionSourceScenario.h"
#include "activities/RenderLock.h"
#include "booksync/reader/Bridge.h"
#include "booksync/services/DustCapture.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/storage/Index.h"
namespace dustProviderScenario {
using namespace booksync;
inline void require(bool okay) {
  if (!okay) {
    LOG_ERR("BSDU", "Production local eligibility scenario failed");
    std::fflush(nullptr);
    std::_Exit(23);
  }
}
inline void run() {
  if (!std::getenv("BOOKSYNC_DUST_SOURCE_PROBE")) return;
#if !CROSSINK_APP_CAP_DUST_HISTORY
  enterLocalLibrary();
  WindowBatchRequest batch;
  batch.count = 1;
  batch.windows[0].limit = 1;
  batch.dust = true;
  require(!offlineLibrary().requestBatch(batch));
  leaveLocalLibrary();
  require(!Storage.exists("/.booksync/dust.journal"));
  LOG_INF("BSDU", "BookSync local eligibility source PASS: X3 request and capture remain off");
  std::fflush(nullptr);
  std::_Exit(0);
#else
  struct Fixture {
    storage::Index index{{"/.booksync/device.index", "/.booksync/device.index.tmp", "/.booksync/device.index.bak"},
                         "/.booksync/device.a",
                         "/.booksync/device.b"};
    std::array<storage::IndexRecord, 2> rows{};
    uint32_t count = 0;
    Admission admission{{nullptr, [](void*) { return MemorySnapshot{128 * 1024, 64 * 1024, 0}; },
                         [](void*) { return true; }, [](void*) { return true; }, [](void*) { return true; }},
                        true};
    acquisitionSourceScenario::Source source;
    reader::Bridge nativeReader;
    DownloadSpec spec{};
    DustWidget value{};
  };
  static Fixture f;
  f.admission.setReading(false);
  require(Storage.ensureDirectoryExists("/.booksync"));
  std::strcpy(f.spec.server.data(), "synthetic-origin");
  std::strcpy(f.spec.account.data(), "synthetic-account");
  std::strcpy(f.spec.book.data(), "opaque-book");
  std::strcpy(f.spec.file.data(), "opaque-file");
  std::strcpy(f.spec.variant.data(), "selected");
  static constexpr uint8_t digest[] = {0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea, 0x41, 0x41, 0x40,
                                       0xde, 0x5d, 0xae, 0x22, 0x23, 0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17,
                                       0x7a, 0x9c, 0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad};
  std::memcpy(f.spec.identity.revision.bytes.data(), digest, 32);
  f.spec.identity.book.bytes[0] = 1;
  f.spec.identity.edition.bytes[0] = 2;
  f.spec.bytes = 3;
  f.spec.sizeKnown = true;
  DownloadPorts ports{&f, [](void*) { return DownloadJobs::Headroom + 10000; },
                      [](void* context, const DownloadSpec& saved) {
                        auto& f = *static_cast<Fixture*>(context);
                        if (f.count == f.rows.size()) return false;
                        auto& row = f.rows[f.count];
                        row.source = saved.identity;
                        std::snprintf(row.path.data(), row.path.size(), "%s", saved.path.data());
                        std::snprintf(row.title.data(), row.title.size(), "Synthetic local book %u",
                                      unsigned(f.count + 1));
                        if (!f.index.begin({f.count + 1, 1, 0, 0})) return false;
                        for (unsigned i = 0; i <= f.count; ++i)
                          if (!f.index.append(f.rows[i])) return false;
                        if (!f.index.commit()) return false;
                        ++f.count;
                        return true;
                      }};
  constexpr DeliveryTicket owner{7, 1};
  {
    DownloadJobs job({"/dust-download", "/dust-download.tmp", "/dust-download.bak"}, f.admission, ports);
    require(job.recover({"synthetic-origin", "synthetic-account"}, owner));
    for (unsigned n = 0; n < 2; ++n) {
      std::snprintf(f.spec.path.data(), f.spec.path.size(), "/dust/book-%u.epub", n);
      f.spec.identity.book.bytes[0] = n + 1;
      require(job.start(f.spec, f.source, owner) != 0);
      for (unsigned tick = 0; tick < 40 && job.busy(); ++tick) job.tick(owner);
      require(job.status(owner).state == DownloadState::Complete);
    }
  }
  require(f.count == 2 && Storage.exists("/.booksync/dust.journal"));
  auto request = [&]() {
    WindowBatchRequest batch;
    batch.count = 1;
    batch.windows[0].limit = 2;
    batch.dust = true;
    require(offlineLibrary().requestBatch(batch));
  };
  auto work = [&]() {
    for (unsigned tick = 0; tick < 10000; ++tick) {
      workLocalLibrary();
      offlineLibrary().readDust(f.value);
      if (f.value.status.state == TimeCardState::Ready || f.value.status.state == TimeCardState::Empty) return;
    }
    require(false);
  };
  leaveLocalLibrary();
  enterLocalLibrary();
  request();
  work();
  require(f.value.status.state == TimeCardState::Ready && f.value.files == 2 && f.value.totalBytes == 6);
  const auto first = f.value.book.key.ordinal;
  require(offlineLibrary().nextDust(f.value.nextToken));
  // The pending action is part of the worker, not a paint or cached-read effect.
  for (unsigned tick = 0; tick < 1000; ++tick) {
    workLocalLibrary();
    offlineLibrary().readDust(f.value);
    if (f.value.status.state == TimeCardState::Ready && f.value.book.key.ordinal != first) break;
  }
  require(f.value.book.key.ordinal != first);
  const auto second = f.value.book.key.ordinal;
  leaveLocalLibrary();
  enterLocalLibrary();
  request();
  work();
  require(f.value.book.key.ordinal == second);
  leaveLocalLibrary();
  {
    RenderLock lock;
    f.nativeReader.open(f.rows[second].path.data(), 1);
  }
  enterLocalLibrary();
  request();
  work();
  require(f.value.status.state == TimeCardState::Ready && f.value.files == 1 && f.value.book.key.ordinal != second);
  const auto remaining = f.value.book.key.ordinal;
  leaveLocalLibrary();
  {
    RenderLock lock;
    f.nativeReader.open(f.rows[remaining].path.data(), 1);
  }
  enterLocalLibrary();
  request();
  work();
  require(f.value.status.state == TimeCardState::Empty);
  leaveLocalLibrary();
  for (unsigned i = 0; i < 2; ++i) {
    FsFile file = Storage.open(f.rows[i].path.data(), O_RDONLY);
    char bytes[4]{};
    require(file && file.fileSize() == 3 && file.read(bytes, 3) == 3);
    require(file.close());
    require(!std::strcmp(bytes, "abc"));
  }
  // Acquisitions occupy their own journal. Reusing Bridge still deduplicates
  // native F09, while both full-path eligibility observations persist.
  storage::LifecycleJournal native(
      {"/.booksync/reader.journal", "/.booksync/reader.journal.tmp", "/.booksync/reader.journal.bak"});
  require(native.recover() == storage::JournalResult::Ok && native.pending() == 1);
  LOG_INF("BSDU", "BookSync local eligibility source PASS: eight production acquisition/Library/reader cases");
  std::fflush(nullptr);
  std::_Exit(0);
#endif
}
}  // namespace dustProviderScenario
