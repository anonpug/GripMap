// SPDX-License-Identifier: MPL-2.0
/* Whether the car is known to stand still, after NBT Manager's rule for the
 * things it only does parked (its src/diag/standstill.cpp). iDrive's speed is
 * published with a sequence number about once a second. Standing still is a 0
 * whose sequence is new since the last look, at most kFreshMs ago, with no
 * other speed since. Moving takes a new sequence number too, which the
 * manager's rule does not ask: the value that is there at the start can be
 * from the last drive. Grip Map locks nothing, so that is "not known", as are
 * a stopped feed and no feed at all. */
#ifndef GRIP_CORE_STANDSTILL_HPP
#define GRIP_CORE_STANDSTILL_HPP

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace grip {

enum Motion { kMotionUnknown, kStandingStill, kMoving };

class Standstill {
 public:
  static const uint64_t kFreshMs = 3000;
  static const uint64_t kSilentMs = 10000;
  Standstill() : sequence_(0), at_(0), sequenced_(false), known_(false), moving_(false) {}

  /* One look at the feed: `value` is NULL when nothing could be read. */
  void sample(const char* value, uint64_t sequence, uint64_t now) {
    if (!value) return;
    const bool fresh = sequenced_ && sequence != sequence_;
    sequenced_ = true;
    sequence_ = sequence;
    unsigned speed;
    // Nothing new, or iDrive's "unknown": what was heard last ages.
    if (!fresh || !parse(value, &speed)) return;
    known_ = true;
    moving_ = speed != 0;
    at_ = now;
  }
  Motion motion(uint64_t now) const {
    if (!known_ || now < at_ || now - at_ > kFreshMs) return kMotionUnknown;
    return moving_ ? kMoving : kStandingStill;
  }
  /* The feed was heard, and has been silent for a while: iDrive has stopped
   * giving values, and those left behind are from before. False when no speed
   * ever came, which says nothing about the others. */
  bool silent(uint64_t now) const { return known_ && now >= at_ && now - at_ > kSilentMs; }
  /* The application stood aside: nothing seen before counts any more. */
  void forget() { *this = Standstill(); }

  /* {"speedActual":<0-65535>} and nothing else. */
  static bool parse(const char* value, unsigned* speed) {
    static const char kKey[] = "{\"speedActual\":";
    if (strncmp(value, kKey, sizeof(kKey) - 1)) return false;
    const char* p = value + sizeof(kKey) - 1;
    if (*p < '0' || *p > '9' || (*p == '0' && p[1] != '}')) return false;
    unsigned v = 0;
    for (; *p >= '0' && *p <= '9'; ++p) {
      v = v * 10 + static_cast<unsigned>(*p - '0');
      if (v > 65535) return false;
    }
    if (p[0] != '}' || p[1]) return false;
    *speed = v;
    return true;
  }

 private:
  uint64_t sequence_, at_;
  bool sequenced_, known_, moving_;
};

}  // namespace grip

#endif
