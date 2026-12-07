// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Catalog.h"
#include "booksync/storage/ProjectionStore.h"
namespace booksync::server {
struct DeltaWorkspace {
  static constexpr size_t Batch = 32, Bits = (storage::Index::MaxBooks + 7) / 8;
  std::array<uint8_t, Bits> dirty{}, seen{};
  struct Slot {
    storage::IndexReference ref{};
    uint64_t alias = 0;
    bool changed = false, received = false;
  };
  std::array<Slot, Batch> slots{};
  std::array<char, Batch * 21 + 1> ids{};
};
// Private adapter seam. The UI still sees only the library interface.
struct DeltaPort {
  virtual ~DeltaPort() = default;
  virtual bool permitted() = 0;
  virtual bool clock(uint64_t&) = 0;
  virtual uint32_t milliseconds() const { return 0; }
  virtual bool start(CatalogRequest) = 0;
  virtual bool bind(const CatalogRow&, storage::IndexRecord&) = 0;
  virtual void progress(unsigned, uint32_t, uint32_t) {}
};
static_assert(sizeof(DeltaWorkspace) <= 8 * 1024);
enum class DeltaResult : uint8_t { Complete, BaselineNeeded, Failed };
class DeltaRefresh {
 public:
  DeltaRefresh(storage::ProjectionStore& store, storage::ProjectionStore& inventory, CatalogSource& source,
               DeltaPort& port, DeltaWorkspace& work, CatalogRow& row, storage::IndexRecord& record, void* scratch,
               size_t capacity)
      : store_(store),
        inventory_(inventory),
        source_(source),
        port_(port),
        w_(work),
        row_(row),
        record_(record),
        scratch_(scratch),
        capacity_(capacity) {}
  // Keep the delta phases out of LiveSync's full-baseline frame. LTO must not
  // combine both paths into a frame above the constrained-worker stack gate.
  __attribute__((noinline)) DeltaResult run(std::string_view device, bool rebind = false);
  uint32_t changed = 0, removed = 0;

 private:
  storage::ProjectionStore& store_;
  storage::ProjectionStore& inventory_;
  CatalogSource& source_;
  DeltaPort& port_;
  DeltaWorkspace& w_;
  CatalogRow& row_;
  storage::IndexRecord& record_;
  void* scratch_;
  size_t capacity_;
  __attribute__((noinline)) bool recent(uint64_t since);
  __attribute__((noinline)) bool inventory(std::string_view);
  __attribute__((noinline)) bool state();
  __attribute__((noinline)) bool stage(std::string_view, bool);
  bool oldMetadata(uint32_t& ordinal, bool& different);
  static bool marked(const std::array<uint8_t, DeltaWorkspace::Bits>&, uint32_t);
  static void set(std::array<uint8_t, DeltaWorkspace::Bits>&, uint32_t);
};
}  // namespace booksync::server
