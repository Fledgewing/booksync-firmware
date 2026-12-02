# #125 state, stale-label and focus corrections

Reviewed the independent combo2 audit and all 12-01 acceptance additions.
Before head: 6af05e2d5ad403685a67055a75501ab8850b5f10. Pinned source: Orbify
c8c514c5feb7a77d5e68748cb1677024d670465d, mockups.html and its linked F40w
specimens. The F40w screens contain no full-size empty/off/error state widget;
those states are specified in compact data-state strips. The actual sentence
span computes to 12px regular, 18px line-height. Headings and explanatory notes
outside those sentences are annotations, not device content. Classic Light's
main No frontlight state is explicitly drawn at full size and remains unchanged.

- Statistics fallbacks used the large general paragraph font. Battery/Word
  fallbacks also fell through legacy scaling to Body18. All widget state
  sentences now use the existing Caption12 regular face with the shared
  positioned text-run renderer (avoiding cumulative per-glyph rounding), with at
  most quarter-pixel negative tracking only where needed to retain the complete
  sentence at its original 12px height, including
  Canvas state labels. Statistics retain their existing outer text clip; the
  state painter does not nest another clip. Shared message geometry spans the
  card above Retry instead of reserving a narrow text column beside it.
- Expanded Year stale age used three legacy line-heights from the tile top,
  colliding with the value. It now occupies the clear y78 caption row between
  the summary and month labels. Year/month fixture captures share this painter.
- Classic Dust gives both Open and Next the existing shared WidgetAction
  contour. Expanded Year keeps the shared card contour when selected. A
  dedicated expanded-target capture selects that tile while retaining the same
  spatial page; normal unselected tiles are not falsely outlined.

Focused regressions compare complete state ink against independently painted
12px regular references, check separate expanded value/age ink bands, both Dust
contours, and the selected expanded Year's own contour. No renderer guard or
boundary contract is weakened. No new font assets, heap allocations, backend
calls or device access. Native text/reference fixtures remain simulator-only.

Before evidence is retained at
`~/booksync-review/captures/pr125-6af-before-state-fixes/` and the reviewer's
`~/booksync-review/captures/combo2/audit/crops/125-*.png`.
New gallery and per-item before/after crops are written under
`~/booksync-review/captures/all/pr125/` after final-head captures. These records
supersede prior blanket state-wrap/focus match claims; statuses come from the
new images under the full acceptance rules, including weight and size.

Future hardware verification (not performed): on X4 Pro and Classic open each
empty/off/unsupported/error widget; check a complete, legible single state line
and Retry below it. Inspect expanded Year with saved age and select it on
Classic; inspect both Dust button contours and normal Open/Next navigation.
Repeat X3 Home button navigation. No cache reset required.
