#pragma once
#include "booksync/interface/Commands.h"
#include "booksync/interface/SettingsSecurity.h"
namespace booksync {
struct SettingsSecurityAccess {
  void* context = nullptr;
  SecurityView (*read)(void*) = nullptr;
  CommandStatus (*action)(void*, SecurityRequest) = nullptr;
};
inline void bindSettingsAuthorization(bool (*)()) {}
inline void bindSettingsSecurityAccess(SettingsSecurityAccess) {}
}  // namespace booksync
