// SPDX-License-Identifier: MPL-2.0
#include "ui/screens.hpp"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace grip {
namespace {

const char* const kAccentNames[kAccents] = {"BMW Orange",  "Electric Blue", "Neon Green",
                                            "Ultraviolet", "Race Red",      "Racing Yellow"};
enum SettingRow { kAccentRow, kUnitRow, kRingRow, kSideRow, kDoneRow };

template <size_t N>
void say(char (&out)[N], const char* text) {
  snprintf(out, N, "%s", text);
}

/* "0.71", without the C library's floating point. */
void say_g(char* out, size_t room, double g) {
  const int n = static_cast<int>(fabs(g) * 100 + 0.5);
  snprintf(out, room, "%d.%02d", n / 100, n % 100);
}
void say_signed(char* out, size_t room, double v) {
  char digits[16];
  say_g(digits, sizeof(digits), v);
  snprintf(out, room, "%s%s", v < 0 && strcmp(digits, "0.00") ? "-" : "", digits);
}
void say_tenths(char* out, size_t room, uint32_t tenths, const char* unit) {
  snprintf(out, room, "%lu.%lu%s", static_cast<unsigned long>(tenths / 10),
           static_cast<unsigned long>(tenths % 10), unit);
}

int16_t thousandths(double part) {
  return static_cast<int16_t>(fmax(fmin(part, 1), -1) * 1000);
}
ViewDot place(double side, double forward, double ring) {
  double x = side / ring, y = -forward / ring;
  const double far = sqrt(x * x + y * y);
  if (far > 1) x /= far, y /= far;  // on the outer ring, where it points
  const ViewDot d = {thousandths(x), thousandths(y)};
  return d;
}

}  // namespace

Screens::Screens(Disk& disk)
    : memory_(disk),
      session_(0),
      side_(1),
      now_(0),
      motion_(kMotionUnknown),
      moving_(false),
      car_data_(false),
      closing_(false),
      dirty_(false),
      failed_(false),
      all_time_(false),
      sure_(false),
      save_from_(0),
      page_(kLivePage),
      focus_(0) {
  memset(counted_, 0, sizeof(counted_));
  memset(&view_, 0, sizeof(view_));
}

Loaded Screens::start(bool load, uint64_t now) {
  now_ = now;
  save_from_ = now + 3000;
  const Loaded out = load ? memory_.load(&kept_) : kFirstRun;
  meter_.set_calibration(kept_.calibration);
  meter_.set_side(kept_.settings.side, now);
  meter_.reset_session(now);
  session_ = meter_.session().number();
  side_ = meter_.side_factor();
  return out;
}

void Screens::tick(uint64_t now, Motion motion, bool car_data) {
  now_ = now;
  motion_ = motion;
  // A speed that stops coming while the car drives does not make it a parked one.
  if (motion != kMotionUnknown) moving_ = motion == kMoving;
  car_data_ = car_data;
  meter_.tick(now);
  if (locked() && page_ != kLivePage) go(kLivePage);
  collect();
}

/* The session's bests become all-time ones once their readings have passed the
 * checks. What was cleared does not come back by itself. */
void Screens::collect() {
  if (side_ != meter_.side_factor()) {
    // The other way round: then so were the turns that already count.
    side_ = meter_.side_factor();
    const Best left = kept_.best[kLeftTurn];
    kept_.best[kLeftTurn] = kept_.best[kRightTurn];
    kept_.best[kRightTurn] = left;
    dirty_ = true;
  }
  if (session_ != meter_.session().number()) {
    session_ = meter_.session().number();
    memset(counted_, 0, sizeof(counted_));
  }
  for (unsigned i = 0; i < kBests; ++i) {
    const Best& b = meter_.session().best(i);
    if (!meter_.trusted(i) || b.g < counted_[i] || b.g <= 0) continue;
    counted_[i] = b.g;
    Best& all = kept_.best[i];
    // The same run again: its end speed and time have moved on.
    if (b.g < all.g || (b.g == all.g && b.to_kmh == all.to_kmh && b.ms == all.ms)) continue;
    all = b;
    dirty_ = true;
  }
  const Calibration &a = kept_.calibration, &b = meter_.calibration();
  if (a.forward != b.forward || a.side != b.side || a.in_g != b.in_g ||
      a.forward_sign != b.forward_sign || a.side_sign != b.side_sign) {
    kept_.calibration = b;
    dirty_ = true;
  }
}

void Screens::go(PageKind page) {
  page_ = page;
  focus_ = page == kBestPage && all_time_ ? 1 : 0;
  sure_ = false;
}

unsigned Screens::slots() const {
  return page_ == kSettingsPage ? kSettingRows : page_ == kTestPage ? 2 : kButtons;
}

void Screens::key(Key key) {
  if (key == kBackKey) {
    if (page_ == kLivePage)
      closing_ = true;
    else
      go(kLivePage);
    return;
  }
  if (locked()) return;
  switch (key) {
    case kTurnLeft:
    case kTiltLeft:
      if (focus_) --focus_;
      sure_ = false;
      break;
    case kTurnRight:
    case kTiltRight:
      if (focus_ + 1 < slots()) ++focus_;
      sure_ = false;
      break;
    case kOptionKey:
      go(page_ == kSettingsPage ? kLivePage : kSettingsPage);
      break;
    case kPress:
      press();
      break;
    default:
      break;
  }
}

void Screens::tap(unsigned slot) {
  if (locked() || slot >= slots()) return;
  if (slot != focus_) sure_ = false;
  focus_ = slot;
  press();
}

void Screens::press() {
  Settings& s = kept_.settings;
  if (page_ == kLivePage) {
    if (focus_ == 0)
      meter_.reset_session(now_);
    else
      go(focus_ == 1 ? kBestPage : focus_ == 2 ? kTestPage : kSettingsPage);
  } else if (page_ == kBestPage) {
    if (focus_ < 2) {
      all_time_ = focus_ == 1;
    } else if (focus_ == 3) {
      go(kLivePage);
    } else if (!sure_) {
      sure_ = true;  // asks once more
    } else {
      sure_ = false;
      if (all_time_) {
        for (unsigned i = 0; i < kBests; ++i) kept_.best[i] = Best();
        for (unsigned i = 0; i < kBests; ++i) counted_[i] = meter_.session().best(i).g + 0.0001;
        dirty_ = true;
      } else {
        meter_.reset_session(now_);
      }
    }
  } else if (page_ == kTestPage) {
    if (focus_ == 1) {
      go(kLivePage);
    } else if (!sure_) {
      sure_ = true;
    } else {
      sure_ = false;
      meter_.check_again(now_);
      collect();
    }
  } else {
    switch (focus_) {
      case kAccentRow:
        s.accent = static_cast<uint8_t>((s.accent + 1) % kAccents);
        break;
      case kUnitRow:
        s.metric = !s.metric;
        break;
      case kRingRow:
        s.ring = !s.ring;
        break;
      case kSideRow:
        s.side = static_cast<int8_t>(s.side == 0 ? 1 : s.side == 1 ? -1 : 0);
        meter_.set_side(s.side, now_);
        break;
      default:
        go(kLivePage);
        return;
    }
    dirty_ = true;
  }
}

bool Screens::wants_save(bool last) const {
  if (!dirty_ || !memory_.may_save()) return false;
  return last || (motion_ != kMoving && now_ >= save_from_);
}
void Screens::save() {
  failed_ = !memory_.save(kept_);
  dirty_ = failed_;  // tried again in a while
  save_from_ = now_ + (failed_ ? 30000 : 3000);
}

// --- What is shown

void Screens::say_speed(char* out, size_t room, double kmh) const {
  const double v = kept_.settings.metric ? kmh : kmh / 1.609344;
  snprintf(out, room, "%d %s", static_cast<int>(v + 0.5), kept_.settings.metric ? "km/h" : "mph");
}

void Screens::say_status(View* v) const {
  Moment m;
  const Calibration& c = meter_.calibration();
  if (!car_data_) {
    say(v->status, "Car data is not allowed");
    v->status_tone = kBad;
  } else if (!meter_.now(now_, &m)) {
    say(v->status, "Waiting for the car's g-forces");
    v->status_tone = kWarn;
  } else if (failed_) {
    say(v->status, "Bests could not be saved");
    v->status_tone = kBad;
  } else if (c.forward != kMatches || !meter_.side_known()) {
    say(v->status, meter_.forward_from_speed()                   ? "No forward reading: rough"
                   : c.forward == kNoMatch || c.side == kNoMatch ? "Readings do not add up"
                                                                 : "Checking the readings");
    v->status_tone = kWarn;
  } else {
    say(v->status, locked() ? "Recording" : "Ready");
    v->status_tone = kGood;
  }
}

void Screens::fill_live(View* v) const {
  static const char* const kNames[] = {"Reset", "Best", "Test", "Settings"};
  for (unsigned i = 0; i < kButtons; ++i) say(v->buttons[i], kNames[i]);
  v->button_count = kButtons;
  say(v->footer, "Closed course use. Buttons lock while moving.");

  ViewLive& l = v->live;
  const double ring = ring_g();
  Moment m;
  if (meter_.now(now_, &m)) {
    double total = sqrt(m.side * m.side + m.forward * m.forward);
    // Parked, the last digit would never rest, and the screen with it.
    if (total < 0.03 && !locked()) total = m.side = m.forward = 0;
    say_g(l.total, sizeof(l.total), fmin(total, 9.99));
    l.has_dot = 1;
    l.dot = place(m.side, m.forward, ring);
    const bool turning = fabs(m.side) >= fabs(m.forward);
    const char* const side = m.side > 0 ? "Right turn" : "Left turn";
    if (total < 0.06) {
      say(l.word, "Steady");
    } else {
      say(l.word, turning ? side : m.forward > 0 ? "Speeding up" : "Braking");
      const double other = turning ? m.forward : m.side;
      if (fabs(other) >= 0.08) {
        const char* const what = !turning        ? (other > 0 ? "turning right" : "turning left")
                                 : m.forward > 0 ? "gas"
                                                 : "braking";
        snprintf(l.more, sizeof(l.more), "and %s%s", fabs(other) < 0.3 && turning ? "light " : "",
                 what);
      }
    }
  } else {
    say(l.total, "-");
    say(l.word, "No reading");
  }
  double kmh;
  if (meter_.speed_now(now_, &kmh)) say_speed(l.speed, sizeof(l.speed), kmh);
  const Session& s = meter_.session();
  l.trail_count = static_cast<uint16_t>(s.trail_count());
  for (unsigned i = 0; i < s.trail_count(); ++i)
    l.trail[i] = place(s.trail(i).side, s.trail(i).forward, ring);
  for (unsigned i = 0; i < kBests; ++i) {
    const double g = s.best(i).g;
    l.fill[i] = thousandths(g / ring);
    l.mark[i] = l.fill[i];
    if (g > 0) {
      say_g(l.best[i], sizeof(l.best[i]), g);
      strcat(l.best[i], " g");
    } else {
      say(l.best[i], "-");
    }
  }
  say(l.ring, kept_.settings.ring ? "0.6 g" : "1.2 g");
}

void Screens::fill_best(View* v) const {
  static const char* const kNames[] = {"Session", "All time", "Clear", "Back"};
  for (unsigned i = 0; i < kButtons; ++i) say(v->buttons[i], kNames[i]);
  if (sure_) say(v->buttons[2], "Press again");
  v->button_count = kButtons;
  v->chosen = all_time_ ? 1 : 0;

  const Session& s = meter_.session();
  const uint64_t minutes = (now_ - s.began()) / 60000;
  if (sure_)
    say(v->footer, all_time_ ? "This clears the all-time bests." : "This clears the session.");
  else if (all_time_)
    say(v->footer, meter_.calibration().forward == kMatches && meter_.side_known()
                       ? "Counts only readings that passed the checks."
                       : "Counts once the checks in Test have passed.");
  else
    snprintf(v->footer, sizeof(v->footer), "Session %lu min", static_cast<unsigned long>(minutes));
  say(v->status, all_time_ ? "Best of all time" : "Best of this session");
  v->status_tone = kMuted;

  const Best* b[kBests];
  for (unsigned i = 0; i < kBests; ++i) b[i] = all_time_ ? &kept_.best[i] : &s.best(i);
  const unsigned corner = b[kRightTurn]->g > b[kLeftTurn]->g ? kRightTurn : kLeftTurn;
  const unsigned kinds[3] = {corner, kBraking, kLaunch};
  static const char* const kTitles[3] = {"BEST CORNER", "HARDEST BRAKING", "BEST LAUNCH"};
  for (unsigned i = 0; i < 3; ++i) {
    ViewGauge& g = v->gauges[i];
    const Best& best = *b[kinds[i]];
    say(g.title, kTitles[i]);
    g.warm = i > 0;
    if (best.g <= 0) {
      say(g.value, "-");
      say(g.line[0], "Nothing yet");
      continue;
    }
    say_g(g.value, sizeof(g.value), best.g);
    g.fill = thousandths(best.g / 1.2);
    char speed[16];
    if (i == 0) {
      say(g.line[0], corner == kRightTurn ? "Right turn" : "Left turn");
      say_speed(speed, sizeof(speed), best.from_kmh);
      snprintf(g.line[1], sizeof(g.line[1]), "at %s", speed);
    } else {
      const double unit = kept_.settings.metric ? 1 : 1 / 1.609344;
      say_speed(speed, sizeof(speed), best.to_kmh);
      snprintf(g.line[0], sizeof(g.line[0]), "%d to %s",
               static_cast<int>(best.from_kmh * unit + 0.5), speed);
      char time[16];
      say_tenths(time, sizeof(time), (best.ms + 50) / 100, " s");
      snprintf(g.line[1], sizeof(g.line[1]), "in %s", time);
    }
  }
}

void Screens::fill_test(View* v) const {
  say(v->buttons[0], sure_ ? "Press again" : "Check again");
  say(v->buttons[1], "Back");
  v->button_count = 2;
  say(v->footer,
      sure_ ? "This starts the checks from zero." : "A photo of this page tells what works.");

  const Feed& f = meter_.feed();
  static const char* const kLabels[kTestRows] = {"Sideways",    "Forward",      "Speed",
                                                 "GPS heading", "New readings", "Longest gap"};
  for (unsigned i = 0; i < kTestRows; ++i) {
    say(v->lines[i].label, kLabels[i]);
    say(v->lines[i].value, "none");
    v->lines[i].tone = kWarn;
  }
  Moment m;
  const bool current = meter_.now(now_, &m);
  if (current && f.has_side) say_signed(v->lines[0].value, sizeof(v->lines[0].value), f.side);
  if (current && f.has_forward)
    say_signed(v->lines[1].value, sizeof(v->lines[1].value), f.forward);
  else if (current && meter_.forward_from_speed())
    say(v->lines[1].value, "none, using speed");
  double kmh;
  if (meter_.speed_now(now_, &kmh)) say_speed(v->lines[2].value, sizeof(v->lines[2].value), kmh);
  if (f.has_heading)
    snprintf(v->lines[3].value, sizeof(v->lines[3].value), "%d",
             static_cast<int>(f.heading + (f.heading < 0 ? -0.5 : 0.5)));
  if (f.updates)
    say_tenths(v->lines[4].value, sizeof(v->lines[4].value), f.per_ten_seconds, " a second");
  if (f.longest_gap_ms)
    say_tenths(v->lines[5].value, sizeof(v->lines[5].value), (f.longest_gap_ms + 50) / 100, " s");
  for (unsigned i = 0; i < kTestRows; ++i)
    if (strncmp(v->lines[i].value, "none", 4)) v->lines[i].tone = kPlain;
  if (!f.longest_gap_ms) {
    say(v->lines[5].value, "after a drive");
    v->lines[5].tone = kMuted;
  }

  const Calibration& c = meter_.calibration();
  const Checker& k = meter_.checker();
  say(v->checks[0].label, "Gas and brake");
  say(v->checks[1].label, "Left and right");
  say(v->checks[2].label, "Unit");
  const Verdict verdicts[2] = {c.forward, c.side};
  const unsigned done[2] = {k.speed_changes(), k.turns()};
  const unsigned needed[2] = {Checker::kSpeedChanges, Checker::kTurns};
  for (unsigned i = 0; i < 2; ++i) {
    ViewLine& line = v->checks[i];
    if (i == 1 && verdicts[1] != kMatches && meter_.side_known()) {
      say(line.value, "set by you");
      line.tone = kGood;
    } else if (verdicts[i] == kMatches) {
      say(line.value, i ? "matches the GPS" : "matches the speed");
      line.tone = kGood;
    } else if (verdicts[i] == kNoMatch) {
      say(line.value, "does not match");
      line.tone = kBad;
    } else if (done[i] < needed[i]) {
      snprintf(line.value, sizeof(line.value), "%u of %u %s", done[i], needed[i],
               i ? "turns" : "speed changes");
      line.tone = kWarn;
    } else {
      say(line.value, "not sure yet");
      line.tone = kWarn;
    }
  }
  const bool unit = c.forward == kMatches || c.side == kMatches;
  say(v->checks[2].value, !unit ? "not known yet" : c.in_g ? "g" : "m/s2");
  v->checks[2].tone = unit ? kGood : kWarn;
  const bool all = c.forward == kMatches && meter_.side_known();
  say(v->note,
      all ? "The readings agree with the speed and the GPS. Bests now count for all time."
          : "Drive a normal trip with Grip Map open: a few stops and a few turns. Then park and "
            "look here again.");
}

void Screens::fill_settings(View* v) const {
  static const char* const kLabels[kSettingRows] = {"Accent color", "Speed", "Outer ring",
                                                    "Left and right", "Done"};
  // One line each in the source: the head unit's compiler takes a split one for a lost comma.
  // clang-format off
  static const char* const kNotes[kSettingRows] = {
      "The color of titles and highlights.",
      "How speeds are shown.",
      "0.6 g fills the circle in everyday driving. 1.2 g is for the track.",
      "Automatic finds out with the GPS. If the dot goes left in a right turn, choose Swapped. Changing it starts a new session.",
      "Back to the live circle."};
  // clang-format on
  const Settings& s = kept_.settings;
  for (unsigned i = 0; i < kSettingRows; ++i) {
    say(v->lines[i].label, kLabels[i]);
    v->lines[i].tone = kMuted;
  }
  say(v->lines[kAccentRow].value, kAccentNames[s.accent]);
  v->lines[kAccentRow].tone = kAccent;
  say(v->lines[kUnitRow].value, s.metric ? "km/h" : "mph");
  say(v->lines[kRingRow].value, s.ring ? "0.6 g" : "1.2 g");
  say(v->lines[kSideRow].value, s.side == 0 ? "Automatic" : s.side == 1 ? "Normal" : "Swapped");
  say(v->note_title, kLabels[focus_]);
  say(v->note, kNotes[focus_]);
  say(v->status, "Settings");
  v->status_tone = kMuted;
  say(v->footer, memory_.may_save() ? "Press to change" : "Settings are not kept: see the log");
}

bool Screens::refresh() {
  static View v;  // large: not on the stack
  memset(&v, 0, sizeof(v));
  v.page = static_cast<uint8_t>(page_);
  v.accent = kept_.settings.accent;
  v.locked = locked();
  v.chosen = -1;
  v.focus = locked() ? -1 : static_cast<int8_t>(focus_);
  say(v.keys, page_ == kSettingsPage ? "OPTION: LIVE" : "OPTION: SETTINGS");
  say_status(&v);
  switch (page_) {
    case kLivePage:
      fill_live(&v);
      break;
    case kBestPage:
      fill_best(&v);
      break;
    case kTestPage:
      fill_test(&v);
      break;
    case kSettingsPage:
      fill_settings(&v);
      break;
  }
  if (!memcmp(&v, &view_, sizeof(v))) return false;
  memcpy(&view_, &v, sizeof(v));
  return true;
}

}  // namespace grip
