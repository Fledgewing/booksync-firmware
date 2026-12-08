// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

namespace booksync::server {
struct HttpLogin;
bool httpLoginFingerprint(const HttpLogin&, std::array<uint8_t, 32>&);
enum class TrustEvidence : uint8_t { PublicRoots, RetainedAnchor, RejectedAnchor };
// Worker-owned, read-only snapshot of the retained native trust decision. The
// native record is never migrated or repaired here. TLS still verifies the
// chain and hostname; this only selects explicit roots for that verification.
class NativeTrust final {
 public:
  static constexpr size_t MaxRecordBytes = 8192;
  static constexpr const char* Path = "/.crosspoint/bookorbit-server-cert.txt";
  // Retained v1 bytes are compatibility data, not a new file format.
  static constexpr std::string_view RecordHeader = "orbify-server-trust 1\n";
  using Permitted = bool (*)();
  bool prepare(std::string_view url, Permitted);
  const char* selectedRoots() const;
  TrustEvidence evidence() const { return evidence_; }
  void reset();

 private:
  std::unique_ptr<char[]> bytes_;
  TrustEvidence evidence_ = TrustEvidence::PublicRoots;
};
}  // namespace booksync::server
