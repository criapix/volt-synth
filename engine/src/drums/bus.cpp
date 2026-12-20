#include "drums/bus.h"
#include <algorithm>
#include <cmath>

namespace volt::drums {

namespace {
// Line length ratios (spread so the lines do not share common factors after rounding to odd).
constexpr float kRatio[DrumBus::kLines] = {1.00f, 1.13f, 1.29f, 1.42f, 1.57f, 1.71f, 1.86f, 2.00f};
// Input injection and output tap signs (rows of a Hadamard-like pattern: decorrelated L/R).
constexpr float kInj[DrumBus::kLines] = {1, -1, 1, 1, -1, 1, -1, -1};
constexpr float kTapL[DrumBus::kLines] = {1, 1, -1, 1, -1, -1, 1, 1};
constexpr float kTapR[DrumBus::kLines] = {1, -1, 1, 1, 1, -1, -1, -1};
constexpr float kHad = 0.35355339f;  // 1/sqrt(8)

inline float flush(float x) { return std::fabs(x) < 1e-20f ? 0.0f : x; }
}  // namespace

DrumBus::DrumBus() : lines_((size_t)kLines * kLineCap, 0.0f), pre_(kPreCap, 0.0f) { updateLines(0.4f); }

void DrumBus::setSampleRate(float sr) {
  sr_ = clampf(sr, 8000.0f, 96000.0f);
  lastSize_ = -1.0f;
  reset();
}

void DrumBus::reset() {
  std::fill(lines_.begin(), lines_.end(), 0.0f);
  std::fill(pre_.begin(), pre_.end(), 0.0f);
  w_ = pw_ = 0;
  for (float& d : damp_) d = 0.0f;
  nHits_ = 0;
  gateHold_ = 0;
  gateGain_ = 0.0f;
  env_ = 0.0f;
  roomOff_ = false;
}

void DrumBus::hit(int sampleOffset) {
  if (nHits_ < kMaxBlock) hits_[nHits_++] = sampleOffset < 0 ? 0 : sampleOffset;
}

void DrumBus::updateLines(float size) {
  const float base = 0.010f + 0.030f * clampf(size, 0.0f, 1.0f);  // shortest line, s
  for (int i = 0; i < kLines; ++i) {
    int n = (int)(base * kRatio[i] * sr_) | 1;  // odd
    len_[i] = std::min(std::max(n, 8), kLineCap - 1);
  }
  lastSize_ = size;
  lastSr_ = sr_;
}

void DrumBus::process(const BusSettings& s, float* l, float* r, const float* send, int n) {
  if (n > kMaxBlock) n = kMaxBlock;
  if (n <= 0) { nHits_ = 0; return; }

  const bool room = s.roomLevel > 0.0f;
  if (room && roomOff_) {
    // Coming back from level 0: the lines froze mid-tail, so start from silence instead of replaying it.
    std::fill(lines_.begin(), lines_.end(), 0.0f);
    std::fill(pre_.begin(), pre_.end(), 0.0f);
    for (float& d : damp_) d = 0.0f;
  }
  roomOff_ = !room;
  if (room) {
    if (s.roomSize != lastSize_ || sr_ != lastSr_) updateLines(s.roomSize);
    const float decay = clampf(s.roomDecay, 0.05f, 30.0f);
    float g[kLines];
    for (int i = 0; i < kLines; ++i) g[i] = std::pow(10.0f, -3.0f * (float)len_[i] / (sr_ * decay));
    const float dmp = 1.0f - 0.9f * clampf(s.roomDamp, 0.0f, 1.0f);  // 1-pole coefficient
    const int pdn = std::min((int)(clampf(s.roomPredelay, 0.0f, 0.1f) * sr_), kPreCap - 1);
    const float level = clampf(s.roomLevel, 0.0f, 1.0f) * 0.5f;
    const int holdN = std::max(1, (int)(std::max(s.gateTime, 0.0f) * sr_));
    const float down = 1.0f / (0.005f * sr_), up = 1.0f / (0.001f * sr_);

    for (int i = 0; i < n; ++i) {
      for (int k = 0; k < nHits_; ++k)
        if (hits_[k] == i) gateHold_ = holdN;
      pre_[pw_] = send[i];
      const float in = pre_[(pw_ - pdn) & (kPreCap - 1)];
      pw_ = (pw_ + 1) & (kPreCap - 1);

      float v[kLines], x[kLines];
      float oL = 0.0f, oR = 0.0f;
      for (int k = 0; k < kLines; ++k) {
        v[k] = lines_[(size_t)k * kLineCap + (size_t)((w_ - len_[k]) & (kLineCap - 1))];
        damp_[k] = flush(damp_[k] + dmp * (v[k] - damp_[k]));
        x[k] = damp_[k] * g[k];
        oL += kTapL[k] * v[k];
        oR += kTapR[k] * v[k];
      }
      // Fast Walsh-Hadamard transform (orthogonal feedback matrix).
      for (int h = 1; h < kLines; h <<= 1)
        for (int a = 0; a < kLines; a += h << 1)
          for (int b = a; b < a + h; ++b) {
            const float p = x[b], q = x[b + h];
            x[b] = p + q;
            x[b + h] = p - q;
          }
      for (int k = 0; k < kLines; ++k)
        lines_[(size_t)k * kLineCap + (size_t)w_] = x[k] * kHad + kInj[k] * in * 0.5f;
      w_ = (w_ + 1) & (kLineCap - 1);

      float gain = 1.0f;
      if (s.gate) {
        if (gateHold_ > 0) { --gateHold_; gateGain_ = std::min(1.0f, gateGain_ + up); }
        else gateGain_ = std::max(0.0f, gateGain_ - down);
        gain = gateGain_;
      }
      const float k2 = level * gain * 0.35f;
      l[i] += oL * k2;
      r[i] += oR * k2;
    }
  }
  nHits_ = 0;

  if (s.drive > 0.0f) {
    const float k = 1.0f + clampf(s.drive, 0.0f, 1.0f) * 4.0f;
    const float comp = 1.0f / std::sqrt(k);
    for (int i = 0; i < n; ++i) {
      l[i] = std::tanh(l[i] * k) * comp;
      r[i] = std::tanh(r[i] * k) * comp;
    }
  }

  if (s.compOn) {
    const float ratio = std::max(s.compRatio, 1.0f);
    const float slope = 1.0f - 1.0f / ratio;
    const float aA = 1.0f - std::exp(-1.0f / (std::max(s.compAttack, 1e-4f) * sr_));
    const float aR = 1.0f - std::exp(-1.0f / (std::max(s.compRelease, 1e-3f) * sr_));
    for (int i = 0; i < n; ++i) {
      const float lv = std::max(std::fabs(l[i]), std::fabs(r[i]));
      env_ += (lv > env_ ? aA : aR) * (lv - env_);
      env_ = flush(env_);
      float grDb = 0.0f;
      if (env_ > 1e-9f) {
        const float over = 6.0205999f * std::log2(env_) - s.compThresholdDb;
        if (over > 0.0f) grDb = over * slope;
      }
      const float gain = std::exp2((s.compMakeupDb - grDb) * 0.16609640f);  // dB -> linear
      l[i] *= gain;
      r[i] *= gain;
    }
  }
}

}  // namespace volt::drums
