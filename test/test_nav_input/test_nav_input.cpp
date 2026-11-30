#include <gtest/gtest.h>

#include "../../examples/companion_radio/ui-lvgl/NavInput.h"

using nav::Action;
using nav::Click;
using nav::ClickTracker;
using nav::Dir;
using nav::Focus;
using nav::KeyAction;
using nav::TrackballSteps;

// ---- trackball pulses -> steps ----

TEST(TrackballSteps, EmitsOneStepPerPulseByDefault) {
  TrackballSteps tb;
  tb.add(2, 0, 0, 0);
  EXPECT_EQ(Dir::Up, tb.next());
  EXPECT_EQ(Dir::Up, tb.next());
  EXPECT_EQ(Dir::None, tb.next());
}

TEST(TrackballSteps, NeedsConfiguredPulsesPerStep) {
  TrackballSteps tb(3);
  tb.add(0, 2, 0, 0);
  EXPECT_EQ(Dir::None, tb.next());
  tb.add(0, 1, 0, 0);
  EXPECT_EQ(Dir::Down, tb.next());
  EXPECT_EQ(Dir::None, tb.next());
}

TEST(TrackballSteps, OppositePulsesCancel) {
  TrackballSteps tb;
  tb.add(3, 2, 1, 1);
  EXPECT_EQ(Dir::Up, tb.next());
  EXPECT_EQ(Dir::None, tb.next());
}

TEST(TrackballSteps, ReportsEachAxis) {
  TrackballSteps tb;
  tb.add(0, 0, 1, 0);
  EXPECT_EQ(Dir::Left, tb.next());
  tb.add(0, 0, 0, 1);
  EXPECT_EQ(Dir::Right, tb.next());
}

TEST(TrackballSteps, CapsBacklogAfterAFlick) {
  TrackballSteps tb;
  tb.add(500, 0, 0, 0);
  int steps = 0;
  while (tb.next() != Dir::None) steps++;
  EXPECT_EQ(TrackballSteps::MAX_BACKLOG, steps);
}

TEST(TrackballSteps, ClearDropsPendingPulses) {
  TrackballSteps tb;
  tb.add(4, 0, 0, 0);
  tb.clear();
  EXPECT_EQ(Dir::None, tb.next());
}

TEST(TrackballSteps, RateLimitSpacesStepsOut) {
  TrackballSteps tb(1, 40);
  tb.add(3, 0, 0, 0);
  EXPECT_EQ(Dir::Up, tb.next(1000));
  EXPECT_EQ(Dir::None, tb.next(1020));   // too soon
  EXPECT_EQ(Dir::Up, tb.next(1040));
  EXPECT_EQ(Dir::None, tb.next(1050));
  EXPECT_EQ(Dir::Up, tb.next(1080));
  EXPECT_EQ(Dir::None, tb.next(2000));   // backlog used up
}

TEST(TrackballSteps, RateLimitHandlesMillisWraparound) {
  TrackballSteps tb(1, 40);
  tb.add(2, 0, 0, 0);
  EXPECT_EQ(Dir::Up, tb.next(0xFFFFFFF0u));
  EXPECT_EQ(Dir::Up, tb.next(0x00000020u));   // 48 ms later
}

TEST(TrackballSteps, FirstStepIsNeverDelayed) {
  TrackballSteps tb(1, 40);
  tb.add(1, 0, 0, 0);
  EXPECT_EQ(Dir::Up, tb.next(5));
}

TEST(TrackballSteps, ZeroPulsesPerStepActsLikeOne) {
  TrackballSteps tb(0);
  tb.add(0, 0, 0, 1);
  EXPECT_EQ(Dir::Right, tb.next());
}

// ---- trackball click: short = select, long = lock ----

TEST(ClickTracker, ShortPressReportsOnRelease) {
  ClickTracker c(700);
  EXPECT_EQ(Click::None, c.update(true, 1000));
  EXPECT_EQ(Click::None, c.update(true, 1200));
  EXPECT_EQ(Click::Short, c.update(false, 1300));
}

TEST(ClickTracker, LongPressReportsOnceWhileHeld) {
  ClickTracker c(700);
  EXPECT_EQ(Click::None, c.update(true, 0));
  EXPECT_EQ(Click::None, c.update(true, 699));
  EXPECT_EQ(Click::Long, c.update(true, 700));
  EXPECT_EQ(Click::None, c.update(true, 2000));
  EXPECT_EQ(Click::None, c.update(false, 2100));   // no Short after a Long
}

TEST(ClickTracker, IdleReportsNothing) {
  ClickTracker c;
  EXPECT_EQ(Click::None, c.update(false, 0));
  EXPECT_EQ(Click::None, c.update(false, 5000));
}

TEST(ClickTracker, HandlesMillisWraparound) {
  ClickTracker c(700);
  EXPECT_EQ(Click::None, c.update(true, 0xFFFFFF00u));
  EXPECT_EQ(Click::Long, c.update(true, 0x000001C0u));   // 704 ms later
}

TEST(ClickTracker, SuppressedPressIsSwallowed) {
  ClickTracker c(700);
  c.update(true, 0);
  c.suppressCurrent();                               // e.g. the press that woke the screen
  EXPECT_EQ(Click::None, c.update(true, 900));
  EXPECT_EQ(Click::None, c.update(false, 1000));
  EXPECT_EQ(Click::None, c.update(true, 1100));      // next press works normally
  EXPECT_EQ(Click::Short, c.update(false, 1200));
}

// ---- direction -> action, depending on what has focus ----

TEST(MapDir, UpDownMoveFocusOnOrdinaryWidgets) {
  EXPECT_EQ(Action::FocusPrev, nav::mapDir(Dir::Up, Focus::Other));
  EXPECT_EQ(Action::FocusNext, nav::mapDir(Dir::Down, Focus::Other));
  EXPECT_EQ(Action::FocusPrev, nav::mapDir(Dir::Up, Focus::Text));
  EXPECT_EQ(Action::FocusNext, nav::mapDir(Dir::Down, Focus::Slider));
}

TEST(MapDir, LeftRightAlsoMoveFocusOnOrdinaryWidgets) {
  EXPECT_EQ(Action::FocusPrev, nav::mapDir(Dir::Left, Focus::Other));
  EXPECT_EQ(Action::FocusNext, nav::mapDir(Dir::Right, Focus::Other));
}

TEST(MapDir, LeftRightGoToTextAndSliders) {
  EXPECT_EQ(Action::KeyLeft, nav::mapDir(Dir::Left, Focus::Text));
  EXPECT_EQ(Action::KeyRight, nav::mapDir(Dir::Right, Focus::Text));
  EXPECT_EQ(Action::KeyLeft, nav::mapDir(Dir::Left, Focus::Slider));
  EXPECT_EQ(Action::KeyRight, nav::mapDir(Dir::Right, Focus::Slider));
}

TEST(MapDir, OpenListScrollsWithUpDownAndLeavesWithLeftRight) {
  EXPECT_EQ(Action::KeyUp, nav::mapDir(Dir::Up, Focus::OpenList));
  EXPECT_EQ(Action::KeyDown, nav::mapDir(Dir::Down, Focus::OpenList));
  EXPECT_EQ(Action::FocusPrev, nav::mapDir(Dir::Left, Focus::OpenList));
  EXPECT_EQ(Action::FocusNext, nav::mapDir(Dir::Right, Focus::OpenList));
}

TEST(MapDir, NoneDoesNothing) {
  EXPECT_EQ(Action::None, nav::mapDir(Dir::None, Focus::Other));
}

// ---- physical keyboard ----

TEST(ClassifyKey, EditingTypesDeletesAndSubmits) {
  EXPECT_EQ(KeyAction::TypeChar, nav::classifyKey('a', true));
  EXPECT_EQ(KeyAction::TypeChar, nav::classifyKey(' ', true));
  EXPECT_EQ(KeyAction::Backspace, nav::classifyKey(0x08, true));
  EXPECT_EQ(KeyAction::Submit, nav::classifyKey('\r', true));
  EXPECT_EQ(KeyAction::Submit, nav::classifyKey('\n', true));
}

TEST(ClassifyKey, NotEditingEnterSelectsAndLettersStartTyping) {
  EXPECT_EQ(KeyAction::Select, nav::classifyKey('\r', false));
  EXPECT_EQ(KeyAction::TypeChar, nav::classifyKey('h', false));
  EXPECT_EQ(KeyAction::None, nav::classifyKey(0x08, false));
}

TEST(ClassifyKey, IgnoresNonPrintables) {
  EXPECT_EQ(KeyAction::None, nav::classifyKey(0x00, true));
  EXPECT_EQ(KeyAction::None, nav::classifyKey(0x1B, true));
  EXPECT_EQ(KeyAction::None, nav::classifyKey(0x7F, true));
  EXPECT_EQ(KeyAction::None, nav::classifyKey(0xC3, false));
}

int main(int argc, char **argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
