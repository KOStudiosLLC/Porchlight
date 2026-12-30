#pragma once
#include "navMotion.h"

// File-operation gaps use the row's existing bounded ease, not carry motion.
// Main thread seeds offsets while the renderer is held; VBlank owns the ticks.
namespace NavFileOpsRowMotion {
struct State {
 int offset[40] = {};
 bool tick() {
  bool moved = false;
  for (auto &x : offset) if (x) { x = NavMotion::follow(x, 0); moved = true; }
  return moved;
 }
 bool busy() const { for (int x : offset) if (x) return true; return false; }
};
extern State state;
}
