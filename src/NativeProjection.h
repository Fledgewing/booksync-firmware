// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Sole-worker closed-file publication. Admission excludes native readers and
// editors. prepared records the exact before/after bytes durably before rename;
// barrier flushes the parent directory/volume, including rename and retirement.
struct NativeProjectionHooks {
  void* context = nullptr;
  bool (*admit)(void*) = nullptr;
  bool (*prepared)(void*, const char* current, const char* staging) = nullptr;
  bool (*barrier)(void*, const char* path) = nullptr;
};
