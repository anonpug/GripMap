// SPDX-License-Identifier: MPL-2.0
#include "app/cluster.hpp"

namespace grip {

using nbt::app::Hud;

void Cluster::update(Screens& screens, uint64_t now) {
  if (!granted_ || (at_ && now - at_ < kEveryMs)) return;
  at_ = now;
  const bool offered = (hud_.features() & Hud::Graphics) != 0;
  screens.set_cluster(offered);
  ViewDot dot;
  if (!offered || !screens.settings().cluster || !screens.dot(&dot)) {
    stop();
    return;
  }
  circle_.move(dot.x, dot.y);
  Hud::Canvas canvas;
  for (unsigned i = 0; i < ClusterCircle::kStrokes; ++i) {
    const Stroke& s = circle_.stroke(i);
    if (!(s.dot ? canvas.box(s.x, s.y, s.end_x, s.end_y, Hud::Amber)
                : canvas.line(s.x, s.y, s.end_x, s.end_y, Hud::Cyan)))
      return;
  }
  if (hud_.draw(canvas)) sent_ = true;
}

void Cluster::stop() {
  if (sent_ && hud_.clear()) sent_ = false;
}

}  // namespace grip
