#pragma once
#include <cmath>
#include "drums/models.h"
#include "util.h"

// The eight analog-style drum models: 808/909-flavoured kicks, snare, toms, clap, the six-square
// metal (hats, cymbals), cowbell and rim/claves. All synthesized per sample, allocation-free,
// deterministic (noise from a member Rng seeded in start()). See models.h for the contract and the
// meaning of p1..p8 of each model.
//
// Shared rules:
//  - HitParams::decay is the main amplitude decay (seconds to -60 dB); a model is done() once its
//    envelopes are below -80 dB (1e-4) and the retrigger ramp has finished.
//  - Velocity scales the level with a v^2 curve; accent adds +4 dB and a little brightness.
//  - Retrigger: start() while sounding carries the current output over as an offset that ramps to
//    zero in 1 ms, so a new hit never steps. The output goes through a soft limiter, so |y| < 1.
namespace volt::drums {

namespace detail {

constexpr float kTwoPi = 6.28318530717959f;

// sin(2*pi*t) for t in turns (any float), a 9th-order polynomial after folding to +-1/4 turn
// (error about 5e-6, plenty for drums).
inline float sinTurns(float t) {
  t -= std::floor(t);
  if (t > 0.5f) t -= 1.0f;
  if (t > 0.25f) t = 0.5f - t;
  else if (t < -0.25f) t = -0.5f - t;
  const float y = t * kTwoPi, y2 = y * y;
  return y * (1.0f + y2 * (-1.0f / 6.0f + y2 * (1.0f / 120.0f + y2 * (-1.0f / 5040.0f + y2 * (1.0f / 362880.0f)))));
}

// Rational tanh, exact enough for saturation; saturates to +-1 at |x| >= 3.
inline float fastTanh(float x) {
  x = clampf(x, -3.0f, 3.0f);
  return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

// Smooth ceiling just under 1: linear up to 0.8, then a tanh knee.
inline float softLimit(float x) {
  const float a = std::fabs(x);
  if (a <= 0.8f) return x;
  const float y = 0.8f + 0.19f * fastTanh((a - 0.8f) * (1.0f / 0.19f));
  return x < 0.0f ? -y : y;
}

// Per-sample multiplier that reaches -60 dB after `seconds`.
inline float decayCoef(float sr, float seconds) {
  return std::exp(-6.907755f / (std::fmax(seconds, 0.0005f) * sr));
}
// Per-sample multiplier of a one-pole exponential with time constant tau (seconds).
inline float tauCoef(float sr, float tau) { return std::exp(-1.0f / (std::fmax(tau, 0.00005f) * sr)); }

inline float velocityGain(float v, bool accent) {
  v = clampf(v, 0.0f, 1.0f);
  return v * v * (accent ? 1.5849f : 1.0f);  // +4 dB on accent
}
inline float brightness(float v, bool accent) { return clampf(0.5f + 0.5f * v + (accent ? 0.2f : 0.0f), 0.0f, 1.2f); }

inline float semis(float tune) { return std::exp2(clampf(tune, -48.0f, 48.0f) * (1.0f / 12.0f)); }

// PolyBLEP residual for a step at phase 0 (t in turns, dt = phase increment per sample).
inline float blep(float t, float dt) {
  if (t < dt) {
    t /= dt;
    return t + t - t * t - 1.0f;
  }
  if (t > 1.0f - dt) {
    t = (t - 1.0f) / dt;
    return t * t + t + t + 1.0f;
  }
  return 0.0f;
}

// Band-limited square (-1..1) at phase p (0..1).
inline float polySquare(float p, float dt) {
  float v = p < 0.5f ? 1.0f : -1.0f;
  v += blep(p, dt);
  float p2 = p + 0.5f;
  if (p2 >= 1.0f) p2 -= 1.0f;
  v -= blep(p2, dt);
  return v;
}

struct Biquad {
  float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f, z1 = 0.0f, z2 = 0.0f;
  void clear() { z1 = z2 = 0.0f; }
  // Constant 0 dB peak band-pass.
  void bandpass(float sr, float fc, float q) {
    fc = clampf(fc, 20.0f, 0.45f * sr);
    const float w = kTwoPi * fc / sr, s = std::sin(w), c = std::cos(w), al = s / (2.0f * q), a0 = 1.0f + al;
    b0 = al / a0; b1 = 0.0f; b2 = -al / a0; a1 = -2.0f * c / a0; a2 = (1.0f - al) / a0;
  }
  void highpass(float sr, float fc, float q) {
    fc = clampf(fc, 20.0f, 0.45f * sr);
    const float w = kTwoPi * fc / sr, s = std::sin(w), c = std::cos(w), al = s / (2.0f * q), a0 = 1.0f + al;
    b0 = (1.0f + c) * 0.5f / a0; b1 = -(1.0f + c) / a0; b2 = b0; a1 = -2.0f * c / a0; a2 = (1.0f - al) / a0;
  }
  float process(float x) {
    const float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
};

// Output stage: soft limiter plus the 1 ms retrigger ramp.
struct OutStage {
  float last = 0.0f, from = 0.0f, inv = 0.0f;
  int rem = 0;
  void retrigger(float sr) {
    from = last;
    rem = (int)(0.001f * sr);
    inv = rem > 0 ? 1.0f / (float)rem : 0.0f;
  }
  float finish(float y) {
    if (rem > 0) {
      y += from * (float)rem * inv;
      --rem;
    }
    y = softLimit(y);
    last = y;
    return y;
  }
  bool settled() const { return rem == 0; }
};

constexpr float kSilent = 1e-4f;  // -80 dBFS

// v *= c for a non-negative envelope, snapped to 0 before it turns denormal (slow on many CPUs).
inline void dec(float& v, float c) {
  v *= c;
  if (v < 1e-15f) v = 0.0f;
}

}  // namespace detail

// kKick808: damped sine (55 Hz) with a short pitch drop, a filtered click and soft saturation.
struct Kick808 {
  void start(const HitParams& h) {
    using namespace detail;
    out_.retrigger(h.sr);
    invSr_ = 1.0f / h.sr;
    f0_ = 55.0f * semis(h.tune);
    pitchExtra_ = std::exp2(clampf(h.p[1], 0.0f, 1.0f)) - 1.0f;  // up to +1 octave at the start
    pe_ = 1.0f;
    pCoef_ = tauCoef(h.sr, 0.03f);
    phase_ = 0.0f;
    env_ = 1.0f;
    coef_ = decayCoef(h.sr, h.decay);
    h2_ = clampf(h.p[0], 0.0f, 1.0f) * 0.25f;
    norm_ = 1.0f / (1.0f + h2_ * 0.8f);
    const float p4 = clampf(h.p[3], 0.0f, 1.0f);
    drive_ = 1.0f + p4 * 4.0f;
    driveNorm_ = 1.0f / fastTanh(drive_);
    driveOn_ = p4 > 0.01f;
    clickIn_ = 4.0f * clampf(h.p[2], 0.0f, 1.0f);
    lp1_ = lp2_ = 0.0f;
    gain_ = 0.85f * velocityGain(h.velocity, h.accent);
  }
  float tick() {
    using namespace detail;
    const float f = f0_ * (1.0f + pitchExtra_ * pe_);
    detail::dec(pe_, pCoef_);
    phase_ += f * invSr_;
    if (phase_ >= 1.0f) phase_ -= 1.0f;
    float s = (sinTurns(phase_) + h2_ * sinTurns(2.0f * phase_)) * norm_;
    if (driveOn_) s = fastTanh(s * drive_) * driveNorm_;
    lp1_ += 0.25f * (clickIn_ - lp1_);
    lp2_ += 0.25f * (lp1_ - lp2_);
    clickIn_ = 0.0f;
    if (lp1_ < 1e-15f && lp1_ > -1e-15f) lp1_ = 0.0f;
    if (lp2_ < 1e-15f && lp2_ > -1e-15f) lp2_ = 0.0f;
    const float y = (s * env_ + lp2_ * 0.5f) * gain_;
    env_ *= coef_;
    return out_.finish(y);
  }
  bool done() const { return env_ < detail::kSilent && out_.settled(); }

 private:
  detail::OutStage out_;
  float invSr_ = 1.0f / 48000.0f, f0_ = 55.0f, pitchExtra_ = 0.0f, pe_ = 0.0f, pCoef_ = 0.0f;
  float phase_ = 0.0f, env_ = 0.0f, coef_ = 0.0f, h2_ = 0.0f, norm_ = 1.0f, drive_ = 1.0f, driveNorm_ = 1.0f;
  bool driveOn_ = false;
  float clickIn_ = 0.0f, lp1_ = 0.0f, lp2_ = 0.0f, gain_ = 0.0f;
};

// kKick909: rounded triangle/sine (50 Hz) with a fast, deep pitch envelope, a noise click and drive.
struct Kick909 {
  void start(const HitParams& h) {
    using namespace detail;
    out_.retrigger(h.sr);
    rng_.s = h.seed * 2654435761u + 0x9E3779B9u;
    if (rng_.s == 0) rng_.s = 1;
    invSr_ = 1.0f / h.sr;
    f0_ = 50.0f * semis(h.tune);
    const float p2 = clampf(h.p[1], 0.0f, 1.0f), p3 = clampf(h.p[2], 0.0f, 1.0f);
    pitchExtra_ = std::exp2(p2 * 3.0f) - 1.0f;
    pe_ = 1.0f;
    pCoef_ = tauCoef(h.sr, 0.003f + p3 * 0.04f);
    phase_ = 0.0f;
    env_ = 1.0f;
    coef_ = decayCoef(h.sr, h.decay);
    const float p5 = clampf(h.p[4], 0.0f, 1.0f);
    drive_ = 1.0f + p5 * 2.5f;
    driveNorm_ = 1.0f / fastTanh(drive_);
    driveOn_ = p5 > 0.01f;
    clickGain_ = clampf(h.p[0], 0.0f, 1.0f) * 0.3f * brightness(h.velocity, h.accent);
    cEnv_ = 1.0f;
    cCoef_ = tauCoef(h.sr, 0.004f);
    cRamp_ = 0.0f;
    cRampInc_ = 1.0f / (0.0004f * h.sr);
    nLp_ = 0.0f;
    nA_ = 0.08f + clampf(h.p[3], 0.0f, 1.0f) * 0.45f;
    gain_ = 0.8f * velocityGain(h.velocity, h.accent);
  }
  float tick() {
    using namespace detail;
    const float f = f0_ * (1.0f + pitchExtra_ * pe_);
    detail::dec(pe_, pCoef_);
    phase_ += f * invSr_;
    if (phase_ >= 1.0f) phase_ -= 1.0f;
    const float tri = phase_ < 0.25f ? 4.0f * phase_ : (phase_ < 0.75f ? 2.0f - 4.0f * phase_ : 4.0f * phase_ - 4.0f);
    float s = 0.65f * sinTurns(phase_) + 0.35f * tri;
    if (driveOn_) s = fastTanh(s * drive_) * driveNorm_;
    nLp_ += nA_ * (rng_.bipolar() - nLp_);
    cRamp_ = cRamp_ < 1.0f ? cRamp_ + cRampInc_ : 1.0f;
    const float click = nLp_ * cEnv_ * cRamp_ * clickGain_;
    detail::dec(cEnv_, cCoef_);
    const float y = (s * env_ + click) * gain_;
    env_ *= coef_;
    return out_.finish(y);
  }
  bool done() const { return env_ < detail::kSilent && out_.settled(); }

 private:
  detail::OutStage out_;
  Rng rng_;
  float invSr_ = 1.0f / 48000.0f, f0_ = 50.0f, pitchExtra_ = 0.0f, pe_ = 0.0f, pCoef_ = 0.0f;
  float phase_ = 0.0f, env_ = 0.0f, coef_ = 0.0f, drive_ = 1.0f, driveNorm_ = 1.0f;
  bool driveOn_ = false;
  float clickGain_ = 0.0f, cEnv_ = 0.0f, cCoef_ = 0.0f, cRamp_ = 1.0f, cRampInc_ = 0.0f, nLp_ = 0.0f, nA_ = 0.3f;
  float gain_ = 0.0f;
};

// kSnareAnalog: two damped sines (180 Hz and x1.83) plus high-passed noise with its own decay.
struct SnareAnalog {
  void start(const HitParams& h) {
    using namespace detail;
    out_.retrigger(h.sr);
    rng_.s = h.seed * 2654435761u + 0x7F4A7C15u;
    if (rng_.s == 0) rng_.s = 1;
    invSr_ = 1.0f / h.sr;
    f1_ = 180.0f * semis(h.tune);
    f2_ = f1_ * 1.833f;
    const float p1 = clampf(h.p[0], 0.0f, 1.0f), p2 = clampf(h.p[1], 0.0f, 1.0f), p3 = clampf(h.p[2], 0.0f, 1.0f);
    const float p4 = clampf(h.p[3], 0.0f, 1.0f), p5 = clampf(h.p[4], 0.0f, 1.0f);
    g1_ = 0.5f * (1.0f - 0.8f * p1);
    g2_ = 0.5f * (0.2f + 0.8f * p1);
    pitchExtra_ = p5 * 0.8f;
    pe_ = 1.0f;
    pCoef_ = tauCoef(h.sr, 0.015f);
    ph1_ = ph2_ = 0.0f;
    tEnv_ = 1.0f;
    tCoef_ = decayCoef(h.sr, h.decay * 0.6f);
    nEnv_ = 1.0f;
    nCoef_ = decayCoef(h.sr, h.decay * (0.1f + 0.9f * p3));
    nRamp_ = 0.0f;
    nRampInc_ = 1.0f / (0.0002f * h.sr);
    const float fc = 1000.0f * std::pow(6.0f, p4) * (0.9f + 0.2f * brightness(h.velocity, h.accent));
    hpA_ = 1.0f - std::exp(-kTwoPi * fc / h.sr);
    hpLp_ = 0.0f;
    smooth_ = 0.0f;
    nGain_ = p2 * 0.35f;
    gain_ = 0.8f * velocityGain(h.velocity, h.accent);
    if (h.artic == 1) {  // cross-stick: a short woody click, almost no wires
      f1_ *= 1.7f;
      f2_ = f1_ * 2.4f;
      g1_ = 0.5f; g2_ = 0.35f;
      pitchExtra_ = 0.0f;
      tCoef_ = decayCoef(h.sr, clampf(h.decay * 0.12f, 0.02f, 0.07f));
      nCoef_ = decayCoef(h.sr, 0.012f);
      nGain_ = 0.05f + 0.05f * p2;
      gain_ *= 0.85f;
    }
  }
  float tick() {
    using namespace detail;
    const float r = 1.0f + pitchExtra_ * pe_;
    detail::dec(pe_, pCoef_);
    ph1_ += f1_ * r * invSr_;
    if (ph1_ >= 1.0f) ph1_ -= 1.0f;
    ph2_ += f2_ * r * invSr_;
    if (ph2_ >= 1.0f) ph2_ -= 1.0f;
    const float tone = (g1_ * sinTurns(ph1_) + g2_ * sinTurns(ph2_)) * tEnv_;
    smooth_ += 0.6f * (rng_.bipolar() - smooth_);
    hpLp_ += hpA_ * (smooth_ - hpLp_);
    nRamp_ = nRamp_ < 1.0f ? nRamp_ + nRampInc_ : 1.0f;
    const float noise = (smooth_ - hpLp_) * nEnv_ * nRamp_ * nGain_;
    detail::dec(tEnv_, tCoef_);
    detail::dec(nEnv_, nCoef_);
    return out_.finish((tone + noise) * gain_);
  }
  bool done() const { return tEnv_ < detail::kSilent && nEnv_ < detail::kSilent && out_.settled(); }

 private:
  detail::OutStage out_;
  Rng rng_;
  float invSr_ = 1.0f / 48000.0f, f1_ = 180.0f, f2_ = 330.0f, g1_ = 0.0f, g2_ = 0.0f;
  float pitchExtra_ = 0.0f, pe_ = 0.0f, pCoef_ = 0.0f, ph1_ = 0.0f, ph2_ = 0.0f;
  float tEnv_ = 0.0f, tCoef_ = 0.0f, nEnv_ = 0.0f, nCoef_ = 0.0f, nRamp_ = 1.0f, nRampInc_ = 0.0f;
  float hpA_ = 0.0f, hpLp_ = 0.0f, smooth_ = 0.0f, nGain_ = 0.0f, gain_ = 0.0f;
};

// kTomAnalog: sine (100 Hz) with a pitch drop, a little noise at the attack and a brightness shaper.
struct TomAnalog {
  void start(const HitParams& h) {
    using namespace detail;
    out_.retrigger(h.sr);
    rng_.s = h.seed * 2654435761u + 0x1B873593u;
    if (rng_.s == 0) rng_.s = 1;
    invSr_ = 1.0f / h.sr;
    f0_ = 100.0f * semis(h.tune);
    pitchExtra_ = clampf(h.p[0], 0.0f, 1.0f);
    pe_ = 1.0f;
    pCoef_ = tauCoef(h.sr, 0.04f);
    phase_ = 0.0f;
    env_ = 1.0f;
    coef_ = decayCoef(h.sr, h.decay);
    nEnv_ = 1.0f;
    nCoef_ = tauCoef(h.sr, 0.012f);
    nRamp_ = 0.0f;
    nRampInc_ = 1.0f / (0.0003f * h.sr);
    nLp_ = 0.0f;
    nGain_ = clampf(h.p[1], 0.0f, 1.0f) * 0.3f * brightness(h.velocity, h.accent);
    h2_ = clampf(h.p[2], 0.0f, 1.0f) * 0.3f;
    norm_ = 1.0f / (1.0f + h2_ * 0.8f);
    gain_ = 0.8f * velocityGain(h.velocity, h.accent);
  }
  float tick() {
    using namespace detail;
    const float f = f0_ * (1.0f + pitchExtra_ * pe_);
    detail::dec(pe_, pCoef_);
    phase_ += f * invSr_;
    if (phase_ >= 1.0f) phase_ -= 1.0f;
    const float s = (sinTurns(phase_) + h2_ * sinTurns(2.0f * phase_)) * norm_;
    nLp_ += 0.35f * (rng_.bipolar() - nLp_);
    nRamp_ = nRamp_ < 1.0f ? nRamp_ + nRampInc_ : 1.0f;
    const float y = (s * env_ + nLp_ * nEnv_ * nRamp_ * nGain_) * gain_;
    env_ *= coef_;
    detail::dec(nEnv_, nCoef_);
    return out_.finish(y);
  }
  bool done() const { return env_ < detail::kSilent && nEnv_ < detail::kSilent && out_.settled(); }

 private:
  detail::OutStage out_;
  Rng rng_;
  float invSr_ = 1.0f / 48000.0f, f0_ = 100.0f, pitchExtra_ = 0.0f, pe_ = 0.0f, pCoef_ = 0.0f, phase_ = 0.0f;
  float env_ = 0.0f, coef_ = 0.0f, nEnv_ = 0.0f, nCoef_ = 0.0f, nRamp_ = 1.0f, nRampInc_ = 0.0f, nLp_ = 0.0f;
  float nGain_ = 0.0f, h2_ = 0.0f, norm_ = 1.0f, gain_ = 0.0f;
};

// kClap: band-passed noise in 2..5 quick bursts, the last one followed by a tail with the main decay.
struct Clap {
  void start(const HitParams& h) {
    using namespace detail;
    out_.retrigger(h.sr);
    rng_.s = h.seed * 2654435761u + 0x2545F491u;
    if (rng_.s == 0) rng_.s = 1;
    const float p1 = clampf(h.p[0], 0.0f, 1.0f), p2 = clampf(h.p[1], 0.0f, 1.0f), p3 = clampf(h.p[2], 0.0f, 1.0f);
    const float p4 = clampf(h.p[3], 0.0f, 1.0f), p5 = clampf(h.p[4], 0.0f, 1.0f);
    bursts_ = 2 + (int)(p2 * 3.0f + 0.5f);
    spacing_ = (int)((0.006f + p1 * 0.009f) * h.sr);
    burst_ = 0;
    cnt_ = 0;
    const float fc = 700.0f * std::pow(2500.0f / 700.0f, p4) * semis(h.tune * 0.5f) *
                     (0.9f + 0.2f * brightness(h.velocity, h.accent));
    const float q = 0.8f + p5 * 5.0f;
    bp_.bandpass(h.sr, fc, q);
    bp_.clear();
    // Gain that brings the band-passed white noise (variance 1/3) to roughly 0.22 rms.
    const float bw = fc / q;
    const float enbw = 1.5708f * bw;
    comp_ = clampf(0.13f / std::sqrt((1.0f / 3.0f) * enbw / (0.5f * h.sr)), 0.5f, 14.0f);
    fast_ = tail_ = g_ = 0.0f;
    fCoef_ = tauCoef(h.sr, 0.0035f);
    tCoef_ = decayCoef(h.sr, h.decay);
    tailLvl_ = 0.15f + 0.55f * p3;
    gain_ = velocityGain(h.velocity, h.accent);
  }
  float tick() {
    using namespace detail;
    if (burst_ < bursts_) {
      if (cnt_ == 0) {
        fast_ = 1.0f;
        if (burst_ == bursts_ - 1) tail_ = tailLvl_;
        ++burst_;
        cnt_ = spacing_;
      } else {
        --cnt_;
      }
    }
    g_ += 0.3f * (fast_ + tail_ - g_);
    if (g_ < 1e-15f) g_ = 0.0f;
    detail::dec(fast_, fCoef_);
    detail::dec(tail_, tCoef_);
    const float y = bp_.process(rng_.bipolar()) * comp_ * g_ * gain_;
    return out_.finish(y);
  }
  bool done() const {
    return burst_ >= bursts_ && fast_ < detail::kSilent && tail_ < detail::kSilent && g_ < detail::kSilent &&
           out_.settled();
  }

 private:
  detail::OutStage out_;
  Rng rng_;
  detail::Biquad bp_;
  int bursts_ = 0, burst_ = 0, spacing_ = 0, cnt_ = 0;
  float comp_ = 1.0f, fast_ = 0.0f, tail_ = 0.0f, g_ = 0.0f, fCoef_ = 0.0f, tCoef_ = 0.0f, tailLvl_ = 0.0f;
  float gain_ = 0.0f;
};

// kMetal: six band-limited squares at the 808 frequencies (optionally mixed with noise) through two
// band-passes and a high-pass. A short decay is a closed hat, a long one an open hat or cymbal.
struct Metal {
  void start(const HitParams& h) {
    using namespace detail;
    out_.retrigger(h.sr);
    rng_.s = h.seed * 2654435761u + 0x68E31DA4u;
    if (rng_.s == 0) rng_.s = 1;
    static const float kFreq[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
    const float k = semis(h.tune);
    for (int i = 0; i < 6; ++i) {
      dt_[i] = clampf(kFreq[i] * k / h.sr, 1e-5f, 0.45f);
      ph_[i] = rng_.unipolar();
    }
    const float p1 = clampf(h.p[0], 0.0f, 1.0f), p2 = clampf(h.p[1], 0.0f, 1.0f), p3 = clampf(h.p[2], 0.0f, 1.0f);
    const float p4 = clampf(h.p[3], 0.0f, 1.0f), p5 = clampf(h.p[4], 0.0f, 1.0f);
    const float shift = std::exp2((p1 - 0.5f) * 1.0f) * semis(h.tune * 0.5f) *
                        (0.92f + 0.16f * brightness(h.velocity, h.accent));
    const float q = 1.2f + p2 * 5.0f;
    bpA_.bandpass(h.sr, 3400.0f * shift, q);
    bpB_.bandpass(h.sr, 7100.0f * shift, q);
    hp_.highpass(h.sr, 1500.0f * std::pow(8.0f, p4), 0.707f);
    bpA_.clear(); bpB_.clear(); hp_.clear();
    noiseMix_ = p3;
    env_ = 1.0f;
    coef_ = decayCoef(h.sr, h.decay);
    atk_ = 0.0f;
    atkInc_ = 1.0f / ((0.0002f + p5 * 0.003f) * h.sr);
    gain_ = 0.9f * velocityGain(h.velocity, h.accent);
  }
  float tick() {
    using namespace detail;
    float sum = 0.0f;
    for (int i = 0; i < 6; ++i) {
      ph_[i] += dt_[i];
      if (ph_[i] >= 1.0f) ph_[i] -= 1.0f;
      sum += polySquare(ph_[i], dt_[i]);
    }
    const float osc = sum * (1.0f / 6.0f);
    const float x = osc * (1.0f - noiseMix_) + rng_.bipolar() * 0.6f * noiseMix_;
    float y = bpA_.process(x) + bpB_.process(x);
    y = hp_.process(y);
    atk_ = atk_ < 1.0f ? atk_ + atkInc_ : 1.0f;
    y *= env_ * atk_ * gain_;
    env_ *= coef_;
    return out_.finish(y);
  }
  bool done() const { return env_ < detail::kSilent && out_.settled(); }

 private:
  detail::OutStage out_;
  Rng rng_;
  detail::Biquad bpA_, bpB_, hp_;
  float dt_[6] = {0, 0, 0, 0, 0, 0}, ph_[6] = {0, 0, 0, 0, 0, 0};
  float noiseMix_ = 0.0f, env_ = 0.0f, coef_ = 0.0f, atk_ = 1.0f, atkInc_ = 0.0f, gain_ = 0.0f;
};

// kCowbell: two squares (540 and 800 Hz) through a band-pass, with a two-stage envelope (a sharp
// strike and a body that rings for the main decay).
struct Cowbell {
  void start(const HitParams& h) {
    using namespace detail;
    out_.retrigger(h.sr);
    const float k = semis(h.tune);
    dtA_ = clampf(540.0f * k / h.sr, 1e-5f, 0.45f);
    dtB_ = clampf(800.0f * k / h.sr, 1e-5f, 0.45f);
    phA_ = phB_ = 0.0f;
    const float p1 = clampf(h.p[0], 0.0f, 1.0f), p2 = clampf(h.p[1], 0.0f, 1.0f), p3 = clampf(h.p[2], 0.0f, 1.0f);
    bp_.bandpass(h.sr, 400.0f * std::exp2(p1 * 3.0f) * k * (0.92f + 0.16f * brightness(h.velocity, h.accent)) * (h.artic == 1 ? 0.85f : 1.0f), 2.5f);
    bp_.clear();
    fast_ = 1.0f;
    body_ = 1.0f;
    const bool muted = h.artic == 1;  // muted: a hand on the bell, short and a little duller
    fCoef_ = tauCoef(h.sr, muted ? 0.006f : 0.012f);
    bCoef_ = decayCoef(h.sr, muted ? h.decay * 0.25f : h.decay);
    fLvl_ = 0.3f + 0.7f * p2;
    bLvl_ = 0.2f + 0.8f * p3;
    atk_ = 0.0f;
    atkInc_ = 1.0f / (0.0003f * h.sr);
    gain_ = 0.75f * velocityGain(h.velocity, h.accent);
  }
  float tick() {
    using namespace detail;
    phA_ += dtA_;
    if (phA_ >= 1.0f) phA_ -= 1.0f;
    phB_ += dtB_;
    if (phB_ >= 1.0f) phB_ -= 1.0f;
    const float x = 0.5f * (polySquare(phA_, dtA_) + polySquare(phB_, dtB_));
    atk_ = atk_ < 1.0f ? atk_ + atkInc_ : 1.0f;
    const float y = bp_.process(x) * (fLvl_ * fast_ + bLvl_ * body_) * atk_ * gain_;
    detail::dec(fast_, fCoef_);
    detail::dec(body_, bCoef_);
    return out_.finish(y);
  }
  bool done() const { return body_ < detail::kSilent && fast_ < detail::kSilent && out_.settled(); }

 private:
  detail::OutStage out_;
  detail::Biquad bp_;
  float dtA_ = 0.0f, dtB_ = 0.0f, phA_ = 0.0f, phB_ = 0.0f;
  float fast_ = 0.0f, body_ = 0.0f, fCoef_ = 0.0f, bCoef_ = 0.0f, fLvl_ = 0.0f, bLvl_ = 0.0f;
  float atk_ = 1.0f, atkInc_ = 0.0f, gain_ = 0.0f;
};

// kRim: two high-Q resonators (about 1.7 kHz and 500 Hz) kicked by a pulse, plus a tiny noise click.
// p3 moves from the 808 rimshot (both resonators, short) to claves (one pure, ringing resonator).
struct Rim {
  void start(const HitParams& h) {
    using namespace detail;
    out_.retrigger(h.sr);
    rng_.s = h.seed * 2654435761u + 0x3C6EF372u;
    if (rng_.s == 0) rng_.s = 1;
    const float p1 = clampf(h.p[0], 0.0f, 1.0f), p2 = clampf(h.p[1], 0.0f, 1.0f), p3 = clampf(h.p[2], 0.0f, 1.0f);
    const float k = semis(h.tune) * std::exp2((p1 - 0.5f) * 0.8f) * (0.95f + 0.1f * brightness(h.velocity, h.accent));
    const float mute = h.artic == 1 ? 0.3f : 1.0f;  // muted: the ring is damped
    setRes(a_, h.sr, 1700.0f * k * (1.0f + 0.4f * p3), (0.02f + 0.12f * p3) * mute);
    setRes(b_, h.sr, 500.0f * k, 0.04f * mute);
    wB_ = 0.8f * (1.0f - p3);
    exc_ = 1.0f;
    ringA_ = ringB_ = 1.0f;
    cEnv_ = 1.0f;
    cCoef_ = tauCoef(h.sr, 0.0005f);
    cGain_ = p2 * 0.5f;
    cLp_ = 0.0f;
    env_ = 1.0f;
    coef_ = decayCoef(h.sr, h.decay * mute);
    gain_ = 0.42f * velocityGain(h.velocity, h.accent);
  }
  float tick() {
    using namespace detail;
    const float ya = step(a_, exc_);
    const float yb = step(b_, exc_);
    exc_ = 0.0f;
    detail::dec(ringA_, a_.r);
    detail::dec(ringB_, b_.r);
    if (ringA_ < 1e-7f) a_.y1 = a_.y2 = 0.0f;  // keep the resonators out of the denormal range
    if (ringB_ < 1e-7f) b_.y1 = b_.y2 = 0.0f;
    cLp_ += 0.4f * (rng_.bipolar() - cLp_);
    const float click = cLp_ * cEnv_ * cGain_;
    detail::dec(cEnv_, cCoef_);
    const float y = ((ya + wB_ * yb) + click) * env_ * gain_;
    env_ *= coef_;
    return out_.finish(y);
  }
  bool done() const {
    const bool quiet = ringA_ < 1e-5f && ringB_ < 1e-5f && cEnv_ < 1e-5f;
    return (env_ < detail::kSilent || quiet) && out_.settled();
  }

 private:
  struct Res {
    float c = 0.0f, r = 0.0f, g = 0.0f, y1 = 0.0f, y2 = 0.0f;
  };
  static void setRes(Res& s, float sr, float hz, float ring60) {
    hz = clampf(hz, 20.0f, 0.45f * sr);
    const float w = detail::kTwoPi * hz / sr;
    s.r = std::exp(-6.907755f / (ring60 * sr));
    s.c = 2.0f * s.r * std::cos(w);
    s.g = std::sin(w);
    s.y1 = s.y2 = 0.0f;
  }
  static float step(Res& s, float x) {
    const float y = s.c * s.y1 - s.r * s.r * s.y2 + s.g * x;
    s.y2 = s.y1;
    s.y1 = y;
    return y;
  }
  detail::OutStage out_;
  Rng rng_;
  Res a_, b_;
  float wB_ = 0.0f, exc_ = 0.0f, ringA_ = 0.0f, ringB_ = 0.0f, cEnv_ = 0.0f, cCoef_ = 0.0f, cGain_ = 0.0f, cLp_ = 0.0f;
  float env_ = 0.0f, coef_ = 0.0f, gain_ = 0.0f;
};

}  // namespace volt::drums
