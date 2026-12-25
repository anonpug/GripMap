// SPDX-License-Identifier: MPL-2.0
/* BACK counts when it is let go, however long the press took. The SDK's moves
 * (nbt::ui::Nav) know a tap shorter than 0.4 s and a hold of 1.4 s; a firm press
 * in between did nothing, as if BACK had to be held. */
#ifndef GRIP_APP_BACK_KEY_HPP
#define GRIP_APP_BACK_KEY_HPP

#include <stdint.h>

#include "nbt/app/back_gesture.hpp"
#include "nbt/ui/window.hpp"

namespace grip {

class BackKey : public nbt::ui::InputObserver {
 public:
  explicit BackKey(nbt::ui::Window& window) : window_(window), down_(false), since_(0), now_(0) {
    nbt::app::BackGestureConfig its;
    nbt::app::back_gesture_defaults(&its);
    tap_ms_ = its.tap_max_ms;
    window_.observe(this);
  }
  ~BackKey() { window_.observe(NULL); }

  /* Instead of Window::poll: both have to measure with the same clock, or a
   * press at the limit would count twice or not at all. */
  void poll(uint64_t now) {
    now_ = now;
    window_.poll(now);
  }

  virtual void on_controller(const nbt_controller_wire_state& state,
                             const nbt::controller::Event&) {
    const bool down = (state.keys & NBT_CONTROLLER_BACK) != 0;
    if (down && !down_) since_ = now_;
    // A lost link lets go of every key: nobody pressed anything then.
    if (!down && down_ && state.connected && now_ - since_ >= tap_ms_)
      window_.nav().push(nbt::ui::kNavBack);
    down_ = down;
  }

 private:
  BackKey(const BackKey&);
  BackKey& operator=(const BackKey&);

  nbt::ui::Window& window_;
  bool down_;
  uint64_t since_, now_, tap_ms_;
};

}  // namespace grip

#endif
