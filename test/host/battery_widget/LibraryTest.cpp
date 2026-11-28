// SPDX-License-Identifier: GPL-3.0-or-later
#include <gtest/gtest.h>
#include "booksync/services/DeviceBridge.h"
#include "booksync/services/Clock.h"
#include "booksync/services/LocalLibrary.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/storage/Index.h"
using namespace booksync;using namespace booksync::storage;
TEST(BatteryLibrary, BatteryReadsAreCachedAndRetireDeviceAndClockEvidence) {
 card={};Index runtime{{"/.booksync/device.index","/.booksync/device.index.tmp","/.booksync/device.index.bak"},"/.booksync/device.a","/.booksync/device.b"};ASSERT_TRUE(runtime.begin({1,1,0,0}));ASSERT_TRUE(runtime.commit());
 struct Retire {~Retire(){leaveLocalLibrary();bindDeviceBridge(nullptr);}} retire;
 DeviceBridge bridge;DeviceSnapshot value;value.battery.supported=value.battery.percentKnown=true;value.battery.percent=0;bridge.publish(value);bindDeviceBridge(&bridge);
 publishClockStatus(projectClock(ClockEvidence::LiveRtc,1795824000,{2026,11,28,6,0,0,0}));publishBatteryHistoryDirectory("/.crosspoint/battery_test");enterLocalLibrary();workLocalLibrary();auto& library=offlineLibrary();
 WindowBatchRequest request;request.count=1;request.windows[0]={0,1,LibraryBytes,WindowSource::Unknown};request.battery=true;ASSERT_TRUE(library.requestBatch(request));for(unsigned i=0;i<4;++i)workLocalLibrary();
 BatteryWidgetValue out;library.readBatteryWidget(out);ASSERT_EQ(out.state,StatsCardState::Ready);EXPECT_TRUE(out.percentageKnown);EXPECT_EQ(out.percentage,0);EXPECT_FALSE(out.usualSeconds.known);EXPECT_FALSE(out.lastChargeLocalKnown);
 card.events.clear();for(unsigned i=0;i<100;++i)library.readBatteryWidget(out);EXPECT_TRUE(card.events.empty());
 publishClockStatus({});library.readBatteryWidget(out);EXPECT_FALSE(out.lastChargeLocalKnown);EXPECT_EQ(out.state,StatsCardState::NotSaved);
 publishBatteryHistoryDirectory(std::string(128,'x'));library.readBatteryWidget(out);EXPECT_FALSE(out.percentageKnown);leaveLocalLibrary();library.readBatteryWidget(out);EXPECT_EQ(out.state,StatsCardState::NotSaved);bindDeviceBridge(nullptr);
}
