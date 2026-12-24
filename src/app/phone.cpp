// SPDX-License-Identifier: MPL-2.0
#include "app/phone.hpp"

#include <algorithm>
#include <stdio.h>
#include <string.h>

namespace grip {
namespace {
const char* const kNames[] = {"Session", "All time", "History", "Sensor check"};
const unsigned kRows = 12;  // of the history at a time: well inside the page's 4 KiB
}  // namespace

bool Phone::update(const Screens& screens, uint64_t now) {
  if (!page_.available()) return true;
  for (nbt::app::Companion::Event e; page_.next(&e);) {
    unsigned first;
    if (!strcmp(e.id, "view")) {
      for (unsigned i = 0; i < kViews; ++i)
        if (!strcmp(e.value, kNames[i]) && view_ != i) view_ = i, first_ = 0, changed_ = true;
    } else if (!strcmp(e.id, "rows") && nbt::app::Companion::window(e, &first)) {
      first_ = first;
      changed_ = true;
    }
  }
  // Every 2 seconds, sooner for the phone's own choice; after refusals in a row
  // less and less often.
  const uint64_t pause = failed_ ? uint64_t(1000) << std::min(failed_, 5u) : changed_ ? 500 : 2000;
  if (at_ && now - at_ < pause) return true;
  at_ = now;
  build(screens);
  /* A write that failed may have reached the phone all the same. If the page is
   * by now what was last written with success, the SDK would not write it again:
   * this line makes it another one. */
  if (failed_) page_.text("Sent again: an update was not written.");
  changed_ = !page_.publish();
  failed_ = changed_ ? failed_ + 1 : 0;
  return !changed_;
}

/* On every page: of when it is. The phone keeps the last page when Grip Map
 * stands behind iDrive or has ended. */
void Phone::build(const Screens& s) {
  char text[121], at[40];
  page_.begin();
  page_.title("Grip Map");
  const Stamp stamp = s.stamp();
  if (stamp.date) {
    say_stamp(at, sizeof(at), stamp, s.settings().metric != 0);
    snprintf(text, sizeof(text), "As of %s", at);
  } else {
    snprintf(text, sizeof(text), "As of the last time Grip Map was on the car's screen");
  }
  page_.text(text);
  static grip::View v;  // large: not on the stack
  memset(&v, 0, sizeof(v));
  s.say_status(&v);
  page_.text(v.status);
  page_.choice("view", "Show", kNames[view_], kNames, kViews);
  if (view_ == kCheck)
    check(s);
  else if (view_ == kHistoryList)
    history(s);
  else
    bests(s, view_ == kAllTime);
}

void Phone::bests(const Screens& s, bool all_time) {
  static const char* const kKinds[3] = {"Best corner", "Hardest braking", "Best launch"};
  ViewGauge g[3];
  memset(g, 0, sizeof(g));
  s.fill_gauges(g, all_time);
  const Meter& m = s.meter();
  bool trusted = true;
  for (unsigned i = 0; i < 3; ++i) {
    char text[121];
    if (g[i].fill > 0)
      snprintf(text, sizeof(text), "%s: %s g, %s %s", kKinds[i], g[i].value, g[i].line[0],
               g[i].line[1]);
    else
      snprintf(text, sizeof(text), "%s: nothing yet", kKinds[i]);
    page_.text(text);
  }
  for (unsigned i = 0; i < kBests; ++i)
    trusted = trusted && (m.session().best(i).g <= 0 || m.trusted(i));
  if (!all_time && !trusted)
    page_.text("Some of this is from before the sensor check had passed.");
  else if (all_time)
    page_.text("Counts only readings that passed the sensor check.");
}

void Phone::history(const Screens& s) {
  if (first_ >= s.sessions()) first_ = 0;  // it got shorter
  char keys[kRows][8], texts[kRows][121];
  nbt::app::Companion::Row rows[kRows];
  unsigned n = 0;
  for (; n < kRows && first_ + n < s.sessions(); ++n) {
    ViewSession e;
    memset(&e, 0, sizeof(e));
    s.fill_session(&e, first_ + n);
    snprintf(keys[n], sizeof(keys[n]), "%u", first_ + n);
    snprintf(texts[n], sizeof(texts[n]), "%s: corner %s, braking %s, launch %s, %s%s", e.when,
             e.corner, e.braking, e.launch, e.minutes,
             e.checked[0] && e.checked[1] && e.checked[2] ? "" : " (not checked)");
    rows[n].key = keys[n];
    rows[n].text = texts[n];
  }
  if (n)
    page_.list("rows", "Sessions, newest first, in g", s.sessions(), first_, rows, n);
  else
    page_.text("No sessions yet.");
}

void Phone::check(const Screens& s) {
  static grip::View v;
  memset(&v, 0, sizeof(v));
  s.fill_check(&v);
  char text[121];
  for (unsigned i = 0; i < 3; ++i) {
    snprintf(text, sizeof(text), "%s: %s", v.checks[i].label, v.checks[i].value);
    page_.text(text);
  }
  for (unsigned i = 0; i < kCheckRows; ++i) {
    snprintf(text, sizeof(text), "%s: %s", v.lines[i].label, v.lines[i].value);
    page_.text(text);
  }
}

}  // namespace grip
