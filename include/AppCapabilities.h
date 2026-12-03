#pragma once

// The app deliberately has a build-time touch capability, separate from a
// runtime probe. Button-only images must not retain the touch UI merely because
// the shared source tree also builds for Sticky.
#ifndef CROSSINK_APP_CAP_TOUCH
#error "Define CROSSINK_APP_CAP_TOUCH as 0 or 1 in the PlatformIO environment"
#endif

#if CROSSINK_APP_CAP_TOUCH != 0 && CROSSINK_APP_CAP_TOUCH != 1
#error "CROSSINK_APP_CAP_TOUCH must be 0 or 1"
#endif

#ifndef CROSSINK_APP_CAP_USB_DRIVE
#error "Define CROSSINK_APP_CAP_USB_DRIVE as 0 or 1 in the PlatformIO environment"
#endif

#if CROSSINK_APP_CAP_USB_DRIVE != 0 && CROSSINK_APP_CAP_USB_DRIVE != 1
#error "CROSSINK_APP_CAP_USB_DRIVE must be 0 or 1"
#endif

// Coordinator-approved settings-code recovery copy is Pro-only. Keep Classic's
// general USB Drive capability intact while omitting that optional recovery note.
#if CROSSINK_APP_CAP_USB_DRIVE && \
    ((defined(FREEINK_DEVICE_X4PRO) && FREEINK_DEVICE_X4PRO) || defined(SIMULATOR_DEVICE_X4_PRO))
#define CROSSINK_APP_CAP_SETTINGS_CODE_USB_RECOVERY 1
#else
#define CROSSINK_APP_CAP_SETTINGS_CODE_USB_RECOVERY 0
#endif

// Native simulator BoardConfig intentionally exposes only simulated runtime
// profiles, so keep this firmware-image identity available at the app layer.
#if defined(FREEINK_DEVICE_X4CLASSIC) && FREEINK_DEVICE_X4CLASSIC
#define CROSSINK_APP_DEVICE_X4CLASSIC 1
#else
#define CROSSINK_APP_DEVICE_X4CLASSIC 0
#endif

// Native simulator BoardConfig deliberately has no FREEINK_CAP_TOUCH macro.
// Firmware builds must keep the app and SDK capability selections in lockstep.
#if !defined(SIMULATOR)
#include <BoardConfig.h>
#if CROSSINK_APP_CAP_TOUCH != FREEINK_CAP_TOUCH
#error "CROSSINK_APP_CAP_TOUCH must match FREEINK_CAP_TOUCH"
#endif
#if CROSSINK_APP_CAP_USB_DRIVE != FREEINK_CAP_USB_MSC
#error "CROSSINK_APP_CAP_USB_DRIVE must match FREEINK_CAP_USB_MSC"
#endif
#endif

// Every button-only reader uses the full-screen menu and its bounded sample preview.
#define CROSSINK_APP_READER_SAMPLE_PREVIEW (!CROSSINK_APP_CAP_TOUCH)

// Approved spatial X4 and Settings-list X3 editor presentations.
#if (defined(FREEINK_DEVICE_X4PRO) && FREEINK_DEVICE_X4PRO) ||                           \
    (defined(FREEINK_DEVICE_X4CLASSIC) && FREEINK_DEVICE_X4CLASSIC) ||                   \
    (defined(FREEINK_DEVICE_X3) && FREEINK_DEVICE_X3) || defined(SIMULATOR_DEVICE_X3) || \
    defined(SIMULATOR_DEVICE_X4_PRO) || defined(SIMULATOR_DEVICE_X4_CLASSIC)
#define CROSSINK_APP_CAP_HOME_EDITOR 1
#else
#define CROSSINK_APP_CAP_HOME_EDITOR 0
#endif

// Only X3/C3 uses the Settings-list editor entry. X4 has its spatial editor.
#if (defined(FREEINK_DEVICE_X3) && FREEINK_DEVICE_X3) || defined(SIMULATOR_DEVICE_X3)
#define CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS 1
#else
#define CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS 0
#endif

// C3's approved BookSync controls must fit the unchanged firmware reserve.
// Retaining the complete native settings tree additionally brings unrelated
// asset/export/editors into the C3 image. S3 retains that native escape.
#define CROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE (!CROSSINK_APP_CAP_HOME_EDITOR_SETTINGS)

// R1 reminders are approved for these BookSync reader profiles only. Keep this
// policy separate from touch, RTC availability and PSRAM capabilities.
#if (defined(FREEINK_DEVICE_X3) && FREEINK_DEVICE_X3) || (defined(FREEINK_DEVICE_X4PRO) && FREEINK_DEVICE_X4PRO) || \
    (defined(FREEINK_DEVICE_X4CLASSIC) && FREEINK_DEVICE_X4CLASSIC) || defined(SIMULATOR_DEVICE_X3) ||              \
    defined(SIMULATOR_DEVICE_X4_PRO) || defined(SIMULATOR_DEVICE_X4_CLASSIC)
#define CROSSINK_APP_CAP_REMINDERS 1
#else
#define CROSSINK_APP_CAP_REMINDERS 0
#endif

#if (defined(FREEINK_DEVICE_X3) && FREEINK_DEVICE_X3) || defined(SIMULATOR_DEVICE_X3)
#define CROSSINK_APP_REMINDER_TEXT_LAYOUT 1
#else
#define CROSSINK_APP_REMINDER_TEXT_LAYOUT 0
#endif

// Approved X4 Home measurement source; C3/X3 and unrelated profiles do not
// retain this producer or its static workspace.
#if (defined(FREEINK_DEVICE_X4PRO) && FREEINK_DEVICE_X4PRO) ||                                             \
    (defined(FREEINK_DEVICE_X4CLASSIC) && FREEINK_DEVICE_X4CLASSIC) || defined(SIMULATOR_DEVICE_X4_PRO) || \
    defined(SIMULATOR_DEVICE_X4_CLASSIC)
#define CROSSINK_APP_CAP_BATTERY_HISTORY 1
#else
#define CROSSINK_APP_CAP_BATTERY_HISTORY 0
#endif
// Positive local-acquisition Home evidence is approved only on the two X4s.
#if (defined(FREEINK_DEVICE_X4PRO) && FREEINK_DEVICE_X4PRO) ||                                             \
    (defined(FREEINK_DEVICE_X4CLASSIC) && FREEINK_DEVICE_X4CLASSIC) || defined(SIMULATOR_DEVICE_X4_PRO) || \
    defined(SIMULATOR_DEVICE_X4_CLASSIC)
#define CROSSINK_APP_CAP_DUST_HISTORY 1
#else
#define CROSSINK_APP_CAP_DUST_HISTORY 0
#endif

// Signed update descriptors/ports exist only for the approved Xteink profiles.
#if (defined(FREEINK_DEVICE_X3) && FREEINK_DEVICE_X3) || (defined(FREEINK_DEVICE_X4PRO) && FREEINK_DEVICE_X4PRO) || \
    (defined(FREEINK_DEVICE_X4CLASSIC) && FREEINK_DEVICE_X4CLASSIC) || defined(SIMULATOR_DEVICE_X3) ||              \
    defined(SIMULATOR_DEVICE_X4_PRO) || defined(SIMULATOR_DEVICE_X4_CLASSIC)
#define CROSSINK_APP_CAP_VERIFIED_UPDATES 1
#else
#define CROSSINK_APP_CAP_VERIFIED_UPDATES 0
#endif

// F42 cached sleep scenes are approved for X4 Pro/Classic only. X3/C3
// keeps the native sleep implementation, including its existing fallbacks.
#if (defined(FREEINK_DEVICE_X4PRO) && FREEINK_DEVICE_X4PRO) || \
    (defined(FREEINK_DEVICE_X4CLASSIC) && FREEINK_DEVICE_X4CLASSIC) || \
    defined(SIMULATOR_DEVICE_X4_PRO) || defined(SIMULATOR_DEVICE_X4_CLASSIC)
#define CROSSINK_APP_CAP_BOOKSYNC_SLEEP 1
#else
#define CROSSINK_APP_CAP_BOOKSYNC_SLEEP 0
#endif
