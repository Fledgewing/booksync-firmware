// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Updates.h"
namespace booksync {
// Main-loop composition only. Clear while rendering is excluded, before the
// owner is freed. Product UI sees only Library's bounded values/commands.
struct UpdateBinding {
  void* context = nullptr;
  UpdateView (*view)(void*) = nullptr;
  bool (*command)(void*, UpdateRequest) = nullptr;
};
void bindUpdates(UpdateBinding);
}  // namespace booksync
