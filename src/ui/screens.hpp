// SPDX-License-Identifier: MPL-2.0
/* What each screen shows and what the knob does there. */
#ifndef GRIP_UI_SCREENS_HPP
#define GRIP_UI_SCREENS_HPP

#include "core/meter.hpp"
#include "core/stamp.hpp"
#include "core/standstill.hpp"
#include "store/memory.hpp"
#include "ui/view.hpp"

namespace grip {

enum Key { kTurnLeft, kTurnRight, kTiltLeft, kTiltRight, kPress, kBackKey, kOptionKey };

class Screens {
 public:
  explicit Screens(Disk& disk);
  /* `load`: false in a health check, which touches no file. */
  Loaded start(bool load, uint64_t now);
  Meter& meter() { return meter_; }

  /* Before keys and view(): whether the car moves, and the clock. */
  void tick(uint64_t now, Motion motion, bool car_data, const Stamp& stamp = Stamp());
  void key(Key key);
  void tap(unsigned slot);
  bool closing() const { return closing_; }

  /* Filled anew; true when it is not what the last call showed. */
  bool refresh();
  const View& view() const { return view_; }

  /* Something to write, and a moment to do so: the car stands, or `last`. */
  bool wants_save(bool last) const;
  void save();
  const Best& all_time(unsigned kind) const { return kept_.best[kind]; }
  const Settings& settings() const { return kept_.settings; }
  /* For the cluster, on any page; false without a whole, current reading. */
  bool forces(ClusterForces* out) const;
  /* Whether the car offers a place for the circle outside of iDrive's screen. */
  void set_cluster(bool offered) { cluster_ = offered; }
  unsigned sessions() const { return kept_.sessions; }

  /* For the phone's page, which shows the same. */
  const Meter& meter() const { return meter_; }
  void fill_gauges(ViewGauge* gauges, bool all_time) const;
  void fill_check(View* v) const;
  void fill_session(ViewSession* row, unsigned index) const;
  void say_status(View* v) const;
  Stamp stamp() const { return stamp_; }

 private:
  bool force(Moment* m) const;
  void go(PageKind page);
  Verdict checked() const;
  unsigned long minutes() const;
  unsigned slots() const;
  void press();
  void collect();
  void turn_round();
  void record();
  double ring_g() const { return kept_.settings.ring ? 0.6 : 1.2; }
  void fill_live(View* v) const;
  void fill_best(View* v) const;
  void fill_history(View* v) const;
  void fill_settings(View* v) const;
  void say_speed(char* out, size_t room, double kmh) const;

  Meter meter_;
  Memory memory_;
  Kept kept_;
  double counted_[kBests];  // of this session's bests, what all time has seen
  uint32_t session_;
  double side_;          // which way round the all-time turns were counted
  bool open_;            // the first of the history is the present session
  uint64_t moved_from_;  // the first time the car moved in the session
  uint64_t drove_at_;    // and the last
  Stamp stamp_;
  unsigned first_row_;
  uint64_t now_;
  Motion motion_;
  bool moving_;  // until the car is known to stand again
  bool car_data_, closing_, dirty_, failed_, all_time_, sure_, cluster_;
  uint64_t sure_at_;
  uint64_t save_from_;  // not more often than every few seconds
  PageKind page_;
  unsigned focus_, live_focus_;  // the live page is left and found the same
  View view_;
};

}  // namespace grip

#endif
