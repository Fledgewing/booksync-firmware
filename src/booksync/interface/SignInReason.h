// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <string_view>

namespace booksync {
enum class SignInReason : uint8_t { WrongCredentials, Unreachable, ServerReply, BadReply, LowMemory, NoCredentials };
inline SignInReason signInReason(int status, bool lowMemory = false, bool noCredentials = false,
                                 bool unreadableReply = false) {
  if (noCredentials) return SignInReason::NoCredentials;
  if (lowMemory) return SignInReason::LowMemory;
  if (unreadableReply) return SignInReason::BadReply;
  if (status <= 0) return SignInReason::Unreachable;
  if (status == 401 || status == 403) return SignInReason::WrongCredentials;
  if (status == 200 || status == 201) return SignInReason::BadReply;
  return SignInReason::ServerReply;
}
// Public value, backed only by these null-terminated static literals.
inline constexpr std::string_view signInReasonCode(SignInReason reason) {
  switch (reason) {
    case SignInReason::WrongCredentials:
      return "wrong-credentials";
    case SignInReason::Unreachable:
      return "unreachable";
    case SignInReason::ServerReply:
      return "server-reply";
    case SignInReason::BadReply:
      return "bad-reply";
    case SignInReason::LowMemory:
      return "low-memory";
    case SignInReason::NoCredentials:
      return "no-credentials";
  }
  return "unknown";
}
}  // namespace booksync
