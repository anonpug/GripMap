// SPDX-License-Identifier: MPL-2.0
#include <string.h>

#include "check.hpp"
#include "core/stamp.hpp"
#include "core/standstill.hpp"
#include "drive.hpp"
#include "trip.hpp"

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
  // On the road a reading that stays the same is one that has stopped coming.
  for (uint64_t t = 2000; t < 20000; t += 1000) {
    m.speed("{\"speedActual\":50}", t, t);
    CHECK(m.now(t, &at) == (t <= 6100));
  }
  // Parked it may stand still: current as long as the speed comes.
  for (uint64_t t = 20000; t < 40000; t += 1000) m.speed("{\"speedActual\":0}", t, t);
  CHECK(m.now(40000, &at));
  CHECK(!m.now(42500, &at));
  m.interrupt();
  CHECK(!m.now(19000, &at));

  Meter r;
  Drive d;
  d.every = 100;
  d.go(r, 0, 0, 20);
  CHECK(r.feed().per_ten_seconds >= 99 && r.feed().per_ten_seconds <= 101);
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

/* Half an hour in town, with a GPS that lags, hills and a crooked sensor: the
 * checks may stay unsure, but are never wrong. */
static void city() {
  static const Trip::Road kRoads[] = {{0, 400, 0, 0, 100},
                                      {2000, 400, 0.03, 0.2, 100},
                                      {2000, 1000, 0.06, 0.3, 50},
                                      {1000, 1000, 0.1, 0.3, 1000},
                                      {3000, 1000, 0.06, 0.5, 200}};
  for (unsigned r = 0; r < sizeof(kRoads) / sizeof(*kRoads); ++r) {
    unsigned forward = 0, side = 0;
    for (unsigned seed = 1; seed <= 40; ++seed) {
      Meter m;
      Trip t(kRoads[r], seed);
      for (int second = 0; second < 1800; ++second) {
        t.second(m);
        const Calibration& c = m.calibration();
        CHECK(c.forward != kMatches || (c.forward_sign == t.forward_sign && c.in_g == t.in_g));
        CHECK(c.side != kMatches || c.side_sign == t.side_sign);
      }
      forward += m.calibration().forward == kMatches;
      side += m.calibration().side == kMatches;
    }
    CHECK(forward >= 36 && side >= 32);
  }
}

/* A tunnel, headings in whole degrees, only when they change, or 0 for a while. */
static void trouble() {
  const Trip::Road road = {1000, 400, 0.03, 0.2, 100};
  for (int kind = 0; kind < 4; ++kind) {
    unsigned side = 0;
    for (unsigned seed = 1; seed <= 20; ++seed) {
      Meter m;
      Trip t(road, seed);
      t.whole_degrees = kind >= 1;
      t.only_changes = kind == 2;
      for (int second = 0; second < 1800; ++second) {
        t.gps = kind || second % 300 > 60;
        t.lost = kind == 3 && second % 120 < 20;
        t.second(m);
        CHECK(m.calibration().side != kMatches || m.calibration().side_sign == t.side_sign);
      }
      side += m.calibration().side == kMatches;
    }
    CHECK(side >= 16);
  }
}

static void say(Meter& m, uint64_t now, double kmh, double forward) {
  static uint64_t sequence = 5000000;
  char text[96];
  if (now % 1000 == 0) {
    snprintf(text, sizeof(text), "{\"speedActual\":%d}", static_cast<int>(kmh));
    m.speed(text, ++sequence, now);
  }
  snprintf(text, sizeof(text), "{\"acceleration\":{\"lateral\":0.00,\"longitudinal\":%.2f}}",
           forward * kGravity);
  m.accel(text, ++sequence, now);
}

/* The speed has no sign: neither reversing nor a hill makes a record. */
static void backwards() {
  Meter m;
  uint64_t now = 1000;
  for (; now < 4000; now += 100) say(m, now, 0, 0);
  double v = 0;
  for (; now < 8000; now += 100) say(m, now, v += 0.7, -0.2);  // off, backwards
  for (; now < 9000; now += 100) say(m, now, v, 0);
  CHECK(m.session().best(kBraking).g == 0);
  for (; now < 11000; now += 100) say(m, now, v = fmax(v - 1.4, 0), 0.4);
  for (; now < 40000; now += 100) say(m, now, 0, 0.15);  // parked on a hill
  CHECK(m.session().best(kLaunch).g == 0 && m.session().best(kBraking).g == 0);
  for (; now < 44000; now += 100) say(m, now, v += 1.4, 0.55);  // and off, uphill
  for (; now < 46000; now += 100) say(m, now, v, 0.15);
  const Best& launch = m.session().best(kLaunch);
  CHECK(near(launch.g, 0.55, 0.01) && launch.from_kmh == 0 && launch.ms <= 8000);
}

/* Nothing that spans a pause counts, nor does a reading that has ended. */
static void pauses() {
  Meter m;
  uint64_t now = 1000;
  for (; now < 4500; now += 100) say(m, now, 80, 0);
  for (; now < 5600; now += 100) say(m, now, 65, -0.5);
  const Best before = m.session().best(kBraking);
  CHECK(near(before.g, 0.5, 0.01) && before.from_kmh == 80 && before.to_kmh == 65);
  // Back within a moment, still braking just as hard, much slower by now.
  m.interrupt();
  for (now = 6000; now < 7900; now += 100) say(m, now, 20, -0.5);
  CHECK(m.session().best(kBraking).to_kmh == 65 && m.session().best(kBraking).ms == before.ms);

  Meter n;
  n.speed("{\"speedActual\":50}", 1, 1000);
  n.accel("{\"acceleration\":{\"lateral\":-1.00,\"longitudinal\":1.00}}", 1, 1000);
  n.accel("{\"acceleration\":{\"lateral\":65535.00,\"longitudinal\":65535.00}}", 2, 1500);
  for (uint64_t t = 2000; t < 60000; t += 1000)
    n.speed(t / 8000 % 2 ? "{\"speedActual\":50}" : "{\"speedActual\":80}", t, t);
  CHECK(n.checker().speed_changes() == 0);
}

/* What stopped coming on the road is not taken for a force that goes on. */
static void silence() {
  Meter m;
  uint64_t sequence = 1;
  m.speed("{\"speedActual\":50}", ++sequence, 1000);
  m.accel("{\"acceleration\":{\"lateral\":-1.00,\"longitudinal\":1.00}}", 1, 1000);
  for (uint64_t t = 2000; t < 200000; t += 1000) {
    char text[40];
    snprintf(text, sizeof(text), "{\"speedActual\":%d}", t / 10000 % 2 ? 50 : 90);
    m.speed(text, ++sequence, t);
  }
  CHECK(m.checker().speed_changes() <= 1);
}

/* The outline has what two readings in a row agree on, in its direction. */
static void outline() {
  Meter m;
  Drive d;
  d.noise = 0;
  d.go(m, 0.4, 0, 6);
  d.go(m, 0, 0.6, 4);
  d.go(m, -0.5, 0, 1);
  const Session& s = m.session();
  CHECK(near(s.reach(0), 0.6, 0.01));                       // right
  CHECK(near(s.reach(Session::kWays / 4), 0.4, 0.01));      // gas
  CHECK(near(s.reach(Session::kWays * 3 / 4), 0.5, 0.01));  // brake
  CHECK(s.reach(Session::kWays / 2) == 0);                  // no left turn
  m.accel("{\"acceleration\":{\"lateral\":15.00,\"longitudinal\":0.00}}", 900001, d.now);
  CHECK(s.reach(Session::kWays / 2) < 0.05 && near(s.reach(0), 0.6, 0.01));  // one odd value
  m.reset_session(d.now);
  CHECK(s.reach(0) == 0);
}

/* Down a long hill the tilt alone reads like light braking, whether the car
 * gains speed or holds it. The hard braking at the bottom is timed on its own. */
static void descent() {
  for (int gaining = 0; gaining < 2; ++gaining) {
    Meter m;
    uint64_t now = 1000;
    for (; now < 5000; now += 100) say(m, now, 80, 0);
    double v = 80;
    for (; now < 5300; now += 100) say(m, now, v, -0.16);  // a touch on the brake
    for (; now < 30000; now += 100) say(m, now, v += gaining ? 0.08 : 0, -0.1);
    const double from = v;
    for (; now < 31800; now += 100) say(m, now, v -= 0.9, -0.55);
    for (; now < 35000; now += 100) say(m, now, v, -0.1);
    const Best& b = m.session().best(kBraking);
    CHECK(near(b.g, 0.55, 0.01) && near(b.from_kmh, from, 2) && b.to_kmh < from - 12);
    CHECK(b.ms <= 3000);
  }
}

/* Off uphill: the tilt goes on reading like gas once the car holds its speed,
 * and the launch is timed to where it stopped gaining. */
static void uphill() {
  Meter m;
  uint64_t now = 1000;
  for (; now < 5000; now += 100) say(m, now, 0, 0);
  double v = 0;
  for (; now < 9000; now += 100) say(m, now, v += 1.5, 0.5);
  for (; now < 40000; now += 100) say(m, now, v, 0.1);
  const Best& b = m.session().best(kLaunch);
  CHECK(near(b.g, 0.5, 0.01) && b.from_kmh == 0 && near(b.to_kmh, v, 1) && b.ms <= 5000);
}

/* The speed that is there when Grip Map starts may be hours old. */
static void stale() {
  Meter m;
  m.accel("{\"acceleration\":{\"lateral\":0.00,\"longitudinal\":0.00}}", 50, 1000);
  m.speed("{\"speedActual\":57}", 100, 1000);  // left from before
  double kmh;
  CHECK(!m.speed_now(1000, &kmh));
  for (uint64_t now = 1100; now < 12000; now += 100) say(m, now, 0, 0);
  CHECK(m.speed_now(11900, &kmh) && kmh == 0 && m.checker().speed_changes() == 0);
  // Back from behind iDrive: what is there now may be from the time away.
  m.interrupt();
  m.speed("{\"speedActual\":57}", 200, 60000);
  CHECK(!m.speed_now(60000, &kmh));
  m.speed("{\"speedActual\":56}", 201, 61000);
  CHECK(m.speed_now(61000, &kmh) && kmh == 56);
}

static void clock() {
  CarClock c;
  char text[40];
  const char* const kTime =
      "{\"time\":{\"hour\":15,\"minute\":41,\"second\":9,\"date\":23,\"month\":12,\"weekday\":3,"
      "\"year\":2026}}";
  CHECK(!c.now(1000).date);
  c.sample(kTime, 1, 1000);
  CHECK(!c.now(1000).date);  // it may have been there for hours
  c.sample(kTime, 2, 1000);
  CHECK(c.now(2000).date == 20261223 && c.now(2000).time == 1541);
  say_stamp(text, sizeof(text), c.now(2000), false);
  CHECK(!strcmp(text, "12/23/2026 3:41 PM"));
  say_stamp(text, sizeof(text), c.now(2000), true);
  CHECK(!strcmp(text, "23.12.2026 15:41"));
  c.sample(kTime, 2, 50000);  // left behind: not new
  CHECK(!c.now(70000).date);
  c.sample("{\"time\":{\"hour\":0,\"minute\":5,\"second\":9,\"date\":1,\"month\":1,\"year\":2000}}",
           3, 71000);
  CHECK(!c.now(71000).date);
  c.sample(kTime, 4, 72000);
  c.forget();  // back from behind iDrive
  c.sample(kTime, 4, 73000);
  CHECK(!c.now(73000).date);
  c.sample(kTime, 5, 74000);
  CHECK(c.now(74000).date == 20261223);
  Stamp midnight;
  midnight.date = 20260101;
  say_stamp(text, sizeof(text), midnight, false);
  CHECK(!strcmp(text, "01/01/2026 12:00 AM"));
}

/* A direction that turns out wrong is put right. */
static void second_thoughts() {
  Meter m;
  Drive d;
  Calibration wrong;
  wrong.forward = wrong.side = kMatches;
  wrong.side_sign = 1;  // the drive's is -1
  wrong.forward_sign = -1;
  m.set_calibration(wrong);
  for (int i = 0; i < 4; ++i) d.block(m);
  CHECK(m.calibration().side_sign == -1 && m.calibration().forward_sign == 1);
  CHECK(near(m.session().best(kBraking).g, 0.4, 0.05));
  // Checking again keeps what was found as the best guess.
  m.check_again(d.now);
  CHECK(m.calibration().side == kUnchecked && m.calibration().side_sign == -1);
}

/* Ten readings a second are ten, whenever in a second one looks. */
static void rate() {
  Meter m;
  uint64_t now = 5000, sequence = 0;
  char text[80];
  for (int i = 0; i < 2000; ++i, now += 10) {
    if (i % 10 == 0) {
      snprintf(text, sizeof(text), "{\"acceleration\":{\"lateral\":%d.00,\"longitudinal\":0.00}}",
               i / 10 % 3);
      m.accel(text, ++sequence, now);
    }
    m.tick(now);
    if (i >= 1100) CHECK(m.feed().per_ten_seconds == 100);
  }
}

int main() {
  rate();
  numbers();
  conventions();
  nonsense();
  without_gps_or_forward();
  bests();
  freshness();
  trail();
  descent();
  uphill();
  stale();
  city();
  trouble();
  backwards();
  pauses();
  silence();
  outline();
  clock();
  second_thoughts();
  Standstill s;
  s.sample("{\"speedActual\":0}", 1, 1000);
  CHECK(s.motion(1000) == kMotionUnknown);
  s.sample("{\"speedActual\":0}", 2, 2000);
  CHECK(s.motion(2000) == kStandingStill && s.motion(6000) == kMotionUnknown);
  s.sample("{\"speedActual\":3}", 3, 6000);
  CHECK(s.motion(6000) == kMoving);
  s.sample("{\"speedActual\":3}", 4, 7000);  // the same speed again, a second later
  CHECK(s.motion(9500) == kMoving && s.motion(10500) == kMotionUnknown);
  s.forget();  // what is there when it comes back may be from the last drive
  s.sample("{\"speedActual\":57}", 40, 20000);
  s.sample("{\"speedActual\":57}", 40, 20050);
  CHECK(s.motion(20050) == kMotionUnknown);
  s.sample("{\"speedActual\":0}", 41, 20900);
  CHECK(s.motion(20900) == kStandingStill);
  printf("test_meter: %u checks passed\n", checks_made);
}
