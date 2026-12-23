// SPDX-License-Identifier: MPL-2.0
/* A made-up drive through a town: random stops, speeds and junctions, hills, a
 * sensor that is mounted crooked, and a speed and a GPS that lag. */
#ifndef GRIP_TESTS_TRIP_HPP
#define GRIP_TESTS_TRIP_HPP

#include <math.h>
#include <stdio.h>

#include "core/meter.hpp"

class Trip {
 public:
  struct Road {
    unsigned gps_lag, speed_lag;  // ms
    double slope, offset;         // a hill's steepest part, m/s2 the sensor is off by
    unsigned every;               // ms between two readings
  };
  int forward_sign, side_sign;
  bool in_g, gps, lost, whole_degrees, only_changes;

  Trip(const Road& road, unsigned seed)
      : forward_sign(seed & 1 ? 1 : -1),
        side_sign(seed & 2 ? 1 : -1),
        in_g((seed & 4) != 0),
        gps(true),
        lost(false),
        whole_degrees(false),
        only_changes(false),
        road_(road),
        random_(seed * 7919),
        step_(0),
        sequence_(0),
        v_(0),
        accel_(0),
        heading_(chance() * 360),
        turn_(0),
        rate_(0),
        target_(0),
        hold_(3),
        next_turn_(20),
        grade_(0),
        grade_for_(0),
        told_(-1) {
    off_side_ = (chance() * 2 - 1) * road.offset;
    off_forward_ = (chance() * 2 - 1) * road.offset;
    for (unsigned i = 0; i < kPast; ++i) speeds_[i] = 0, headings_[i] = heading_;
  }

  void second(grip::Meter& m) {
    for (int i = 0; i < 20; ++i) step(m);
  }

 private:
  static const unsigned kPast = 100;

  double chance() {
    random_ = random_ * 1103515245u + 12345u;
    return (random_ >> 8 & 0xffff) / 65536.0;
  }
  void move() {
    const double dt = 0.05;
    hold_ -= dt;
    if (hold_ <= 0) {
      const double r = chance();
      target_ = r < 0.25 ? 0 : r < 0.6 ? 30 + chance() * 20 : 50 + chance() * 40;
      hold_ = 8 + chance() * 20;
    }
    double kmh = target_;
    if (turn_ != 0 || next_turn_ < 6) kmh = fmin(kmh > 0 ? kmh : 25, 22);  // slow for a corner
    const double want = kmh / 3.6 - v_;
    accel_ += ((fabs(want) < 0.3 ? want : want > 0 ? 1.8 : -2.5) - accel_) * 0.1;
    if (v_ <= 0 && accel_ < 0) accel_ = 0;
    v_ = fmax(0, v_ + accel_ * dt);
    next_turn_ -= dt;
    if (next_turn_ <= 0 && turn_ == 0 && v_ > 3 && v_ < 8)
      turn_ = (chance() < 0.5 ? -1 : 1) * (60 + chance() * 50);
    if (turn_ != 0) {
      rate_ += ((turn_ > 0 ? 20 : -20) - rate_) * 0.08;
      const double left = turn_ - rate_ * dt;
      const bool done = turn_ > 0 ? left <= 0 : left >= 0;
      turn_ = done ? 0 : left;
      if (done) next_turn_ = 15 + chance() * 60;
    } else {
      rate_ *= 0.9;
    }
    heading_ = fmod(heading_ + rate_ * dt + 360, 360);
    grade_for_ -= dt;
    if (grade_for_ <= 0) {
      grade_ = (chance() * 2 - 1) * road_.slope;
      grade_for_ = 10 + chance() * 30;
    }
  }
  void step(grip::Meter& m) {
    move();
    speeds_[step_ % kPast] = v_;
    headings_[step_ % kPast] = heading_;
    const uint64_t now = 1000 + step_ * 50;
    char text[128];
    if (step_ % (road_.every / 50) == 0) {
      const double unit = in_g ? 1 / grip::kGravity : 1;
      const double side = v_ * rate_ * M_PI / 180 + off_side_ + (chance() - 0.5) * 0.3;
      const double forward =
          accel_ + grade_ * grip::kGravity + off_forward_ + (chance() - 0.5) * 0.3;
      snprintf(text, sizeof(text), "{\"acceleration\":{\"lateral\":%.2f,\"longitudinal\":%.2f}}",
               side_sign * side * unit, forward_sign * forward * unit);
      m.accel(text, ++sequence_, now);
    }
    if (step_ % 20 == 0) {
      snprintf(text, sizeof(text), "{\"speedActual\":%d}",
               static_cast<int>(past(speeds_, road_.speed_lag) * 3.6));
      m.speed(text, ++sequence_, now);
    }
    if (step_ % 20 == 7 && gps) {
      double degrees = past(headings_, road_.gps_lag);
      if (whole_degrees) degrees = floor(degrees);
      if (lost) degrees = 0;
      if (!only_changes || degrees != told_) {
        snprintf(text, sizeof(text), "{\"GPSExtendedInfo\":{\"heading\":%.4f}}", degrees);
        m.heading(text, ++sequence_, now);
      }
      told_ = degrees;
    }
    ++step_;
  }
  double past(const double* values, unsigned ms) const {
    const uint64_t back = ms / 50;
    return values[(step_ >= back ? step_ - back : 0) % kPast];
  }

  Road road_;
  unsigned random_;
  uint64_t step_, sequence_;
  double v_, accel_, heading_, turn_, rate_, target_, hold_, next_turn_, grade_, grade_for_;
  double off_side_, off_forward_, told_;
  double speeds_[kPast], headings_[kPast];
};

#endif
