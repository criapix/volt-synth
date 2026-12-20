#pragma once
#include "util.h"

// The "digital era" stage of the sample-based machines (Linn, DMX, 707): sample-and-hold at a lower
// rate with no reconstruction filter (the aliasing is the point), optional mu-law-like companding,
// and quantization to a few bits. One instance per track (the hold state is per voice).
// STUB from the spine commit: the analog-models front implements it.
namespace volt::drums {

class EraStage {
 public:
  // rateHz 4000..48000 (>= the output rate means no hold), bits 4..16 (16 = no audible quantization),
  // law: companding on/off. Cheap: may be called every block.
  void set(float sr, float rateHz, int bits, bool law) { (void)sr; (void)rateHz; (void)bits; (void)law; }
  void reset() {}
  float process(float x) { return x; }
};

}  // namespace volt::drums
