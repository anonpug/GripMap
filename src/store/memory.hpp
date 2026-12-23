// SPDX-License-Identifier: MPL-2.0
/* What Grip Map keeps between drives, in one small text file: the settings,
 * what the checks found and the all-time bests. */
#ifndef GRIP_STORE_MEMORY_HPP
#define GRIP_STORE_MEMORY_HPP

#include "core/meter.hpp"
#include "store/disk.hpp"

namespace grip {

static const unsigned kAccents = 6;

struct Settings {
  uint8_t accent;  // 0 to kAccents - 1
  uint8_t metric;  // km/h instead of mph
  uint8_t ring;    // the outer ring: 0 is 1.2 g, 1 is 0.6 g
  int8_t side;     // Meter::set_side
  Settings() : accent(0), metric(0), ring(0), side(0) {}
};

struct Kept {
  Settings settings;
  Calibration calibration;
  Best best[kBests];
};

enum Loaded { kLoaded, kFirstRun, kDamaged, kNewer, kUnreadable };

/* The file's text; its size. */
static const size_t kMemoryRoom = 1024;
size_t write_memory(const Kept& kept, char* out);
/* kLoaded, kDamaged or kNewer. `kept` is only changed when it is loaded. */
Loaded read_memory(const char* text, size_t size, Kept* kept);

class Memory {
 public:
  explicit Memory(Disk& disk) : disk_(disk), may_save_(false) {}
  /* A damaged file is set aside as gripmap.bad and Grip Map starts afresh. One
   * of a newer version, or one that cannot be read, is left alone, and nothing
   * is saved. */
  Loaded load(Kept* kept);
  bool save(const Kept& kept);
  bool may_save() const { return may_save_; }

 private:
  Disk& disk_;
  bool may_save_;
};

}  // namespace grip

#endif
