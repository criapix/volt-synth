#pragma once
#include <cmath>
#include <cstdint>

// Key finder of the AUTO mode (acomp design 6.1): Krumhansl-Kessler profiles over a duration-weighted pitch-class
// histogram that decays with an ~8 bar window, with hysteresis. Key numbering: 0..11 major, 12..23 minor.
namespace volt::accomp {

class KeyFinder {
 public:
  static constexpr float kMargin = 0.04f;       // the new key must beat the current one by this correlation
  static constexpr int kBarsToSwitch = 2;       // ... for this many consecutive bars
  static constexpr float kWindowBars = 6.0f;    // decay time constant (a bit under the 8 bar window)
  static constexpr float kFirstMargin = 0.15f;  // ... to drop the first-note guess (songs tend to start on the tonic)
  static constexpr float kMinMass = 2.0f;       // bars of material before the provisional key is replaced

  void reset() {
    for (float& v : h_) v = 0.0f;
    timer_ = 0.0f;
    key_ = -1;
    provisional_ = false;
    pending_ = -1;
    pendingBars_ = 0;
  }
  void setBarSamples(float s) { if (s > 1.0f) bar_ = s; }
  float barSamples() const { return bar_; }

  // The key now (-1 until the first note), and whether it is still the first-note guess.
  int key() const { return key_; }
  bool provisional() const { return provisional_; }

  // A note starts: a small onset weight so that short notes count, and the first note gives the provisional key.
  void noteOn(int pc) {
    pc %= 12;
    h_[pc] += bar_ * (1.0f / 16.0f);
    if (key_ < 0) { key_ = pc; provisional_ = true; }
  }

  // Time passes: `held` is the bit set of pitch classes sounding (bit i = pitch class i).
  void advance(int samples, uint16_t held) {
    float n = (float)samples;
    float decay = std::exp(-n / (kWindowBars * bar_));
    for (int i = 0; i < 12; ++i) {
      h_[i] *= decay;
      if (held & (1u << i)) h_[i] += n;
    }
    timer_ += n;
    while (timer_ >= bar_) { timer_ -= bar_; evaluate(); }
  }

  // One bar elapsed: look for a better key.
  void evaluate() {
    float mass = 0.0f;
    for (float v : h_) mass += v;
    if (mass < 1e-3f * bar_) return;
    float corr[24];
    int best = 0;
    for (int k = 0; k < 24; ++k) {
      corr[k] = correlate(k);
      if (corr[k] > corr[best]) best = k;
    }
    if (key_ < 0) return;
    if (provisional_) {
      // The first-note guess is dropped once there is material and a clearly better key; otherwise it stays.
      if (mass >= kMinMass * bar_ && corr[best] - corr[key_] > kFirstMargin) {
        key_ = best; provisional_ = false; pending_ = -1; pendingBars_ = 0;
      }
      return;
    }
    if (best != key_ && corr[best] - corr[key_] > kMargin) {
      if (pending_ == best) ++pendingBars_; else { pending_ = best; pendingBars_ = 1; }
      if (pendingBars_ >= kBarsToSwitch) { key_ = best; pending_ = -1; pendingBars_ = 0; }
    } else {
      pending_ = -1;
      pendingBars_ = 0;
    }
  }

  const float* histogram() const { return h_; }

 private:
  float correlate(int k) const {
    static const float kMajor[12] = {6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f};
    static const float kMinor[12] = {6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f};
    const float* p = k < 12 ? kMajor : kMinor;
    int tonic = k % 12;
    float mx = 0, mp = 0;
    for (int i = 0; i < 12; ++i) { mx += h_[(tonic + i) % 12]; mp += p[i]; }
    mx /= 12; mp /= 12;
    float sxy = 0, sxx = 0, syy = 0;
    for (int i = 0; i < 12; ++i) {
      float x = h_[(tonic + i) % 12] - mx, y = p[i] - mp;
      sxy += x * y; sxx += x * x; syy += y * y;
    }
    if (sxx <= 0.0f) return 0.0f;
    return sxy / std::sqrt(sxx * syy);
  }

  float h_[12] = {};
  float bar_ = 96000.0f;
  float timer_ = 0.0f;
  int key_ = -1;
  bool provisional_ = false;
  int pending_ = -1;
  int pendingBars_ = 0;
};

}  // namespace volt::accomp
