#pragma once
#include <cmath>
#include "drums/models.h"
#include "drums/models_analog.h"
#include "drums/models_fm.h"
#include "util.h"

// The percussion models of the arranger (arranger design 6.1): pandeiro, chocalho, cuica.
// Same contract as the other models: start(h) at a hit, tick() one sample, done() when silent.
// Allocation-free, every state member by value, noise from a member Rng seeded in start().
// p1..p8 and the base pitch of each are documented in models.h.
namespace volt::drums {

// kPandeiro: a short skin (four damped modes, like ModalDrum) plus the jingles (platinelas): four
// high, ringing metal resonators kicked by a small cluster of random impacts.
// Articulation: 0 thumb (round skin), 1 slap (bright skin + big jingle burst), 2 jingles only
// (a shake), 3 muted (dry skin, jingles stopped).
struct Pandeiro {
  static constexpr int kSkin = 4;
  static constexpr int kJingle = 4;
  static constexpr int kPulses = 8;

  void start(const HitParams& h) {
    using namespace fmx;
    sr_ = h.sr;
    smooth_.arm(last_, sr_);
    rng_.s = seedState(h.seed);
    const float lvl = hitLevel(h);
    const float bright = hitBright(h);
    const float tension = clampf(h.p[0], 0.0f, 1.0f);
    const float jing = clampf(h.p[1], 0.0f, 1.0f);
    const float damp = clampf(h.p[2], 0.0f, 1.0f);
    const float palm = clampf(h.p[3], 0.0f, 1.0f);
    const float jbright = clampf(h.p[4], 0.0f, 1.0f);
    const float jdur = clampf(h.p[5], 0.0f, 1.0f);
    const float skinLvl = clampf(h.p[6], 0.0f, 1.0f);
    const float burst = clampf(h.p[7], 0.0f, 1.0f);
    const int art = h.artic < 0 ? 0 : (h.artic > 3 ? 3 : h.artic);

    float f0 = 200.0f * std::exp2(h.tune / 12.0f) * (0.75f + 0.5f * tension);
    float skinG = 1.0f, jingG = 0.35f, skinT = h.decay * 0.8f, jingT = h.decay * (0.25f + 0.75f * jdur);
    float click = 0.2f + 0.5f * (1.0f - palm);
    float burstW = 0.006f + 0.03f * burst;
    int pulses = 3 + (int)(4.0f * burst + 0.5f);
    float hi = 1.0f - 0.8f * palm;  // finger: more upper modes
    switch (art) {
      case 1:  // slap
        f0 *= 1.15f; skinG = 0.75f; jingG = 1.0f; skinT = h.decay * 0.35f; jingT *= 0.8f;
        click *= 1.6f; hi = 1.0f; burstW *= 1.3f;
        break;
      case 2:  // jingles only
        skinG = 0.08f; jingG = 1.3f; skinT = h.decay * 0.3f; burstW = burstW * 2.0f + 0.01f;
        pulses = kPulses; click = 0.05f;
        break;
      case 3:  // muted
        skinG = 0.9f; jingG = 0.12f; skinT = h.decay * 0.2f; jingT *= 0.2f; click *= 0.7f;
        break;
      default: break;
    }
    skinT /= 1.0f + 2.0f * damp;
    jingT /= 1.0f + 1.5f * damp;
    skinT = skinT < 0.01f ? 0.01f : skinT;
    jingT = jingT < 0.01f ? 0.01f : jingT;
    skinG *= skinLvl * 0.7f + 0.3f;

    static const float kRatio[kSkin] = {1.0f, 1.593f, 2.136f, 2.653f};
    static const float kJing[kJingle] = {5200.0f, 6800.0f, 8600.0f, 10900.0f};
    static const float kJingT[kJingle] = {1.0f, 0.8f, 0.65f, 0.5f};
    float amp[kSkin];
    float norm = 0.0f;
    for (int k = 0; k < kSkin; ++k) {
      amp[k] = (k == 0 ? 1.0f : 0.8f * hi * (1.0f + 0.4f * bright) / (float)k);
      norm += amp[k] * amp[k];
    }
    norm = 0.7f * lvl * skinG / std::sqrt(norm);
    float tMax = skinT;
    for (int k = 0; k < kSkin; ++k) {
      const float w = kTwoPi * f0 * kRatio[k] / sr_;
      const float t60 = skinT / (1.0f + 0.6f * (kRatio[k] - 1.0f));
      const float r = t60Coef(t60, sr_);
      sRe_[k] = f0 * kRatio[k] > 0.45f * sr_ ? 0.0f : amp[k] * norm;
      sIm_[k] = 0.0f;
      sC_[k] = r * std::cos(w);
      sS_[k] = r * std::sin(w);
    }
    const float jf = (0.8f + 0.5f * jbright) * std::exp2(h.tune / 24.0f);
    for (int j = 0; j < kJingle; ++j) {
      float f = kJing[j] * jf;
      if (f > 0.45f * sr_) f = 0.45f * sr_;
      const float w = kTwoPi * f / sr_;
      const float t60 = jingT * kJingT[j];
      const float r = t60Coef(t60, sr_);
      jRe_[j] = jIm_[j] = 0.0f;
      jC_[j] = r * std::cos(w);
      jS_[j] = r * std::sin(w);
      if (t60 > tMax) tMax = t60;
    }
    jGain_ = jing * jingG * 0.18f * lvl * (1.0f + 0.4f * bright);
    // Impact times (samples) spread over burstW.
    int t = 0;
    const int gap = (int)(burstW * sr_ / (float)pulses) + 1;
    for (int i = 0; i < kPulses; ++i) {
      t += (int)(rng_.unipolar() * 2.0f * (float)gap);
      pAt_[i] = i < pulses ? t : 0x7FFFFFFF;
      pAmp_[i] = 0.5f + 0.5f * rng_.unipolar();
    }
    nextPulse_ = 0;
    // Short noise at the strike: the "tssh" of the jingles and the skin's snap.
    hsEnv_ = 1.0f;
    hsR_ = std::exp(-1.0f / (0.006f * sr_));
    hsLp_ = 0.0f;
    hsGain_ = jing * jingG * 0.18f * lvl;
    clickAmt_ = click * 0.5f * lvl * skinG;
    clickEnv_ = 1.0f;
    clickR_ = std::exp(-1.0f / (0.0008f * sr_));
    clickLp_ = 0.0f;
    age_ = 0;
    endN_ = (int)((tMax * 1.4f + burstW + 0.01f) * sr_);
    minN_ = (int)((burstW + 0.03f) * sr_);
    fol_ = 0.0f;
    run_ = true;
  }

  float tick() {
    using namespace fmx;
    if (!run_) return 0.0f;
    // Jingle impacts.
    while (nextPulse_ < kPulses && age_ >= pAt_[nextPulse_]) {
      const float a = pAmp_[nextPulse_] * jGain_;
      for (int j = 0; j < kJingle; ++j) jRe_[j] += a * (0.4f + 0.6f * rng_.unipolar());
      ++nextPulse_;
    }
    float sum = 0.0f;
    for (int k = 0; k < kSkin; ++k) {
      const float re = sC_[k] * sRe_[k] - sS_[k] * sIm_[k];
      const float im = sS_[k] * sRe_[k] + sC_[k] * sIm_[k];
      sRe_[k] = re; sIm_[k] = im;
      sum += im;
    }
    for (int j = 0; j < kJingle; ++j) {
      const float re = jC_[j] * jRe_[j] - jS_[j] * jIm_[j];
      const float im = jS_[j] * jRe_[j] + jC_[j] * jIm_[j];
      jRe_[j] = re; jIm_[j] = im;
      sum += im;
    }
    // High-passed noise burst and the skin click.
    const float n = rng_.bipolar();
    hsLp_ += 0.25f * (n - hsLp_);
    sum += (n - hsLp_) * hsEnv_ * hsGain_;
    hsEnv_ *= hsR_;
    clickLp_ += 0.35f * (rng_.bipolar() - clickLp_);
    sum += clickLp_ * clickEnv_ * clickAmt_;
    clickEnv_ *= clickR_;
    const float y = clampf(smooth_.process(sum), -1.0f, 1.0f);
    last_ = y;
    ++age_;
    const float ay = std::fabs(y);
    fol_ = ay > fol_ ? ay : fol_ * 0.9992f;
    if (age_ >= endN_ || (age_ > minN_ && fol_ < 5e-5f && smooth_.settled())) run_ = false;
    return y;
  }

  bool done() const { return !run_; }

 private:
  float sr_ = 48000.0f;
  float sRe_[kSkin] = {}, sIm_[kSkin] = {}, sC_[kSkin] = {}, sS_[kSkin] = {};
  float jRe_[kJingle] = {}, jIm_[kJingle] = {}, jC_[kJingle] = {}, jS_[kJingle] = {};
  int pAt_[kPulses] = {};
  float pAmp_[kPulses] = {};
  int nextPulse_ = kPulses;
  float jGain_ = 0.0f, hsEnv_ = 0.0f, hsR_ = 0.0f, hsLp_ = 0.0f, hsGain_ = 0.0f;
  float clickAmt_ = 0.0f, clickEnv_ = 0.0f, clickR_ = 0.0f, clickLp_ = 0.0f;
  float last_ = 0.0f, fol_ = 0.0f;
  int age_ = 0, endN_ = 0, minN_ = 0;
  bool run_ = false;
  fmx::Smooth smooth_;
  Rng rng_;
};

// kChocalho: granular shaker. White noise through one band-pass, multiplied by a "grain" envelope
// that is fed by random impacts (a Poisson stream) and/or a regular ridge stream (the guiro).
// The stroke envelope swells (arrasto), holds (long scrape only) and dies; its square root drives
// the grain rate and size so the sound thins out as it fades, like beads settling.
// Articulation: 0 forward, 1 back (shorter, brighter, quicker), 2 long scrape (a guiro stroke).
struct Chocalho {
  void start(const HitParams& h) {
    using namespace fmx;
    sr_ = h.sr;
    smooth_.arm(last_, sr_);
    rng_.s = seedState(h.seed);
    const float lvl = hitLevel(h);
    const float bright = hitBright(h);
    const float dens = clampf(h.p[0], 0.0f, 1.0f);
    const float grain = clampf(h.p[1], 0.0f, 1.0f);
    const float color = clampf(h.p[2], 0.0f, 1.0f);
    const float drag = clampf(h.p[3], 0.0f, 1.0f);
    const float scrape = clampf(h.p[4], 0.0f, 1.0f);
    const float reson = clampf(h.p[5], 0.0f, 1.0f);
    const float rate = clampf(h.p[6], 0.0f, 1.0f);
    const int art = h.artic < 0 ? 0 : (h.artic > 2 ? 2 : h.artic);

    const float tk = std::exp2(h.tune / 12.0f);
    float lambda = 150.0f * std::pow(20.0f, dens);          // grains per second at full stroke
    float tau = 0.001f + 0.011f * grain;                    // grain size
    float fc = 2500.0f * std::pow(4.0f, color) * tk;        // band-pass centre
    float ta = 0.004f + 0.1f * drag;                        // swell time
    float hold = 0.0f;
    float dec = h.decay;
    float level = 1.0f;
    ridge_ = scrape;
    ridgeHz_ = 50.0f + 90.0f * rate;
    sweep_ = 0.0f;
    switch (art) {
      case 1:  // back stroke
        ta *= 0.4f; dec *= 0.6f; fc *= 1.15f; level = 0.85f; tau *= 0.8f;
        break;
      case 2:  // long scrape
        ridge_ = 0.5f + 0.5f * scrape;
        ta = 0.12f * dec; hold = 0.4f * dec; sweep_ = 0.5f; level = 0.9f;
        break;
      default: break;
    }
    fc *= 1.0f + 0.15f * (bright - 0.5f);
    if (ta > 0.5f * dec && art != 2) ta = 0.5f * dec;
    if (ta < 0.002f) ta = 0.002f;
    const float tail = dec - ta - hold;
    // Stroke envelope in the square-root domain: s^2 is the amplitude envelope.
    s_ = 0.0f;
    sUp_ = 1.0f / (ta * sr_);
    holdN_ = (int)(hold * sr_);
    sDec_ = t60Coef(2.0f * (tail > 0.3f * dec ? tail : 0.3f * dec), sr_);
    n_ = 0;
    attackN_ = (int)(ta * sr_);
    totalSweepN_ = attackN_ + holdN_ + 1;

    // Loudness normalization: the effective grain load, random grains plus the (stronger) ridge pulses.
    const float lt = lambda * (1.0f - ridge_) * tau + ridge_ * ridgeHz_ * 0.006f;
    const float m = 0.7f * lt;
    gain_ = 1.1f * lvl * level / std::sqrt(m * m + 0.26f * lt);
    const float q = 0.7f + 3.3f * reson;
    bp_.bandpass(sr_, fc, art == 2 ? 0.7f + 1.5f * reson : q);
    bp_.clear();
    invSr_ = 1.0f / sr_;
    lambdaDt_ = lambda * (1.0f - ridge_) * invSr_;
    d1_ = std::exp(-1.0f / (tau * sr_));
    d2_ = std::exp(-1.0f / (2.5f * tau * sr_));
    dR_ = std::exp(-1.0f / (0.0015f * sr_));
    e1_ = e2_ = eR_ = 0.0f;
    ridgePh_ = 0.0f;
    // A regular ridge pulse is stronger than a random grain (it is a resonant tick).
    ridgeAmp_ = 2.2f * ridge_;
    run_ = true;
  }

  float tick() {
    using namespace fmx;
    if (!run_) return 0.0f;
    // Stroke envelope.
    if (n_ < attackN_) { s_ += sUp_; if (s_ > 1.0f) s_ = 1.0f; }
    else if (n_ < attackN_ + holdN_) s_ = 1.0f;
    else s_ *= sDec_;
    ++n_;
    // Grains.
    if (s_ > 1e-3f) {
      if (lambdaDt_ > 0.0f && rng_.unipolar() < lambdaDt_ * s_) {
        const float a = (0.4f + 0.6f * rng_.unipolar()) * s_;
        if (rng_.next() & 1u) e1_ += a; else e2_ += a;
      }
      if (ridge_ > 0.0f) {
        float prog = (float)n_ / (float)totalSweepN_;
        if (prog > 1.0f) prog = 1.0f;
        ridgePh_ += ridgeHz_ * (1.0f + sweep_ * (prog - 0.5f)) * invSr_;
        if (ridgePh_ >= 1.0f) {
          ridgePh_ -= 1.0f;
          eR_ += ridgeAmp_ * (0.7f + 0.3f * rng_.unipolar()) * s_ * s_;
        }
      }
    }
    const float env = e1_ + e2_ + eR_;
    e1_ *= d1_; e2_ *= d2_; eR_ *= dR_;
    const float y0 = bp_.process(rng_.bipolar()) * env * gain_;
    const float y = clampf(smooth_.process(y0), -1.0f, 1.0f);
    last_ = y;
    if (n_ > attackN_ + holdN_ && s_ * s_ * gain_ < 5e-5f && env * gain_ < 5e-5f && smooth_.settled()) run_ = false;
    return y;
  }

  bool done() const { return !run_; }

 private:
  float sr_ = 48000.0f, invSr_ = 1.0f / 48000.0f;
  float s_ = 0.0f, sUp_ = 0.0f, sDec_ = 1.0f;
  int n_ = 0, attackN_ = 0, holdN_ = 0, totalSweepN_ = 1;
  float gain_ = 0.0f, lambdaDt_ = 0.0f, d1_ = 0.0f, d2_ = 0.0f, dR_ = 0.0f, e1_ = 0.0f, e2_ = 0.0f, eR_ = 0.0f;
  float ridge_ = 0.0f, ridgeHz_ = 80.0f, ridgePh_ = 0.0f, ridgeAmp_ = 0.0f, sweep_ = 0.0f;
  float last_ = 0.0f;
  bool run_ = false;
  detail::Biquad bp_;
  fmx::Smooth smooth_;
  Rng rng_;
};

// kCuica: friction drum. A harmonic source (sine plus 2nd and 3rd) whose pitch glides, broken up by
// stick-slip amplitude modulation and friction noise, through a fixed body formant.
// Articulation: 0 high (the pitch rises into the note), 1 low (about a sixth down, falls into it).
struct Cuica {
  void start(const HitParams& h) {
    using namespace fmx;
    sr_ = h.sr;
    smooth_.arm(last_, sr_);
    rng_.s = seedState(h.seed);
    const float lvl = hitLevel(h);
    const float bright = hitBright(h);
    const float alt = clampf(h.p[0], 0.0f, 1.0f);
    const float gl = clampf(h.p[1], 0.0f, 1.0f);
    const float rough = clampf(h.p[2], 0.0f, 1.0f);
    const float form = clampf(h.p[3], 0.0f, 1.0f);
    const float rate = clampf(h.p[4], 0.0f, 1.0f);
    const float tone = clampf(h.p[5], 0.0f, 1.0f);
    const bool low = h.artic == 1;
    f0_ = 440.0f * std::exp2(h.tune / 12.0f + (alt - 0.5f)) * (low ? 0.62f : 1.0f);
    const float glide = gl * 7.0f;
    semis_ = low ? 0.6f * glide : -glide;  // semitones away from the target at the start
    gR_ = std::exp(-1.0f / ((0.03f + 0.25f * h.decay) * sr_));
    h2_ = 0.25f + 0.5f * tone;
    h3_ = 0.08f + 0.4f * tone * (0.6f + 0.4f * bright);
    slapHz_ = 40.0f + 80.0f * rate;
    slipPh_ = 0.0f;
    slipDepth_ = 0.1f + 0.5f * rough;
    noiseAmt_ = rough * 0.35f;
    nEnv_ = 1.0f;
    nR_ = std::exp(-1.0f / (0.03f * sr_));
    nLp_ = 0.0f;
    bp_.bandpass(sr_, clampf(f0_ * (1.4f + 2.6f * form), 200.0f, 0.45f * sr_), 3.5f);
    bp_.clear();
    const float dec = low ? h.decay * 1.15f : h.decay;
    env_ = 0.0f;
    atkInc_ = 1.0f / (0.008f * sr_);
    attacking_ = true;
    dR2_ = t60Coef(dec, sr_);
    gain_ = 0.8f * lvl;
    ph_ = 0.0f;
    inc_ = f0_ / sr_;
    age_ = 0;
    run_ = true;
  }

  float tick() {
    using namespace fmx;
    if (!run_) return 0.0f;
    if ((age_ & 15) == 0) inc_ = f0_ * std::exp2(semis_ * (1.0f / 12.0f)) / sr_;
    semis_ *= gR_;
    ph_ += inc_;
    if (ph_ >= 1.0f) ph_ -= 1.0f;
    const float th = kTwoPi * ph_;
    const float s1 = std::sin(th), c1 = std::cos(th);
    const float src = s1 + h2_ * (2.0f * s1 * c1) + h3_ * (s1 * (3.0f - 4.0f * s1 * s1));
    slipPh_ += slapHz_ / sr_;
    if (slipPh_ >= 1.0f) slipPh_ -= 1.0f;
    const float am = 1.0f - slipDepth_ * slipPh_ * slipPh_;
    nLp_ += 0.3f * (rng_.bipolar() - nLp_);
    const float fr = src * am + nLp_ * nEnv_ * noiseAmt_ * 2.0f;
    nEnv_ *= nR_;
    float e;
    if (attacking_) { env_ += atkInc_; if (env_ >= 1.0f) { env_ = 1.0f; attacking_ = false; } }
    else env_ *= dR2_;
    e = env_;
    const float y0 = (0.55f * fr + 0.9f * bp_.process(fr)) * e * gain_;
    const float y = clampf(smooth_.process(y0), -1.0f, 1.0f);
    last_ = y;
    ++age_;
    if (!attacking_ && env_ < 1e-4f && smooth_.settled()) run_ = false;
    return y;
  }

  bool done() const { return !run_; }

 private:
  float sr_ = 48000.0f, f0_ = 440.0f, semis_ = 0.0f, gR_ = 0.0f, h2_ = 0.0f, h3_ = 0.0f;
  float slapHz_ = 60.0f, slipPh_ = 0.0f, slipDepth_ = 0.0f, noiseAmt_ = 0.0f, nEnv_ = 0.0f, nR_ = 0.0f, nLp_ = 0.0f;
  float env_ = 0.0f, atkInc_ = 0.0f, dR2_ = 1.0f, gain_ = 0.0f, ph_ = 0.0f, inc_ = 0.0f, last_ = 0.0f;
  int age_ = 0;
  bool attacking_ = true, run_ = false;
  detail::Biquad bp_;
  fmx::Smooth smooth_;
  Rng rng_;
};

}  // namespace volt::drums
