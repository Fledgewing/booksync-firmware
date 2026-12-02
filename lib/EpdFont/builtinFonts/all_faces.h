#pragma once

#include <builtinFonts/ui_symbols_10.h>

#if !CROSSINK_SCALABLE_FONTS
// Built-in reading fonts retain the PHM fallback ranges but exclude emoticons.
#include <builtinFonts/bitter_10_bold.h>
#include <builtinFonts/bitter_10_bolditalic.h>
#include <builtinFonts/bitter_10_italic.h>
#include <builtinFonts/bitter_10_regular.h>
#include <builtinFonts/bitter_12_bold.h>
#include <builtinFonts/bitter_12_bolditalic.h>
#include <builtinFonts/bitter_12_italic.h>
#include <builtinFonts/bitter_12_regular.h>
#include <builtinFonts/bitter_14_bold.h>
#include <builtinFonts/bitter_14_bolditalic.h>
#include <builtinFonts/bitter_14_italic.h>
#include <builtinFonts/bitter_14_regular.h>
#include <builtinFonts/bitter_16_bold.h>
#include <builtinFonts/bitter_16_bolditalic.h>
#include <builtinFonts/bitter_16_italic.h>
#include <builtinFonts/bitter_16_regular.h>
#include <builtinFonts/lexenddeca_10_bold.h>
#include <builtinFonts/lexenddeca_10_bolditalic.h>
#include <builtinFonts/lexenddeca_10_italic.h>
#include <builtinFonts/lexenddeca_10_regular.h>
#include <builtinFonts/lexenddeca_12_bold.h>
#include <builtinFonts/lexenddeca_12_bolditalic.h>
#include <builtinFonts/lexenddeca_12_italic.h>
#include <builtinFonts/lexenddeca_12_regular.h>
#include <builtinFonts/lexenddeca_14_bold.h>
#include <builtinFonts/lexenddeca_14_bolditalic.h>
#include <builtinFonts/lexenddeca_14_italic.h>
#include <builtinFonts/lexenddeca_14_regular.h>
#include <builtinFonts/lexenddeca_16_bold.h>
#include <builtinFonts/lexenddeca_16_bolditalic.h>
#include <builtinFonts/lexenddeca_16_italic.h>
#include <builtinFonts/lexenddeca_16_regular.h>

#endif

// UI fonts - no emoji or PHM variants.
#include <builtinFonts/inter_10_bold.h>
#include <builtinFonts/inter_10_regular.h>
#include <builtinFonts/inter_12_bold.h>
#include <builtinFonts/inter_12_regular.h>
#include <builtinFonts/inter_8_regular.h>

#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
#include <builtinFonts/booksync_caption_compact_regular.h>
#include <builtinFonts/booksync_caption_compact_bold.h>
#include <builtinFonts/booksync_body_compact_regular.h>
#include <builtinFonts/booksync_row_compact_bold.h>
#include <builtinFonts/booksync_back_compact_bold.h>
#include <builtinFonts/booksync_title_compact_bold.h>
#include <builtinFonts/booksync_surface_button_compact_bold.h>
#include <builtinFonts/booksync_body_compact_bold.h>
#include <builtinFonts/booksync_label_compact_bold.h>
#include <builtinFonts/booksync_value_compact_regular.h>
#include <builtinFonts/booksync_account_meta_compact_regular.h>

#else
#include <builtinFonts/booksync_caption_regular.h>
#include <builtinFonts/booksync_caption_bold.h>
#include <builtinFonts/booksync_body_regular.h>
#include <builtinFonts/booksync_body_bold.h>
#include <builtinFonts/booksync_label_bold.h>
#include <builtinFonts/booksync_value_regular.h>

#endif

#if CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
#include <builtinFonts/booksync_dialog_compact_bold.h>
#else
#include <builtinFonts/booksync_dialog_bold.h>
#include <builtinFonts/booksync_row_bold.h>
#include <builtinFonts/booksync_back_bold.h>
#include <builtinFonts/booksync_account_value_regular.h>
#include <builtinFonts/booksync_surface_caption_regular.h>
#include <builtinFonts/booksync_surface_caption_bold.h>
#include <builtinFonts/booksync_surface_regular.h>
#include <builtinFonts/booksync_surface_bold.h>
#include <builtinFonts/booksync_surface_button_bold.h>
#include <builtinFonts/booksync_title_bold.h>
#include <builtinFonts/booksync_serif_regular.h>
#include <builtinFonts/booksync_widget_label_bold.h>
#include <builtinFonts/booksync_widget_title_bold.h>
#include <builtinFonts/booksync_widget_eyebrow_semibold.h>
#include <builtinFonts/booksync_widget_action_semibold.h>
#endif

#if !CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS
#include <builtinFonts/booksync_micro8_regular.h>
#include <builtinFonts/booksync_micro9_regular.h>
#include <builtinFonts/booksync_micro9_bold.h>
#include <builtinFonts/booksync_micro10_regular.h>
#include <builtinFonts/booksync_micro10_bold.h>
#include <builtinFonts/booksync_micro11_regular.h>
#include <builtinFonts/booksync_micro11_bold.h>
#include <builtinFonts/booksync_micro13_regular.h>
#include <builtinFonts/booksync_micro13_bold.h>
#include <builtinFonts/booksync_clock_semibold.h>
#include <builtinFonts/booksync_widget_count_semibold.h>
#endif
