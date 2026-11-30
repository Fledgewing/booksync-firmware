// SPDX-License-Identifier: GPL-3.0-or-later
#include "HalHttp.h"
#if defined(HAL_HTTP_OUT_OF_LINE) || (defined(ARDUINO) && !defined(SIMULATOR))
// Keep the SDK's bounded 2 KiB read buffer in its measured HAL frame rather
// than instantiating it in a 256/512-byte application workspace translation unit.
#define HAL_HTTP_BODY_ATTR __attribute__((noinline))
#include "HalHttpOpen.h"
#endif
