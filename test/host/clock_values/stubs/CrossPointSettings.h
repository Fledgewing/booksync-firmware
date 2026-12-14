#pragma once
#include <cstdint>
struct TestClockSettings { uint8_t clockUtcOffsetQ=48; };
extern TestClockSettings testClockSettings;
#define SETTINGS testClockSettings
