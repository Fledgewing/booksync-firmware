#include <gtest/gtest.h>

#include "booksync/services/CardControls.h"
using namespace booksync;
namespace {
struct Port {
  bool held = false, start = true, stop = true, disconnect = true;
  unsigned starts = 0, stops = 0, disconnects = 0;
  CardPorts ports() {
    return {this, [](void* c, bool held) { static_cast<Port*>(c)->held = held; },
            [](void* c) {
              auto& p = *static_cast<Port*>(c);
              ++p.starts;
              return p.start;
            },
            [](void* c) {
              auto& p = *static_cast<Port*>(c);
              ++p.disconnects;
              return p.disconnect;
            },
            [](void* c) {
              auto& p = *static_cast<Port*>(c);
              ++p.stops;
              return p.stop;
            }};
  }
};
CommandStatus send(CardControls& c, CardAction a) {
  auto v = c.cardView();
  return c.submitCard({v.epoch, v.revision, a});
}
CardFacts ready() { return {true, true, true, false, false, true, CardHost::Waiting}; }
void handoff(CardControls& c, Port& p, CardFacts f = ready()) {
  ASSERT_TRUE(c.enterCard(f));
  send(c, CardAction::Start);
  c.workCard(f, p.ports());
  c.workCard(f, p.ports());
}
}  // namespace
TEST(CardControls, ReserveThenDrainBeforeHandoff) {
  CardControls c;
  Port p;
  auto f = ready();
  f.drained = false;
  c.enterCard(f);
  send(c, CardAction::Start);
  c.workCard(f, p.ports());
  EXPECT_TRUE(p.held);
  EXPECT_EQ(p.starts, 0u);
  c.workCard(f, p.ports());
  EXPECT_EQ(p.starts, 0u);
  f.drained = true;
  c.workCard(f, p.ports());
  EXPECT_EQ(c.cardView().scene, CardScene::Waiting);
  EXPECT_TRUE(c.cardView().owned);
}
TEST(CardControls, ReadingAndNoUsbCannotHandoff) {
  CardControls c;
  Port p;
  auto f = ready();
  f.reading = true;
  c.enterCard(f);
  send(c, CardAction::Start);
  c.workCard(f, p.ports());
  EXPECT_EQ(c.cardView().scene, CardScene::Failed);
  EXPECT_EQ(p.starts, 0u);
  c.retireCard(c.cardView().epoch, p.ports());
  f = ready();
  f.usb = false;
  c.enterCard(f);
  EXPECT_EQ(send(c, CardAction::Start), CommandStatus::Unsupported);
}
TEST(CardControls, ActiveBackNeedsConfirmationAndFlushFailureKeepsOwnership) {
  CardControls c;
  Port p;
  handoff(c, p);
  auto f = ready();
  f.host = CardHost::Active;
  c.workCard(f, p.ports());
  send(c, CardAction::Cancel);
  EXPECT_EQ(c.cardView().scene, CardScene::Disconnect);
  EXPECT_EQ(p.stops, 0u);
  EXPECT_FALSE(c.retireCard(c.cardView().epoch, p.ports()));
  send(c, CardAction::KeepConnected);
  EXPECT_EQ(c.cardView().scene, CardScene::Active);
  send(c, CardAction::Disconnect);
  send(c, CardAction::ConfirmDisconnect);
  p.stop = false;
  c.workCard(f, p.ports());
  EXPECT_TRUE(c.cardView().owned);
  EXPECT_TRUE(p.held);
  p.stop = true;
  send(c, CardAction::ConfirmDisconnect);
  c.workCard(f, p.ports());
  EXPECT_EQ(c.cardView().scene, CardScene::Returning);
  EXPECT_EQ(send(c, CardAction::Cancel), CommandStatus::Unavailable);
  EXPECT_TRUE(c.retireCard(c.cardView().epoch, p.ports()));
  EXPECT_FALSE(p.held);
}
TEST(CardControls, EjectionReturnsButWaitingNeverPretendsHostOwnsFiles) {
  CardControls c;
  Port p;
  handoff(c, p);
  auto f = ready();
  f.host = CardHost::Ejected;
  c.workCard(f, p.ports());
  c.workCard(f, p.ports());
  EXPECT_EQ(c.cardView().scene, CardScene::Returning);
  EXPECT_EQ(p.stops, 1u);
}
TEST(CardControls, MissingReadOnlyFullAndStaleRequests) {
  CardControls c;
  Port p;
  auto f = ready();
  f.present = false;
  c.enterCard(f);
  EXPECT_EQ(c.cardView().scene, CardScene::Missing);
  auto old = c.cardView();
  c.retireCard(old.epoch, p.ports());
  f = ready();
  f.writable = false;
  c.enterCard(f);
  EXPECT_EQ(c.cardView().scene, CardScene::ReadOnly);
  EXPECT_NE(c.submitCard({old.epoch, old.revision, CardAction::Start}), CommandStatus::Accepted);
  c.retireCard(c.cardView().epoch, p.ports());
  f = ready();
  f.full = true;
  c.enterCard(f);
  EXPECT_EQ(c.cardView().scene, CardScene::Full);
}
TEST(CardControls, FailedStartAndCancelledPreparationReleaseReservation) {
  CardControls c;
  Port p;
  p.start = false;
  handoff(c, p);
  EXPECT_EQ(c.cardView().scene, CardScene::Failed);
  EXPECT_FALSE(p.held);
  c.retireCard(c.cardView().epoch, p.ports());
  p.start = true;
  c.enterCard(ready());
  send(c, CardAction::Start);
  c.workCard(ready(), p.ports());
  send(c, CardAction::Cancel);
  EXPECT_TRUE(c.retireCard(c.cardView().epoch, p.ports()));
  EXPECT_FALSE(p.held);
  EXPECT_EQ(p.starts, 1u);
}
TEST(CardControls, UnknownHealthWaitsAndHelpNeverSharesStorage) {
  CardControls c;
  Port p;
  auto f = ready();
  f.checked = false;
  c.enterCard(f);
  EXPECT_EQ(c.cardView().scene, CardScene::Checking);
  c.workCard(f, p.ports());
  EXPECT_EQ(p.starts, 0u);
  f.checked = true;
  f.writable = false;
  c.workCard(f, p.ports());
  EXPECT_EQ(c.cardView().scene, CardScene::ReadOnly);
  send(c, CardAction::StorageHelp);
  EXPECT_EQ(c.cardView().scene, CardScene::Help);
  send(c, CardAction::Cancel);
  EXPECT_EQ(c.cardView().scene, CardScene::ReadOnly);
  send(c, CardAction::UseSavedBooks);
  EXPECT_EQ(c.cardView().exit, CardExit::Home);
  EXPECT_FALSE(c.cardView().open);
  EXPECT_EQ(p.starts, 0u);
}
TEST(CardControls, UnavailableUsbCanPowerOffWithoutReservingCard) {
  CardControls c;
  Port p;
  auto f = ready();
  f.usb = false;
  c.enterCard(f);
  EXPECT_EQ(c.cardView().scene, CardScene::Available);
  EXPECT_EQ(send(c, CardAction::PowerOff), CommandStatus::Accepted);
  EXPECT_EQ(c.cardView().exit, CardExit::PowerOff);
  EXPECT_FALSE(c.cardView().open);
  EXPECT_FALSE(p.held);
  EXPECT_EQ(p.starts, 0u);
}
