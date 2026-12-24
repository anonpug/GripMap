// SPDX-License-Identifier: MPL-2.0
#include "app/cluster.hpp"

namespace grip {

using nbt::app::Hud;

void Cluster::update(Screens& screens, uint64_t now) {
  if (!granted_ || (at_ && now - at_ < kEveryMs)) return;
  at_ = now;
  const bool offered = (hud_.features() & Hud::Graphics) != 0;
  screens.set_cluster(offered);
  const Look look = static_cast<Look>(screens.settings().cluster);
  ClusterForces forces;
  if (!offered || look == kNoLook || !screens.forces(&forces)) {
    stop();
    return;
  }
  drawing_.draw(look, forces);
  static const Hud::Color kColors[] = {Hud::Cyan, Hud::White, Hud::Amber};
  Hud::Canvas canvas;
  for (unsigned i = 0; i < drawing_.count(); ++i) {
    const Stroke& s = drawing_.stroke(i);
    const Hud::Color color = kColors[s.ink];
    if (!(s.filled ? canvas.box(s.x, s.y, s.end_x, s.end_y, color)
                   : canvas.line(s.x, s.y, s.end_x, s.end_y, color)))
      return;
  }
  if (hud_.draw(canvas)) sent_ = true;
}

void Cluster::stop() {
  if (sent_ && hud_.clear()) sent_ = false;
}

}  // namespace grip
