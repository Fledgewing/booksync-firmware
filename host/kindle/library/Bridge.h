// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Progress.h"
#include "Protocol.h"
#include "Tailnet.h"
namespace booksync::posix {
// Bit 3 means Library command 32. Legacy reader bit 2 is not advertised.
constexpr uint64_t LibraryCapabilities = 8;
class Bridge final {
 public:
  explicit Bridge(ReaderLibrary& l) : library_(l), progress_(l) {}
  bool recover() {
    progress_.booksRoot(library_.managedRoot());
    return progress_.recover();
  }
  static void dispatch(void*, const ipc::Message&, ipc::Message&);
  bool exchange(std::string_view, std::vector<uint8_t>&);
  bool bootstrap(std::string_view product, std::string& literal);
  void reconnect() {
    if (progress_.activate()) progress_.retry();
  }
  void privateDirectory(std::string_view path) { tailnet_.configure(path); }

 private:
  ReaderLibrary& library_;
  Progress progress_;
  Tailnet tailnet_;
  wire::Value input_, output_;
  QueryRequest request_{};
  QueryResult query_{};
  CatalogRow row_{};
  BookKey prepared_{};
  std::array<std::string, 4> fileReferences_{}, destinations_{}, variants_{};
  std::string selectionOwner_;
  bool stopped_ = false;
  wire::Id error(std::string_view);
  wire::Id freshness(bool saved);
  wire::Id account();
  wire::Id capabilities();
  wire::Id catalogState();
  wire::Id book(BookKey, const CatalogRow&, std::string_view localOverride = {});
  wire::Id read(wire::Id);
  wire::Id command(std::string_view, wire::Id);
  wire::Id action(std::string_view, wire::Id);
  wire::Id transfer(uint64_t);
  bool query(wire::Id, QueryKind = QueryKind::Books, uint16_t maxRows = 24, std::string_view category = {});
  wire::Id window(wire::Id);
  wire::Id sources(wire::Id);
  wire::Id options(BookKey);
};
}  // namespace booksync::posix
