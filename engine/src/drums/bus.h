#pragma once
#include <vector>
#include "util.h"

// The drum bus (design 3.4): a light room reverb fed by the per-track sends (with an optional gate
// for the 80s sound), then saturation and a compressor on dry + room. Allocation happens in the
// constructor only; process() never allocates.
//
// Room: 8-line feedback delay network (Hadamard mixing), per-line 1-pole damping in the loop, a
// pre-delay line, decorrelated stereo taps. Lengths scale with roomSize (about 10..80 ms), the
// per-line gain gives the requested RT60.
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
  static constexpr int kLines = 8;
  static constexpr int kMaxBlock = 64;

  DrumBus();
  void setSampleRate(float sr);
  void reset();
  // In place on l/r (the dry mix); `send` is the mono room input. The gate opens on every hit:
  // call hit() at the sample the hit starts (sampleOffset inside the next process() call).
  void hit(int sampleOffset);
  void process(const BusSettings& s, float* l, float* r, const float* send, int n);

 private:
  static constexpr int kLineCap = 8192;   // >= 80 ms at 96 kHz (7680), power of two
  static constexpr int kPreCap = 16384;   // >= 0.1 s at 96 kHz (9600), power of two

  void updateLines(float size);

  float sr_ = 48000.0f;
  std::vector<float> lines_;  // kLines * kLineCap
  std::vector<float> pre_;    // kPreCap
  int w_ = 0, pw_ = 0;
  int len_[kLines] = {};
  float damp_[kLines] = {};
  float lastSize_ = -1.0f, lastSr_ = 0.0f;

  // Gate.
  int hits_[kMaxBlock] = {};
  int nHits_ = 0;
  int gateHold_ = 0;
  float gateGain_ = 0.0f;

  // Compressor envelope.
  float env_ = 0.0f;
  bool roomOff_ = false;  // the room was skipped (level 0): its lines hold a stale tail
};

}  // namespace volt::drums
