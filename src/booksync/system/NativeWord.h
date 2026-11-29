// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <memory>

#include "activities/Activity.h"
#include "booksync/services/WordWorker.h"
namespace booksync {
std::unique_ptr<Activity> createNativeWordLookup(GfxRenderer&, MappedInputManager&, std::unique_ptr<NativeWordRequest>);
}  // namespace booksync
