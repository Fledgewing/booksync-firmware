// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>

#include "booksync/interface/Commands.h"
#include "booksync/interface/SettingsSecurity.h"
namespace booksync {
// Codes are never part of a public view/result, copied to logs or kept by paint.
using SettingsCode = std::array<uint8_t, 4>;
struct SettingsSecurityPorts {
  void* context = nullptr;
  bool (*verify)(void*, const SettingsCode&) = nullptr;
  bool (*store)(void*, const SettingsCode&) = nullptr;
  bool (*remove)(void*) = nullptr;
};
class SettingsSecurity {
 public:
  bool enterSecurity(bool configured, bool readable = true, bool gate = false, bool authorized = false);
  SecurityView securityView() const { return view_; }
  CommandStatus submitSecurity(SecurityRequest);
  bool workSecurity(SettingsSecurityPorts);
  void retireSecurity(uint64_t);

 private:
  SecurityView view_{};
  SettingsCode entered_{}, first_{};
  uint64_t sequence_ = 0;
  SecurityAction pending_ = SecurityAction::Back;
  bool gate_ = false, readable_ = true;
  void wipeSecurityCode();
};
static_assert(sizeof(SettingsSecurity) <= 64);
}  // namespace booksync
