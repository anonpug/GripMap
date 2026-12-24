// SPDX-License-Identifier: MPL-2.0
#include "core/cluster.hpp"

#include <stdlib.h>

namespace grip {
namespace {

const int kX = 80, kY = 47;           // the middle
const int kFlat = 41, kCorner = 17;   // an octagon: from the middle to a side, half a side
const int kReach = 40, kHalfDot = 4;  // the dot's way to the ring, and its size
const unsigned kDot = 2;              // after the cross, which it covers

Stroke between(int x, int y, int end_x, int end_y, bool dot) {
  const Stroke s = {static_cast<uint8_t>(kX + x), static_cast<uint8_t>(kY + y),
                    static_cast<uint8_t>(kX + end_x), static_cast<uint8_t>(kY + end_y), dot};
  return s;
}

int pixels(int thousandths) {
  const int v = thousandths * kReach;
  return (v + (v < 0 ? -500 : 500)) / 1000;
}

}  // namespace

ClusterCircle::ClusterCircle() : x_(0), y_(0) {
  static const int8_t kRing[9][2] = {{-kCorner, -kFlat}, {kCorner, -kFlat},  {kFlat, -kCorner},
                                     {kFlat, kCorner},   {kCorner, kFlat},   {-kCorner, kFlat},
                                     {-kFlat, kCorner},  {-kFlat, -kCorner}, {-kCorner, -kFlat}};
  strokes_[0] = between(-kFlat, 0, kFlat, 0, false);
  strokes_[1] = between(0, -kFlat, 0, kFlat, false);
  strokes_[kDot] = between(-kHalfDot, -kHalfDot, kHalfDot, kHalfDot, true);
  for (unsigned i = 0; i < 8; ++i)
    strokes_[kDot + 1 + i] =
        between(kRing[i][0], kRing[i][1], kRing[i + 1][0], kRing[i + 1][1], false);
}

void ClusterCircle::move(int x, int y) {
  x = pixels(x), y = pixels(y);
  // One pixel back and forth is the sensor's noise. The middle is always exact.
  if ((x || y) && abs(x - x_) < 2 && abs(y - y_) < 2) return;
  x_ = x, y_ = y;
  strokes_[kDot] = between(x - kHalfDot, y - kHalfDot, x + kHalfDot, y + kHalfDot, true);
}

}  // namespace grip
