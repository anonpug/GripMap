// SPDX-License-Identifier: MPL-2.0
/* The SDK's moves (nbt::ui::Nav) go back when BACK is let go, however firm the
 * press. A lost controller link lets go of every key too, which they would take
 * for that: nobody pressed anything then. */
#ifndef GRIP_APP_LOST_LINK_HPP
#define GRIP_APP_LOST_LINK_HPP

#include <stddef.h>

#include "nbt/ui/window.hpp"

namespace grip {

class LostLink : public nbt::ui::InputObserver {
 public:
  explicit LostLink(nbt::ui::Window& window) : window_(window), back_down_(false) {
    window_.observe(this);
  }
  ~LostLink() { window_.observe(NULL); }

  virtual void on_controller(const nbt_controller_wire_state& state,
                             const nbt::controller::Event&) {
    // Called before the moves see this state: what they drop now is no press.
    if (back_down_ && !state.connected) window_.nav().drop();
    back_down_ = (state.keys & NBT_CONTROLLER_BACK) != 0;
  }

 private:
  LostLink(const LostLink&);
  LostLink& operator=(const LostLink&);

  nbt::ui::Window& window_;
  bool back_down_;
};

}  // namespace grip

#endif
