// SPDX-License-Identifier: MPL-2.0
/* The date and time on the car's own clock (vehicle.time). The head unit's
 * system clock may be hours off, so it is not asked. */
#ifndef GRIP_CORE_STAMP_HPP
#define GRIP_CORE_STAMP_HPP

#include <stdint.h>

namespace grip {

struct Stamp {
  uint32_t date;  // 20261223; 0 when it is not known
  uint16_t time;  // 1541
  Stamp() : date(0), time(0) {}
};

class CarClock {
 public:
  CarClock() : sequence_(0), at_(0), sequenced_(false), heard_(false) {}
  void sample(const char* text, uint64_t sequence, uint64_t now);
  /* Not known once the car has stopped telling it. */
  Stamp now(uint64_t now) const { return heard_ && now - at_ <= 60000 ? stamp_ : Stamp(); }
  void forget() { sequenced_ = heard_ = false; }

 private:
  Stamp stamp_;
  uint64_t sequence_, at_;
  bool sequenced_, heard_;
};

/* "12/23/2026 3:41 PM", or "23.12.2026 15:41" with `metric`. */
void say_stamp(char* out, unsigned room, const Stamp& stamp, bool metric);

}  // namespace grip

#endif
