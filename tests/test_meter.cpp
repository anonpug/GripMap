// SPDX-License-Identifier: MPL-2.0
#include <string.h>

#include "check.hpp"
#include "core/standstill.hpp"
#include "drive.hpp"

using namespace grip;

static bool near(double a, double b, double by) {
  return fabs(a - b) <= by;
}

static void numbers() {
  double v = 0;
  const char* const kText = "{\"acceleration\":{\"lateral\":-0.19,\"longitudinal\":65535.00}}";
  CHECK(json_number(kText, "lateral", &v) && v == -0.19);
  CHECK(json_number(kText, "longitudinal", &v) && v == 65535);
  CHECK(!json_number(kText, "acceleration", &v) && !json_number(kText, "later", &v));
  CHECK(!json_number("", "lateral", &v) && !json_number("{\"lateral\":", "lateral", &v));
  CHECK(!json_number("{\"lateral\":nan}", "lateral", &v));
  CHECK(!json_number("{\"lateral\":-}", "lateral", &v));
  CHECK(!json_number("{\"lateral\":1e99}", "lateral", &v));
}

/* Whatever the car's convention, the checks find it. */
static void conventions() {
  static const unsigned kEvery[] = {50, 100, 200, 500, 1000};
  for (int unit = 0; unit < 2; ++unit)
    for (int f = -1; f <= 1; f += 2)
      for (int s = -1; s <= 1; s += 2)
        for (int e = 0; e < 5; ++e)
          for (unsigned lag = 0; lag <= 1000; lag += 500) {
            Meter m;
            Drive d;
            d.scale = unit ? 1 / kGravity : 1;
            d.forward_sign = f;
            d.side_sign = s;
            d.every = kEvery[e];
            d.speed_lag = lag;
            CHECK(!m.trusted(kBraking) && !m.trusted(kLeftTurn));
            for (int i = 0; i < 4; ++i) d.block(m);
            const Calibration& c = m.calibration();
            CHECK(c.forward == kMatches && c.side == kMatches);
            CHECK(c.in_g == (unit == 1) && c.forward_sign == f && c.side_sign == s);
            m.reset_session(d.now);
            d.block(m);
            CHECK(near(m.session().best(kBraking).g, 0.4, 0.02));
            CHECK(near(m.session().best(kLaunch).g, 0.25, 0.02));
            CHECK(near(m.session().best(kRightTurn).g, 0.35, 0.02));
            CHECK(near(m.session().best(kLeftTurn).g, 0.35, 0.02));
            CHECK(m.trusted(kBraking) && m.trusted(kLeftTurn));
          }
}

/* Readings that have nothing to do with the drive are not believed: by luck at
 * most once in a hundred drives. */
static void nonsense() {
  unsigned believed = 0;
  for (unsigned seed = 1; seed <= 1000; ++seed) {
    Meter m;
    Drive d;
    d.random = seed * 7919;
    d.scale = 0;  // only the speed and the GPS are of the drive
    char text[96];
    uint64_t sequence = 1000000;
    for (int i = 0; i < 6; ++i) {
      for (int k = 0; k < 20; ++k) {
        d.noise = 4;
        snprintf(text, sizeof(text), "{\"acceleration\":{\"lateral\":%.2f,\"longitudinal\":%.2f}}",
                 d.rough(), d.rough());
        const double forward = k % 4 == 0 ? 0.3 : k % 4 == 2 ? -0.3 : 0;
        // The car's own readings are left out: `text` stands instead.
        d.every = 1000000000;
        m.accel(text, ++sequence, d.now);
        d.go(m, forward, k % 4 == 1 ? 0.3 : k % 4 == 3 ? -0.3 : 0, 4);
      }
    }
    CHECK(m.checker().speed_changes() >= Checker::kSpeedChanges);
    if (m.calibration().forward == kMatches || m.calibration().side == kMatches) ++believed;
  }
  CHECK(believed <= 10);
}

static void without_gps_or_forward() {
  Meter m;
  Drive d;
  d.has_gps = false;
  for (int i = 0; i < 3; ++i) d.block(m);
  CHECK(m.calibration().forward == kMatches && m.calibration().side == kUnchecked);
  CHECK(!m.trusted(kLeftTurn) && m.trusted(kBraking));
  m.set_side(1, d.now);  // the owner looked
  CHECK(m.trusted(kLeftTurn));
  d.block(m);
  const double left = m.session().best(kLeftTurn).g;
  CHECK(near(left, 0.35, 0.02));
  m.set_side(-1, d.now);
  CHECK(m.session().best(kLeftTurn).g == 0);  // the session starts again
  d.go(m, 0.3, 0, 4);
  d.go(m, 0, -0.3, 3);
  CHECK(near(m.session().best(kRightTurn).g, 0.3, 0.02) && m.session().best(kLeftTurn).g < 0.05);

  // 65535 for the forward reading: the speed gives a rough one, never a record.
  Meter n;
  Drive e;
  e.sends_forward = false;
  e.go(n, 0, 0, 3);
  e.go(n, 0.3, 0, 5);
  Moment at;
  CHECK(n.now(e.now, &at) && at.has_forward && n.forward_from_speed());
  CHECK(near(at.forward, 0.3, 0.04));
  for (int i = 0; i < 4; ++i) e.block(n);
  CHECK(!n.trusted(kBraking) && !n.trusted(kLaunch));
  CHECK(n.calibration().side == kMatches && n.trusted(kLeftTurn));
}

static void bests() {
  Meter m;
  Drive d;
  d.noise = 0;
  d.go(m, 0, 0, 3);
  d.go(m, 0.4, 0, 4);
  d.go(m, 0, 0, 3);
  const Best launch = m.session().best(kLaunch);
  CHECK(near(launch.g, 0.4, 0.01) && launch.from_kmh == 0);
  CHECK(near(launch.to_kmh, 0.4 * kGravity * 4 * 3.6, 2) && near(launch.ms, 4000, 200));
  d.go(m, 0.6, 0, 1);  // harder, but not from a standstill
  CHECK(m.session().best(kLaunch).g == launch.g);
  d.go(m, 0, 0, 2);
  const double from = d.v * 3.6;
  d.go(m, -0.7, 0, 1.5);
  const double to = d.v * 3.6;
  d.go(m, 0, 0, 3);
  const Best brake = m.session().best(kBraking);
  CHECK(near(brake.g, 0.7, 0.01) && near(brake.from_kmh, from, 1.5) && near(brake.to_kmh, to, 1.5));
  CHECK(near(brake.ms, 1500, 200));

  // One wild reading is no record; neither is a slammed door while parked.
  const double left = m.session().best(kLeftTurn).g;
  m.accel("{\"acceleration\":{\"lateral\":9.00,\"longitudinal\":0.00}}", 900001, d.now);
  d.go(m, 0, 0, 1);
  m.accel("{\"acceleration\":{\"lateral\":25.00,\"longitudinal\":-25.00}}", 900002, d.now);
  m.accel("{\"acceleration\":{\"lateral\":25.00,\"longitudinal\":-25.00}}", 900003, d.now + 20);
  CHECK(m.session().best(kLeftTurn).g <= left + 0.01 && m.session().best(kBraking).g == brake.g);
  d.go(m, -0.5, 0, 12);
  for (int i = 0; i < 4; ++i)
    m.accel("{\"acceleration\":{\"lateral\":6.00,\"longitudinal\":-8.00}}",
            910000 + static_cast<uint64_t>(i), d.now + static_cast<uint64_t>(i));
  CHECK(m.session().best(kLeftTurn).g <= left + 0.01 && m.session().best(kBraking).g == brake.g);
}

static void freshness() {
  Meter m;
  Moment at;
  CHECK(!m.now(1000, &at));
  m.speed("{\"speedActual\":50}", 1, 1000);
  CHECK(!m.now(1000, &at));  // a speed is no g-force
  m.accel("{\"acceleration\":{\"lateral\":65535.00,\"longitudinal\":65535.00}}", 1, 1000);
  CHECK(!m.now(1000, &at) && m.feed().heard && !m.feed().updates);
  m.accel("{\"acceleration\":{\"lateral\":-1.00,\"longitudinal\":0.00}}", 2, 1100);
  CHECK(m.now(1100, &at) && near(at.side, 1 / kGravity, 0.001));
  // Unchanged is not sent again: current as long as the speed comes.
  for (uint64_t t = 2000; t < 20000; t += 1000) m.speed("{\"speedActual\":50}", t, t);
  CHECK(m.now(20000, &at));
  CHECK(!m.now(22500, &at));
  m.interrupt();
  CHECK(!m.now(19000, &at));

  Meter r;
  Drive d;
  d.every = 100;
  d.go(r, 0, 0, 20);
  CHECK(r.feed().per_ten_seconds >= 90 && r.feed().per_ten_seconds <= 100);
  r.tick(d.now + 60000);
  CHECK(r.feed().per_ten_seconds == 0);
}

static void trail() {
  Meter m;
  Drive d;
  d.block(m);
  CHECK(m.session().trail_count() == Session::kTrail);
  d.go(m, 0.3, 0, 2);
  CHECK(near(m.session().trail(Session::kTrail - 1).forward, 0.3, 0.02));
}

int main() {
  numbers();
  conventions();
  nonsense();
  without_gps_or_forward();
  bests();
  freshness();
  trail();
  Standstill s;
  s.sample("{\"speedActual\":0}", 1, 1000);
  CHECK(s.motion(1000) == kMotionUnknown);
  s.sample("{\"speedActual\":0}", 2, 2000);
  CHECK(s.motion(2000) == kStandingStill && s.motion(6000) == kMotionUnknown);
  s.sample("{\"speedActual\":3}", 3, 6000);
  CHECK(s.motion(6000) == kMoving);
  printf("test_meter: %u checks passed\n", checks_made);
}
