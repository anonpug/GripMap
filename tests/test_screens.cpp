// SPDX-License-Identifier: MPL-2.0
#include <string.h>

#include "check.hpp"
#include "drive.hpp"
#include "fake_disk.hpp"
#include "ui/screens.hpp"

struct Bench {
  FakeDisk disk;
  Screens s;
  Drive d;
  Motion motion;
  Bench() : s(disk), motion(kStandingStill) {
    s.start(true, d.now);
    pass();
  }
  const View& pass() {
    s.tick(d.now, motion, true);
    s.refresh();
    return s.view();
  }
  const View& key(Key k, int times = 1) {
    while (times--) s.key(k);
    return pass();
  }
  void drive(int blocks) {
    motion = kMoving;
    for (int i = 0; i < blocks; ++i) d.block(s.meter()), pass();
    motion = kStandingStill;
    pass();
  }
  void save() {
    d.now += 40000;
    pass();
    if (s.wants_save(false)) s.save();
  }
};

static bool is(const char* a, const char* b) {
  if (strcmp(a, b)) printf("\"%s\", not \"%s\"\n", a, b);
  return !strcmp(a, b);
}

int main() {
  {
    Bench b;
    CHECK(is(b.s.view().status, "Waiting for the car's g-forces") &&
          is(b.s.view().live.total, "-"));
    CHECK(!b.s.wants_save(true));
    b.s.tick(b.d.now, kMotionUnknown, false);
    b.s.refresh();
    CHECK(is(b.s.view().status, "Car data is not allowed"));
  }
  Bench b;
  b.d.noise = 0;
  // While it moves: only the circle, nothing to press.
  b.motion = kMoving;
  b.d.go(b.s.meter(), 0.3, 0, 5);
  b.d.go(b.s.meter(), -0.1, 0.35, 1);
  const View& v = b.pass();
  CHECK(v.locked && v.focus == -1 && is(v.status, "Checking the readings"));
  CHECK(is(v.live.word, "Right turn") && is(v.live.more, "and light braking"));
  CHECK(v.live.dot.x > 250 && v.live.dot.y > 50);  // right and down
  b.key(kTurnRight);
  b.key(kPress);
  b.key(kOptionKey);
  CHECK(v.page == kLivePage && !b.s.closing());
  b.motion = kStandingStill;
  b.pass();
  b.key(kOptionKey);
  CHECK(v.page == kSettingsPage);
  b.motion = kMoving;
  b.pass();
  CHECK(v.page == kLivePage);  // it drives off: back to the circle

  // Not one all-time best before the checks have passed; then they count.
  CHECK(b.s.all_time(kRightTurn).g == 0 && b.s.meter().session().best(kRightTurn).g > 0.3);
  b.drive(4);
  CHECK(is(v.status, "Ready") && b.s.all_time(kRightTurn).g > 0.3);
  CHECK(b.s.all_time(kBraking).g > 0.35 && b.s.all_time(kLaunch).g > 0.2);

  // The best moments.
  b.key(kTurnRight);
  b.key(kPress);
  CHECK(v.page == kBestPage && is(v.gauges[1].value, "0.40") && is(v.gauges[2].value, "0.30"));
  CHECK(is(v.gauges[0].title, "BEST CORNER") && v.chosen == 0);
  b.key(kTurnRight);
  b.key(kPress);
  CHECK(v.chosen == 1 && is(v.gauges[1].value, "0.40"));
  // Clearing asks once more, and a turn takes it back.
  b.key(kTurnRight);
  b.key(kPress);
  CHECK(is(v.buttons[2], "Press again"));
  b.key(kTurnLeft);
  b.key(kTurnRight);
  CHECK(is(v.buttons[2], "Clear") && b.s.all_time(kBraking).g > 0);
  b.key(kPress, 2);
  CHECK(b.s.all_time(kBraking).g == 0 && is(v.gauges[1].value, "-"));
  b.pass();
  CHECK(b.s.all_time(kBraking).g == 0);  // the session does not bring it back
  CHECK(b.s.meter().session().best(kBraking).g > 0.35);
  b.key(kBackKey);
  CHECK(v.page == kLivePage && !b.s.closing());

  // The test page.
  b.key(kTurnRight, 2);
  b.key(kPress);
  CHECK(v.page == kTestPage && is(v.checks[0].value, "matches the speed"));
  CHECK(is(v.checks[1].value, "matches the GPS") && is(v.checks[2].value, "m/s2"));
  b.key(kPress, 2);
  CHECK(is(v.checks[0].value, "0 of 6 speed changes") && is(v.checks[1].value, "0 of 6 turns"));
  b.key(kTurnRight);
  b.key(kPress);
  CHECK(v.page == kLivePage);

  // Settings, and all of it again after a restart.
  b.drive(4);
  b.key(kOptionKey);
  b.key(kPress);
  b.key(kTurnRight);
  b.key(kPress);
  CHECK(is(v.lines[0].value, "Electric Blue") && is(v.lines[1].value, "km/h"));
  b.key(kTurnRight, 2);
  b.key(kPress);
  CHECK(is(v.lines[3].value, "Normal"));
  b.key(kTurnRight, 9);
  b.key(kPress);
  CHECK(v.page == kLivePage);
  CHECK(b.s.wants_save(true));
  const double best = b.s.all_time(kBraking).g;
  CHECK(best > 0.3);
  b.disk.stop = b.disk.step;  // the disk fails once: said, and tried again
  b.save();
  b.d.go(b.s.meter(), 0, 0, 2);
  CHECK(is(b.pass().status, "Bests could not be saved") && !b.s.wants_save(false));
  b.save();
  CHECK(!b.s.wants_save(true));
  Screens again(b.disk);
  CHECK(again.start(true, 5000) == kLoaded);
  CHECK(again.settings().accent == 1 && again.settings().metric && again.settings().side == 1);
  CHECK(fabs(again.all_time(kBraking).g - best) < 0.001);
  CHECK(again.meter().trusted(kBraking) && again.meter().calibration().forward == kMatches);

  CHECK(!b.s.refresh());  // nothing new: nothing to draw
  b.key(kBackKey);
  CHECK(b.s.closing());

  // Swapped sides swap the all-time turns too, there and back.
  Bench w;
  w.drive(4);
  w.d.go(w.s.meter(), 0.3, 0, 5);
  w.d.go(w.s.meter(), 0, 0.5, 2);
  w.pass();
  const double left = w.s.all_time(kLeftTurn).g, right = w.s.all_time(kRightTurn).g;
  CHECK(right > left + 0.1 && left > 0.2);
  w.key(kOptionKey);
  w.key(kTurnRight, 3);
  w.key(kPress);  // Normal: as the GPS found it
  CHECK(w.s.all_time(kLeftTurn).g == left && w.s.all_time(kRightTurn).g == right);
  w.key(kPress);  // Swapped
  CHECK(w.s.all_time(kLeftTurn).g == right && w.s.all_time(kRightTurn).g == left);
  w.key(kPress);  // Automatic again
  CHECK(w.s.all_time(kLeftTurn).g == left && w.s.all_time(kRightTurn).g == right);

  // The speed stops coming on the road: the buttons stay locked.
  w.motion = kMoving;
  CHECK(w.pass().locked);
  w.motion = kMotionUnknown;
  CHECK(w.pass().locked);
  w.motion = kStandingStill;
  CHECK(!w.pass().locked);

  // Rough numbers from the speed never become all-time bests.
  Bench q;
  q.drive(4);
  const double braking = q.s.all_time(kBraking).g;
  q.d.sends_forward = false;
  q.d.go(q.s.meter(), 0, 0, 5);
  q.d.go(q.s.meter(), 0.5, 0, 6);
  q.d.go(q.s.meter(), -0.9, 0, 3);
  q.d.go(q.s.meter(), 0, 0, 3);
  CHECK(q.s.meter().session().best(kBraking).g > braking + 0.1);
  q.d.sends_forward = true;
  q.d.go(q.s.meter(), 0, 0, 3);
  q.pass();
  CHECK(q.s.all_time(kBraking).g == braking);

  // Any keys in any order.
  Bench r;
  r.d.block(r.s.meter());
  unsigned seed = 5;
  for (int i = 0; i < 20000; ++i) {
    seed = seed * 1103515245u + 12345u;
    const unsigned what = seed >> 16 & 15;
    if (what < 7)
      r.s.key(static_cast<Key>(what));
    else if (what < 12)
      r.s.tap(seed >> 20 & 7);
    else if (what == 12)
      r.motion = static_cast<Motion>((seed >> 20) % 3);
    r.d.now += 50;
    const View& w = r.pass();
    CHECK(w.focus >= -1 && w.focus < 6 && w.page <= kSettingsPage);
    CHECK(!w.locked || w.page == kLivePage);
  }
  printf("test_screens: %u checks passed\n", checks_made);
}
