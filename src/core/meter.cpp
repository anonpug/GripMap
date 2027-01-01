// SPDX-License-Identifier: MPL-2.0
#include "core/meter.hpp"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace grip {
namespace {

const uint64_t kFreshMs = 3000;        // a value older than this is not "now"
const uint64_t kHoldMs = 1500;         // the longest a reading stands for in a sum
const uint64_t kStretchMs = 4000;      // the length of a stretch that is compared
const double kSpeedChange = 10 / 3.6;  // m/s: a stretch with less says too little
const double kTurn = 25 * M_PI / 180;
const uint64_t kLateMs = 3500;        // the latest a GPS heading is
const uint64_t kRestMs = 2500;        // a turn is over when the heading rests this long
const double kRest = 4 * M_PI / 180;  // ... within this much
const uint64_t kLongestTurnMs = 40000;
const double kLeastTurnSpeed = 10 / 3.6;
const double kMostRaw = 30;     // iDrive says "no value" with 65535
const double kMostG = 2;        // a road car's tyres hold less: a glitch
const uint64_t kPairMs = 2500;  // two readings further apart are no pair
const uint64_t kSilentMs = 5000;
const uint64_t kStallMs = 3500;        // a launch or braking that leaves the speed alone is over
const double kJump = 60 * M_PI / 180;  // in a second no car turns that far: the GPS was lost
const double kMoving = 5;              // km/h: below it bumps and doors count for nothing

double turned(double from, double to) {
  double d = fmod(to - from, 360);
  if (d > 180) d -= 360;
  if (d < -180) d += 360;
  return d * M_PI / 180;
}

}  // namespace

bool json_number(const char* text, const char* key, double* out) {
  const size_t n = strlen(key);
  for (const char* p = strchr(text, '"'); p; p = strchr(p + 1, '"')) {
    if (strncmp(p + 1, key, n) || p[1 + n] != '"' || p[2 + n] != ':') continue;
    const char* from = p + 3 + n;
    while (*from == ' ') ++from;
    if (*from != '-' && (*from < '0' || *from > '9')) return false;  // "nan", "inf", an object
    char* end = NULL;
    const double v = strtod(from, &end);
    if (end == from || v != v || v > 1e9 || v < -1e9) return false;
    *out = v;
    return true;
  }
  return false;
}

// --- Checker

Checker::Checker()
    : has_side_(false),
      has_forward_(false),
      has_speed_(false),
      raw_side_(0),
      raw_forward_(0),
      kmh_(0),
      at_(0),
      speed_open_(false),
      speed_from_(0),
      speed_sum_(0),
      speed_at_(0),
      mark_next_(0),
      mark_count_(0),
      turning_(false),
      has_heading_(false),
      turn_since_(0),
      heading_(0),
      last_heading_(0),
      turn_sum_(0) {
  memset(marks_, 0, sizeof(marks_));
  memset(&turn_from_, 0, sizeof(turn_from_));
}

void Checker::interrupt() {
  has_side_ = has_forward_ = has_speed_ = speed_open_ = has_heading_ = false;
  forget_turn();
}

/* The readings that stood until now join the sums. iDrive passes on changes
 * only, so a reading stands until the next; the speed comes every second, and
 * without anything new for longer the feed has stopped. */
void Checker::advance(uint64_t now) {
  const uint64_t gap = now - at_;
  at_ = now;
  if (gap > kHoldMs) {
    speed_open_ = false;
    forget_turn();
    return;
  }
  const double s = static_cast<double>(gap) / 1000;
  if (has_forward_)
    speed_sum_ += raw_forward_ * s;
  else
    speed_open_ = false;
  if (has_side_ && has_speed_ && kmh_ / 3.6 >= kLeastTurnSpeed)
    turn_sum_ += raw_side_ / (kmh_ / 3.6) * s;
  else
    forget_turn();
}

void Checker::accel(bool has_side, double side, bool has_forward, double forward, uint64_t now) {
  advance(now);
  has_side_ = has_side, raw_side_ = side;
  has_forward_ = has_forward, raw_forward_ = forward;
}

void Checker::speed(double kmh, uint64_t now) {
  advance(now);
  has_speed_ = true;
  kmh_ = kmh;
  turn(now);
  if (!has_forward_) return;
  if (speed_open_ && now - speed_at_ >= kStretchMs) {
    const double change = (kmh - speed_from_) / 3.6;
    if (fabs(change) >= kSpeedChange) {
      if (forward_.count() >= kGiveUp) forward_.fade();
      forward_.add(speed_sum_, change);
    }
    speed_open_ = false;
  }
  if (!speed_open_) {
    speed_open_ = true;
    speed_from_ = kmh;
    speed_sum_ = 0;
    speed_at_ = now;
  }
}

void Checker::heading(double degrees, uint64_t now) {
  advance(now);
  if (has_heading_) {
    const double by = turned(last_heading_, degrees);
    if (fabs(by) > kJump) forget_turn();
    heading_ += by;
  }
  last_heading_ = degrees;
  has_heading_ = true;
  turn(now);
}

/* The newest mark that is not after `at`. */
const Checker::Mark* Checker::mark_before(uint64_t at) const {
  for (unsigned i = 1; i <= mark_count_; ++i) {
    const Mark& m = marks_[(mark_next_ + kMarks - i) % kMarks];
    if (m.at <= at) return &m;
  }
  return NULL;
}

void Checker::turn(uint64_t now) {
  if (!has_heading_ || !has_side_ || !has_speed_ || kmh_ / 3.6 < kLeastTurnSpeed) {
    forget_turn();
    return;
  }
  if (!mark_count_) turn_since_ = now;
  if (!mark_count_ || now - marks_[(mark_next_ + kMarks - 1) % kMarks].at >= 900) {
    const Mark m = {now, heading_, turn_sum_};
    marks_[mark_next_] = m;
    mark_next_ = (mark_next_ + 1) % kMarks;
    if (mark_count_ < kMarks) ++mark_count_;
  }
  if (!turning_) {
    // What the GPS says right after a stop may still be from before it.
    const Mark* from = now > kLateMs ? mark_before(now - kLateMs) : NULL;
    if (!from || from->at < turn_since_ + kLateMs || fabs(heading_ - from->heading) < kTurn / 3)
      return;
    turning_ = true;
    turn_from_ = *from;
    return;
  }
  const Mark* before = mark_before(now - kRestMs);
  if (before && before->at > turn_from_.at && fabs(heading_ - before->heading) < kRest) {
    const double angle = heading_ - turn_from_.heading;
    if (fabs(angle) >= kTurn) {
      if (side_.count() >= kGiveUp) side_.fade();
      side_.add(turn_sum_ - turn_from_.sum, angle);
    }
    turning_ = false;
    turn_since_ = now - kLateMs;
  } else if (now - turn_from_.at > kLongestTurnMs) {
    forget_turn();
  }
}

Verdict Checker::judge(const Trend& fit, unsigned needed, double least_match, bool* in_g,
                       int8_t* sign) {
  if (fit.count() < needed || !fit.both_ways()) return kUnchecked;
  const double k = fabs(fit.slope());
  const bool metric = k > 0.6 && k < 1.6, g = k > 0.6 * kGravity && k < 1.6 * kGravity;
  if (fit.match() >= least_match && (metric || g)) {
    *in_g = g;
    *sign = fit.slope() > 0 ? 1 : -1;
    return kMatches;
  }
  return fit.count() >= kGiveUp ? kNoMatch : kUnchecked;
}
Verdict Checker::forward(bool* in_g, int8_t* sign) const {
  return judge(forward_, kSpeedChanges, 0.85, in_g, sign);
}
Verdict Checker::side(bool* in_g, int8_t* sign) const {
  return judge(side_, kTurns, 0.85, in_g, sign);
}

// --- Session

void Session::reset(uint64_t now) {
  for (unsigned i = 0; i < kBests; ++i) best_[i] = Best();
  memset(runs_, 0, sizeof(runs_));
  memset(reach_, 0, sizeof(reach_));
  first_ = count_ = 0;
  has_last_ = has_speed_ = stood_ = false;
  memset(&last_, 0, sizeof(last_));
  kmh_ = 0;
  began_ = now;
  stood_at_ = 0;
  ++number_;
}

void Session::interrupt() {
  memset(runs_, 0, sizeof(runs_));
  has_last_ = has_speed_ = stood_ = false;
}

void Session::speed(double kmh, uint64_t now) {
  has_speed_ = true;
  kmh_ = kmh;
  if (kmh < 1) {
    stood_ = true;
    stood_at_ = now;
    // On a hill a car that stands can seem to pull: a launch begins with rolling.
    if (runs_[1].open && now - runs_[1].began > 2000) runs_[1].open = false, runs_[1].peak = 0;
  }
  for (unsigned i = 0; i < 2; ++i) {
    Run& r = runs_[i];
    if (r.open && (i ? kmh > r.mark : kmh < r.mark)) r.mark = kmh, r.mark_at = now;
  }
  // The speed follows by up to a second: the end of a run is set right after it.
  for (unsigned i = 0; i < 2; ++i)
    if (runs_[i].peak > 0 && now - runs_[i].last_strong <= 1600) {
      runs_[i].to = kmh;
      keep(runs_[i], kBraking + i);
    }
  // A stretch that has not changed the speed for a while is the tilt of a hill:
  // it has ended, and the next one is its own.
  for (unsigned i = 0; i < 2; ++i)
    if (runs_[i].open && now - runs_[i].mark_at > kStallMs)
      runs_[i].open = false, runs_[i].peak = 0;
}

void Session::keep(const Run& r, unsigned kind) {
  Best& b = best_[kind];
  // Braking makes a car slower and a launch faster. Setting off backwards does
  // neither: the speed has no sign.
  if (kind == kBraking ? r.to >= r.from : r.to < r.from + 3) return;
  if (r.peak <= 0 || r.peak < b.g) return;
  b.g = r.peak;
  b.from_kmh = r.from;
  b.to_kmh = r.to;
  // It is over when the speed stops changing, whatever the tilt still reads.
  const uint64_t end = r.mark_at < r.last_strong ? r.mark_at : r.last_strong;
  b.ms = static_cast<uint32_t>(end - r.began);
  b.rough = r.rough;
}

/* `g` is what two readings in a row agree on, `now_g` the newest. */
void Session::run(Run& r, unsigned kind, double g, double now_g, double open_at, bool may_open,
                  bool rough, uint64_t at) {
  static const uint64_t kLull = 1000;  // a gear change is no end
  if (r.open && now_g < open_at / 2 && at - r.last_strong > kLull) r.open = false;
  if (!r.open) {
    if (now_g < open_at || !may_open) return;
    r.open = true;
    r.peak = 0;
    r.rough = false;
    // A launch is from a standstill, even if the speed already says a little.
    r.from = r.to = r.mark = kind == kLaunch ? 0 : kmh_;
    r.began = r.last_strong = r.mark_at = at;
  }
  if (now_g >= open_at / 2) r.last_strong = at;
  if (g > r.peak) r.peak = g;
  r.rough = r.rough || rough;
  keep(r, kind);
}

void Session::add(const Moment& m) {
  if ((m.has_side && fabs(m.side) > kMostG) || (m.has_forward && fabs(m.forward) > kMostG)) return;
  // A parked car draws nothing, also not on a hill: the last drive's trail stays.
  if (!has_speed_ || kmh_ >= 1 || fabs(m.side) > kHill || fabs(m.forward) > kHill) {
    TrailPoint& p = trail_[(first_ + count_) % kTrail];
    p.side = static_cast<float>(m.side);
    p.forward = static_cast<float>(m.forward);
    if (count_ < kTrail)
      ++count_;
    else
      first_ = (first_ + 1) % kTrail;
  }

  // One odd value is no record: two in a row have to reach it.
  const bool pair = has_last_ && m.at - last_.at <= kPairMs;
  const bool moving = has_speed_ && kmh_ >= kMoving;
  if (pair && moving && m.has_side && last_.has_side) {
    for (unsigned kind = kLeftTurn; kind <= kRightTurn; ++kind) {
      const double sign = kind == kRightTurn ? 1 : -1;
      const double g = fmin(sign * m.side, sign * last_.side);
      if (g > best_[kind].g) {
        best_[kind].g = g;
        best_[kind].from_kmh = best_[kind].to_kmh = kmh_;
      }
    }
  }
  if (pair && moving && m.has_side && m.has_forward && last_.has_side && last_.has_forward &&
      !m.rough && !last_.rough) {
    const double g = sqrt(m.side * m.side + m.forward * m.forward);
    if (g > 0.05) {
      const double held = fmin(g, (m.side * last_.side + m.forward * last_.forward) / g);
      const double turn = atan2(m.forward, m.side) / (2 * M_PI) + 1;
      double& reach = reach_[static_cast<unsigned>(turn * kWays + 0.5) % kWays];
      if (held > reach) reach = held;
    }
  }
  if (m.has_forward) {
    const bool both = pair && last_.has_forward;
    run(runs_[0], kBraking, both ? fmin(-m.forward, -last_.forward) : 0, -m.forward, 0.15, moving,
        m.rough, m.at);
    const bool standing = stood_ && m.at - stood_at_ <= 2000;
    run(runs_[1], kLaunch, both ? fmin(m.forward, last_.forward) : 0, m.forward, 0.1, standing,
        m.rough, m.at);
  }
  last_ = m;
  has_last_ = true;
}

// --- Meter

Meter::Meter()
    : side_choice_(0),
      accel_sequence_(0),
      speed_sequence_(0),
      heading_sequence_(0),
      accel_sequenced_(false),
      speed_sequenced_(false),
      heading_sequenced_(false),
      accel_at_(0),
      forward_at_(0),
      speed_at_(0),
      has_speed_(false),
      rough_(false),
      kmh_(0),
      rough_forward_(0),
      rough_from_(-1),
      rough_at_(0),
      bucket_(0) {
  memset(&feed_, 0, sizeof(feed_));
  memset(buckets_, 0, sizeof(buckets_));
}

void Meter::interrupt() {
  checker_.interrupt();
  session_.interrupt();
  accel_at_ = speed_at_ = forward_at_ = 0;
  has_speed_ = speed_sequenced_ = false;
  feed_.has_side = feed_.has_forward = feed_.has_heading = false;
  rough_ = false;
  rough_from_ = -1;
}

double Meter::side_factor() const {
  return side_choice_ ? -1.0 * side_choice_ : calibration_.side_sign;
}

Moment Meter::convert(uint64_t at) const {
  const double unit = calibration_.in_g ? 1 : 1 / kGravity;
  Moment m;
  m.at = at;
  m.has_side = feed_.has_side;
  m.side = feed_.has_side ? feed_.side * unit * side_factor() : 0;
  const bool rough = !feed_.has_forward && rough_ && at - speed_at_ <= kFreshMs;
  m.rough = rough;
  m.has_forward = feed_.has_forward || rough;
  m.forward = feed_.has_forward ? feed_.forward * unit * calibration_.forward_sign
              : rough           ? rough_forward_
                                : 0;
  m.has_speed = has_speed_;
  m.kmh = kmh_;
  return m;
}

void Meter::accel(const char* text, uint64_t sequence, uint64_t now) {
  if (!text || (accel_sequenced_ && sequence == accel_sequence_)) return;
  accel_sequenced_ = true;
  accel_sequence_ = sequence;
  double side = 0, forward = 0;
  const bool has_side = json_number(text, "lateral", &side) && fabs(side) <= kMostRaw;
  const bool has_forward = json_number(text, "longitudinal", &forward) && fabs(forward) <= kMostRaw;
  feed_.heard = true;
  feed_.has_side = has_side, feed_.side = has_side ? side : 0;
  feed_.has_forward = has_forward, feed_.forward = has_forward ? forward : 0;
  if (!has_side && !has_forward) {
    checker_.accel(false, 0, false, 0, now);
    return;
  }
  if (accel_at_ && has_speed_ && kmh_ >= kMoving && now - accel_at_ > feed_.longest_gap_ms)
    feed_.longest_gap_ms = static_cast<uint32_t>(now - accel_at_);
  tick(now);
  ++feed_.updates;
  ++buckets_[now / 1000 % kBuckets];
  accel_at_ = now;
  if (has_forward) {
    forward_at_ = now;
    rough_ = false;
  }
  checker_.accel(has_side, side, has_forward, forward, now);
  session_.add(convert(now));
}

void Meter::speed(const char* text, uint64_t sequence, uint64_t now) {
  if (!text) return;
  // The speed that is there at the start may be hours old: only a new one
  // counts. It comes every second.
  const bool fresh = speed_sequenced_ && sequence != speed_sequence_;
  speed_sequenced_ = true;
  speed_sequence_ = sequence;
  if (!fresh) return;
  double kmh;
  if (!json_number(text, "speedActual", &kmh) || kmh < 0 || kmh > 400) return;
  has_speed_ = true;
  kmh_ = kmh;
  speed_at_ = now;
  // On the road a reading never stands still for long: the feed has stopped.
  if (kmh >= 1 && accel_at_ && now - accel_at_ > kSilentMs) checker_.accel(false, 0, false, 0, now);
  checker_.speed(kmh, now);
  session_.speed(kmh, now);
  // Some cars send no forward reading (65535): the speed gives a rough one.
  if (rough_from_ < 0 || now - rough_at_ > kFreshMs) {
    rough_from_ = kmh;
    rough_at_ = now;
    rough_ = false;
  } else if (now - rough_at_ >= 900) {
    rough_forward_ =
        (kmh - rough_from_) / 3.6 / (static_cast<double>(now - rough_at_) / 1000) / kGravity;
    rough_from_ = kmh;
    rough_at_ = now;
    rough_ = feed_.heard && !feed_.has_forward && (!forward_at_ || now - forward_at_ > kFreshMs);
    if (rough_ && !feed_.has_side) session_.add(convert(now));
  }
  judge(now);
}

void Meter::heading(const char* text, uint64_t sequence, uint64_t now) {
  if (!text || (heading_sequenced_ && sequence == heading_sequence_)) return;
  heading_sequenced_ = true;
  heading_sequence_ = sequence;
  double degrees;
  if (!json_number(text, "heading", &degrees) || degrees < -360 || degrees > 360) {
    feed_.has_heading = false;
    return;
  }
  feed_.has_heading = true;
  feed_.heading = degrees;
  checker_.heading(degrees, now);
}

/* A check that has passed stays passed, unless later drives show the opposite
 * just as clearly. Readings found the other way round, or in g, start the
 * session again, as its numbers were wrong. */
void Meter::judge(uint64_t now) {
  const bool unit = calibration_.in_g;
  const double side = side_factor();
  const int forward = calibration_.forward_sign;
  bool in_g = false;
  int8_t sign = 1;
  const Verdict f = checker_.forward(&in_g, &sign);
  if (f == kMatches) {
    calibration_.forward = f;
    calibration_.in_g = in_g;
    calibration_.forward_sign = sign;
  } else if (calibration_.forward != kMatches) {
    calibration_.forward = f;
  }
  const Verdict s = checker_.side(&in_g, &sign);
  if (s == kMatches) {
    calibration_.side = s;
    calibration_.side_sign = sign;
    if (calibration_.forward != kMatches) calibration_.in_g = in_g;
  } else if (calibration_.side != kMatches) {
    calibration_.side = s;
  }
  if (unit != calibration_.in_g || side != side_factor() || forward != calibration_.forward_sign)
    session_.reset(now);
}

void Meter::tick(uint64_t now) {
  const uint64_t second = now / 1000;
  if (second != bucket_) {
    const uint64_t passed = second - bucket_;
    for (uint64_t i = 1; i <= passed && i <= kBuckets; ++i) buckets_[(bucket_ + i) % kBuckets] = 0;
    bucket_ = second;
  }
  // The present second is not over: it would count as a slow one.
  feed_.per_ten_seconds = 0;
  for (unsigned i = 1; i < kBuckets; ++i)
    feed_.per_ten_seconds += buckets_[(bucket_ + i) % kBuckets];
}

bool Meter::speed_now(uint64_t now, double* kmh) const {
  *kmh = kmh_;
  return has_speed_ && now - speed_at_ <= kFreshMs;
}

bool Meter::now(uint64_t now, Moment* out) const {
  // An unchanged reading may not be sent again. A parked car's is current while
  // the speed comes; on the road it changes all the time.
  const bool alive = (accel_at_ && now - accel_at_ <= kFreshMs) ||
                     (accel_at_ && speed_at_ && now - speed_at_ <= kFreshMs &&
                      (kmh_ < 1 || now - accel_at_ <= kSilentMs)) ||
                     (rough_ && now - speed_at_ <= kFreshMs);
  if (!alive) return false;
  *out = convert(now);
  return out->has_side || out->has_forward;
}

void Meter::check_again(uint64_t now) {
  // What was found stays the best guess until the checks say otherwise.
  calibration_.forward = calibration_.side = kUnchecked;
  checker_ = Checker();
  feed_.updates = feed_.longest_gap_ms = 0;
  session_.reset(now);
}

void Meter::set_side(int choice, uint64_t now) {
  const double before = side_factor();
  side_choice_ = choice;
  if (before != side_factor()) session_.reset(now);
}

bool Meter::trusted(unsigned kind) const {
  const bool unit = calibration_.forward == kMatches || calibration_.side == kMatches;
  if (kind <= kRightTurn) return unit && side_known();
  return calibration_.forward == kMatches && !session_.best(kind).rough;
}

}  // namespace grip
