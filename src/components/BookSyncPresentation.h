// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <GfxRenderer.h>

#include "TouchActionButtons.h"

// Presentation only: callers supply translated labels and cached values. No
// Library/device-status reads, storage, allocations, or second framebuffer.
namespace BookSyncPresentation {
// One layout standard for every BookSync screen (X3 and X4 family share it).
// Physical pixels; touch targets come from DeviceMetrics::target().
constexpr int kScreenTopGap = 24;    // bezel-safe gap above every native header
constexpr int kHeaderPixels = 66;    // Back alone, then a rule; the page title leads the content
constexpr int kContentGap = 16;      // rule to first content line
constexpr int kMarginPixels = 18;    // left/right content margin
constexpr int kRowPixels = 62;       // list rows and settings rows
constexpr int kActionGap = 14;       // between stacked/side-by-side buttons
constexpr int kBackLinkPixels = 92;  // surface "‹ Back" tap width (matches the capsule)
// Smallest text drawn on list/library surfaces. Below this the thin pixel
// faces lose contrast on e-ink; captions use at least this. Home widgets keep
// their approved mockup sizes.
constexpr int kMinTextPixels = 16;
enum class Type : uint8_t {
  Title,
  Body,
  Label,
  Value,
  Caption,
  Section,
  Brand,
  SurfaceTitle,
  Button,
  Back,
  Dialog,
  Serif,
  WidgetLabel,
  SurfaceButton,
  WidgetTitle,
  WidgetAction,
  WidgetEyebrow,
  Clock,
  WidgetCount,
  CoverCaption,
  // Arm's-length display text (34 px bold cap): Home numbers, the clock and
  // page titles. ASCII on the X3 compact face; others fall back to UI_12.
  Display
};
struct Frame {
  Rect area;
  bool touch;
  bool textDevice;
  // Absolute usable boundaries; the design canvas itself starts at panel zero.
  int16_t safeTop = 0, safeRight = 0, safeBottom = 0, safeLeft = 0;
  uint8_t footerPixels = 50;
  bool surface = false;
  bool navigationFooter = false;
  // 0.11 physical-pixel spacing, identical on X3 and the X4 family.
  int unit(int value) const { return value; }
  Rect content() const;
  Rect header() const;
  Rect back() const;
  Rect backLink() const;
  Rect icon() const;
  Rect footer() const;
  Rect row(int y, int height = kRowPixels) const;
  TouchActionButtons::Layout actions(int y, uint8_t count, bool stacked = true) const;
};
static_assert(sizeof(Frame) <= 32);
static_assert(sizeof(TouchActionButtons::Layout) <= 96);
Frame frame(const GfxRenderer& renderer, bool touch, bool textDevice);
#ifdef SIMULATOR
// Start an ink-audit frame for screens which do not use the shared header.
void auditFrame(const Frame& frame);
#endif
// CSS semantic weight; measurement and painting must use the same style.
EpdFontFamily::Style weight(Type type);
int font(Type type, bool textDevice = false);
// Compact widget/editor specimens retain hinted pixel faces independently of
// native device screens and their larger text/list spacing.
int widgetFont(Type type);
int lineHeight(Type type, bool textDevice = false);
struct PixelFace {
  int id;
  int sourcePixels;
};
PixelFace sansFace(int pixels, bool surface = false, bool bold = false);
// Adapt legacy UI point sizes once, then draw small roles at their native pixels.
void nativeSmallText(int& font, int& scale, bool bold = false);
bool clockDigits(const char* text);
// CSS section/title/body margins and collapsed paragraph/action spacing.
struct Flow {
  int titleY, bodyY, rowsY, actionsY;
};
Flow flow(const GfxRenderer& renderer, const Frame& frame, const char* title, const char* body, unsigned rows = 0,
          int rowPixels = kRowPixels);
Frame surfaceFrame(const GfxRenderer& renderer, bool touch, bool textDevice);
// Every native screen (settings, Sync Now/Full refresh, account, notices,
// book details) uses this frame: the header starts kScreenTopGap below the
// panel edge so the bezel never clips the Back capsule.
Frame screenFrame(const GfxRenderer& renderer, bool touch, bool textDevice);
constexpr int kSettingsTopMargin = kScreenTopGap;
inline Frame settingsFrame(const GfxRenderer& renderer, bool touch, bool textDevice) {
  return screenFrame(renderer, touch, textDevice);
}
// Settings list rows: bold label, value on the right, divider; finger sized.
constexpr int kSettingsRowPixels = kRowPixels;
// Shared list pager: "<", "page / pages", ">" outlines across bounds.
void pager(const GfxRenderer& renderer, const Frame& frame, Rect bounds, unsigned page, unsigned pages);
Rect dialogBounds(const GfxRenderer& renderer, const Frame& frame, const char* title);
Rect dialogTitle(const Frame& frame, Rect bounds);
Rect dialogAction(const Frame& frame, Rect bounds);
// Reuse the current BW ink mask in-place for modal gray planes; no backup framebuffer.
void dimBackdrop(const GfxRenderer& renderer, Rect area);
// A pre-dithered shadow is a foreground mask too; do not dim it a second time.
bool containsRoundedPixel(Rect bounds, int radius, int x, int y);
void encodePlane(const GfxRenderer& renderer, Rect backdrop, Rect foreground, bool msb, Rect shadow = Rect(),
                 int foregroundRadius = 0, int shadowRadius = 0);
void coverPlaceholder(const GfxRenderer& renderer, Rect bounds, Rect halo = Rect(), bool gray = false);
// Single-line labels ellipsize at a UTF-8 boundary. Paragraphs wrap into the
// supplied container. Both use a bounded 128-byte stack scratch buffer.
void text(const GfxRenderer& renderer, const Frame& frame, Rect container, const char* label, Type type,
          bool centered = false, bool black = true, bool reinforce = false);
int paragraph(const GfxRenderer& renderer, const Frame& frame, Rect container, const char* label,
              Type type = Type::Body);
// Detail bookline uses shared serif/sans faces at 22/16px, without new assets.
void detailText(const GfxRenderer&, const Frame&, Rect, const char*, int pixels, bool centered);
int paragraphHeight(const GfxRenderer& renderer, const Frame& frame, int width, const char* label,
                    Type type = Type::Body);
// Surface headers use the plain Back link; branded account headers keep the capsule.
void backLink(const GfxRenderer& renderer, const Frame& frame);
void header(const GfxRenderer& renderer, const Frame& frame, const char* subtitle, const char* iconLabel = nullptr,
            bool pageTitle = false, const char* backOverride = nullptr, bool backEnabled = true,
            bool disabledBadge = false);
// Same per-screen label API as F36c #74; omitted labels retain account defaults.
void footer(const GfxRenderer& renderer, const Frame& frame, const char* screen, const char* leading = nullptr,
            const char* trailing = nullptr);
// Compact outlined controls retain their shape on every profile. Callers can
// compose outline with their existing wrapped labels; pill uses the kit value face.
void outline(const GfxRenderer& renderer, const Frame& frame, Rect bounds, bool focused = false, bool rounded = true);
void pill(const GfxRenderer& renderer, const Frame& frame, Rect bounds, const char* label, bool focused = false);
// Width that fits a pill's label with side padding, never below `minimum`.
int pillWidth(const GfxRenderer& renderer, const Frame& frame, const char* label, int minimum);
// Shared keyboard text and symbols retain bounded, profile-aware rendering.
enum class KeySymbol : uint8_t { None, Erase, Accept };
void keyboardKey(const GfxRenderer& renderer, const Frame& frame, Rect bounds, const char* label, bool focused = false,
                 KeySymbol symbol = KeySymbol::None);
void backCapsule(const GfxRenderer& renderer, const Frame& frame);
void headerAction(const GfxRenderer& renderer, const Frame& frame, const char* label, bool search = false,
                  bool focused = false);
#ifdef SIMULATOR
using GeometrySink = void (*)(Rect, const char*, bool);
void setGeometrySink(GeometrySink sink);
// Report text drawn outside the kit (Home grid) to the same geometry sink.
void auditText(Rect bounds, const char* label);
#endif
void section(const GfxRenderer& renderer, const Frame& frame, Rect container, const char* label);
void choicePill(const GfxRenderer& renderer, const Frame& frame, Rect bounds, const char* label, const char* value,
                bool focused = false);
void row(const GfxRenderer& renderer, const Frame& frame, Rect bounds, const char* label, const char* value,
         bool focused = false, bool chevron = false, bool selected = false);
// DeviceDefault keeps X3 labels left-aligned and other devices centered.
// Series specimens explicitly opt into centered labels, including any prefix.
enum class ActionAlignment : uint8_t { DeviceDefault, Centered };
// Per-screen label correction; zero preserves the shared baseline and all outlines.
void actionPills(const GfxRenderer& renderer, const Frame& frame, const TouchActionButtons::Layout& layout,
                 const char* const* labels, int primary, int focused,
                 ActionAlignment alignment = ActionAlignment::DeviceDefault, int labelOffsetY = 0,
                 bool specimenFocus = false, bool reinforceLabel = false, int radiusOverride = -1);
void drawActions(const GfxRenderer& renderer, const Frame& frame, const TouchActionButtons::Layout& layout,
                 const char* const* labels, int primary, int focused,
                 ActionAlignment alignment = ActionAlignment::DeviceDefault, bool specimenFocus = false);
}  // namespace BookSyncPresentation
