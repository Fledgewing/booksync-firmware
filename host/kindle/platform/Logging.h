// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdio>
// Services log fixed operation names and numeric error codes, never paths/data.
#define LOG_ERR(tag, ...)              \
  do {                                 \
    std::fprintf(stderr, "%s: ", tag); \
    std::fprintf(stderr, __VA_ARGS__); \
    std::fputc('\n', stderr);          \
  } while (0)
#define LOG_INF(...) \
  do {               \
  } while (0)
#define LOG_DBG(...) \
  do {               \
  } while (0)
