# F40w Light and Quick controls

Approved F40w gallery: Light 1×1 on X4 Pro; Quick controls 2×1 on X4 Pro and Classic. X3 does not install either widget. Classic saved Light cards explain the missing hardware. No optional sizes apply.

Library publishes one bounded DeviceWidgetBatch after native work. UI copies the batch once and each renderer consumes values only. No paint path performs I/O, settings writes, native calls or network work. Existing DeviceBridge owns revision-checked absolute commands. Plus/minus use the native panel’s five percent step; off is zero and plus wakes at five. Wi-Fi respects network ownership; Sync submits the existing neutral intent with the current account scope.

Rotation saves the native reader orientation preference. Home retains native portrait geometry; native readers continue to apply their saved orientation on entry. Reader code is unchanged. Retry acknowledges a completed failure without canceling pending native work or replaying a command.

All values use fixed buffers. The projection batch is capped at 128 bytes and drawing structs at 256 bytes. No new heap allocation, store, timer or writer is introduced. Known false values and zero brightness differ from missing samples. Stale values carry saved age; unsupported, off, empty, missing, failed and oversize cards remain isolated from siblings.

Verification: independent projection, state, revision, scope, drawing and host tests; `test/simulator/device_widgets.py` on Pro, Classic and X3; existing `device_bridge.py` verifies the native orientation invariant. Build all three physical environments and measure against the 128 KiB reserve. Native RSS is not ESP32 heap or stack evidence.

Hardware follow-up (no devices accessed): on Pro Home add Light and Quick controls, compare plus/minus with the native light panel, turn light off then plus, toggle Night, and cycle Rotate through four preferences before opening a book. Home remains portrait and the reader uses the saved orientation. On Classic check the four button focus targets and missing Light hardware text. While another network owner is active Wi-Fi remains disabled; no cache reset is needed.

Compact native typography matches the approval: 15-pixel bold headings, 13-pixel control labels, 10-pixel state labels, and a 30-pixel sans light level with an 18-pixel percent suffix. Classic shows No frontlight at 20 pixels and on this reader at 12 pixels. Native glyph advances determine the centered level width, including the complete 0/40/100 and percent cells. Thirty-six independent cases include error/Retry separation and undersized action rejection.
