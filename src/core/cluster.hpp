// SPDX-License-Identifier: MPL-2.0
/* The circle as the instrument cluster or the head-up display can show it: at
 * most 16 lines and boxes of 160 x 96, in four colors. A terminal of the F30's
 * kind takes three commands for each of them, one every 12 ms or so. So there
 * are few of them, and the dot rests until it has moved for certain: an
 * unchanged drawing costs nothing. */
#ifndef GRIP_CORE_CLUSTER_HPP
#define GRIP_CORE_CLUSTER_HPP

#include <stdint.h>

namespace grip {

struct Stroke {
  uint8_t x, y, end_x, end_y;
  bool dot;  // a filled box in the dot's color, not a line of the circle
};

class ClusterCircle {
 public:
  static const unsigned kStrokes = 11;
  ClusterCircle();
  /* Where the dot is, in thousandths of the outer ring's radius: right, down. */
  void move(int x, int y);
  const Stroke& stroke(unsigned i) const { return strokes_[i]; }

 private:
  Stroke strokes_[kStrokes];
  int x_, y_;
};

}  // namespace grip

#endif
