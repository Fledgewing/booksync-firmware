// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/Sleep.h"
namespace booksync {
SleepExtraLayout sleepExtraLayout(SleepExtraStyle style, int height, bool twoLines) {
  SleepExtraLayout out;
  if (style == SleepExtraStyle::Bar) out.bandHeight = height * (twoLines ? 10 : 7) / 100;
  out.vertical = style == SleepExtraStyle::Left || style == SleepExtraStyle::Right;
  out.batteryTop = style == SleepExtraStyle::Bottom;
  out.batteryRight = style == SleepExtraStyle::Left;
  return out;
}
SleepExtras boundedSleepExtras(SleepExtras extras) {
  unsigned offset = 0, count = 0;
  while (offset < extras.text.size() && extras.text[offset] && count < 60) {
    const auto lead = static_cast<uint8_t>(extras.text[offset]);
    unsigned width = lead < 0x80                    ? 1
                     : lead >= 0xc2 && lead <= 0xdf ? 2
                     : lead >= 0xe0 && lead <= 0xef ? 3
                     : lead >= 0xf0 && lead <= 0xf4 ? 4
                                                    : 0;
    if (!width || offset + width >= extras.text.size()) break;
    bool wellFormed = true;
    for (unsigned i = 1; i < width; ++i)
      if ((static_cast<uint8_t>(extras.text[offset + i]) & 0xc0) != 0x80) wellFormed = false;
    if (width >= 3) {
      const auto second = static_cast<uint8_t>(extras.text[offset + 1]);
      if ((lead == 0xe0 && second < 0xa0) || (lead == 0xed && second >= 0xa0) || (lead == 0xf0 && second < 0x90) ||
          (lead == 0xf4 && second >= 0x90))
        wellFormed = false;
    }
    if (!wellFormed) break;
    offset += width;
    ++count;
  }
  extras.text[offset] = 0;
  return extras;
}

void SleepPresentation::adoptSleep(const Library& library) { cached_ = library.sleepView(); }
bool SleepPresentation::retainNative(uint64_t generation) const {
  return generation && cached_.generation == generation && cached_.captured;
}
void SleepPresentation::retireSleepPresentation() { cached_ = {}; }
}  // namespace booksync
