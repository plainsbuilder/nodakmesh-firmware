#pragma once

// Hardware-free input logic for keyboard + trackball boards (T-Deck):
// trackball pulses -> steps, click timing -> short/long, direction -> focus
// action, and what a physical key should do. No Arduino or LVGL here so the
// native test suite can cover it (test/test_nav_input).

#include <stdint.h>

namespace nav {

enum class Dir : uint8_t { None, Up, Down, Left, Right };

// The trackball pulses one GPIO per direction as it rolls. Pulses build up
// here between polls and come out as steps; opposite directions cancel.
class TrackballSteps {
public:
  // a hard flick shouldn't keep scrolling after the ball stops
  static constexpr uint32_t MAX_BACKLOG = 4;

  // min_step_ms > 0 spaces steps out when polled with next(now_ms)
  explicit TrackballSteps(uint8_t pulses_per_step = 1, uint32_t min_step_ms = 0)
    : per_step_(pulses_per_step == 0 ? 1 : pulses_per_step), min_step_ms_(min_step_ms) {}

  void add(uint16_t up, uint16_t down, uint16_t left, uint16_t right) {
    up_ = cap(up_ + up);
    down_ = cap(down_ + down);
    left_ = cap(left_ + left);
    right_ = cap(right_ + right);
    cancel(up_, down_);
    cancel(left_, right_);
  }

  // one step per call, vertical first; Dir::None when nothing is pending
  Dir next() {
    if (take(up_)) return Dir::Up;
    if (take(down_)) return Dir::Down;
    if (take(left_)) return Dir::Left;
    if (take(right_)) return Dir::Right;
    return Dir::None;
  }

  // rate-limited: at most one step per min_step_ms
  Dir next(uint32_t now_ms) {
    if (stepped_ && (uint32_t)(now_ms - last_step_ms_) < min_step_ms_) return Dir::None;
    Dir d = next();
    if (d != Dir::None) {
      stepped_ = true;
      last_step_ms_ = now_ms;
    }
    return d;
  }

  void clear() { up_ = down_ = left_ = right_ = 0; }

private:
  uint32_t cap(uint32_t v) const {
    uint32_t limit = MAX_BACKLOG * per_step_;
    return v > limit ? limit : v;
  }
  static void cancel(uint32_t& a, uint32_t& b) {
    uint32_t m = a < b ? a : b;
    a -= m;
    b -= m;
  }
  bool take(uint32_t& v) {
    if (v < per_step_) return false;
    v -= per_step_;
    return true;
  }

  uint32_t per_step_;
  uint32_t min_step_ms_;
  uint32_t last_step_ms_ = 0;
  bool stepped_ = false;
  uint32_t up_ = 0, down_ = 0, left_ = 0, right_ = 0;
};

// Trackball press: a short press selects, holding it locks the screen.
enum class Click : uint8_t { None, Short, Long };

class ClickTracker {
public:
  explicit ClickTracker(uint32_t long_ms = 700) : long_ms_(long_ms) {}

  // call regularly with the button state; reports Short on release, or Long
  // once while held past long_ms (no Short follows a Long)
  Click update(bool pressed, uint32_t now_ms) {
    if (pressed && !down_) {
      down_ = true;
      since_ = now_ms;
      return Click::None;
    }
    if (pressed) {
      if (!done_ && (uint32_t)(now_ms - since_) >= long_ms_) {
        done_ = true;
        return Click::Long;
      }
      return Click::None;
    }
    if (down_) {
      down_ = false;
      bool was_done = done_;
      done_ = false;
      return was_done ? Click::None : Click::Short;
    }
    return Click::None;
  }

  // swallow the press in progress (e.g. the one that just woke the screen)
  void suppressCurrent() {
    if (down_) done_ = true;
  }

private:
  uint32_t long_ms_;
  uint32_t since_ = 0;
  bool down_ = false;
  bool done_ = false;   // this press already reported or was suppressed
};

// What the focused widget does with the trackball's directions.
enum class Focus : uint8_t {
  Other,     // buttons, rows, switches...: all four directions move focus
  Text,      // text field: left/right move the cursor
  Slider,    // left/right change the value
  OpenList,  // open dropdown / roller: up/down pick, left/right leave
};

enum class Action : uint8_t { None, FocusPrev, FocusNext, KeyUp, KeyDown, KeyLeft, KeyRight };

inline Action mapDir(Dir d, Focus f) {
  switch (d) {
    case Dir::Up:
      return f == Focus::OpenList ? Action::KeyUp : Action::FocusPrev;
    case Dir::Down:
      return f == Focus::OpenList ? Action::KeyDown : Action::FocusNext;
    case Dir::Left:
      return (f == Focus::Text || f == Focus::Slider) ? Action::KeyLeft : Action::FocusPrev;
    case Dir::Right:
      return (f == Focus::Text || f == Focus::Slider) ? Action::KeyRight : Action::FocusNext;
    default:
      return Action::None;
  }
}

// What a key from the physical keyboard should do. `editing` = a text field
// is taking input right now.
enum class KeyAction : uint8_t { None, TypeChar, Backspace, Submit, Select };

inline KeyAction classifyKey(uint8_t key, bool editing) {
  if (key == '\r' || key == '\n') return editing ? KeyAction::Submit : KeyAction::Select;
  if (key == 0x08) return editing ? KeyAction::Backspace : KeyAction::None;
  if (key >= 0x20 && key < 0x7F) return KeyAction::TypeChar;
  return KeyAction::None;
}

}  // namespace nav
