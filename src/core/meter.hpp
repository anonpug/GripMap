// SPDX-License-Identifier: MPL-2.0
/* From what the car sends to g-forces. Everything here takes iDrive's own
 * texts and a clock in milliseconds, so it is tested without a car.
 *
 * driving.acceleration, {"acceleration":{"lateral":%1.2f,"longitudinal":%1.2f}},
 * is documented nowhere: not its unit, not which way is positive, not how often
 * it comes. So Grip Map checks it against two things that are known:
 *   - the car's speed (whole km/h): what the forward reading adds up to over a
 *     few seconds must be the change of speed;
 *   - the GPS heading (degrees, clockwise): what the sideways reading, divided
 *     by the speed, adds up to must be the angle the car turned.
 * Each gives the direction, and the first the unit as well. */
#ifndef GRIP_CORE_METER_HPP
#define GRIP_CORE_METER_HPP

#include <stddef.h>
#include <stdint.h>

namespace grip {

static const double kGravity = 9.80665;

/* In g, the most a hill pulls on a car that stands: less is no driving. */
static const double kHill = 0.15;

/* Where the dot goes on every drawing: the way the people in the car are
 * pushed. -1 is left or up, +1 right or down. */
static const int kRightTurnGoes = -1, kSpeedingUpGoes = 1;

/* A number after `"key":` in iDrive's JSON; false without one. */
bool json_number(const char* text, const char* key, double* out);

/* y = k * x through zero, from pairs that come one by one. */
class Trend {
 public:
  Trend() : xx_(0), xy_(0), yy_(0), up_(0), n_(0) {}
  void add(double x, double y) {
    xx_ += x * x, xy_ += x * y, yy_ += y * y, up_ += y > 0 ? y * y : 0, ++n_;
  }
  /* The older pairs count half: a bad start does not last. */
  void fade() { xx_ /= 2, xy_ /= 2, yy_ /= 2, up_ /= 2, n_ /= 2; }
  double slope() const { return xx_ > 0 ? xy_ / xx_ : 0; }
  /* How well the line fits, 0 to 1. */
  double match() const { return xx_ > 0 && yy_ > 0 ? xy_ * xy_ / (xx_ * yy_) : 0; }
  unsigned count() const { return n_; }
  /* A fair share of both signs: a reading that is merely stuck fits one alone. */
  bool both_ways() const { return up_ > 0.2 * yy_ && up_ < 0.8 * yy_; }

 private:
  double xx_, xy_, yy_, up_;
  unsigned n_;
};

enum Verdict { kUnchecked, kMatches, kNoMatch };

/* What the checks found; kept between drives. */
struct Calibration {
  Verdict forward, side;
  bool in_g;            // the car sends g, not m/s2
  int8_t forward_sign;  // +1: positive is speeding up
  int8_t side_sign;     // +1: positive is a right turn
  Calibration()
      : forward(kUnchecked), side(kUnchecked), in_g(false), forward_sign(1), side_sign(-1) {}
};

/* The two checks. Feed it every new value; what is missing breaks the stretch
 * under way, never counts as zero. */
class Checker {
 public:
  static const unsigned kSpeedChanges = 6, kTurns = 6;  // needed for a verdict
  static const unsigned kGiveUp = 16;                   // "does not match" from here on
  Checker();
  void accel(bool has_side, double side, bool has_forward, double forward, uint64_t now);
  void speed(double kmh, uint64_t now);
  void heading(double degrees, uint64_t now);
  /* The feed stopped or the application was set aside. */
  void interrupt();

  Verdict forward(bool* in_g, int8_t* sign) const;
  Verdict side(bool* in_g, int8_t* sign) const;
  unsigned speed_changes() const { return forward_.count(); }
  unsigned turns() const { return side_.count(); }

 private:
  void advance(uint64_t now);
  static Verdict judge(const Trend& fit, unsigned needed, double least_match, bool* in_g,
                       int8_t* sign);

  Trend forward_, side_;
  bool has_side_, has_forward_, has_speed_;
  double raw_side_, raw_forward_, kmh_;
  uint64_t at_;
  bool speed_open_;
  double speed_from_, speed_sum_;
  uint64_t speed_at_;

  /* The GPS says up to a few seconds late that the car has turned. So a turn is
   * compared as a whole: from a heading kLateMs before it moved to where it
   * rests again. */
  struct Mark {
    uint64_t at;
    double heading, sum;
  };
  static const unsigned kMarks = 12;
  void turn(uint64_t now);
  void forget_turn() { mark_count_ = 0, turning_ = false; }
  const Mark* mark_before(uint64_t at) const;
  Mark marks_[kMarks], turn_from_;
  unsigned mark_next_, mark_count_;
  bool turning_, has_heading_;
  uint64_t turn_since_;
  double heading_, last_heading_, turn_sum_;  // `heading_` goes on past 360
};

/* One moment, in g: `side` positive in a right turn, `forward` when speeding up. */
struct Moment {
  bool has_side, has_forward, has_speed;
  bool rough;  // `forward` is worked out from the speed
  double side, forward, kmh;
  uint64_t at;
};

enum BestKind { kLeftTurn, kRightTurn, kBraking, kLaunch };
static const unsigned kBests = 4;

/* The strongest of its kind, with the drive around it. */
struct Best {
  double g;                 // 0: none yet
  double from_kmh, to_kmh;  // a corner: both the speed in it
  uint32_t ms;
  bool rough;  // of readings that count for no record
  Best() : g(0), from_kmh(0), to_kmh(0), ms(0), rough(false) {}
};

struct TrailPoint {
  float side, forward;
};

/* What happened since the last reset. */
class Session {
 public:
  static const unsigned kTrail = 240;
  static const unsigned kWays = 36;  // directions of the outline
  Session() : number_(0) { reset(0); }
  void reset(uint64_t now);
  void add(const Moment& m);
  void speed(double kmh, uint64_t now);
  /* Nothing goes on across a pause. */
  void interrupt();
  const Best& best(unsigned kind) const { return best_[kind]; }
  unsigned trail_count() const { return count_; }
  /* 0 is the oldest. */
  const TrailPoint& trail(unsigned i) const { return trail_[(first_ + i) % kTrail]; }
  /* The strongest force so far in each direction, side first and then round by
   * way of forward; 0 where the car has not been. */
  double reach(unsigned way) const { return reach_[way]; }
  uint64_t began() const { return began_; }
  /* Another one with each reset. */
  uint32_t number() const { return number_; }

 private:
  /* A stretch of braking, or a launch. */
  struct Run {
    bool open, rough;
    double peak, from, to;
    double mark;  // the furthest the speed got: the most of a launch, the least of braking
    uint64_t began, last_strong, mark_at;
  };
  void run(Run& r, unsigned kind, double g, double now_g, double open_at, bool may_open, bool rough,
           uint64_t at);
  void keep(const Run& r, unsigned kind);

  Best best_[kBests];
  Run runs_[2];  // braking, launch
  TrailPoint trail_[kTrail];
  unsigned first_, count_;
  bool has_last_, has_speed_;
  Moment last_;
  double kmh_;
  uint64_t began_, stood_at_;
  uint32_t number_;
  double reach_[kWays];
  bool stood_;
};

/* What the self-test page tells about the feed. */
struct Feed {
  bool heard, has_side, has_forward;
  double side, forward;      // as sent
  uint32_t updates;          // since the start
  uint32_t per_ten_seconds;  // new values in the last ten whole seconds
  uint32_t longest_gap_ms;   // between two values while driving
  bool has_heading;
  double heading;
};

class Meter {
 public:
  Meter();
  /* The latest text of each value and its sequence number; NULL when there is
   * none. The same sequence again changes nothing. */
  void accel(const char* text, uint64_t sequence, uint64_t now);
  void speed(const char* text, uint64_t sequence, uint64_t now);
  void heading(const char* text, uint64_t sequence, uint64_t now);
  void interrupt();
  void tick(uint64_t now);

  /* The car's speed is known and current. */
  bool speed_now(uint64_t now, double* kmh) const;
  /* What the car does now; false when nothing current is known. */
  bool now(uint64_t now, Moment* out) const;
  /* The forward force is worked out from the speed: the car sends none. */
  bool forward_from_speed() const { return rough_; }
  const Feed& feed() const { return feed_; }
  const Session& session() const { return session_; }
  void reset_session(uint64_t now) { session_.reset(now); }

  const Calibration& calibration() const { return calibration_; }
  void set_calibration(const Calibration& c) { calibration_ = c; }
  void check_again(uint64_t now);
  const Checker& checker() const { return checker_; }

  /* The owner's word on left and right: 0 none, 1 as the car sends it now, -1
   * the other way round. */
  void set_side(int choice, uint64_t now);
  /* +1 when the car's positive is taken for right, -1 for left. */
  double side_factor() const;
  bool side_known() const { return side_choice_ || calibration_.side == kMatches; }
  /* Whether a best of this kind can be believed. */
  bool trusted(unsigned kind) const;

 private:
  Moment convert(uint64_t at) const;
  void judge(uint64_t now);

  Calibration calibration_;
  Checker checker_;
  Session session_;
  Feed feed_;
  int side_choice_;
  uint64_t accel_sequence_, speed_sequence_, heading_sequence_;
  bool accel_sequenced_, speed_sequenced_, heading_sequenced_;
  uint64_t accel_at_, forward_at_, speed_at_;
  bool has_speed_, rough_;
  double kmh_, rough_forward_, rough_from_;
  uint64_t rough_at_;
  static const unsigned kBuckets = 11;  // the last ten seconds and the present one
  uint32_t buckets_[kBuckets];
  uint64_t bucket_;
};

}  // namespace grip

#endif
