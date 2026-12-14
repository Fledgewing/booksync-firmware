#pragma once
namespace trustedtime {
enum class ClockSource { Unknown, Sntp, Rtc, Retained };
inline ClockSource clockStatus(){return ClockSource::Sntp;}
inline void processSync(){}
}
