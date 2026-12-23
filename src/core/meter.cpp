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
const double kLeastTurnSpeed = 10 / 3.6;
const double kMostRaw = 30;  // iDrive says "no value" with 65535
const double kMostG = 2;     // a road car's tyres hold less: a glitch
const double kMoving = 5;    // km/h: below it bumps and doors count for nothing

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
      turn_open_(false),
      speed_from_(0),
      speed_sum_(0),
      turn_from_(0),
      turn_sum_(0),
      speed_at_(0),
      turn_at_(0) {}

void Checker::interrupt() {
  has_side_ = has_forward_ = has_speed_ = speed_open_ = turn_open_ = false;
}

/* The readings that stood until now join the sums. iDrive passes on changes
 * only, so a reading stands until the next; the speed comes every second, and
 * without anything new for longer the feed has stopped. */
void Checker::advance(uint64_t now) {
  const uint64_t gap = now - at_;
  at_ = now;
  if (gap > kHoldMs) {
    speed_open_ = turn_open_ = false;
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
    turn_open_ = false;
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
  if (!has_side_ || !has_speed_ || kmh_ / 3.6 < kLeastTurnSpeed) return;
  if (turn_open_ && now - turn_at_ >= kStretchMs) {
    const double angle = turned(turn_from_, degrees);
    if (fabs(angle) >= kTurn) {
      if (side_.count() >= kGiveUp) side_.fade();
      side_.add(turn_sum_, angle);
    }
    turn_open_ = false;
  }
  if (!turn_open_) {
    turn_open_ = true;
    turn_from_ = degrees;
    turn_sum_ = 0;
    turn_at_ = now;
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
  first_ = count_ = 0;
  has_last_ = has_speed_ = stood_ = false;
  memset(&last_, 0, sizeof(last_));
  kmh_ = 0;
  began_ = now;
  stood_at_ = 0;
}

void Session::speed(double kmh, uint64_t now) {
  has_speed_ = true;
  kmh_ = kmh;
  if (kmh < 1) {
    stood_ = true;
    stood_at_ = now;
  }
  // The speed follows by up to a second: the end of a run is set right after it.
  for (unsigned i = 0; i < 2; ++i)
    if (runs_[i].peak > 0 && now - runs_[i].last_strong <= 1600) {
      runs_[i].to = kmh;
      keep(runs_[i], kBraking + i);
    }
}

void Session::keep(const Run& r, unsigned kind) {
  Best& b = best_[kind];
  if (r.peak <= 0 || r.peak < b.g) return;
  b.g = r.peak;
  b.from_kmh = r.from;
  b.to_kmh = r.to;
  b.ms = static_cast<uint32_t>(r.last_strong - r.began);
}

/* `g` is what two readings in a row agree on, `now_g` the newest. */
void Session::run(Run& r, unsigned kind, double g, double now_g, double open_at, bool may_open,
                  uint64_t at) {
  static const uint64_t kLull = 1000;  // a gear change is no end
  if (r.open && now_g < open_at / 2 && at - r.last_strong > kLull) r.open = false;
  if (!r.open) {
    if (now_g < open_at || !may_open) return;
    r.open = true;
    r.peak = 0;
    r.from = r.to = kmh_;
    r.began = r.last_strong = at;
  }
  if (now_g >= open_at / 2) r.last_strong = at;
  if (g > r.peak) r.peak = g;
  keep(r, kind);
}

void Session::add(const Moment& m) {
  if ((m.has_side && fabs(m.side) > kMostG) || (m.has_forward && fabs(m.forward) > kMostG)) return;
  TrailPoint& p = trail_[(first_ + count_) % kTrail];
  p.side = static_cast<float>(m.has_side ? m.side : 0);
  p.forward = static_cast<float>(m.has_forward ? m.forward : 0);
  if (count_ < kTrail)
    ++count_;
  else
    first_ = (first_ + 1) % kTrail;

  // One odd value is no record: two in a row have to reach it.
  const bool pair = has_last_ && m.at - last_.at <= kHoldMs;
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
  if (m.has_forward) {
    const bool both = pair && last_.has_forward;
    run(runs_[0], kBraking, both ? fmin(-m.forward, -last_.forward) : 0, -m.forward, 0.15, moving,
        m.at);
    const bool standing = stood_ && m.at - stood_at_ <= 2000;
    run(runs_[1], kLaunch, both ? fmin(m.forward, last_.forward) : 0, m.forward, 0.1, standing,
        m.at);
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
  accel_at_ = speed_at_ = forward_at_ = 0;
  has_speed_ = false;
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
  m.has_forward = feed_.has_forward || rough_;
  m.forward = feed_.has_forward ? feed_.forward * unit * calibration_.forward_sign
              : rough_          ? rough_forward_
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
  if (!has_side && !has_forward) return;
  if (accel_at_ && has_speed_ && kmh_ >= kMoving && now - accel_at_ > feed_.longest_gap_ms)
    feed_.longest_gap_ms = static_cast<uint32_t>(now - accel_at_);
  tick(now);
  ++feed_.updates;
  ++buckets_[now / 1000 % 10];
  accel_at_ = now;
  if (has_forward) {
    forward_at_ = now;
    rough_ = false;
  }
  checker_.accel(has_side, side, has_forward, forward, now);
  session_.add(convert(now));
}

void Meter::speed(const char* text, uint64_t sequence, uint64_t now) {
  if (!text || (speed_sequenced_ && sequence == speed_sequence_)) return;
  speed_sequenced_ = true;
  speed_sequence_ = sequence;
  double kmh;
  if (!json_number(text, "speedActual", &kmh) || kmh < 0 || kmh > 400) return;
  has_speed_ = true;
  kmh_ = kmh;
  speed_at_ = now;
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

/* A check that has passed stays passed; one that found the readings the other
 * way round, or in g, starts the session again, as its numbers were wrong. */
void Meter::judge(uint64_t now) {
  const double unit = calibration_.in_g ? 1 : 0, side = side_factor();
  const int forward = calibration_.forward_sign;
  bool in_g = false;
  int8_t sign = 1;
  if (calibration_.forward != kMatches) {
    calibration_.forward = checker_.forward(&in_g, &sign);
    if (calibration_.forward == kMatches) {
      calibration_.in_g = in_g;
      calibration_.forward_sign = sign;
    }
  }
  if (calibration_.side != kMatches) {
    calibration_.side = checker_.side(&in_g, &sign);
    if (calibration_.side == kMatches) {
      calibration_.side_sign = sign;
      if (calibration_.forward != kMatches) calibration_.in_g = in_g;
    }
  }
  if (unit != (calibration_.in_g ? 1 : 0) || side != side_factor() ||
      forward != calibration_.forward_sign)
    session_.reset(now);
}

void Meter::tick(uint64_t now) {
  const uint64_t second = now / 1000;
  if (second != bucket_) {
    const uint64_t passed = second - bucket_;
    for (uint64_t i = 1; i <= passed && i <= 10; ++i) buckets_[(bucket_ + i) % 10] = 0;
    if (passed > 10) memset(buckets_, 0, sizeof(buckets_));
    bucket_ = second;
  }
  feed_.per_ten_seconds = 0;
  for (unsigned i = 0; i < 10; ++i) feed_.per_ten_seconds += buckets_[i];
}

bool Meter::now(uint64_t now, Moment* out) const {
  // An unchanged reading is not sent again: it is current while the speed comes.
  const bool alive = (accel_at_ && now - accel_at_ <= kFreshMs) ||
                     (accel_at_ && speed_at_ && now - speed_at_ <= kFreshMs) ||
                     (rough_ && now - speed_at_ <= kFreshMs);
  if (!alive) return false;
  *out = convert(now);
  return out->has_side || out->has_forward;
}

void Meter::check_again(uint64_t now) {
  calibration_ = Calibration();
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
  return calibration_.forward == kMatches && !rough_;
}

}  // namespace grip
