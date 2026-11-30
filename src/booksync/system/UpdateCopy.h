// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <I18nKeys.h>

#include "booksync/interface/Updates.h"
namespace booksync {
struct UpdateCopy {
  StrId cap, title, body;
  StrId actions[2];
  uint8_t count;
  int8_t primary;
  bool formatted;
};
const UpdateCopy& updateCopy(UpdateScreen);
}  // namespace booksync
