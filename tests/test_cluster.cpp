// SPDX-License-Identifier: MPL-2.0
/* The drawings for the instrument cluster or the head-up display. */
#include "core/cluster.hpp"

#include <math.h>
#include <string.h>

#include "check.hpp"

using namespace grip;

static ClusterForces at(double side, double forward) {
  ClusterForces f;
  memset(&f, 0, sizeof(f));
  f.x = static_cast<int>(-side / 1.2 * 1000);  // a right turn pushes to the left
  f.y = static_cast<int>(forward / 1.2 * 1000);
  f.total = sqrt(side * side + forward * forward);
  return f;
}
static bool dot_at(const ClusterDrawing& c, int x, int y) {
  const Stroke& s = c.stroke(2);
  CHECK(s.filled && s.ink == kDotInk);
  return (s.x + s.end_x) / 2 == x && (s.y + s.end_y) / 2 == y;
}
static bool joins(const Stroke& s, int x, int y, int end_x, int end_y) {
  return s.x == x && s.y == y && s.end_x == end_x && s.end_y == end_y && !s.filled;
}

/* What the number says, read back from its boxes. */
static int number(const ClusterDrawing& c) {
  static const char* const kLit[10] = {"abcdef", "bc",     "abdeg", "abcdg",   "bcfg",
                                       "acdfg",  "acdefg", "abc",   "abcdefg", "abcdfg"};
  static const int kPlace[7][2] = {{13, -27}, {23, -15}, {23, 15}, {13, 27},
                                   {3, 15},   {3, -15},  {13, 0}};  // the middle of each segment
  int out = 0;
  for (int side = 0; side < 2; ++side) {
    char lit[8] = "";
    for (unsigned i = 0; i < 7; ++i) {
      const int x = 80 + (side ? 12 : -42) + kPlace[i][0], y = 47 + kPlace[i][1];
      bool on = false;
      for (unsigned k = 0; k < c.count(); ++k) {
        const Stroke& s = c.stroke(k);
        CHECK(s.filled && s.x < s.end_x && s.y < s.end_y);
        on = on || (s.x <= x && x <= s.end_x && s.y <= y && y <= s.end_y);
      }
      const char name[2] = {static_cast<char>('a' + i), 0};
      if (on) strcat(lit, name);
    }
    int digit = -1;
    for (int d = 0; d < 10; ++d)
      if (!strcmp(lit, kLit[d])) digit = d;
    CHECK(digit >= 0);
    out = out * 10 + digit;
  }
  return out;
}

int main() {
  // Whatever the forces are, every look fits in the picture and in 16 strokes.
  static const unsigned kStrokes[kLooks] = {0, 7, 11, 3, 4, 0};
  for (unsigned look = 0; look < kLooks; ++look) {
    ClusterDrawing c;
    for (int degrees = 0; degrees < 360; degrees += 3)
      for (int tenths = 1; tenths <= 12; ++tenths) {
        const double a = degrees * M_PI / 180, g = tenths / 10.0;
        ClusterForces f = at(g * cos(a), g * sin(a));
        for (unsigned i = 0; i < kBests; ++i) f.best[i] = 250 * static_cast<int>(i + 1);
        c.draw(static_cast<Look>(look), f);
        CHECK(look == kNumberLook ? c.count() >= 3 && c.count() <= 11
                                  : c.count() <= kStrokes[look] && c.count() + 1 >= kStrokes[look]);
        for (unsigned i = 0; i < c.count(); ++i) {
          const Stroke& s = c.stroke(i);
          CHECK(s.x < 160 && s.end_x < 160 && s.y < 96 && s.end_y < 96);
        }
        if (look == kNoLook || look == kNumberLook) continue;
        const Stroke& dot = c.stroke(2);
        CHECK(fabs((dot.x + dot.end_x) / 2 - 80 + 40 * g / 1.2 * cos(a)) <= 2);
        CHECK(fabs((dot.y + dot.end_y) / 2 - 47 - 40 * g / 1.2 * sin(a)) <= 2);
      }
  }

  ClusterDrawing c;
  c.draw(kRingLook, at(0, 0));
  CHECK(c.count() == 11 && dot_at(c, 80, 47));
  for (unsigned i = 0; i < 8; ++i) {
    const Stroke &s = c.stroke(3 + i), &next = c.stroke(3 + (i + 1) % 8);
    CHECK(!s.filled && s.end_x == next.x && s.end_y == next.y);
  }
  // A right turn pushes to the left, and braking to the front, which is up.
  c.draw(kCrosshairLook, at(0.6, 0));
  CHECK(c.count() == 3 && dot_at(c, 60, 47));
  c.draw(kCrosshairLook, at(0, -1.2));
  CHECK(dot_at(c, 80, 7));
  // A pixel of noise does not redraw it, two do, and it always finds the middle.
  c.draw(kCrosshairLook, at(0.6, -0.6));
  CHECK(dot_at(c, 60, 27));
  c.draw(kCrosshairLook, at(0.62, -0.58));
  CHECK(dot_at(c, 60, 27));
  c.draw(kCrosshairLook, at(0.66, -0.6));
  CHECK(dot_at(c, 58, 27));
  c.draw(kPointerLook, at(0.6, 0.3));
  CHECK(c.count() == 4 && dot_at(c, 60, 57) && joins(c.stroke(3), 80, 47, 60, 57));
  c.draw(kPointerLook, at(0, 0));
  CHECK(c.count() == 3 && dot_at(c, 80, 47));

  // The outline grows from nothing, one corner at a time.
  ClusterForces f = at(0, 0);
  c.draw(kOutlineLook, f);
  CHECK(c.count() == 3);
  f.best[kLaunch] = 250;
  c.draw(kOutlineLook, f);
  CHECK(c.count() == 4 && joins(c.stroke(3), 80, 47, 80, 57));  // once, not there and back
  f.best[kLaunch] = 0, f.best[kLeftTurn] = 500;
  c.draw(kOutlineLook, f);
  CHECK(c.count() == 4 && joins(c.stroke(3), 80, 47, 100, 47));
  f.best[kRightTurn] = 750;  // from left to right by way of the middle
  c.draw(kOutlineLook, f);
  CHECK(c.count() == 5);
  f.best[kLaunch] = 250;
  f.best[kLeftTurn] = 500, f.best[kRightTurn] = 750, f.best[kBraking] = 1000;
  c.draw(kOutlineLook, f);
  // The left turns' best is on the right, the braking on top.
  CHECK(c.count() == 7 && joins(c.stroke(3), 100, 47, 80, 57) &&
        joins(c.stroke(4), 80, 57, 50, 47) && joins(c.stroke(5), 50, 47, 80, 7) &&
        joins(c.stroke(6), 80, 7, 100, 47));

  // Every number can be read, and it does not flicker between two of them.
  for (int tenths = 0; tenths <= 99; ++tenths) {
    c.draw(kNumberLook, at(tenths / 10.0, 0));
    CHECK(number(c) == tenths);
  }
  c.draw(kNumberLook, at(50, 0));
  CHECK(number(c) == 99);
  c.draw(kNumberLook, at(0.7, 0));
  c.draw(kNumberLook, at(0.76, 0));
  CHECK(number(c) == 7);
  c.draw(kNumberLook, at(0.78, 0));
  CHECK(number(c) == 8);
  c.draw(kNumberLook, at(0.74, 0));
  CHECK(number(c) == 8);
  c.draw(kNumberLook, at(0, 0));
  CHECK(number(c) == 0);
  printf("test_cluster: %u checks passed\n", checks_made);
}
