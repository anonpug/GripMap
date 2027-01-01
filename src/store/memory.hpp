// SPDX-License-Identifier: MPL-2.0
/* What Grip Map keeps between drives, in one small text file: the settings,
 * what the checks found, the all-time bests and the last sessions. */
#ifndef GRIP_STORE_MEMORY_HPP
#define GRIP_STORE_MEMORY_HPP

#include "core/cluster.hpp"
#include "core/meter.hpp"
#include "store/disk.hpp"

namespace grip {

static const unsigned kAccents = 6;

struct Settings {
  uint8_t accent;   // 0 to kAccents - 1
  uint8_t metric;   // km/h instead of mph
  uint8_t ring;     // the outer ring: 0 is 1.2 g, 1 is 0.6 g
  int8_t side;      // Meter::set_side
  uint8_t cluster;  // Look: what the instrument cluster or head-up display shows
  uint8_t labels;   // words around the circle
  Settings() : accent(0), metric(0), ring(0), side(0), cluster(0), labels(0) {}
};

/* A session that is over, or the present one so far. */
struct Entry {
  uint32_t date;     // 20261223; 0 when the car's clock was not known
  uint16_t time;     // 1541
  uint16_t minutes;  // from the first to the last time the car moved in it
  uint8_t trusted;   // a bit for each best whose readings had passed the checks
  double g[kBests];
  Entry() : date(0), time(0), minutes(0), trusted(0) {
    for (unsigned i = 0; i < kBests; ++i) g[i] = 0;
  }
};
static const unsigned kHistory = 40;

struct Kept {
  Settings settings;
  Calibration calibration;
  Best best[kBests];
  Entry history[kHistory];  // the newest first
  unsigned sessions;
  Kept() : sessions(0) {}
};

enum Loaded { kLoaded, kFirstRun, kDamaged, kNewer, kUnreadable };

/* The file's text; its size. */
static const size_t kMemoryRoom = 4096;
size_t write_memory(const Kept& kept, char* out);
/* kLoaded, kDamaged or kNewer. `kept` is only changed when it is loaded. */
Loaded read_memory(const char* text, size_t size, Kept* kept);

class Memory {
 public:
  explicit Memory(Disk& disk) : disk_(disk), may_save_(false) {}
  /* A damaged file is set aside as gripmap.bad and Grip Map starts afresh. One
   * of a newer version, or one that can be neither read nor set aside, is left
   * alone, and nothing is saved. */
  Loaded load(Kept* kept);
  bool save(const Kept& kept);
  bool may_save() const { return may_save_; }

 private:
  Disk& disk_;
  bool may_save_;
};

}  // namespace grip

#endif
