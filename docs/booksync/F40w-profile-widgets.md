# BookSync Home widget build profiles

X3/default is ESP32-C3 without PSRAM. It builds Continue reading, Book list and Browse. X4 Pro and X4 Classic are ESP32-S3 profiles with PSRAM and retain the approved compact graphical widgets. Native reader behavior, the partition map and the 131,072-byte application reserve are unchanged.

`interface/WidgetBuild.h` defines overridable per-widget compile flags. `widgetBuilt()` is shared by layout admission, the Home editor and the host. The editor filters its established order through that registry; disabled saved instances remain preserved by the layout parser. Provider and paint/input call guards let section collection remove excluded support. The C3 size check rejects excluded renderer class symbols, and a host target links the production widget host with only its three retained renderer files.

The measured C3 image is **6,416,480 bytes**, leaving **137,120 bytes**, or **6,048 bytes above the reserve**. Enabling all graphical support produces **6,532,576 bytes**, leaving only **21,024 bytes** and failing the reserve by **110,048 bytes**. The profile set removes **116,096 image bytes** from that otherwise identical build.

## Omitted X3 widgets

The original slice keeps new widgets off X3. The values below measure additional compiled support on top of the three-widget C3 image, with one flag enabled at a time. They include shared provider/rendering dependencies and **must not be added together**. An entry that fits the remaining margin still has no new X3 face in this slice. Native controls and Library screens remain available independently of Home widget selection.

| Omitted widget | Additional image bytes | Why omitted |
|---|---:|---|
| This week | 22,000 | X4 graphical card; X3 retains its text Home. |
| Reading streak | 22,464 | X4 graphical card; X3 retains its text Home. |
| Year in reading | 23,536 | X4 graphical card; X3 retains its text Home. |
| Monthly reading | 23,248 | X4 graphical card; X3 retains its text Home. |
| Today | 22,464 | X4 graphical card; X3 retains its text Home. |
| Pages read | 22,464 | X4 graphical card; X3 retains its text Home. |
| When you read | 23,520 | X4 graphical card; X3 retains its text Home. |
| Reading records | 23,328 | X4 graphical card; X3 retains its text Home. |
| Reading goal | 23,264 | X4 graphical card; X3 retains its text Home. |
| Finish forecast | 23,536 | X4 graphical card; X3 retains its text Home. |
| Clock / date | 13,712 | X4 graphical card; X3 retains its text Home. |
| Moon phase | 13,728 | X4 graphical card; X3 retains its text Home. |
| Battery | 17,024 | X4 graphical card; X3 retains its text Home. |
| A year ago | 14,064 | X4 graphical card; X3 retains its text Home. |
| Achievements | 8,000 | X4 graphical card; X3 retains its text Home. |
| Gathering dust | 9,392 | X4 graphical card; X3 retains its text Home. |
| Glyph of the day | 13,712 | X4 graphical card; X3 retains its text Home. |
| Word of the day | 5,840 | X4 graphical card; X3 retains its text Home. |
| Reading buddy | 19,920 | X4 graphical card; X3 retains its text Home. |
| Highlight of the day | 13,504 | X4 graphical card; X3 retains its text Home. |
| Sync now | 3,552 | X4 graphical card; X3 retains its text Home. |
| Light | 4,512 | No X3 frontlight; X4 Pro face only. |
| Quick controls | 4,832 | X4 graphical card; X3 retains its text Home. |
| Next stop | 5,520 | X4 graphical card; X3 retains its text Home. |
| Library card | 2,688 | X4 graphical card; X3 retains its text Home. |
| Lists card | 2,720 | X4 graphical card; X3 retains its text Home. |
| Discover | 3,280 | X4 graphical card; X3 retains its text Home. |
| Recommended for you | 2,288 | X4 graphical card; X3 retains its text Home. |

## Measurement evidence

The [machine-readable receipt](F40w-profile-costs.json) records the source head, flags, image sizes and hashes. Measurements use the normal default compiler commands, the same board/SDK/partition settings and eight translation units that consume the widget registry. Each trial relinks their rebuilt objects against an archived copy of the remaining default build. A control with no flag changes reproduces the original firmware **byte for byte**. All 28 single-widget trials and the all-graphical trial have separate ELF, map and image evidence in the local `reports/c3-audit/` review output.

Local physical builds use the firmware size/map/stack checks. Static RAM reports cover linked data/BSS; they do not measure runtime heap, task high-water or PSRAM use. Full host and three-profile simulator validation accompanies the integration PR.

Hardware acceptance: on X3, open Home → Edit and verify the three retained choices, saved-layout exclusion and normal reader Back/resume. On Pro and Classic, exercise approved main/optional sizes, source states and sibling navigation; Pro also exercises native frontlight steps. No device or serial access is required for the automated checks.
