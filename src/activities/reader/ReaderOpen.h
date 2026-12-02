// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Optional owned-route result. Existing reader callers keep their alerts and
// navigation; a foreground caller can present a typed failure after child pop.
enum class ReaderOpenResult { Opened, Missing, Failed };
struct ReaderOpenObserver {
  void* context = nullptr;
  void (*completed)(void*, ReaderOpenResult) = nullptr;
  void report(ReaderOpenResult result) const {
    if (completed) completed(context, result);
  }
};
