#pragma once
#include <cstdint>
#include "util.h"

namespace volt {

// Lowers the polyphony when the audio callback runs out of time and raises it back once there is
// room again. Called from the audio callback: no allocation, no locks.
class LoadGovernor {
 public:
  static constexpr int kMin = 8, kStep = 4;
  static constexpr float kHigh = 0.80f;      // load (fraction of the callback period) that counts as overload
  static constexpr float kXrunLoad = 0.50f;  // an xrun above this load also counts
  static constexpr float kLow = 0.40f;       // load that counts as room to grow
  static constexpr float kHighTime = 0.25f;  // seconds of overload before a drop
  static constexpr float kLowTime = 10.0f;   // seconds of room before a raise
  static constexpr float kHold = 2.0f;       // seconds after a drop before the next one

  // load: smoothed engine load; xruns: the stream's running xrun count; dt: seconds since the last call.
  int update(float load, int32_t xruns, float dt) {
    const bool newXrun = lastXruns_ >= 0 && xruns > lastXruns_;
    lastXruns_ = xruns;  // also resets when a reopened stream counts from zero
    sinceDrop_ += dt;
    high_ = load > kHigh ? high_ + dt : 0.0f;
    low_ = load < kLow ? low_ + dt : 0.0f;
    const bool overloaded = high_ >= kHighTime || (newXrun && load > kXrunLoad);
    if (overloaded && sinceDrop_ >= kHold && (layersActive_ ? shed_ < kShedMax : false)) {
      ++shed_;  // the accompaniment layers give way first (acomp design 7.7): pad 6 -> 3, then chord 6 -> 4
      sinceDrop_ = 0.0f; high_ = 0.0f; low_ = 0.0f;
    } else if (overloaded && limit_ > kMin && sinceDrop_ >= kHold) {
      limit_ -= kStep;
      sinceDrop_ = 0.0f; high_ = 0.0f; low_ = 0.0f;
    } else if (low_ >= kLowTime && limit_ < kMaxVoices) {
      limit_ += kStep;  // the main synth recovers first
      low_ = 0.0f;
    } else if (low_ >= kLowTime && shed_ > 0) {
      --shed_;
      low_ = 0.0f;
    }
    return limit_;
  }

  // Whether any accompaniment layer is sounding: only then do drops shed layer voices before the synth's.
  void setLayersActive(bool on) { layersActive_ = on; }

  int limit() const { return limit_; }
  // Voice caps for the layers (Engine::setLayerVoiceCap).
  int padCap() const { return shed_ >= 1 ? 3 : 6; }
  int chordCap() const { return shed_ >= 2 ? 4 : 6; }

 private:
  static constexpr int kShedMax = 2;
  int limit_ = kMaxVoices;
  int shed_ = 0;  // 0 none, 1 pad shed, 2 pad and chord shed
  bool layersActive_ = false;
  int32_t lastXruns_ = -1;
  float sinceDrop_ = 1e9f, high_ = 0.0f, low_ = 0.0f;
};

}  // namespace volt
