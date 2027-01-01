// SPDX-License-Identifier: MPL-2.0
#include "core/stamp.hpp"

#include <stdio.h>

#include "core/meter.hpp"

namespace grip {
namespace {

bool whole(const char* text, const char* name, unsigned least, unsigned most, unsigned* out) {
  double v;
  if (!json_number(text, name, &v) || v < least || v > most) return false;
  *out = static_cast<unsigned>(v);
  return true;
}

}  // namespace

void CarClock::sample(const char* text, uint64_t sequence, uint64_t now) {
  if (!text) return;
  // A value that is there already may be hours old: only a new one counts.
  const bool fresh = sequenced_ && sequence != sequence_;
  sequenced_ = true;
  sequence_ = sequence;
  if (!fresh) return;
  unsigned year, month, day, hour, minute;
  // A clock that was never set says 2000 or so.
  if (!whole(text, "year", 2024, 2099, &year) || !whole(text, "month", 1, 12, &month) ||
      !whole(text, "date", 1, 31, &day) || !whole(text, "hour", 0, 23, &hour) ||
      !whole(text, "minute", 0, 59, &minute)) {
    heard_ = false;
    return;
  }
  heard_ = true;
  at_ = now;
  stamp_.date = year * 10000 + month * 100 + day;
  stamp_.time = static_cast<uint16_t>(hour * 100 + minute);
}

void say_stamp(char* out, unsigned room, const Stamp& s, bool metric) {
  const unsigned year = s.date / 10000 % 10000, month = s.date / 100 % 100, day = s.date % 100,
                 hour = s.time / 100u, minute = s.time % 100u;
  if (!s.date)
    snprintf(out, room, "Date not known");
  else if (metric)
    snprintf(out, room, "%02u.%02u.%u %02u:%02u", day, month, year, hour, minute);
  else
    snprintf(out, room, "%02u/%02u/%u %u:%02u %s", month, day, year, (hour + 11) % 12 + 1, minute,
             hour < 12 ? "AM" : "PM");
}

}  // namespace grip
