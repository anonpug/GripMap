// SPDX-License-Identifier: MPL-2.0
/* The circle in the instrument cluster or the head-up display, by way of NBT
 * Manager, which decides whether and where it appears. */
#ifndef GRIP_APP_CLUSTER_HPP
#define GRIP_APP_CLUSTER_HPP

#include <stdint.h>

#include "core/cluster.hpp"
#include "nbt/app/hud.hpp"
#include "ui/screens.hpp"

namespace grip {

class Cluster {
 public:
  Cluster() : granted_(false), sent_(false), at_(0) {}
  bool start() { return granted_ = hud_.init(); }
  /* Call it often: it sends ten times a second. NBT Manager takes the newest at
   * most five times a second, whenever it is ready, so that one is fresh. The
   * drawing is taken back as soon as there is nothing current to show. */
  void update(Screens& screens, uint64_t now);
  void stop();

 private:
  static const uint64_t kEveryMs = 100;  // NBT Manager forgets a drawing after 1.2 s
  nbt::app::Hud hud_;
  ClusterDrawing drawing_;
  bool granted_, sent_;
  uint64_t at_;
};

}  // namespace grip

#endif
