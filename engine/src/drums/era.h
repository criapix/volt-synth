#pragma once
#include <cmath>
#include "util.h"

// The "digital era" stage of the sample-based machines (Linn, DMX, 707): sample-and-hold at a lower
// rate with no reconstruction filter (the aliasing is the point), optional mu-law companding
// (mu = 255), and quantization to a few bits. One instance per track (the hold state is per voice).
// At the defaults (rate >= output rate, 16 bits, no companding) it is an exact pass-through.
namespace volt::drums {

class EraStage {
 public:
  // rateHz 4000..48000 (>= the output rate means no hold), bits 4..16 (16 = no audible quantization),
  // law: companding on/off. Cheap: may be called every block; it keeps the hold phase.
  void set(float sr, float rateHz, int bits, bool law) {
    bits = bits < 2 ? 2 : (bits > 24 ? 24 : bits);
    law_ = law;
    levels_ = (float)(1 << (bits - 1));
    inv_ = 1.0f / levels_;
    inc_ = (sr > 0.0f && rateHz < sr) ? (rateHz > 1.0f ? rateHz / sr : 1.0f / sr) : 1.0f;
    pass_ = inc_ >= 1.0f && bits >= 16 && !law;
  }
  void reset() {
    phase_ = 1.0f;  // the next sample is captured
    held_ = 0.0f;
  }
  float process(float x) {
    if (pass_) return x;
    if (phase_ >= 1.0f) {
      phase_ -= 1.0f;
      held_ = quantize(x);
    }
    phase_ += inc_;
    return held_;
  }

 private:
  float quantize(float x) const {
    x = clampf(x, -1.0f, 1.0f);
    if (law_) {
      const float a = std::log1p(255.0f * std::fabs(x)) * kInvLog256;
      x = x < 0.0f ? -a : a;
    }
    float q = std::round(x * levels_);
    q = clampf(q, -levels_, levels_ - 1.0f);
    x = q * inv_;
    if (law_) {
      const float a = (std::exp(std::fabs(x) * kLog256) - 1.0f) * (1.0f / 255.0f);
      x = x < 0.0f ? -a : a;
    }
    return x;
  }

  static constexpr float kLog256 = 5.545177444f;
  static constexpr float kInvLog256 = 1.0f / 5.545177444f;
  bool pass_ = true, law_ = false;
  float levels_ = 32768.0f, inv_ = 1.0f / 32768.0f, inc_ = 1.0f;
  float phase_ = 1.0f, held_ = 0.0f;
};

}  // namespace volt::drums
