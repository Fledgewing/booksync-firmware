// SPDX-License-Identifier: GPL-3.0-or-later
#include "Dispatch.h"

#include <cstring>

#include "Vault.h"
namespace booksync::posix {
namespace {
struct Input {
  const std::vector<uint8_t>& bytes;
  size_t at = 0;
  bool ok = true;
  uint64_t number(unsigned n) {
    if (at + n > bytes.size()) {
      ok = false;
      return 0;
    }
    uint64_t v = 0;
    for (unsigned i = 0; i < n; ++i) v |= uint64_t(bytes[at++]) << (8 * i);
    return v;
  }
  bool text(char* out, size_t capacity) {
    auto n = number(2);
    if (!ok || n >= capacity || at + n > bytes.size()) {
      ok = false;
      return false;
    }
    memcpy(out, bytes.data() + at, n);
    out[n] = 0;
    at += n;
    if (memchr(out, 0, n)) ok = false;
    return ok;
  }
  bool end() const { return ok && at == bytes.size(); }
  BookKey key() {
    BookKey k;
    k.provenance.generation = number(4);
    k.provenance.accountEpoch = 1;
    k.ordinal = number(4);
    return k;
  }
};
struct Output {
  std::vector<uint8_t>& bytes;
  explicit Output(std::vector<uint8_t>& b) : bytes(b) { bytes.reserve(ipc::MaxBody); }
  void number(uint64_t v, unsigned n) {
    while (n--) {
      bytes.push_back(v & 255);
      v >>= 8;
    }
  }
  void text(std::string_view s) {
    number(s.size(), 2);
    bytes.insert(bytes.end(), s.begin(), s.end());
  }
};
}  // namespace
void dispatchLibrary(void* raw, const ipc::Message& in, ipc::Message& out) {
  auto& library = *static_cast<booksync::Library*>(raw);
  Input input{in.body};
  Output output(out.body);
  using ipc::Command;
  using ipc::Result;
  out.result = Result::Invalid;
  switch (in.command) {
    case Command::SignIn: {
      AccountEntry entry;
      bool ok = input.text(entry.server.data(), entry.server.size()) &&
                input.text(entry.user.data(), entry.user.size()) &&
                input.text(entry.password.data(), entry.password.size()) && input.end();
      if (ok)
        out.result = library.submitAccount({}, entry) == CommandStatus::Accepted ? Result::Ok : Result::Unavailable;
      wipe(&entry, sizeof(entry));
      return;
    }
    case Command::SignInStatus: {
      if (!input.end()) return;
      auto status = library.accountView();
      output.number(status.syncReady, 1);
      output.number(status.catalogReady, 1);
      out.result = Result::Ok;
      return;
    }
    case Command::Query: {
      QueryRequest request;
      request.requestId = in.request;
      request.offset = input.number(4);
      request.limit = input.number(2);
      if (!input.text(request.filter.text.data(), request.filter.text.size()) || !input.end()) return;
      if (!library.requestQuery(request)) {
        out.result = Result::Unavailable;
        return;
      }
      QueryResult result;
      library.readQuery(result);
      // 24 x (8-byte key + 2-byte length + <=95-byte title) fits the 4 KiB frame.
      output.number(result.count, 2);
      output.number(result.hasMore, 1);
      for (unsigned i = 0; i < result.count; ++i) {
        const auto& book = result.entries[i].book;
        output.number(book.key.provenance.generation, 4);
        output.number(book.key.ordinal, 4);
        output.text(book.title.data());
      }
      out.result = Result::Ok;
      return;
    }
    case Command::Detail: {
      auto key = input.key();
      if (!input.end()) return;
      if (library.showBookDetails(key) != CommandStatus::Accepted) {
        out.result = Result::Unavailable;
        return;
      }
      output.text(library.detailBookRow().title.data());
      output.text(library.detailText(DetailTextField::Author, 0).text.data());
      output.text(library.detailText(DetailTextField::Series, 0).text.data());
      DownloadChoices choices;
      library.readDownloadChoices(key, choices);
      output.number(choices.count, 1);
      for (unsigned i = 0; i < choices.count; ++i) {
        auto& c = choices.rows[i];
        output.number(c.ordinal, 1);
        output.text(c.label.data());
        output.number(c.bytes, 8);
        output.number(c.bytesKnown, 1);
      }
      out.result = Result::Ok;
      return;
    }
    case Command::Download: {
      auto key = input.key();
      auto choice = input.number(1);
      if (!input.end()) return;
      out.result = library.download(key, choice) == CommandStatus::Accepted ? Result::Ok : Result::Unavailable;
      // Current operation is available through bookDownloadStatus, never guessed
      // from a global counter by the transport/UI.
      if (out.result == Result::Ok) output.number(library.bookDownloadStatus(key).id, 8);
      return;
    }
    case Command::DownloadStatus: {
      auto id = input.number(8);
      if (!input.end()) return;
      auto s = library.downloadStatus(id);
      output.number(s.id, 8);
      output.number(s.received, 8);
      output.number(s.total, 8);
      output.number(static_cast<uint8_t>(s.state), 1);
      output.number(static_cast<uint8_t>(s.error), 1);
      output.number(s.totalKnown, 1);
      out.result = Result::Ok;
      return;
    }
    case Command::CancelDownload: {
      auto id = input.number(8);
      if (!input.end()) return;
      out.result = library.cancelDownload(id) == CommandStatus::Accepted ? Result::Ok : Result::Unavailable;
      return;
    }
    default:
      out.result = Result::Unavailable;
      return;
  }
}
}  // namespace booksync::posix
