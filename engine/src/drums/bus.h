#pragma once
#include <memory>
#include "util.h"

// The drum bus (design 3.4): a light room reverb fed by the per-track sends (with an optional gate
// for the 80s sound), then saturation and a compressor on dry + room. Allocation happens in the
// constructor only. STUB from the spine commit: the bus front implements it.
namespace volt::drums {

struct BusSettings {
  float roomSize = 0.4f;       // 0..1
  float roomDecay = 0.8f;      // s, RT60
  float roomDamp = 0.5f;       // 0..1
  float roomPredelay = 0.01f;  // s, 0..0.1
  bool gate = false;
  float gateTime = 0.25f;      // s
  float roomLevel = 0.5f;      // 0..1
  float drive = 0.0f;          // 0..1
  bool compOn = false;
  float compThresholdDb = -12.0f, compRatio = 3.0f, compAttack = 0.005f, compRelease = 0.15f, compMakeupDb = 0.0f;
};

class DrumBus {
 public:
  DrumBus() = default;
  void setSampleRate(float sr) { (void)sr; }
  void reset() {}
  // In place on l/r (the dry mix); `send` is the mono room input. The gate opens on every hit:
  // call hit() at the sample the hit starts (sampleOffset inside the next process() call).
  void hit(int sampleOffset) { (void)sampleOffset; }
  void process(const BusSettings& s, float* l, float* r, const float* send, int n) { (void)s; (void)l; (void)r; (void)send; (void)n; }
};

}  // namespace volt::drums
