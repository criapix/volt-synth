#pragma once
#include <cmath>
#include "drums/models.h"
#include "drums/models_analog.h"
#include "util.h"

// FM percussion (kFm) plus the small helpers shared with models_modal.h (namespace fmx).
namespace volt::drums {

namespace fmx {

constexpr float kTwoPi = 6.28318530718f;
constexpr float kInvTwoPi = 1.0f / 6.28318530718f;

// Per-sample multiplier that takes an exponential envelope down 60 dB in t60 seconds.
inline float t60Coef(float t60, float sr) {
  return std::exp(-6.9077553f / (std::fmax(t60, 1e-3f) * sr));
}

// Level at velocity v: roughly v^1.5, accents a little louder.
inline float hitLevel(const HitParams& h) {
  const float v = clampf(h.velocity, 0.0f, 1.0f);
  const float l = v * std::sqrt(v);
  return h.accent ? l * 1.4f : l;
}

// Hit brightness 0..1 from velocity (harder hits excite more of the spectrum).
inline float hitBright(const HitParams& h) {
  return clampf(h.velocity * 0.8f + (h.accent ? 0.2f : 0.0f), 0.0f, 1.0f);
}

inline uint32_t seedState(uint32_t seed) {
  const uint32_t s = seed * 2654435761u + 0x9E3779B9u;
  return s ? s : 1u;
}

// Click-free retrigger plus a very short attack ramp. arm() is given the last output sample of the
// previous hit: the new hit starts from that value and glides to its own waveform in ~1 ms.
struct Smooth {
  float off = 0.0f, offStep = 0.0f, atkInv = 1.0f;
  int offLeft = 0, atkN = 0;
  void arm(float last, float sr) {
    offLeft = (int)(0.001f * sr) + 1;
    off = last;
    offStep = last / (float)offLeft;
    atkN = 0;
    atkInv = 1.0f / (0.0004f * sr);
  }
  bool settled() const { return offLeft == 0; }
  float process(float x) {
    float g = (float)atkN * atkInv;
    if (g >= 1.0f) g = 1.0f; else ++atkN;
    x *= g;
    if (offLeft > 0) { x += off; off -= offStep; --offLeft; }
    return x;
  }
};

}  // namespace fmx

// kFm: two carrier/modulator sine pairs. Pair A is tuned by p1 (ratio) with an index envelope and a
// self-feedback modulator; pair B is inharmonic (p7) and mixed in by p8. Noise p5, pitch drop p6.
struct FmPerc {
  void start(const HitParams& h) {
    using namespace fmx;
    sr_ = h.sr;
    smooth_.arm(last_, sr_);
    rng_.s = seedState(h.seed);
    const float lvl = hitLevel(h);
    const float bright = 0.4f + 0.6f * hitBright(h);
    // Articulation 1 (high / closed): a fourth up and a shorter ring (agogo high bell, closed triangle).
    const bool hi = h.artic == 1;
    const float decay = hi ? h.decay * 0.55f : h.decay;
    f0_ = 200.0f * std::exp2(h.tune / 12.0f) * (hi ? 1.3348f : 1.0f);
    ratioA_ = 0.5f + 7.5f * clampf(h.p[0], 0.0f, 1.0f);
    idxA_ = clampf(h.p[1], 0.0f, 1.0f) * 8.0f * bright * (h.accent ? 1.15f : 1.0f);
    const float idxDecay = decay * std::fmax(0.03f, clampf(h.p[2], 0.0f, 1.0f));
    fb_ = clampf(h.p[3], 0.0f, 1.0f) * 1.3f;
    noiseAmt_ = clampf(h.p[4], 0.0f, 1.0f) * 0.3f;
    const float drop = clampf(h.p[5], 0.0f, 1.0f) * 2.0f;
    ratioB_ = 1.41f + 2.29f * clampf(h.p[6], 0.0f, 1.0f);
    mixB_ = clampf(h.p[7], 0.0f, 1.0f) * 0.5f;
    gain_ = 0.85f * lvl;

    ampEnv_ = 1.0f; ampR_ = t60Coef(decay, sr_);
    idxEnv_ = 1.0f; idxR_ = t60Coef(idxDecay, sr_);
    idxRB_ = t60Coef(idxDecay * 0.7f, sr_);
    idxEnvB_ = 1.0f;
    noiseEnv_ = 1.0f; noiseR_ = t60Coef(std::fmax(0.02f, 0.4f * decay), sr_);
    dropK_ = drop; dropR_ = std::exp(-1.0f / (0.03f * sr_));
    phCA_ = phMA_ = phCB_ = phMB_ = 0.0f;
    mPrevA_ = mPrevB_ = 0.0f;
    run_ = true;
  }

  float tick() {
    using namespace fmx;
    if (!run_) return 0.0f;
    const float fm = 1.0f + dropK_;
    dropK_ *= dropR_;
    const float inc = f0_ * fm / sr_;
    // Pair A
    const float mA = detail::sinTurns(phMA_ + fb_ * mPrevA_ * kInvTwoPi);
    mPrevA_ = mA;
    const float a = detail::sinTurns(phCA_ + idxA_ * idxEnv_ * mA * kInvTwoPi);
    // Pair B (inharmonic)
    const float mB = detail::sinTurns(phMB_ + fb_ * mPrevB_ * kInvTwoPi);
    mPrevB_ = mB;
    const float b = detail::sinTurns(phCB_ + 0.7f * idxA_ * idxEnvB_ * mB * kInvTwoPi);
    phCA_ = wrap(phCA_ + inc);
    phMA_ = wrap(phMA_ + inc * ratioA_);
    phCB_ = wrap(phCB_ + inc * ratioB_);
    phMB_ = wrap(phMB_ + inc * ratioB_ * (0.5f + 0.35f * ratioA_));
    const float tones = a * (1.0f - mixB_) + b * mixB_;
    const float y0 = ((1.0f - noiseAmt_) * tones + noiseAmt_ * noiseEnv_ * rng_.bipolar()) * ampEnv_ * gain_;
    ampEnv_ *= ampR_; idxEnv_ *= idxR_; idxEnvB_ *= idxRB_; noiseEnv_ *= noiseR_;
    float y = smooth_.process(y0);
    y = clampf(y, -1.0f, 1.0f);
    last_ = y;
    if (ampEnv_ < 1e-4f && smooth_.settled()) run_ = false;
    return y;
  }

  bool done() const { return !run_; }

 private:
  static float wrap(float p) { return p >= 1.0f ? p - 1.0f : p; }
  float sr_ = 48000.0f, f0_ = 200.0f, ratioA_ = 1.0f, ratioB_ = 2.0f, idxA_ = 0.0f, fb_ = 0.0f;
  float noiseAmt_ = 0.0f, mixB_ = 0.0f, gain_ = 0.0f, dropK_ = 0.0f, dropR_ = 0.0f;
  float ampEnv_ = 0.0f, ampR_ = 1.0f, idxEnv_ = 0.0f, idxR_ = 1.0f, idxEnvB_ = 0.0f, idxRB_ = 1.0f;
  float noiseEnv_ = 0.0f, noiseR_ = 1.0f;
  float phCA_ = 0.0f, phMA_ = 0.0f, phCB_ = 0.0f, phMB_ = 0.0f, mPrevA_ = 0.0f, mPrevB_ = 0.0f;
  float last_ = 0.0f;
  bool run_ = false;
  fmx::Smooth smooth_;
  Rng rng_;
};

}  // namespace volt::drums
