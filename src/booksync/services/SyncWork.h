// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <string_view>

#include "RefreshProgress.h"
#include "booksync/interface/Delivery.h"
#include "booksync/storage/Identity.h"
namespace booksync {
class Account;
struct SyncWorkRequest {
  DeliveryTicket owner{};
  std::string_view device;
  bool (*permitted)() = nullptr;
  bool (*entropy)(uint8_t*, size_t, void*) = nullptr;
  void* context = nullptr;
  uint64_t (*wallClock)() = nullptr;  // Worker-safe verified wall time; zero stays unknown.
  bool (*connect)() = nullptr;        // Optional worker-only radio admission after local scope restore.
  RefreshProgress* progress = nullptr;
  uint32_t (*millis)() = nullptr;
  bool startOver = false;
};
enum class SyncWorkResult : uint8_t {
  Complete,
  More,
  Unavailable,
  SignInRequired,
  RateLimited,
  Unreachable,
  ServerBusy,
  Memory,
  Quarantined
};
struct SyncPublication {
  std::array<char, 129> server{}, account{};
  uint32_t confirmedChanges = 0;  // Outgoing records durably retired by this admitted worker.
  bool catalog = false;
  uint64_t lastCheckUtc = 0;
  storage::ScopeView scope() const { return {server.data(), account.data()}; }
};
}  // namespace booksync
