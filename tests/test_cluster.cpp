// SPDX-License-Identifier: MPL-2.0
/* The drawing for the instrument cluster or the head-up display. */
#include "core/cluster.hpp"

#include <math.h>
#include <string.h>

#include "check.hpp"

using grip::ClusterCircle;
using grip::Stroke;

static const Stroke& dot(const ClusterCircle& c) {
  unsigned found = 0;
  for (unsigned i = 0; i < ClusterCircle::kStrokes; ++i)
    if (c.stroke(i).dot) found = i;
  CHECK(c.stroke(found).dot);
  return c.stroke(found);
}
static bool at(const ClusterCircle& c, int x, int y) {
  return (dot(c).x + dot(c).end_x) / 2 == x && (dot(c).y + dot(c).end_y) / 2 == y;
}

int main() {
  CHECK(ClusterCircle::kStrokes <= 16);
  ClusterCircle c;
  CHECK(at(c, 80, 47));
  // The dot stays in the picture and the ring closed, wherever the force points.
  for (int degrees = 0; degrees < 360; ++degrees) {
    const double a = degrees * M_PI / 180;
    c.move(static_cast<int>(1000 * cos(a)), static_cast<int>(1000 * sin(a)));
    for (unsigned i = 0; i < ClusterCircle::kStrokes; ++i) {
      const Stroke& s = c.stroke(i);
      CHECK(s.x < 160 && s.end_x < 160 && s.y < 96 && s.end_y < 96);
    }
    const double x = (dot(c).x + dot(c).end_x) / 2 - 80, y = (dot(c).y + dot(c).end_y) / 2 - 47;
    CHECK(fabs(x - 40 * cos(a)) <= 2 && fabs(y - 40 * sin(a)) <= 2);
  }
  const unsigned ring = ClusterCircle::kStrokes - 8;
  for (unsigned i = 0; i < 8; ++i) {
    const Stroke &s = c.stroke(ring + i), &next = c.stroke(ring + (i + 1) % 8);
    CHECK(!s.dot && s.end_x == next.x && s.end_y == next.y);
  }
  // Right is right, and down is braking.
  c.move(500, 0);
  CHECK(at(c, 100, 47));
  c.move(0, 1000);
  CHECK(at(c, 80, 87));
  // A pixel of noise does not redraw it, two do, and it always finds the middle.
  c.move(500, 500);
  CHECK(at(c, 100, 67));
  c.move(520, 480);
  CHECK(at(c, 100, 67));
  c.move(550, 500);
  CHECK(at(c, 102, 67));
  c.move(25, 0);
  CHECK(at(c, 81, 47));
  c.move(0, 0);
  CHECK(at(c, 80, 47));
  printf("test_cluster: %u checks passed\n", checks_made);
}
