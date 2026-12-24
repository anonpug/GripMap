// SPDX-License-Identifier: MPL-2.0
/* The page in the NBT Manager phone app: the bests, the sessions and what the
 * checks found, read only. The phone chooses what it looks at; nothing it
 * sends changes anything here. */
#ifndef GRIP_APP_PHONE_HPP
#define GRIP_APP_PHONE_HPP

#include "nbt/app/companion.hpp"
#include "ui/screens.hpp"

namespace grip {

class Phone {
 public:
  Phone() : view_(0), first_(0), changed_(true), failed_(0), at_(0) {}
  /* False when NBT Manager gives no page. */
  bool start() { return page_.init(); }
  /* Takes the phone's choices and writes the page when it changed, every few
   * seconds at most. False when a write failed: it is tried again. */
  bool update(const Screens& screens, uint64_t now);

 private:
  Phone(const Phone&);
  Phone& operator=(const Phone&);
  enum View { kSession, kAllTime, kHistoryList, kCheck, kViews };
  void build(const Screens& screens);
  void bests(const Screens& screens, bool all_time);
  void history(const Screens& screens);
  void check(const Screens& screens);

  nbt::app::Companion page_;
  unsigned view_, first_;
  bool changed_;
  unsigned failed_;  // writes in a row
  uint64_t at_;
};

}  // namespace grip

#endif
