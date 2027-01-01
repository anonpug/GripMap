// SPDX-License-Identifier: MPL-2.0
#include "ui/screens.hpp"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace grip {
namespace {

const char* const kAccentNames[kAccents] = {"BMW Orange",  "Electric Blue", "Neon Green",
                                            "Ultraviolet", "Race Red",      "Racing Yellow"};
const char* const kLookNames[kLooks] = {"Off",       "Grip outline", "Ring",
                                        "Crosshair", "Pointer",      "Number"};
const uint64_t kSureMs = 10000;  // for the second press of what asks once more
enum SettingRow {
  kAccentRow,
  kUnitRow,
  kRingRow,
  kLabelRow,
  kSideRow,
  kClusterRow,
  kCheckRow,
  kBackRow
};
enum LiveButton { kBestButton, kHistoryButton, kResetButton, kSettingsButton };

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
  double x = kRightTurnGoes * side / ring, y = kSpeedingUpGoes * forward / ring;
  const double far = sqrt(x * x + y * y);
  if (far > 1) x /= far, y /= far;  // on the outer ring, where it points
  const ViewDot d = {thousandths(x), thousandths(y)};
  return d;
}

/* The outline of the strongest forces in all directions: the tightest string
 * around them and the middle. Returns how many corners it has, at most
 * Session::kWays + 1; 0 until there are forces in a few directions. */
unsigned outline(const Session& s, double ring, ViewDot* out) {
  ViewDot p[Session::kWays + 1];
  unsigned n = 0;
  for (unsigned i = 0; i < Session::kWays; ++i) {
    const double g = s.reach(i), angle = 2 * M_PI * i / Session::kWays;
    if (g > 0) p[n++] = place(g * cos(angle), g * sin(angle), ring);
  }
  if (n < 4) return 0;
  const ViewDot middle = {0, 0};
  p[n++] = middle;
  for (unsigned i = 1; i < n; ++i)  // from left to right
    for (unsigned k = i;
         k > 0 && (p[k].x < p[k - 1].x || (p[k].x == p[k - 1].x && p[k].y < p[k - 1].y)); --k) {
      const ViewDot swap = p[k];
      p[k] = p[k - 1];
      p[k - 1] = swap;
    }
  // Along the top and back along the bottom, leaving out what lies inside.
  ViewDot hull[2 * (Session::kWays + 1) + 1];
  unsigned h = 0;
  for (int way = 0; way < 2; ++way) {
    const unsigned from = h + 1;
    for (unsigned i = 0; i < n; ++i) {
      const ViewDot& q = p[way ? n - 1 - i : i];
      while (h > from) {
        const ViewDot &a = hull[h - 2], &b = hull[h - 1];
        if ((b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x) > 0) break;
        --h;
      }
      hull[h++] = q;
    }
    --h;  // the other way begins with it
  }
  if (h < 3) return 0;
  memcpy(out, hull, h * sizeof(hull[0]));
  return h;
}

}  // namespace

Screens::Screens(Disk& disk)
    : memory_(disk),
      session_(0),
      side_(1),
      open_(false),
      moved_from_(0),
      drove_at_(0),
      first_row_(0),
      now_(0),
      motion_(kMotionUnknown),
      moving_(false),
      car_data_(false),
      closing_(false),
      dirty_(false),
      failed_(false),
      all_time_(false),
      sure_(false),
      cluster_(false),
      sure_at_(0),
      save_from_(0),
      page_(kLivePage),
      focus_(0),
      live_focus_(0) {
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

void Screens::tick(uint64_t now, Motion motion, bool car_data, const Stamp& stamp) {
  now_ = now;
  stamp_ = stamp;
  motion_ = motion;
  // A speed that stops coming while the car drives does not make it a parked one.
  if (motion != kMotionUnknown) moving_ = motion == kMoving;
  car_data_ = car_data;
  meter_.tick(now);
  if (motion == kMoving) {
    if (!moved_from_ || moved_from_ < meter_.session().began()) moved_from_ = now;
    drove_at_ = now;
  }
  if (sure_ && now - sure_at_ > kSureMs) sure_ = false;  // a press much later means something else
  collect();
  record();
  if (first_row_ >= kept_.sessions) first_row_ = 0;  // it got shorter
}

/* What the sensor check has found, all in all. */
Verdict Screens::checked() const {
  const Calibration& c = meter_.calibration();
  if (c.forward == kMatches && meter_.side_known()) return kMatches;
  return c.forward == kNoMatch || (c.side == kNoMatch && !meter_.side_known()) ? kNoMatch
                                                                               : kUnchecked;
}

/* How long the session has been driven: from the first time the car moved in
 * it to the last, so standing before the drive counts for nothing. */
unsigned long Screens::minutes() const {
  if (moved_from_ < meter_.session().began() || drove_at_ < moved_from_) return 0;
  return static_cast<unsigned long>((drove_at_ - moved_from_ + 30000) / 60000);
}

/* What was taken for a left turn was a right one, in every number kept. */
void Screens::turn_round() {
  side_ = meter_.side_factor();
  const Best left = kept_.best[kLeftTurn];
  kept_.best[kLeftTurn] = kept_.best[kRightTurn];
  kept_.best[kRightTurn] = left;
  for (unsigned i = 0; i < kept_.sessions; ++i) {
    Entry& e = kept_.history[i];
    const double g = e.g[kLeftTurn];
    e.g[kLeftTurn] = e.g[kRightTurn];
    e.g[kRightTurn] = g;
    e.trusted =
        static_cast<uint8_t>((e.trusted & 12) | (e.trusted & 1) << 1 | (e.trusted >> 1 & 1));
  }
  dirty_ = true;
}

/* The present session stands first in the history as soon as there is
 * something to tell. */
void Screens::record() {
  const Session& s = meter_.session();
  double most = 0;
  for (unsigned i = 0; i < kBests; ++i) most = fmax(most, s.best(i).g);
  if (most < 0.1) return;
  if (!open_) {
    if (kept_.sessions < kHistory) ++kept_.sessions;
    for (unsigned i = kept_.sessions - 1; i > 0; --i) kept_.history[i] = kept_.history[i - 1];
    kept_.history[0] = Entry();
    open_ = dirty_ = true;
  }
  Entry& e = kept_.history[0];
  if (!e.date && stamp_.date) e.date = stamp_.date, e.time = stamp_.time, dirty_ = true;
  if (minutes() != e.minutes && minutes() < 65535)
    e.minutes = static_cast<uint16_t>(minutes()), dirty_ = true;
  for (unsigned i = 0; i < kBests; ++i) {
    const uint8_t bit = static_cast<uint8_t>(1 << i);
    const uint8_t trusted =
        static_cast<uint8_t>(meter_.trusted(i) ? e.trusted | bit : e.trusted & ~bit);
    if (e.g[i] == s.best(i).g && e.trusted == trusted) continue;
    e.g[i] = s.best(i).g;
    e.trusted = trusted;
    dirty_ = true;
  }
}

/* The session's bests become all-time ones once their readings have passed the
 * checks. What was cleared does not come back by itself. */
void Screens::collect() {
  const Calibration &a = kept_.calibration, &b = meter_.calibration();
  if (side_ != meter_.side_factor()) turn_round();
  if (a.in_g != b.in_g) {
    // The unit was taken wrong: not one of the numbers stands for what it says.
    for (unsigned i = 0; i < kBests; ++i) kept_.best[i] = Best();
    kept_.sessions = 0;
    open_ = false;
    dirty_ = true;
  } else if (a.forward_sign != b.forward_sign) {
    kept_.best[kBraking] = kept_.best[kLaunch] = Best();
    unsigned left = 0;
    for (unsigned i = 0; i < kept_.sessions; ++i) {
      Entry e = kept_.history[i];
      e.g[kBraking] = e.g[kLaunch] = 0;
      if (e.g[kLeftTurn] > 0 || e.g[kRightTurn] > 0) kept_.history[left++] = e;
    }
    kept_.sessions = left;
    dirty_ = true;
  }
  if (session_ != meter_.session().number()) {
    session_ = meter_.session().number();
    open_ = false;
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
  if (a.forward != b.forward || a.side != b.side || a.in_g != b.in_g ||
      a.forward_sign != b.forward_sign || a.side_sign != b.side_sign) {
    kept_.calibration = b;
    dirty_ = true;
  }
}

void Screens::go(PageKind page) {
  if (page_ == kLivePage) live_focus_ = focus_;
  const bool from_check = page_ == kCheckPage;
  page_ = page;
  first_row_ = 0;
  switch (page) {
    case kLivePage:
      focus_ = live_focus_;
      break;
    case kBestPage:
      focus_ = all_time_ ? 1 : 0;
      break;
    case kCheckPage:
      focus_ = 1;  // Back: nothing to do here but look
      break;
    case kSettingsPage:
      focus_ = from_check ? kCheckRow : 0;
      break;
    case kHistoryPage:
      focus_ = kept_.sessions > kHistoryRows ? 1 : 3;
      break;
  }
  sure_ = false;
}

unsigned Screens::slots() const {
  return page_ == kSettingsPage ? kSettingRows : page_ == kCheckPage ? 2 : 4;
}

void Screens::key(Key key) {
  if (key == kBackKey) {
    if (page_ == kLivePage)
      closing_ = true;
    else if (page_ == kCheckPage)
      go(kSettingsPage);
    else
      go(kLivePage);
    return;
  }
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
  if (slot >= slots()) return;
  if (slot != focus_) sure_ = false;
  focus_ = slot;
  press();
}

void Screens::press() {
  if (!sure_) sure_at_ = now_;
  Settings& s = kept_.settings;
  if (page_ == kLivePage) {
    if (focus_ != kResetButton)
      go(focus_ == kBestButton      ? kBestPage
         : focus_ == kHistoryButton ? kHistoryPage
                                    : kSettingsPage);
    else if (!sure_)
      sure_ = true;  // asks once more
    else
      sure_ = false, meter_.reset_session(now_);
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
  } else if (page_ == kHistoryPage) {
    if (focus_ == 0) {
      first_row_ -= first_row_ ? kHistoryRows : 0;
    } else if (focus_ == 1) {
      if (first_row_ + kHistoryRows < kept_.sessions) first_row_ += kHistoryRows;
    } else if (focus_ == 3) {
      go(kLivePage);
    } else if (kept_.sessions <= (open_ ? 1u : 0u)) {
      // Nothing to clear.
    } else if (!sure_) {
      sure_ = true;
    } else {
      // The present session goes on.
      sure_ = false;
      kept_.sessions = open_ ? 1 : 0;
      first_row_ = 0;
      dirty_ = true;
    }
  } else if (page_ == kCheckPage) {
    if (focus_ == 1) {
      go(kSettingsPage);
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
      case kLabelRow:
        s.labels = !s.labels;
        break;
      case kSideRow:
        s.side = static_cast<int8_t>(s.side == 0 ? 1 : s.side == 1 ? -1 : 0);
        meter_.set_side(s.side, now_);
        break;
      case kClusterRow:
        s.cluster = static_cast<uint8_t>((s.cluster + 1) % kLooks);
        break;
      case kCheckRow:
        go(kCheckPage);
        return;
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
  if (!car_data_) {
    say(v->status, "Car data is not allowed");
    v->status_tone = kBad;
  } else if (!meter_.now(now_, &m)) {
    say(v->status, "Waiting for the car's g-forces");
    v->status_tone = kWarn;
  } else if (failed_) {
    say(v->status, "Bests could not be saved");
    v->status_tone = kBad;
  } else if (!memory_.may_save()) {
    say(v->status, "Bests cannot be saved");
    v->status_tone = kBad;
  } else if (meter_.forward_from_speed()) {
    say(v->status, "Braking and gas are estimated");
    v->status_tone = kWarn;
  } else if (checked() != kMatches) {
    say(v->status, checked() == kNoMatch ? "Readings do not add up" : "Checking the readings");
    v->status_tone = kWarn;
  } else {
    say(v->status, moving_ ? "Recording" : "Ready");
    v->status_tone = kGood;
  }
}

/* The force on the car now, as every display shows it. */
bool Screens::force(Moment* m) const {
  if (!car_data_ || !meter_.now(now_, m)) return false;
  // Parked, the last digit would never rest, and the screen with it.
  if (sqrt(m->side * m->side + m->forward * m->forward) < 0.03 && !moving_)
    m->side = m->forward = 0;
  return true;
}

bool Screens::forces(ClusterForces* out) const {
  Moment m;
  if (!force(&m) || !m.has_side || !m.has_forward) return false;
  const ViewDot dot = place(m.side, m.forward, ring_g());
  out->x = dot.x, out->y = dot.y;
  for (unsigned i = 0; i < kBests; ++i)
    out->best[i] = thousandths(meter_.session().best(i).g / ring_g());
  out->total = sqrt(m.side * m.side + m.forward * m.forward);
  return true;
}

void Screens::fill_live(View* v) const {
  static const char* const kNames[] = {"Best", "History", "Reset", "Settings"};
  for (unsigned i = 0; i < 4; ++i) say(v->buttons[i], kNames[i]);
  if (sure_) say(v->buttons[kResetButton], "Press again");
  v->button_count = 4;

  ViewLive& l = v->live;
  l.labels = kept_.settings.labels;
  const double ring = ring_g();
  Moment m;
  const bool current = force(&m);
  say(v->footer, sure_                               ? "This ends the session and starts a new one."
                 : !car_data_                        ? "Allow car data in NBT Manager, then reopen."
                 : !current || checked() == kMatches ? "For closed courses."
                 : checked() == kNoMatch             ? "See Sensor check in Settings."
                                         : "A few stops and turns finish the sensor check.");
  if (current) {
    const double total = sqrt(m.side * m.side + m.forward * m.forward);
    say_g(l.total, sizeof(l.total), fmin(total, 9.99));
    l.has_dot = 1;
    l.dot = place(m.side, m.forward, ring);
    const bool turning = fabs(m.side) >= fabs(m.forward);
    const char* const side = m.side > 0 ? "Right turn" : "Left turn";
    // Parked on a hill the car seems to pull. A launch shows before the speed.
    if (motion_ == kStandingStill && total < kHill) {
      say(l.word, "Standing still");
    } else if (total < 0.06) {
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
    // Half of it is missing or a guess: say so, whatever the number.
    if (!m.has_side)
      say(l.more, "no sideways reading");
    else if (!m.has_forward)
      say(l.more, "no forward reading");
    else if (m.rough)
      say(l.more, "forward estimated");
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
    l.fill[i] = g < 0.005 ? 0 : thousandths(g / ring);
    l.mark[i] = l.fill[i];
    if (l.fill[i] > 0) {
      say_g(l.best[i], sizeof(l.best[i]), g);
      strcat(l.best[i], " g");
    } else {
      say(l.best[i], "-");
    }
  }
  l.outline_count = static_cast<uint16_t>(outline(s, ring, l.outline));
  say(l.ring, kept_.settings.ring ? "0.6 g" : "1.2 g");
}

void Screens::fill_best(View* v) const {
  static const char* const kNames[] = {"Session", "All time", "Clear", "Back"};
  for (unsigned i = 0; i < 4; ++i) say(v->buttons[i], kNames[i]);
  if (sure_) say(v->buttons[2], "Press again");
  v->button_count = 4;
  v->chosen = all_time_ ? 1 : 0;

  if (sure_)
    say(v->footer, all_time_ ? "This clears the all-time bests." : "This clears the session.");
  else if (all_time_)
    say(v->footer, checked() == kMatches ? "Your strongest ever."
                                         : "Counts once the sensor check has passed.");
  else if (minutes())
    snprintf(v->footer, sizeof(v->footer), "%lu min driven", minutes());
  else
    say(v->footer, "Under 1 min driven");
  say(v->status, all_time_ ? "Best of all time" : "Best of this session");
  v->status_tone = kMuted;

  fill_gauges(v->gauges, all_time_);
}

void Screens::fill_gauges(ViewGauge* gauges, bool all_time) const {
  const Session& s = meter_.session();
  const Best* b[kBests];
  for (unsigned i = 0; i < kBests; ++i) b[i] = all_time ? &kept_.best[i] : &s.best(i);
  const unsigned corner = b[kRightTurn]->g > b[kLeftTurn]->g ? kRightTurn : kLeftTurn;
  const unsigned kinds[3] = {corner, kBraking, kLaunch};
  static const char* const kTitles[3] = {"BEST CORNER", "HARDEST BRAKING", "BEST LAUNCH"};
  for (unsigned i = 0; i < 3; ++i) {
    ViewGauge& g = gauges[i];
    const Best& best = *b[kinds[i]];
    say(g.title, kTitles[i]);
    g.warm = i > 0;
    if (best.g < 0.005) {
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

void Screens::fill_session(ViewSession* row, unsigned index) const {
  const Entry& e = kept_.history[index];
  Stamp at;
  at.date = e.date, at.time = e.time;
  if (index == 0 && open_)
    say(row->when, "This session");
  else
    say_stamp(row->when, sizeof(row->when), at, kept_.settings.metric != 0);
  const unsigned corner = e.g[kRightTurn] > e.g[kLeftTurn] ? kRightTurn : kLeftTurn;
  const unsigned kinds[3] = {corner, kBraking, kLaunch};
  char g[3][8];
  for (unsigned i = 0; i < 3; ++i) {
    row->checked[i] = e.g[kinds[i]] <= 0 || (e.trusted >> kinds[i] & 1);
    if (e.g[kinds[i]] > 0)
      say_g(g[i], sizeof(g[i]), e.g[kinds[i]]);
    else
      say(g[i], "-");
  }
  snprintf(row->corner, sizeof(row->corner), "%s%s", g[0],
           e.g[corner] <= 0       ? ""
           : corner == kRightTurn ? " R"
                                  : " L");
  say(row->braking, g[1]);
  say(row->launch, g[2]);
  if (e.minutes)
    snprintf(row->minutes, sizeof(row->minutes), "%u min", e.minutes);
  else
    say(row->minutes, "under 1 min");
}

void Screens::fill_history(View* v) const {
  static const char* const kNames[] = {"Newer", "Older", "Clear", "Back"};
  for (unsigned i = 0; i < 4; ++i) say(v->buttons[i], kNames[i]);
  if (sure_) say(v->buttons[2], "Press again");
  v->button_count = 4;
  v->idle[0] = first_row_ == 0;
  v->idle[1] = first_row_ + kHistoryRows >= kept_.sessions;
  v->idle[2] = kept_.sessions <= (open_ ? 1u : 0u);
  bool all = true;
  for (unsigned i = first_row_; i < kept_.sessions && v->row_count < kHistoryRows; ++i) {
    ViewSession& row = v->rows[v->row_count++];
    fill_session(&row, i);
    all = all && row.checked[0] && row.checked[1] && row.checked[2];
  }
  if (sure_)
    say(v->footer, "This clears all sessions but the present one.");
  else if (!all)
    say(v->footer, "Yellow: before the sensor check had passed.");
  else
    say(v->footer, "Strongest forces of each session, in g.");
  if (kept_.sessions)
    snprintf(v->status, sizeof(v->status), "%u to %u of %u", first_row_ + 1,
             first_row_ + v->row_count, kept_.sessions);
  else
    say(v->status, "History");
  v->status_tone = kMuted;
}

void Screens::fill_check(View* v) const {
  say(v->buttons[0], sure_ ? "Press again" : "Check again");
  say(v->buttons[1], "Back");
  v->button_count = 2;
  say(v->footer, sure_ ? "This starts the check from zero."
                       : "The numbers on the left come straight from the car.");

  const Feed& f = meter_.feed();
  static const char* const kLabels[kCheckRows] = {"Sideways",    "Forward",      "Speed",
                                                  "GPS heading", "New readings", "Longest gap"};
  for (unsigned i = 0; i < kCheckRows; ++i) {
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
  for (unsigned i = 0; i < kCheckRows; ++i)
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
  say(v->note, all && c.side == kMatches
                   ? "The readings agree with the speed and the GPS. Bests count for all time."
               : all ? "Gas and brake agree with the speed. Left and right are as you set "
                       "them. Bests count for all time."
               : checked() == kNoMatch
                   ? "The readings do not fit the way the car moves, so bests do not "
                     "count for all time. Check again starts over."
                   : "Drive normally with Grip Map on the screen. A few stops and "
                     "turns finish the check. Bests then count for all time.");
}

void Screens::fill_settings(View* v) const {
  static const char* const kLabels[kSettingRows] = {
      "Accent color",   "Speed",           "Outer ring",   "Circle labels",
      "Left and right", "Cluster and HUD", "Sensor check", "Back"};
  // One line each in the source: the head unit's compiler takes a split one for a lost comma.
  // clang-format off
  static const char* const kNotes[kSettingRows] = {
      "The color of titles and highlights.",
      "How speeds are shown.",
      "0.6 g fills the circle in everyday driving. 1.2 g is for the track.",
      "Words around the circle: braking at the top, gas at the bottom, and the turns at the sides. The dot goes the way you are pushed.",
      "Automatic uses the GPS. If a right turn is called a left turn, choose Swapped. A change starts a new session.",
      "Shows the forces in the instrument cluster or head-up display too, in one of five looks. First choose your car in NBT Manager: Settings, Display, HUD / KOMBI.",
      "Compares the car's g-forces with its speed and the GPS, so that you can trust the numbers.",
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
  say(v->lines[kLabelRow].value, s.labels ? "On" : "Off");
  say(v->lines[kSideRow].value, s.side == 0 ? "Automatic" : s.side == 1 ? "Normal" : "Swapped");
  say(v->lines[kClusterRow].value, kLookNames[s.cluster]);
  if (s.cluster && !cluster_) v->lines[kClusterRow].tone = kWarn;
  const Verdict found = checked();
  say(v->lines[kCheckRow].value, found == kMatches   ? "Passed"
                                 : found == kNoMatch ? "Does not match"
                                                     : "Not finished");
  v->lines[kCheckRow].tone = found == kMatches ? kGood : found == kNoMatch ? kBad : kWarn;
  say(v->note_title, kLabels[focus_]);
  say(v->note, kNotes[focus_]);
  if (focus_ == kClusterRow && s.cluster && !cluster_)
    say(v->note,
        "The car's display takes no drawings just now. While parked, choose your car in NBT "
        "Manager: Settings, Display, HUD / KOMBI.");
  say(v->status, "Settings");
  v->status_tone = kMuted;
  say(v->footer, !memory_.may_save()  ? "Settings cannot be saved."
                 : focus_ < kCheckRow ? "Press to change"
                 : focus_ == kBackRow ? "Press to go back"
                                      : "Press to open");
}

bool Screens::refresh() {
  static View v;  // large: not on the stack
  memset(&v, 0, sizeof(v));
  v.page = static_cast<uint8_t>(page_);
  v.accent = kept_.settings.accent;
  v.chosen = -1;
  v.focus = static_cast<int8_t>(focus_);
  say(v.keys, page_ == kSettingsPage ? "OPTION: LIVE" : "OPTION: SETTINGS");
  say_status(&v);
  switch (page_) {
    case kLivePage:
      fill_live(&v);
      break;
    case kBestPage:
      fill_best(&v);
      break;
    case kCheckPage:
      fill_check(&v);
      break;
    case kSettingsPage:
      fill_settings(&v);
      break;
    case kHistoryPage:
      fill_history(&v);
      break;
  }
  if (!memcmp(&v, &view_, sizeof(v))) return false;
  memcpy(&view_, &v, sizeof(v));
  return true;
}

}  // namespace grip
