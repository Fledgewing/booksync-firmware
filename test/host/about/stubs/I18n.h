#pragma once
// Small translation fixture: formatting still executes production AboutRuntime.
enum StrId {
  STR_ABOUT_BUILD,
  STR_ABOUT_CHIP,
  STR_ABOUT_CPU,
  STR_ABOUT_DEVICE,
  STR_ABOUT_DISPLAY,
  STR_ABOUT_FIRMWARE,
  STR_ABOUT_FLASH,
  STR_ABOUT_FREEINK_SDK,
  STR_ABOUT_IMU,
  STR_ABOUT_INTERNAL_FREE,
  STR_ABOUT_INTERNAL_LARGEST,
  STR_ABOUT_INTERNAL_MINIMUM,
  STR_ABOUT_PSRAM,
  STR_ABOUT_PSRAM_FREE,
  STR_ABOUT_PSRAM_LARGEST,
  STR_ABOUT_RESET,
  STR_ABOUT_RESOLUTION,
  STR_ABOUT_RTC,
  STR_ABOUT_SDK,
  STR_ABOUT_SD_CAPACITY,
  STR_ABOUT_SD_TRANSPORT,
  STR_ABOUT_TOUCH,
  STR_ABOUT_UPTIME,
  STR_FRONTLIGHT,

  STR_ABOUT_NOT_PRESENT,
  STR_ABOUT_AVAILABLE,
  STR_ABOUT_SIMULATED,
  STR_UNAVAILABLE,
  STR_NOT_SUPPORTED,
  STR_ABOUT_MODIFIED,
  STR_ABOUT_CLEAN,
  STR_ABOUT_CPU_FORMAT,
  STR_ABOUT_UPTIME_FORMAT
};
inline const char* aboutTranslation(StrId id) {
  switch (id) {
    case STR_ABOUT_NOT_PRESENT:
      return "Not present";
    case STR_ABOUT_AVAILABLE:
      return "Available";
    case STR_ABOUT_SIMULATED:
      return "Simulated";
    case STR_UNAVAILABLE:
      return "Unavailable";
    case STR_ABOUT_MODIFIED:
      return "Modified";
    case STR_ABOUT_CLEAN:
      return "Clean";
    case STR_ABOUT_CPU_FORMAT:
      return "%u cores / %u MHz";
    case STR_ABOUT_UPTIME_FORMAT:
      return "%lu seconds";
    default:
      return "Not supported";
  }
}
#define tr(id) aboutTranslation(id)
