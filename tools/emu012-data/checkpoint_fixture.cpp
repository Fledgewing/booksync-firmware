// Host-only preparation of a disposable synthetic card using production codecs.
#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "booksync/server/bookorbit/SyncScopes.h"
#include "booksync/storage/ProjectionStore.h"
#include "booksync/storage/RecoveryStore.h"
#include "booksync/storage/RefreshControl.h"

using namespace booksync;
using namespace booksync::storage;
int main(int argc, char** argv) {
  assert(argc == 2);
  HalStorage::setRoot(argv[1]);
  RecoveryStore recovery;
  RecoveryLedger ledger;
  assert(recovery.load(ledger));
  ledger.newsSeen = true;
  assert(recovery.save(ledger));
  RefreshControl::guardBoot = false;
  assert(RefreshControl::cancel());
  server::SyncScope scope;
  unsigned authorities = 0;
  for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::path(argv[1]) / ".booksync")) {
    const auto name = entry.path().filename().string();
    if (!name.starts_with("scope-") || !name.ends_with(".authority")) continue;
    std::array<char, 76> bytes{};
    std::ifstream input(entry.path(), std::ios::binary);
    assert(input.read(bytes.data(), bytes.size()));
    std::array<uint8_t, 32> lookup{};
    std::memcpy(lookup.data(), bytes.data() + 8, lookup.size());
    const auto path = "/.booksync/" + name, temp = path + ".tmp", backup = path + ".bak";
    server::SyncScopes authority({path.c_str(), temp.c_str(), backup.c_str()});
    assert(authority.select(lookup, nullptr, nullptr, scope));
    ++authorities;
  }
  assert(authorities == 1);
  static CatalogRow row;
  IndexRecord record;
  for (const auto domain : {std::string_view{}, std::string_view{"inventory-v1"}}) {
    ProjectionStore reader(1, 1, scope.scopeTokens(), domain);
    const bool recovered = reader.recover();
    if (!recovered || !reader.index().ready() || reader.index().count() != 10020) {
      std::fprintf(stderr, "fixture-count recovered=%u ready=%u rows=%u\n", unsigned(recovered),
                   unsigned(reader.index().ready()), reader.index().count());
      return 1;
    }
    ProjectionStore writer(1, 1, scope.scopeTokens(), domain);
    assert(writer.retireStage() && writer.begin(true));
    for (unsigned n = 0; n < 10000; ++n) {
      const BookKey key{reader.index().provenance(), n};
      assert(reader.read(key, row) && reader.index().read(key, record));
      assert(writer.append(row, record));
    }
    CatalogCheckpoint cp;
    cp.rows = cp.lastId = 10000;
    cp.total = 10020;
    cp.page = domain.empty() ? 101 : 1;
    if (!domain.empty()) std::strcpy(cp.cursor.data(), "10000");
    assert(writer.checkpoint(cp));
  }
  assert(RefreshControl::request(true));
  std::puts("published=10020 checkpoint=10000 feeds=2");
}
