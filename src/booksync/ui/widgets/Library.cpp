// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Library.h"
namespace booksync::widgets {
bool LibraryCard::libraryTarget(WidgetBox box, uint8_t targetIndex, WidgetCell& cell) const {
  if (box.textOnly || box.width < 180 || box.height < 100) return false;
  if (!targetIndex) {
    cell = {0, 0, box.width, box.height};
    return true;
  }
  if (box.width < 360 || box.height < 210 || targetIndex > 3) return false;
  const int width = (box.width - 48) / 3;
  cell = {12 + (targetIndex - 1) * (width + 12), box.height - 64, width, 50};
  return true;
}
uint8_t LibraryCard::hitLibrary(WidgetBox box, int x, int y) const {
  if (x < 0 || y < 0 || x >= box.width || y >= box.height) return 255;
  WidgetCell cell;
  for (uint8_t i = 1; i <= 3; ++i)
    if (libraryTarget(box, i, cell) && x >= cell.x && x < cell.x + cell.width && y >= cell.y &&
        y < cell.y + cell.height)
      return i;
  return libraryTarget(box, 0, cell) ? 0 : 255;
}
void LibraryCard::paint(Canvas& paintCanvas, const LibraryWidgetValues& summaryValue, WidgetBox box, uint8_t selected,
                        WidgetState checked) const {
  CollectionWidgetState paintState = summaryValue.state;
  if (checked != WidgetState::Known && checked != WidgetState::Empty) {
    paintState = checked == WidgetState::Error         ? CollectionWidgetState::Error
                 : checked == WidgetState::Oversize    ? CollectionWidgetState::Oversize
                 : checked == WidgetState::Off         ? CollectionWidgetState::Off
                 : checked == WidgetState::Unsupported ? CollectionWidgetState::Unsupported
                                                       : CollectionWidgetState::NotSaved;
  }
  paintCanvas.clear();
  if (box.textOnly || box.width < 180 || box.height < 100 || box.line <= 0) return;
  paintCanvas.border({0, 0, box.width, box.height}, true, 1, 9);

  paintCanvas.text({12, 10, summaryValue.stale ? box.width - 152 : box.width - 24, 20}, Label::LibraryTitle, true, true);
  const bool hasCounts = paintState == CollectionWidgetState::Ready || paintState == CollectionWidgetState::Empty;
  if (!hasCounts) {
    Label message = Label::LibraryNotSaved;
    if (paintState == CollectionWidgetState::Off) message = Label::Off;
    if (paintState == CollectionWidgetState::Unsupported) message = Label::Unsupported;
    if (paintState == CollectionWidgetState::Error) message = Label::Error;
    if (paintState == CollectionWidgetState::Oversize) message = Label::OversizedData;
    const bool widgetDataFailure =
        paintState == CollectionWidgetState::Error || paintState == CollectionWidgetState::Oversize;
    paintCanvas.text({12, 36, box.width - 24, 40}, message, true);
    if (widgetDataFailure) paintCanvas.text({box.width - 76, box.height - 28, 64, 20}, Label::Retry, true, true);
    return;
  }
  const bool expanded = box.width >= 360 && box.height >= 210;
  const int half = (box.width - 32) / 2;
  const int numberY = expanded ? 42 : 31;
  const int numberHeight = expanded ? 44 : 32;
  if (paintState == CollectionWidgetState::Empty) {
    paintCanvas.text({12, numberY, box.width - 24, 44}, Label::LibraryEmpty, true);
  } else if (!summaryValue.booksKnown && !summaryValue.onCardKnown) {
    paintCanvas.text({12, numberY, box.width - 24, 44}, Label::LibraryNotSaved, true);
  } else {
    const bool bothCounts = summaryValue.booksKnown && summaryValue.onCardKnown;
    if (summaryValue.booksKnown) {
      paintCanvas.text({12, numberY, half, numberHeight}, Label::LibraryBooksNumber, true, true, summaryValue.books, true);
      paintCanvas.commands[paintCanvas.count - 1].scale = expanded ? 384 : 256;
      paintCanvas.microText({12, expanded ? 90 : 63, half, 17}, Label::LibraryBooksCaption, true, summaryValue.books,
                            summaryValue.booksKnown);
    }
    if (summaryValue.onCardKnown) {
      const int x = bothCounts ? 32 + half : 12;
      paintCanvas.text({x, numberY, bothCounts ? half - 12 : box.width - 24, numberHeight}, Label::OnCardNumber, true, true,
                  summaryValue.onCard, true);
      paintCanvas.commands[paintCanvas.count - 1].scale = expanded ? 384 : 256;
      paintCanvas.microText({x, expanded ? 90 : 63, bothCounts ? half - 12 : box.width - 24, 17}, Label::OnCardCaption,
                       true);
    }
    if (bothCounts) paintCanvas.fill({box.width / 2 + 5, expanded ? 44 : 32, 1, expanded ? 58 : 44}, true);
  }
  const int storageY = expanded ? 113 : box.height - 26;
  // Reserve the complete storage caption before allocating the progress track.
  // Unknown storage has no track: an empty track would imply known free space.
  const int captionWidth =
      summaryValue.storageKnown ? (summaryValue.freeBytes < 1000000000000ULL ? 50 : 88) : box.width - 24;
  if (summaryValue.storageKnown) {
    const int barWidth = box.width - captionWidth - 26;
    paintCanvas.border({12, storageY + 5, barWidth, 5}, true);
    paintCanvas.fill({12, storageY + 5, barWidth * summaryValue.storageUsedPercent / 100, 5}, true);
  }
  paintCanvas.microText({box.width - captionWidth - 8, storageY, captionWidth, 22}, Label::StorageFree, true,
                   summaryValue.freeBytes, summaryValue.storageKnown);
  if (summaryValue.stale)
    paintCanvas.microText({box.width - 134, 11, 122, 20}, summaryValue.ageKnown ? Label::SavedAge : Label::SavedUnknown,
                     true, summaryValue.ageDays);
  else {
    paintCanvas.books({box.width - 33, 9, 21, 21});
  }
  if (expanded) {
    constexpr Label links[] = {Label::AuthorsLink, Label::SeriesLink, Label::CollectionsLink};
    for (uint8_t i = 1; i <= 3; ++i) {
      WidgetCell cell;
      if (!libraryTarget(box, i, cell)) continue;
      paintCanvas.border({cell.x, cell.y, cell.width, cell.height}, true, selected == i ? 2 : 1, 23);
      if (!box.touch) paintCanvas.border({cell.x - 4, cell.y - 4, cell.width + 8, cell.height + 8}, true, 2, 27);
      paintCanvas.text({cell.x + 9, cell.y + 17, cell.width - 18, 20}, links[i - 1], true, true);
    }
  }
}
}  // namespace booksync::widgets
