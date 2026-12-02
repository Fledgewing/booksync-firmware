#!/bin/bash

set -e

cd "$(dirname "$0")"

case "${1:-}" in
  ""|--ui-only|--booksync-only|--series-only|--booksync-title-only|--booksync-surfaces-only|--booksync-account-only) ;;
  *) echo "Usage: $0 [--ui-only|--booksync-only|--series-only|--booksync-title-only|--booksync-surfaces-only|--booksync-account-only]" >&2; exit 2 ;;
esac

# F37c's 14px Arial-compatible subtitle is a native hinted face, S3 only.
if [[ "${1:-}" == "--booksync-account-only" ]]; then
  "${PYTHON:-python3}" fontconvert.py booksync_account_value_regular 14 --dpi 72 --bw-threshold 8 \
    --monochrome --codepoints-file booksync-ui-codepoints.json --no-default-intervals \
    --additional-intervals 0x0020,0x017F --additional-intervals 0x2000,0x206F \
    ../builtinFonts/source/LiberationSans/LiberationSans-Regular.ttf \
    > ../builtinFonts/booksync_account_value_regular.h.tmp
  mv ../builtinFonts/booksync_account_value_regular.h.tmp ../builtinFonts/booksync_account_value_regular.h
  # C3's 13px origin metadata must not reference the S3 bitmap pool.
  "${PYTHON:-python3}" fontconvert.py booksync_account_meta_compact_regular 13 --dpi 72 --bw-threshold 8 \
    --monochrome --codepoints-file booksync-ui-codepoints.json --no-default-intervals \
    --additional-intervals 0x0020,0x00FF --additional-intervals 0x2000,0x203F \
    ../builtinFonts/source/Inter/Inter-Regular.ttf \
    > ../builtinFonts/booksync_account_meta_compact_regular.h.tmp
  mv ../builtinFonts/booksync_account_meta_compact_regular.h.tmp ../builtinFonts/booksync_account_meta_compact_regular.h
  exit 0
fi

# OFL metric-compatible Arial/Helvetica substitute for Library/Series surfaces.
if [[ "${1:-}" == "--booksync-surfaces-only" ]]; then
  for spec in 'surface 18 Regular' 'surface 18 Bold' 'surface_button 15 Bold' 'surface_button_compact 15 Bold' 'surface_caption 12 Regular' 'surface_caption 12 Bold' 'dialog 23 Bold' 'dialog_compact 23 Bold'; do
    read -r role pixels style <<< "$spec"
    name="booksync_${role}_$(echo "$style" | tr '[:upper:]' '[:lower:]')"
    # C3 retains ASCII dialog glyphs; registered UI fallbacks supply punctuation
    # and other scripts. Full surface/dialog faces are gated to S3.
    latin_end=0x017F
    punctuation_end=0x206F
    if [[ "$role" == dialog ]]; then latin_end=0x00FF; punctuation_end=0x203F; fi
    intervals=(--additional-intervals "0x2000,${punctuation_end}")
    if [[ "$role" == dialog_compact ]]; then latin_end=0x007E; intervals=(); fi
    if [[ "$role" == surface_button_compact ]]; then latin_end=0x007E; intervals=(--additional-intervals 0x2039,0x203A); fi
    raster_args=()
    if [[ "$role" == surface_caption ]]; then raster_args=(--monochrome --additional-intervals 0x03B4,0x03B4); fi
    "${PYTHON:-python3}" fontconvert.py "$name" "$pixels" "${raster_args[@]}" --dpi 72 --bw-threshold 8 --codepoints-file booksync-ui-codepoints.json \
      --no-default-intervals --additional-intervals "0x0020,${latin_end}" \
      "${intervals[@]}" \
      "../builtinFonts/source/LiberationSans/LiberationSans-${style}.ttf" \
      > "../builtinFonts/${name}.h.tmp"
    mv "../builtinFonts/${name}.h.tmp" "../builtinFonts/${name}.h"
  done
  exit 0
fi

# BookSync titles use the mockup's 28 CSS pixels, not the retained reader's
# 14pt at 150 DPI (29.17px). Keep reader assets and converter defaults intact.
if [[ "${1:-}" == "--booksync-title-only" ]]; then
  "${PYTHON:-python3}" fontconvert.py booksync_title_bold 14 --dpi 144 --bw-threshold 8 --codepoints-file booksync-ui-codepoints.json \
    --no-default-intervals --additional-intervals 0x0020,0x017F \
    --additional-intervals 0x2000,0x206F \
    ../builtinFonts/source/Bitter/Bitter-Bold.ttf \
    > ../builtinFonts/booksync_title_bold.h.tmp
  mv ../builtinFonts/booksync_title_bold.h.tmp ../builtinFonts/booksync_title_bold.h
  # The same C3 binary serves older X4 serif screens. Keep their English
  # titles at 28px too; registered UI fallbacks supply other characters.
  "${PYTHON:-python3}" fontconvert.py booksync_title_compact_bold 14 --dpi 144 --bw-threshold 8 --codepoints-file booksync-ui-codepoints.json \
    --no-default-intervals --additional-intervals 0x0020,0x007E \
    ../builtinFonts/source/Bitter/Bitter-Bold.ttf \
    > ../builtinFonts/booksync_title_compact_bold.h.tmp
  mv ../builtinFonts/booksync_title_compact_bold.h.tmp ../builtinFonts/booksync_title_compact_bold.h
  # Word's CSS role is regular 24px. Calibrate the licensed serif's width
  # separately from bold screen headings; retain reader font assets.
  "${PYTHON:-python3}" fontconvert.py booksync_serif_regular 24 --dpi 72 --bw-threshold 8 --codepoints-file booksync-ui-codepoints.json --horizontal-scale 0.94 \
    --no-default-intervals --additional-intervals 0x0020,0x017F \
    --additional-intervals 0x2000,0x206F \
    ../builtinFonts/source/Bitter/Bitter-UIRegular.ttf \
    > ../builtinFonts/booksync_serif_regular.h.tmp
  mv ../builtinFonts/booksync_serif_regular.h.tmp ../builtinFonts/booksync_serif_regular.h
  exit 0
fi

# FK compact UI faces reuse the retained font source/converter. These are not
# reader-selectable families; only the BookSync presentation registers them.
if [[ "${1:-}" == "--booksync-only" ]]; then
  generate_booksync_face() {
    local role="$1" size="$2" style="$3" dpi="$4"
    local variant="${5:-}" latin_end=0x017F punctuation_end=0x206F
    if [[ "$variant" == _compact ]]; then latin_end=0x00FF; punctuation_end=0x203F; fi
    local name="booksync_${role}${variant}_$(echo "$style" | tr '[:upper:]' '[:lower:]')"
    # Inter's body advances are about 2% wider than Avenir Next. Calibrate
    # outlines and advances together, retaining CSS size and zero tracking.
    local symbol_args=()
    if [[ "$role" == caption || "$role" == micro* || "$role" == widget_count ]]; then symbol_args=(--additional-intervals 0x2248,0x2248); fi
    local width_args=()
    local raster_args=()
    if [[ "$role" == caption || "$role" == value || "$role" == back || "$role" == micro* || "$role" == widget_eyebrow || "$role" == widget_action || "$role" == widget_count ]]; then
      raster_args=(--monochrome --additional-intervals 0x03B4,0x03B4)
    fi
    if [[ "$role" == body ]]; then width_args=(--horizontal-scale 0.98); fi
    "${PYTHON:-python3}" fontconvert.py "$name" "$size" --dpi "$dpi" --bw-threshold 8 --codepoints-file booksync-ui-codepoints.json "${width_args[@]}" "${symbol_args[@]}" "${raster_args[@]}" \
      --no-default-intervals --additional-intervals "0x0020,${latin_end}" \
      --additional-intervals "0x2000,${punctuation_end}" \
      "../builtinFonts/source/Inter/Inter-${style}.ttf" \
      > "../builtinFonts/${name}.h.tmp"
    mv "../builtinFonts/${name}.h.tmp" "../builtinFonts/${name}.h"
  }
  # CSS pixels: 6pt/9pt at 144 DPI are exactly 12px/18px. Retained UI
  # fallback faces supply scripts outside this compact Latin/punctuation set.
  generate_booksync_face micro8 8 Regular 72
  for pixels in 9 10 11 13; do
    generate_booksync_face micro${pixels} "$pixels" Regular 72
    generate_booksync_face micro${pixels} "$pixels" Bold 72
  done
  "${PYTHON:-python3}" fontconvert.py booksync_clock_semibold 34 --dpi 72 --bw-threshold 8 --codepoints-file booksync-ui-codepoints.json \
    --no-default-intervals --additional-intervals 0x0030,0x003A \
    ../builtinFonts/source/Inter/Inter-SemiBold.ttf > ../builtinFonts/booksync_clock_semibold.h
  generate_booksync_face caption 6 Regular 144
  generate_booksync_face caption 6 Bold 144
  generate_booksync_face body 9 Regular 144
  generate_booksync_face body 9 Bold 144
  generate_booksync_face label 16 Bold 72
  generate_booksync_face widget_label 15 Bold 72
  generate_booksync_face widget_title 21 Bold 72
  generate_booksync_face widget_eyebrow 11 SemiBold 72
  generate_booksync_face widget_action 12 SemiBold 72
  generate_booksync_face widget_count 10 SemiBold 72
  generate_booksync_face row 17 Bold 72
  generate_booksync_face back 14 Bold 72
  generate_booksync_face value 7 Regular 144
  # C3 keeps Latin-1 at native role metrics. Extended Latin uses the existing
  # registered UI fallback, instead of duplicating its glyphs in every role.
  generate_booksync_face caption 6 Regular 144 _compact
  generate_booksync_face caption 6 Bold 144 _compact
  generate_booksync_face body 9 Regular 144 _compact
  generate_booksync_face body 9 Bold 144 _compact
  generate_booksync_face label 16 Bold 72 _compact
  generate_booksync_face value 7 Regular 144 _compact
  generate_booksync_face row 17 Bold 72 _compact
  generate_booksync_face back 14 Bold 72 _compact

  exit 0
fi

SYMBOLS_FONT="../builtinFonts/source/NotoSymbols/NotoSansSymbols-Regular.ttf"
PHM_FONT="../builtinFonts/source/NotoSansCJKsc/NotoSansCJKsc-Regular.otf"

# Additional Unicode intervals to include beyond the default Latin/Cyrillic/math set.
# 0x2669-0x266F: Music notes and accidentals (♩♪♫♬♭♮♯)
# 0x03BB: Greek lambda (λ)
# 0x0410-0x0414, 0x0418, 0x041B, 0x041D-0x0423, 0x0425, 0x0427,
# 0x042B-0x042C, 0x042E-0x0432, 0x0434-0x0435, 0x0437, 0x043A,
# 0x043D-0x043E, 0x0440, 0x0442, 0x0446, 0x044C, 0x044E: Cyrillic subset
# 0x2113: Script small l (ℓ)
COMMON_FALLBACK_INTERVALS=(
  --additional-intervals 0x03BB,0x03BB
  --additional-intervals 0x0410,0x0414
  --additional-intervals 0x0418,0x0418
  --additional-intervals 0x041B,0x041B
  --additional-intervals 0x041D,0x0423
  --additional-intervals 0x0425,0x0425
  --additional-intervals 0x0427,0x0427
  --additional-intervals 0x042B,0x042C
  --additional-intervals 0x042E,0x0432
  --additional-intervals 0x0434,0x0435
  --additional-intervals 0x0437,0x0437
  --additional-intervals 0x043A,0x043A
  --additional-intervals 0x043D,0x043E
  --additional-intervals 0x0440,0x0440
  --additional-intervals 0x0442,0x0442
  --additional-intervals 0x0446,0x0446
  --additional-intervals 0x044C,0x044C
  --additional-intervals 0x044E,0x044E
  --additional-intervals 0x2113,0x2113
)

MUSIC_SYMBOL_INTERVALS=(
  --additional-intervals 0x2669,0x266F
)

READING_FALLBACK_INTERVALS=(
  "${COMMON_FALLBACK_INTERVALS[@]}"
  "${MUSIC_SYMBOL_INTERVALS[@]}"
)

# CJK for PHM
PHM_INTERVALS=(
  --additional-intervals 0x4F1A,0x4F1A
  --additional-intervals 0x53BB,0x53BB
  --additional-intervals 0x5458,0x5458
  --additional-intervals 0x59DA,0x59DA
  --additional-intervals 0x5B98,0x5B98
  --additional-intervals 0x5BA4,0x5BA4
  --additional-intervals 0x5E26,0x5E26
  --additional-intervals 0x6211,0x6211
  --additional-intervals 0x62C9,0x62C9
  --additional-intervals 0x653E,0x653E
  --additional-intervals 0x6746,0x677F
  --additional-intervals 0x7532,0x7532
  --additional-intervals 0x7684,0x7684
  --additional-intervals 0x8BAE,0x8BAE
  --additional-intervals 0x8BF7,0x8BF7
  --additional-intervals 0x91CA,0x91CA
)

CHAREINK_FALLBACK_RANGES=(
  0x03BB,0x03BB
  0x0410,0x0414
  0x0418,0x0418
  0x041B,0x041B
  0x041D,0x0423
  0x0425,0x0425
  0x0427,0x0427
  0x042B,0x042C
  0x042E,0x0432
  0x0434,0x0435
  0x0437,0x0437
  0x043A,0x043A
  0x043D,0x043E
  0x0440,0x0440
  0x0442,0x0442
  0x0446,0x0446
  0x044C,0x044C
  0x044E,0x044E
  0x2113,0x2113
)

SYMBOL_FALLBACK_RANGES=(
  0x2669,0x266F
)

# CJK for PHM
PHM_FALLBACK_RANGES=(
  0x4F1A,0x4F1A
  0x53BB,0x53BB
  0x5458,0x5458
  0x59DA,0x59DA
  0x5B98,0x5B98
  0x5BA4,0x5BA4
  0x5E26,0x5E26
  0x6211,0x6211
  0x62C9,0x62C9
  0x653E,0x653E
  0x6746,0x677F
  0x7532,0x7532
  0x7684,0x7684
  0x8BAE,0x8BAE
  0x8BF7,0x8BF7
  0x91CA,0x91CA
)

READING_FONT_SIZES=(10 12 14 16)
READING_FONT_STYLES=("Regular" "Bold" "Italic" "BoldItalic")
READING_FONT_RENDER_ARGS=(--2bit --compress --pnum --darken-aa --zopfli)

font_include_args() {
  local face_index="$1"
  shift
  for range in "$@"; do
    printf '%s\n' --font-include-intervals "${face_index}:${range}"
  done
}

generate_family() {
  local family_name="$1"
  local source_dir="$2"
  local source_prefix="$3"
  local use_chareink_common_fallback="$4"

  for size in ${READING_FONT_SIZES[@]}; do
    for style in ${READING_FONT_STYLES[@]}; do
      local style_lower
      style_lower="$(echo $style | tr '[:upper:]' '[:lower:]')"
      local font_name="${family_name}_${size}_${style_lower}"
      local font_path="../builtinFonts/source/${source_dir}/${source_prefix}-${style}.ttf"
      local output_path="../builtinFonts/${font_name}.h"
      local font_stack=("$font_path")
      local interval_args=("${READING_FALLBACK_INTERVALS[@]}")
      local include_args=()

      if [[ "$use_chareink_common_fallback" == "yes" ]]; then
        font_stack+=("../builtinFonts/source/ChareInk7/ChareInk7-${style}.ttf")
        include_args+=($(font_include_args $(( ${#font_stack[@]} - 1 )) "${CHAREINK_FALLBACK_RANGES[@]}"))
      fi
      font_stack+=("$SYMBOLS_FONT")
      include_args+=($(font_include_args $(( ${#font_stack[@]} - 1 )) "${SYMBOL_FALLBACK_RANGES[@]}"))

      if [[ "$style" == "Regular" ]]; then
        interval_args+=("${PHM_INTERVALS[@]}")
        font_stack+=("$PHM_FONT")
        include_args+=($(font_include_args $(( ${#font_stack[@]} - 1 )) "${PHM_FALLBACK_RANGES[@]}"))
      fi

      python fontconvert.py $font_name $size "${font_stack[@]}" "${interval_args[@]}" "${include_args[@]}" "${READING_FONT_RENDER_ARGS[@]}" > $output_path
      echo "Generated $output_path"
    done
  done
}

generate_reading_fonts() {
  echo "Generating built-in reading fonts..."
  generate_family lexenddeca LexendDeca LexendDeca yes
  generate_family bitter Bitter Bitter yes
  echo ""
  echo "Built-in reading fonts complete."
  echo ""
}

if [[ "${1:-}" != "--ui-only" && "${1:-}" != "--series-only" ]]; then
  # Built-in reader fonts retain the PHM fallback ranges, but exclude emoticons.
  generate_reading_fonts

  # Shared fixed-size UI symbols
  bash ./generate-ui-symbols.sh
fi

# UI Font - Inter

UI_FONT_SIZES=(10 12)
UI_FONT_STYLES=("Regular" "Bold")
# Azerbaijani schwa lies outside the default Latin ranges. Only the UI stack
# needs this extra coverage; leave the built-in reading fonts unchanged.
AZERBAIJANI_INTERVALS=(
  --additional-intervals 0x018F,0x018F
  --additional-intervals 0x0259,0x0259
)

# Arabic glyphs for UI text (menus, file browser titles). The built-in fonts
# must cover the *output* of MiniBidi's do_shape() — contextual presentation
# forms — not base letters, or shaped UI text silently drops glyphs.
# Curated for firmware-size budget: core Arabic (Presentation Forms-B,
# incl. the Lam-Alef ligature forms) plus the Farsi/Urdu extra letters'
# Presentation Forms-A blocks, the few characters shaping leaves at their
# base codepoint, Arabic punctuation, both digit sets, and marks used by the
# shipped Persian UI. Additional harakat and Sindhi/Pashto/Kurdish forms
# remain in the SD-card reading fonts.
ARABIC_INTERVALS=(
  --additional-intervals 0x060C,0x060C  # Arabic comma
  --additional-intervals 0x061B,0x061B  # Arabic semicolon
  --additional-intervals 0x061F,0x061F  # Arabic question mark
  --additional-intervals 0x0621,0x0621  # hamza (non-joining, never shaped)
  --additional-intervals 0x0640,0x0640  # tatweel
  --additional-intervals 0x064B,0x064B  # fathatan
  --additional-intervals 0x0650,0x0650  # kasra
  --additional-intervals 0x0654,0x0654  # combining hamza above (Persian)
  --additional-intervals 0x0660,0x0669  # Arabic-Indic digits
  --additional-intervals 0x066A,0x066A  # Arabic percent sign
  --additional-intervals 0x06BA,0x06BA  # noon ghunna base (initial/medial keep base cp)
  --additional-intervals 0x06D4,0x06D4  # Urdu full stop
  --additional-intervals 0x06F0,0x06F9  # extended Arabic-Indic digits (Farsi/Urdu)
  --additional-intervals 0xFB56,0xFB59  # peh (Farsi)
  --additional-intervals 0xFB66,0xFB69  # tteh (Urdu)
  --additional-intervals 0xFB7A,0xFB7D  # tcheh (Farsi)
  --additional-intervals 0xFB88,0xFB95  # ddal, jeh, rreh (Urdu), keheh, gaf (Farsi/Urdu)
  --additional-intervals 0xFB9E,0xFB9F  # noon ghunna isolated/final (Urdu)
  --additional-intervals 0xFBA6,0xFBB1  # heh goal, heh doachashmee, yeh barree(+hamza) (Urdu)
  --additional-intervals 0xFBFC,0xFBFF  # farsi yeh (Farsi/Urdu)
  --additional-intervals 0xFE80,0xFEFC  # Presentation Forms-B: core Arabic + Lam-Alef
)

if [[ "${1:-}" != "--series-only" ]]; then
for size in ${UI_FONT_SIZES[@]}; do
  for style in ${UI_FONT_STYLES[@]}; do
    font_name="inter_${size}_$(echo $style | tr '[:upper:]' '[:lower:]')"
    font_path="../builtinFonts/source/Inter/Inter-${style}.ttf"
    hebrew_path="../builtinFonts/source/IBMPlexSansHebrew/IBMPlexSansHebrew-${style}.ttf"
    arabic_path="../builtinFonts/source/NotoSansArabic/NotoSansArabic-${style}.ttf"
    output_path="../builtinFonts/${font_name}.h"
    python fontconvert.py $font_name $size $font_path $hebrew_path $arabic_path \
      --additional-intervals 0x05D0,0x05EA "${AZERBAIJANI_INTERVALS[@]}" "${ARABIC_INTERVALS[@]}" > $output_path
    echo "Generated $output_path"
  done
done

# Small UI Font - Inter

python fontconvert.py inter_8_regular 8 \
  ../builtinFonts/source/Inter/Inter-Regular.ttf \
  ../builtinFonts/source/IBMPlexSansHebrew/IBMPlexSansHebrew-Regular.ttf \
  ../builtinFonts/source/NotoSansArabic/NotoSansArabic-Regular.ttf \
  --additional-intervals 0x05D0,0x05EA "${AZERBAIJANI_INTERVALS[@]}" "${ARABIC_INTERVALS[@]}" > ../builtinFonts/inter_8_regular.h

echo ""
fi

# Compact statistics face: numeric-only, no reader/font preference changes.
python fontconvert.py inter_16_numbers 16 ../builtinFonts/source/Inter/Inter-Bold.ttf \
  --no-default-intervals --additional-intervals 0x30,0x39 > ../builtinFonts/inter_16_numbers.h

echo "Running compression verification..."
python verify_compression.py ../builtinFonts/
