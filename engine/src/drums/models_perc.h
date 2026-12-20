#pragma once
#include "drums/models.h"

// The percussion models of the arranger (arranger design 6.1): pandeiro, chocalho, cuíca.
// Same contract as the other models: start(h) at a hit, tick() one sample, done() when silent.
// Allocation-free, every state member by value.
//
// SPINE STUB: silent placeholders so the table and the voice switch compile. The models front
// replaces this file with the real synthesis (and documents p1..p8 in models.h).
namespace volt::drums {

class Pandeiro {
 public:
  void start(const HitParams&) { done_ = true; }
  float tick() { return 0.0f; }
  bool done() const { return done_; }

 private:
  bool done_ = true;
};

class Chocalho {
 public:
  void start(const HitParams&) { done_ = true; }
  float tick() { return 0.0f; }
  bool done() const { return done_; }

 private:
  bool done_ = true;
};

class Cuica {
 public:
  void start(const HitParams&) { done_ = true; }
  float tick() { return 0.0f; }
  bool done() const { return done_; }

 private:
  bool done_ = true;
};

}  // namespace volt::drums
