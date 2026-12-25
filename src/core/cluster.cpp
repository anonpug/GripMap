// SPDX-License-Identifier: MPL-2.0
#include "core/cluster.hpp"

#include <math.h>
#include <stdlib.h>

namespace grip {
namespace {

const int kX = 80, kY = 47;           // the middle, from which add() counts
const int kFlat = 41, kCorner = 17;   // an octagon: from the middle to a side, half a side
const int kReach = 40, kHalfDot = 4;  // the dot's way to the ring, and its size

int pixels(int thousandths) {
  const int v = thousandths * kReach;
  return (v + (v < 0 ? -500 : 500)) / 1000;
}

}  // namespace

void ClusterDrawing::add(int x, int y, int end_x, int end_y, Ink ink, bool filled) {
  if (count_ >= kMost) return;
  const Stroke s = {static_cast<uint8_t>(kX + x),
                    static_cast<uint8_t>(kY + y),
                    static_cast<uint8_t>(kX + end_x),
                    static_cast<uint8_t>(kY + end_y),
                    ink,
                    filled};
  strokes_[count_++] = s;
}

/* One pixel back and forth is the sensor's noise. The middle is always exact. */
void ClusterDrawing::settle(const ClusterForces& now) {
  const int x = pixels(now.x), y = pixels(now.y);
  if ((!x && !y) || abs(x - x_) > 1 || abs(y - y_) > 1) x_ = x, y_ = y;
  // The number changes once it is clearly nearer to the next one.
  const double tenths = fmin(fabs(now.total) * 10, 99);
  if (tenths == 0 || fabs(tenths - tenths_) > 0.7) tenths_ = static_cast<int>(tenths + 0.5);
}

/* Seven segments: the top one first, then clockwise, the middle one last. Two
 * upright ones above each other are one box: it looks the same and is sooner
 * drawn. */
void ClusterDrawing::digit(int x, unsigned value) {
  static const uint8_t kSegments[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
  const int w = 26, h = 30, t = 6;  // the width, half the height, the thickness
  const unsigned lit = kSegments[value];
  if (lit & 1) add(x, -h, x + w, t - h, kDotInk, true);
  if (lit & 0x40) add(x, -t / 2, x + w, t / 2, kDotInk, true);
  if (lit & 8) add(x, h - t, x + w, h, kDotInk, true);
  const bool left_up = lit & 0x20, left_down = lit & 0x10, right_up = lit & 2, right_down = lit & 4;
  if (left_up || left_down) add(x, left_up ? -h : 0, x + t, left_down ? h : 0, kDotInk, true);
  if (right_up || right_down)
    add(x + w - t, right_up ? -h : 0, x + w, right_down ? h : 0, kDotInk, true);
}

void ClusterDrawing::number() {
  digit(-42, static_cast<unsigned>(tenths_) / 10);
  add(-6, 24, 0, 30, kDotInk, true);
  digit(12, static_cast<unsigned>(tenths_) % 10);
}

void ClusterDrawing::draw(Look look, const ClusterForces& now) {
  static const int8_t kRing[9][2] = {{-kCorner, -kFlat}, {kCorner, -kFlat},  {kFlat, -kCorner},
                                     {kFlat, kCorner},   {kCorner, kFlat},   {-kCorner, kFlat},
                                     {-kFlat, kCorner},  {-kFlat, -kCorner}, {-kCorner, -kFlat}};
  count_ = 0;
  settle(now);
  if (look == kNoLook) return;
  if (look == kNumberLook) {
    number();
    return;
  }
  line(-kFlat, 0, kFlat, 0, kFrameInk);
  line(0, -kFlat, 0, kFlat, kFrameInk);
  add(x_ - kHalfDot, y_ - kHalfDot, x_ + kHalfDot, y_ + kHalfDot, kDotInk, true);
  if (look == kRingLook) {
    for (unsigned i = 0; i < 8; ++i)
      line(kRing[i][0], kRing[i][1], kRing[i + 1][0], kRing[i + 1][1], kFrameInk);
  } else if (look == kPointerLook) {
    if (x_ || y_) line(0, 0, x_, y_, kDotInk);
  } else if (look == kOutlineLook) {
    // Around the bests: left, launch, right, braking.
    const int left = -kRightTurnGoes * pixels(now.best[kLeftTurn]);
    const int corners[5][2] = {{left, 0},
                               {0, kSpeedingUpGoes * pixels(now.best[kLaunch])},
                               {kRightTurnGoes * pixels(now.best[kRightTurn]), 0},
                               {0, -kSpeedingUpGoes * pixels(now.best[kBraking])},
                               {left, 0}};
    for (unsigned i = 0; i < 4; ++i) {
      const int *a = corners[i], *b = corners[i + 1];
      const int* const before = corners[(i + 3) % 4];
      const bool from_middle = !a[0] && !a[1], to_middle = !b[0] && !b[1];
      // Not from the middle to the middle, nor the same way back.
      if (to_middle && (from_middle || (!before[0] && !before[1]))) continue;
      line(a[0], a[1], b[0], b[1], kBestInk);
    }
  }
}

}  // namespace grip
