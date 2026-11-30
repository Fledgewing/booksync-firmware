// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateEmbedded.h"
#ifdef BOOKSYNC_UPDATE_DESCRIPTOR_BUILD
#include "UpdateDescriptorBytes.h"
#else
#define BOOKSYNC_UPDATE_DESCRIPTOR_BYTES 0
#endif
// Immutable flash bytes covered by the artifact's existing whole-image signature.
extern "C" const uint8_t booksync_update_descriptor[booksync::update::descriptorBytes] = {
    BOOKSYNC_UPDATE_DESCRIPTOR_BYTES};
namespace booksync::update {
bool embeddedDescriptor(Descriptor& out) {
  return decodeDescriptor(booksync_update_descriptor, sizeof(booksync_update_descriptor), out);
}
}  // namespace booksync::update
