#pragma once
#include "drums/models.h"
#include "util.h"

// STUB from the spine commit: the FM/modal front replaces the bodies (and adds private state).
// Keep the struct names and the three-method contract of models.h.
namespace volt::drums {

// kFm
struct FmPerc {
  void start(const HitParams& h) { (void)h; }
  float tick() { return 0.0f; }
  bool done() const { return true; }
};

}  // namespace volt::drums
