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
  Stamp stamp;
  Bench() : s(disk), motion(kStandingStill) {
    s.start(true, d.now);
    pass();
  }
  const View& pass() {
    s.tick(d.now, motion, true, stamp);
    s.refresh();
    return s.view();
  }
  const View& key(Key k, int times = 1) {
    while (times--) s.key(k);
    return pass();
  }
  void drive(int blocks) {
    motion = kMoving;
    pass();  // as the app does all the while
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
    CHECK(is(b.s.view().footer, "Allow car data in NBT Manager, then reopen."));
  }
  {  // Parked on a hill the car seems to pull: no braking, and no trail.
    Bench h;
    h.d.noise = 0;
    h.drive(1);
    const Session& drive = h.s.meter().session();
    const float newest = drive.trail(drive.trail_count() - 1).forward;
    for (uint64_t i = 1; i <= 600; ++i) {
      char text[96];
      snprintf(text, sizeof(text), "{\"acceleration\":{\"lateral\":0.00,\"longitudinal\":%.2f}}",
               -0.12 * kGravity);
      h.s.meter().accel(text, 5000000 + i, h.d.now += 50);
      if (i % 20 == 0) h.s.meter().speed("{\"speedActual\":0}", 6000000 + i, h.d.now);
    }
    CHECK(is(h.pass().live.word, "Standing still") && is(h.s.view().live.more, ""));
    CHECK(is(h.s.view().live.total, "0.12"));
    CHECK(drive.trail(drive.trail_count() - 1).forward == newest);
    h.s.meter().accel("{\"acceleration\":{\"lateral\":0.00,\"longitudinal\":3.00}}", 7000000,
                      h.d.now += 50);
    CHECK(is(h.pass().live.word, "Speeding up"));  // off, before the speed says so
  }
  Bench b;
  b.d.noise = 0;
  // While it moves everything works as it does parked.
  b.d.go(b.s.meter(), 0, 0, 2);  // standing as Grip Map starts
  b.motion = kMoving;
  b.d.go(b.s.meter(), 0.3, 0, 5);
  b.d.go(b.s.meter(), -0.1, 0.35, 1);
  const View& v = b.pass();
  CHECK(v.focus == 0 && is(v.status, "Checking the readings"));
  CHECK(is(v.live.word, "Right turn") && is(v.live.more, "and light braking"));
  CHECK(v.live.dot.x < -250 && v.live.dot.y < -50);  // pushed to the left and to the front
  static const PageKind kPages[] = {kBestPage, kHistoryPage, kSettingsPage};
  for (unsigned i = 0; i < 3; ++i) {
    if (i) b.key(kTurnRight, static_cast<int>(i));  // the knob is where it was
    b.key(kPress);
    CHECK(v.page == kPages[i]);
    b.d.go(b.s.meter(), 0, 0, 1);
    CHECK(b.pass().page == kPages[i]);  // and stays while it drives on
    if (i == 2) {
      b.key(kPress);
      CHECK(is(v.lines[0].value, "Electric Blue") && !b.s.wants_save(false));
      CHECK(b.s.wants_save(true));  // on the disk at the next stop, or at the end
      b.key(kPress, 5);
      b.key(kTurnRight, 6);
      b.key(kPress);
      CHECK(v.page == kCheckPage);
      b.key(kBackKey);
      CHECK(v.page == kSettingsPage && v.focus == 6);
    }
    b.key(kBackKey);
    CHECK(v.page == kLivePage && !b.s.closing());
  }
  CHECK(v.focus == 3);
  b.s.tap(0);
  CHECK(b.pass().page == kBestPage);
  b.key(kBackKey);
  CHECK(v.focus == 0 && is(v.footer, "A few stops and turns finish the sensor check."));

  // Not one all-time best before the checks have passed; then they count.
  CHECK(b.s.all_time(kRightTurn).g == 0 && b.s.meter().session().best(kRightTurn).g > 0.3);
  b.drive(4);
  CHECK(is(v.status, "Ready") && b.s.all_time(kRightTurn).g > 0.3);
  CHECK(b.s.all_time(kBraking).g > 0.35 && b.s.all_time(kLaunch).g > 0.2);

  // The best moments.
  CHECK(is(v.footer, "For closed courses."));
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

  // The sensor check.
  b.key(kOptionKey);
  CHECK(is(v.lines[6].value, "Passed") && is(v.footer, "Press to change"));
  b.key(kTurnRight, 7);
  CHECK(is(v.footer, "Press to go back"));
  b.key(kTurnLeft);
  CHECK(is(v.footer, "Press to open"));
  b.key(kPress);
  CHECK(v.page == kCheckPage && v.focus == 1 && is(v.checks[0].value, "matches the speed"));
  CHECK(is(v.checks[1].value, "matches the GPS") && is(v.checks[2].value, "m/s2"));
  b.key(kTurnLeft);
  b.key(kPress, 2);
  CHECK(is(v.checks[0].value, "0 of 6 speed changes") && is(v.checks[1].value, "0 of 6 turns"));
  b.key(kTurnRight);
  b.key(kPress);
  CHECK(v.page == kSettingsPage && is(v.lines[6].value, "Not finished"));
  b.key(kBackKey);
  CHECK(v.page == kLivePage);

  // Settings, and all of it again after a restart.
  b.drive(4);
  b.key(kOptionKey);
  b.key(kPress);
  b.key(kTurnRight);
  b.key(kPress);
  CHECK(is(v.lines[0].value, "Electric Blue") && is(v.lines[1].value, "km/h"));
  b.key(kTurnRight, 2);
  CHECK(is(v.lines[3].label, "Circle labels") && is(v.lines[3].value, "Off"));
  b.key(kPress);
  CHECK(is(v.lines[3].value, "On"));
  b.key(kTurnRight);
  b.key(kPress);
  CHECK(is(v.lines[4].value, "Normal"));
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
  CHECK(again.settings().accent == 1 && again.settings().metric && again.settings().labels &&
        again.settings().side == 1);
  CHECK(fabs(again.all_time(kBraking).g - best) < 0.001);
  CHECK(again.meter().trusted(kBraking) && again.meter().calibration().forward == kMatches);

  CHECK(!b.s.refresh());  // nothing new: nothing to draw
  b.key(kBackKey);
  CHECK(b.s.closing());

  // Reset asks once more; turning away or waiting takes it back.
  Bench z;
  z.drive(4);
  z.key(kTurnRight, 2);
  z.key(kPress);
  CHECK(is(z.s.view().buttons[2], "Press again") && z.s.meter().session().best(kBraking).g > 0);
  z.key(kTurnRight);
  z.key(kTurnLeft);
  CHECK(is(z.s.view().buttons[2], "Reset"));
  z.key(kPress);
  z.d.now += 11000;
  z.pass();
  CHECK(is(z.s.view().buttons[2], "Reset") && z.s.meter().session().best(kBraking).g > 0);
  CHECK(z.s.view().live.outline_count >= 4);
  CHECK(z.s.sessions() == 1);
  z.key(kPress, 2);
  CHECK(z.s.meter().session().best(kBraking).g == 0 && z.s.view().live.outline_count == 0);
  CHECK(z.s.sessions() == 1);  // over, and nothing new yet

  // The history: one more with each drive, dated, the newest first.
  for (int i = 0; i < 6; ++i) {
    z.stamp.date = 20261224u + static_cast<unsigned>(i);
    z.stamp.time = 905;
    z.drive(1);
    z.key(kPress, 2);
  }
  CHECK(z.s.sessions() == 7);
  z.drive(1);
  z.key(kTurnLeft);
  z.key(kPress);
  const View& h = z.s.view();
  CHECK(h.page == kHistoryPage && h.row_count == 5 && is(h.status, "1 to 5 of 8"));
  CHECK(is(h.rows[0].when, "This session") && is(h.rows[1].when, "12/29/2026 9:05 AM"));
  CHECK(!strncmp(h.rows[1].corner, "0.3", 3) && strlen(h.rows[1].corner) == 6);
  CHECK(h.rows[1].checked[0] && h.rows[1].checked[1] && is(h.rows[1].minutes, "1 min"));
  CHECK(h.focus == 1 && h.idle[0] && !h.idle[1] && !h.idle[2]);
  z.key(kPress, 3);  // Older, as far as it goes
  CHECK(h.row_count == 3 && is(h.status, "6 to 8 of 8") && is(h.rows[2].when, "Date not known"));
  CHECK(!h.idle[0] && h.idle[1]);
  z.save();
  Screens later(z.disk);
  CHECK(later.start(true, 5000) == kLoaded && later.sessions() == 8);
  z.key(kTurnRight);
  z.key(kPress);
  CHECK(is(h.buttons[2], "Press again") && z.s.sessions() == 8);
  z.key(kPress);
  CHECK(z.s.sessions() == 1 && h.row_count == 1 && is(h.rows[0].when, "This session"));
  CHECK(h.idle[0] && h.idle[1] && h.idle[2]);
  z.key(kPress);  // nothing left to clear: it does not ask
  CHECK(is(h.buttons[2], "Clear") && z.s.sessions() == 1);
  z.key(kBackKey);
  CHECK(h.page == kLivePage && h.focus == 1);
  // No more than there is room for.
  for (int i = 0; i < 45; ++i) z.drive(1), z.s.meter().reset_session(z.d.now);
  CHECK(z.s.sessions() == kHistory);

  // A unit that was taken wrong takes its numbers with it.
  Bench u;
  u.d.scale = 1 / kGravity;  // it sends g; at first m/s2 is assumed
  u.d.go(u.s.meter(), 0, 0, 3);
  u.d.go(u.s.meter(), 1.5, 0, 2);
  u.d.go(u.s.meter(), -1.5, 0, 1.5);
  u.pass();
  const unsigned before = u.s.sessions();
  u.drive(4);
  CHECK(u.s.meter().calibration().in_g && before == 1 && u.s.sessions() == 1);
  CHECK(u.s.all_time(kBraking).g > 0.3 && u.s.all_time(kBraking).g < 0.6);

  // Left and right set by hand is not called a match with the GPS.
  Bench y;
  y.d.has_gps = false;
  y.drive(4);
  y.key(kOptionKey);
  y.key(kTurnRight, 4);
  y.key(kPress);
  CHECK(is(y.s.view().lines[6].value, "Passed"));
  y.key(kTurnRight, 2);
  y.key(kPress);
  CHECK(y.s.view().page == kCheckPage && is(y.s.view().checks[1].value, "set by you"));
  CHECK(!strstr(y.s.view().note, "GPS") && strstr(y.s.view().note, "as you set them"));

  // The dot for the cluster, on any page and only from a whole, current reading.
  {
    Bench h;
    ClusterForces now;
    CHECK(!h.s.forces(&now));
    h.d.noise = 0;
    h.motion = kMoving;
    h.d.go(h.s.meter(), 0.3, 0, 5);
    h.d.go(h.s.meter(), -0.1, 0.35, 1);
    const View& shown = h.pass();
    CHECK(h.s.forces(&now) && now.x == shown.live.dot.x && now.y == shown.live.dot.y &&
          now.x < -250);
    CHECK(now.total > 0.35 && now.total < 0.38);
    for (unsigned i = 0; i < kBests; ++i) CHECK(now.best[i] == shown.live.mark[i]);
    CHECK(now.best[kRightTurn] > 250 && !now.best[kLeftTurn]);
    h.key(kOptionKey);
    h.key(kTurnRight, 5);
    CHECK(is(shown.lines[5].label, "Cluster and HUD") && is(shown.lines[5].value, "Off"));
    static const char* const kNames[] = {"Grip outline", "Ring", "Crosshair",   "Pointer",
                                         "Number",       "Off",  "Grip outline"};
    for (unsigned i = 0; i < 7; ++i) {
      h.key(kPress);
      CHECK(h.s.settings().cluster == (i + 1) % kLooks && is(shown.lines[5].value, kNames[i]));
      CHECK(shown.lines[5].tone == (h.s.settings().cluster ? kWarn : kMuted));
      CHECK(!strncmp(shown.note, h.s.settings().cluster ? "The car's display" : "Shows the", 9));
    }
    h.s.set_cluster(true);
    h.pass();
    CHECK(shown.lines[5].tone == kMuted && !strncmp(shown.note, "Shows the", 9));
    CHECK(h.s.forces(&now));
    h.d.now += 10000;
    h.pass();
    CHECK(!h.s.forces(&now));
    h.s.meter().accel("{\"acceleration\":{\"lateral\":-3.00,\"longitudinal\":65535.00}}", 99999,
                      h.d.now);
    h.pass();
    CHECK(!h.s.forces(&now));
  }

  // Half a reading is called that.
  Bench x;
  x.d.now += 1000;
  x.s.meter().accel("{\"acceleration\":{\"lateral\":-3.00,\"longitudinal\":65535.00}}", 1, x.d.now);
  CHECK(is(x.pass().live.more, "no forward reading"));
  x.s.meter().accel("{\"acceleration\":{\"lateral\":65535.00,\"longitudinal\":3.00}}", 2, x.d.now);
  CHECK(is(x.pass().live.more, "no sideways reading"));

  // Swapped sides swap the all-time turns too, there and back.
  Bench w;
  w.drive(4);
  w.d.go(w.s.meter(), 0.3, 0, 5);
  w.d.go(w.s.meter(), 0, 0.5, 2);
  w.pass();
  const double left = w.s.all_time(kLeftTurn).g, right = w.s.all_time(kRightTurn).g;
  CHECK(right > left + 0.1 && left > 0.2);
  w.key(kOptionKey);
  w.key(kTurnRight, 4);
  w.key(kPress);  // Normal: as the GPS found it
  CHECK(w.s.all_time(kLeftTurn).g == left && w.s.all_time(kRightTurn).g == right);
  w.key(kPress);  // Swapped
  CHECK(w.s.all_time(kLeftTurn).g == right && w.s.all_time(kRightTurn).g == left);
  w.key(kPress);  // Automatic again
  CHECK(w.s.all_time(kLeftTurn).g == left && w.s.all_time(kRightTurn).g == right);

  // Reset works while it moves, or with no speed at all, with the same second press.
  static const Motion kAny[] = {kMoving, kMotionUnknown};
  for (unsigned i = 0; i < 2; ++i) {
    Bench t;
    t.drive(2);
    t.motion = kAny[i];
    t.key(kTurnRight, 2);
    t.key(kPress);
    CHECK(is(t.s.view().buttons[2], "Press again"));
    t.d.go(t.s.meter(), 0, 0, 1);
    t.key(kPress);
    CHECK(t.s.meter().session().best(kBraking).g == 0 && is(t.s.view().buttons[2], "Reset"));
  }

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

  // A history that gets shorter while its last page is open starts at the top.
  {
    Kept many;
    many.sessions = 12;
    for (unsigned i = 0; i < many.sessions; ++i) many.history[i].g[kBraking] = 0.4;
    char text[kMemoryRoom];
    const size_t size = write_memory(many, text);
    Bench o;
    o.disk.files["gripmap.dat"].assign(text, text + size);
    Screens t(o.disk);
    CHECK(t.start(true, 0) == kLoaded && t.sessions() == 12);
    t.key(kTurnRight), t.key(kPress), t.key(kPress), t.key(kPress);
    t.refresh();
    CHECK(is(t.view().status, "11 to 12 of 12"));
    Drive g;
    g.noise = 0;
    g.scale = 1 / kGravity;  // the unit was taken wrong: none of the sessions stands
    for (int i = 0; i < 4; ++i) {
      g.block(t.meter());
      t.tick(g.now, kMoving, true);
      t.refresh();
      CHECK(t.view().row_count > 0 || t.sessions() == 0);
    }
    CHECK(t.sessions() == 1 && is(t.view().status, "1 to 1 of 1"));
  }

  // Standing with the app open before the drive is no driving.
  Bench late;
  late.d.now += 30 * 60000;
  late.pass();
  late.drive(4);  // of 76 s each
  late.key(kPress);
  CHECK(late.s.view().page == kBestPage && is(late.s.view().footer, "5 min driven"));
  late.key(kTurnRight, 2), late.key(kPress, 2);  // cleared: the time starts over
  CHECK(is(late.s.view().footer, "Under 1 min driven"));
  late.d.now += 30 * 60000;
  late.pass();
  late.drive(1);
  CHECK(is(late.s.view().footer, "1 min driven"));

  // A speed that stops coming does not make the session longer.
  Bench c;
  c.drive(1);
  c.motion = kMoving;
  c.pass();
  c.motion = kMotionUnknown;
  c.d.now += 600000;
  c.key(kPress);
  CHECK(c.s.view().page == kBestPage && is(c.s.view().footer, "1 min driven"));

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
    CHECK(w.focus >= -1 && w.focus < static_cast<int>(kSettingRows) && w.page <= kHistoryPage);
  }
  printf("test_screens: %u checks passed\n", checks_made);
}
