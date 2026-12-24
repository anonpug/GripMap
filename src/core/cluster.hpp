// SPDX-License-Identifier: MPL-2.0
/* What the instrument cluster or the head-up display can show of the circle: at
 * most 16 lines and boxes of 160 x 96, in four colors. A terminal of the F30's
 * kind takes three commands for each of them, one every 12 ms or so. So there
 * are few of them, and nothing moves until it has moved for certain: an
 * unchanged drawing costs nothing. */
#ifndef GRIP_CORE_CLUSTER_HPP
#define GRIP_CORE_CLUSTER_HPP

#include <stdint.h>

#include "core/meter.hpp"

namespace grip {

/* As the memory file keeps them. */
enum Look { kNoLook, kOutlineLook, kRingLook, kCrosshairLook, kPointerLook, kNumberLook };
static const unsigned kLooks = 6;

enum Ink { kFrameInk, kBestInk, kDotInk };

struct Stroke {
  uint8_t x, y, end_x, end_y;
  Ink ink;
  bool filled;  // a box, not a line
};

/* What there is to show; the forces in thousandths of the outer ring's radius. */
struct ClusterForces {
  int x, y;          // the dot: right, down
  int best[kBests];  // how far out this session's bests are; 0 none
  double total;      // in g
};

class ClusterDrawing {
 public:
  static const unsigned kMost = 16;
  ClusterDrawing() : count_(0), x_(0), y_(0), tenths_(0) {}
  void draw(Look look, const ClusterForces& now);
  unsigned count() const { return count_; }
  const Stroke& stroke(unsigned i) const { return strokes_[i]; }

 private:
  void add(int x, int y, int end_x, int end_y, Ink ink, bool filled);
  void line(int x, int y, int end_x, int end_y, Ink ink) { add(x, y, end_x, end_y, ink, false); }
  void digit(int x, unsigned value);
  void number();
  void settle(const ClusterForces& now);

  Stroke strokes_[kMost];
  unsigned count_;
  int x_, y_;   // the dot as it is drawn
  int tenths_;  // the number as it is drawn
};

}  // namespace grip

#endif
