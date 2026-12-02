#pragma once
// Small translation fixture: formatting still executes production AboutRuntime.
enum StrId {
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
