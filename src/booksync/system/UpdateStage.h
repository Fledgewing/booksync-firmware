// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "UpdateProof.h"
namespace booksync::update {
// A cached selection is never authority: resuming requires the actual staged
// image, root/signature/board/layout and current F32 admission to pass again.
class UpdateStage final {
 public:
  bool loadRelease(Feed::Release&);
  bool saveRelease(const Feed::Release&);

 private:
  static bool valid(FsFile&, void*);
  uint8_t bytes_[936]{};
};
static_assert(sizeof(UpdateStage) <= 1024);
}  // namespace booksync::update
