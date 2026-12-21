#pragma once
#include <cmath>
#include "drums/models.h"
#include "drums/models_fm.h"
#include "util.h"

// Modal models: banks of damped quadrature resonators (re/im rotating by r*e^{jw}; the output is the
// imaginary part, so a hit starts at zero and has no onset click of its own).
namespace volt::drums {

// kModalDrum: circular-membrane modes + shell resonators, excited by a stick pulse (hardness p2) or by
// brush noise (p6), with a beater click (p8) and a pitch drop (p5).
struct ModalDrum {
  static constexpr int kMembrane = 16;
  static constexpr int kShell = 2;
  static constexpr int kN = kMembrane + kShell;

  void start(const HitParams& h) {
    using namespace fmx;
    sr_ = h.sr;
    smooth_.arm(last_, sr_);
    rng_.s = seedState(h.seed);
    static const float kRatio[kMembrane] = {1.0f, 1.593f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.501f,
                                            3.600f, 3.652f, 4.060f, 4.154f, 4.230f, 4.601f, 4.647f, 4.903f};
    static const int kOrder[kMembrane] = {0, 1, 2, 0, 3, 1, 4, 2, 0, 5, 3, 6, 1, 4, 7, 2};
    const float lvl = hitLevel(h);
    float mat = clampf(h.p[0], 0.0f, 1.0f);
    float hard = clampf(0.65f * h.p[1] + 0.45f * hitBright(h), 0.0f, 1.0f);
    float rho = 0.05f + 0.9f * clampf(h.p[2], 0.0f, 1.0f);
    const float shell = clampf(h.p[3], 0.0f, 1.0f);
    float drop = clampf(h.p[4], 0.0f, 1.0f) * 0.9f;
    const float brush = clampf(h.p[5], 0.0f, 1.0f);
    float damp = clampf(h.p[6], 0.0f, 1.0f);
    float click = clampf(h.p[7], 0.0f, 1.0f);
    float f0 = 60.0f * std::exp2(h.tune / 12.0f);
    float decay = h.decay;
    // Articulation (arranger design 6.2); 0 = open leaves everything as set.
    switch (h.artic) {
      case 1:  // muted: a hand on the skin, short and dull
        decay *= 0.3f; damp = fminf(1.0f, damp + 0.55f); hard *= 0.8f; drop *= 0.4f; click *= 0.6f;
        break;
      case 2:  // slap: hard, bright, a snap at the edge
        decay *= 0.55f; hard = 0.8f + 0.2f * hard; rho = 0.55f + 0.45f * rho; click = fmaxf(click, 0.45f);
        damp = fminf(1.0f, damp + 0.25f);
        break;
      case 3:  // rim / bacalhau: a stick on the rim, high, woody and dry
        f0 *= 2.2f; decay *= 0.3f; mat = 0.35f + 0.65f * mat; hard = 1.0f; rho = 0.7f; click = 0.9f;
        damp = fminf(1.0f, damp + 0.4f); drop = 0.0f;
        break;
      default: break;
    }
    const float dampK = 0.3f + 2.2f * damp;
    const float width = 1.5f + 16.0f * hard;
    const float noiseDur = brush > 0.02f ? 0.02f + 0.1f * brush : 0.0f;

    float amp[kN], t60[kN];
    float norm = 0.0f, t60Max = 0.0f;
    for (int k = 0; k < kMembrane; ++k) {
      const float ratio = kRatio[k] + (1.0f + 0.75f * (float)k - kRatio[k]) * mat;
      ratio_[k] = ratio;
      w_[k] = kTwoPi * f0 * ratio / sr_;
      t60[k] = fmaxf(0.01f, decay / (1.0f + dampK * (ratio - 1.0f)));
      float g = std::pow(rho, (float)kOrder[k]) * std::exp(-(ratio - 1.0f) / width) / (1.0f + 0.1f * (float)k);
      if (f0 * ratio > 0.45f * sr_) g = 0.0f;
      amp[k] = g;
      norm += g * g;
    }
    norm = 0.7f * lvl / std::sqrt(fmaxf(norm, 1e-9f));
    for (int k = 0; k < kMembrane; ++k) amp[k] *= norm;
    // Shell: two fixed low resonators.
    static const float kShellHz[kShell] = {118.0f, 191.0f};
    for (int j = 0; j < kShell; ++j) {
      const int k = kMembrane + j;
      w_[k] = kTwoPi * kShellHz[j] / sr_;
      ratio_[k] = 0.0f;
      t60[k] = fmaxf(0.03f, 0.3f * decay);
      amp[k] = shell * 0.4f * lvl * (j == 0 ? 1.0f : 0.7f);
    }
    const float pulse = 1.0f - brush;
    for (int k = 0; k < kN; ++k) {
      const float r = t60Coef(t60[k], sr_);
      r_[k] = r;
      re_[k] = amp[k] * pulse;
      im_[k] = 0.0f;
      c_[k] = r * std::cos(w_[k]);
      s_[k] = r * std::sin(w_[k]);
      // White noise through a resonator of time constant tau has std ~ sqrt(tau*sr/2) times the input std.
      const float tau = fminf(t60[k] / 6.9078f, 0.5f * noiseDur);
      ng_[k] = amp[k] * brush * 1.6f / std::sqrt(fmaxf(1.0f, 0.5f * tau * sr_));
      if (t60[k] > t60Max) t60Max = t60[k];
      // A mode is dropped from the loop once it is ~80 dB down (1.35 t60) and the noise excitation is over.
      modeEnd_[k] = (int)((t60[k] * 1.35f + noiseDur + 0.002f) * sr_);
      act_[k] = k;
    }
    nAct_ = kN;
    noiseTotal_ = (int)(noiseDur * sr_);
    noiseN_ = 0;
    dropK_ = drop;
    dropR_ = std::exp(-1.0f / (0.03f * sr_));
    dropOn_ = drop > 0.002f;
    clickAmt_ = click * 0.5f * lvl;
    clickEnv_ = 1.0f;
    clickR_ = std::exp(-1.0f / (0.0008f * sr_));
    clickLp_ = 0.0f;
    age_ = 0;
    minN_ = (int)((noiseDur + 0.03f) * sr_);
    endN_ = (int)((t60Max * 1.4f + noiseDur + 0.005f) * sr_);
    fol_ = 0.0f;
    run_ = true;
  }

  float tick() {
    using namespace fmx;
    if (!run_) return 0.0f;
    if ((age_ & 15) == 0) {  // retire the modes that have rung out
      int n = 0;
      for (int i = 0; i < nAct_; ++i) if (age_ < modeEnd_[act_[i]]) act_[n++] = act_[i];
      nAct_ = n;
    }
    if (dropOn_ && (age_ & 15) == 0) {
      const float pf = 1.0f + dropK_;
      const bool last = dropK_ < 0.002f;
      for (int i = 0; i < nAct_; ++i) {
        const int k = act_[i];
        if (k >= kMembrane) continue;
        const float wt = (last ? w_[k] : w_[k] * pf) * kInvTwoPi;  // turns
        c_[k] = r_[k] * detail::sinTurns(wt + 0.25f);
        s_[k] = r_[k] * detail::sinTurns(wt);
      }
      if (last) dropOn_ = false;
    }
    if (dropOn_) dropK_ *= dropR_;
    float nIn = 0.0f;
    const bool noisy = noiseN_ < noiseTotal_;
    if (noisy) {
      const float e = std::sin(3.14159265f * (float)noiseN_ / (float)noiseTotal_);
      nIn = rng_.bipolar() * e * e;
      ++noiseN_;
    }
    float sum = 0.0f;
    for (int i = 0; i < nAct_; ++i) {
      const int k = act_[i];
      const float re = c_[k] * re_[k] - s_[k] * im_[k] + (noisy ? ng_[k] * nIn : 0.0f);
      const float im = s_[k] * re_[k] + c_[k] * im_[k];
      re_[k] = re;
      im_[k] = im;
      sum += im;
    }
    // Beater click: a very short low-passed noise burst.
    clickLp_ += 0.35f * (rng_.bipolar() - clickLp_);
    sum += clickLp_ * clickEnv_ * clickAmt_;
    clickEnv_ *= clickR_;
    float y = clampf(smooth_.process(sum), -1.0f, 1.0f);
    last_ = y;
    ++age_;
    const float ay = std::fabs(y);
    fol_ = ay > fol_ ? ay : fol_ * 0.9992f;
    if (age_ >= endN_ || (age_ > minN_ && fol_ < 5e-5f && smooth_.settled())) run_ = false;
    return y;
  }

  bool done() const { return !run_; }

 private:
  static float fmaxf(float a, float b) { return a > b ? a : b; }
  static float fminf(float a, float b) { return a < b ? a : b; }
  float sr_ = 48000.0f;
  int modeEnd_[kN] = {}, act_[kN] = {}, nAct_ = 0;
  float re_[kN] = {}, im_[kN] = {}, c_[kN] = {}, s_[kN] = {}, r_[kN] = {}, w_[kN] = {}, ng_[kN] = {}, ratio_[kN] = {};
  float dropK_ = 0.0f, dropR_ = 0.0f, clickAmt_ = 0.0f, clickEnv_ = 0.0f, clickR_ = 0.0f, clickLp_ = 0.0f;
  float last_ = 0.0f, fol_ = 0.0f;
  int noiseTotal_ = 0, noiseN_ = 0, age_ = 0, minN_ = 0, endN_ = 0;
  bool dropOn_ = false, run_ = false;
  fmx::Smooth smooth_;
  Rng rng_;
};

// kModalSnare: a tuned ModalDrum plus snare wires (band-passed noise riding the membrane energy),
// rimshot (a strong high mode and a crack) and a brush mode.
struct ModalSnare {
  void start(const HitParams& h) {
    using namespace fmx;
    sr_ = h.sr;
    wireSmooth_.arm(lastWire_, sr_);
    rng_.s = seedState(h.seed ^ 0xA5A5A5A5u);
    const float lvl = hitLevel(h);
    const float tension = clampf(h.p[0], 0.0f, 1.0f);
    float wires = clampf(h.p[1], 0.0f, 1.0f);
    const float wireDecay = clampf(h.p[2], 0.0f, 1.0f);
    const float hard = clampf(h.p[3], 0.0f, 1.0f);
    const float brush = clampf(h.p[4], 0.0f, 1.0f);
    float rim = clampf(h.p[5], 0.0f, 1.0f);
    const float damp = clampf(h.p[6], 0.0f, 1.0f);
    // Articulation: 1 cross-stick (sidestick: short woody click, no wires), 2 slap of the head, 3 rimshot.
    const bool cross = h.artic == 1;
    if (cross) { wires = 0.0f; rim = 0.0f; }
    if (h.artic == 3) rim = fmaxf(rim, 0.85f);

    HitParams d = h;
    d.tune = h.tune + 19.96f + (tension - 0.5f) * 4.0f;  // 60 Hz base -> 190 Hz base
    d.decay = h.decay * 0.6f;
    d.p[0] = 0.3f; d.p[1] = hard; d.p[2] = 0.3f; d.p[3] = 0.25f;
    d.p[4] = 0.05f; d.p[5] = brush; d.p[6] = damp; d.p[7] = 0.2f;
    d.artic = cross ? 3 : (h.artic == 2 ? 2 : 0);
    drum_.start(d);

    wireGain_ = wires * 0.4f * lvl * (1.0f + 0.4f * brush);
    wireEnv_ = 1.0f;
    wireR_ = t60Coef(cross ? 0.03f : h.decay * (0.15f + 0.85f * wireDecay), sr_);
    wireAtkK_ = brush > 0.02f ? std::exp(-1.0f / ((0.001f + 0.03f * brush) * sr_)) : 0.0f;
    wireAtk_ = 1.0f;
    const float g1 = 1.0f - std::exp(-kTwoPi * 1800.0f / sr_);
    const float g2 = 1.0f - std::exp(-kTwoPi * (7000.0f + 2500.0f * hard) / sr_);
    hpG_ = g1; lpG_ = g2;
    hpL_ = lpL_ = 0.0f;
    memFol_ = 0.0f;

    rimAmt_ = rim * 0.5f * lvl;
    const float rimW = kTwoPi * 1900.0f * std::exp2(h.tune / 24.0f) / sr_;
    const float rr = t60Coef(0.04f + 0.06f * h.decay, sr_);
    rimRe_ = rimAmt_; rimIm_ = 0.0f;
    rimC_ = rr * std::cos(rimW); rimS_ = rr * std::sin(rimW);
    crackEnv_ = 1.0f; crackR_ = std::exp(-1.0f / (0.0012f * sr_));
    crackAmt_ = (cross ? 0.12f : rim * 0.35f) * lvl;
    crackLp_ = 0.0f;
    folK_ = cross ? 0.995f : 0.9992f;
    run_ = true;
  }

  float tick() {
    using namespace fmx;
    if (!run_) return 0.0f;
    const float m = drum_.tick();
    const float am = std::fabs(m);
    memFol_ = am > memFol_ ? am : memFol_ * 0.9993f;
    // Wires: band-passed noise, level follows the membrane.
    const float n = rng_.bipolar();
    hpL_ += hpG_ * (n - hpL_);
    lpL_ += lpG_ * ((n - hpL_) - lpL_);
    float atk = 1.0f;
    if (wireAtkK_ > 0.0f) { atk = 1.0f - wireAtk_; wireAtk_ *= wireAtkK_; }
    const float follow = 0.35f + 0.65f * clampf(memFol_ * 2.0f, 0.0f, 1.0f);
    float w = lpL_ * wireEnv_ * follow * atk * wireGain_;
    wireEnv_ *= wireR_;
    // Rimshot: strong high mode and a crack.
    const float rre = rimC_ * rimRe_ - rimS_ * rimIm_;
    const float rim = rimS_ * rimRe_ + rimC_ * rimIm_;
    rimRe_ = rre; rimIm_ = rim;
    crackLp_ += 0.7f * ((rng_.bipolar()) - crackLp_);
    w += rim + (rng_.bipolar() - crackLp_) * crackEnv_ * crackAmt_;
    crackEnv_ *= crackR_;
    w = wireSmooth_.process(w);
    lastWire_ = w;
    const float y = clampf(m + w, -1.0f, 1.0f);
    const float ay = std::fabs(w);
    wireFol_ = ay > wireFol_ ? ay : wireFol_ * folK_;
    if (drum_.done() && wireFol_ < 5e-5f && wireEnv_ < 1e-3f && wireSmooth_.settled()) run_ = false;
    return y;
  }

  bool done() const { return !run_; }

 private:
  float sr_ = 48000.0f;
  ModalDrum drum_;
  float wireGain_ = 0.0f, wireEnv_ = 0.0f, wireR_ = 1.0f, wireAtkK_ = 0.0f, wireAtk_ = 0.0f;
  float hpG_ = 0.0f, lpG_ = 0.0f, hpL_ = 0.0f, lpL_ = 0.0f, memFol_ = 0.0f, wireFol_ = 0.0f;
  float rimAmt_ = 0.0f, rimRe_ = 0.0f, rimIm_ = 0.0f, rimC_ = 0.0f, rimS_ = 0.0f;
  float crackEnv_ = 0.0f, crackR_ = 0.0f, crackAmt_ = 0.0f, crackLp_ = 0.0f;
  float lastWire_ = 0.0f, folK_ = 0.9992f;
  bool run_ = false;
  fmx::Smooth wireSmooth_;
  Rng rng_;
};

// kCymbal: a cymbal is a dense wash of noise, not a set of sines. The previous design (24..48 impulse-
// excited modes) was built from long, sparse, discrete partials, which the ear resolves as a pitched
// bell; measured at 0.3 s, 40 FFT bins held 81 % (crash) / 96 % (ride) of the energy. This model
// instead excites 20..32 log-spaced, jittered two-pole resonators (500 Hz..16 kHz) with white noise: each
// resonator is a wide band (short ring, so the bandwidth overlaps its neighbours) whose amplitude
// follows its own decay and a rise envelope, so the spectrum has no stable lines (top-40 share ~0.13).
// A few lightly damped "ping" modes (stick definition) and "bell" modes (p3 dome) ride on top at low weight,
// plus a short high-passed stick tick. Parameters: p1 brightness, p2 density (band count/overlap),
// p3 dome (ping/bell), p4 attack swell, p5 brush, p6 hi-hat (0) .. crash/ride (1) cutoff and decay.
// Bands are sorted by decay so short ones drop out of the loop early; one noise sample feeds all bands
// (random signs on the band gains decorrelate them), and band amplitudes update every kBlock samples.
struct Cymbal {
  static constexpr int kBands = 32;   // multiple of 4
  static constexpr int kPing = 9;     // 6 stick-ping modes + 3 bell modes
  static constexpr int kBlock = 16;   // control-rate block (samples)

  Cymbal() {
    Rng r;
    r.s = 0xC0FFEE11u;
    for (int i = 0; i < kBands; ++i) { tabJ_[i] = r.unipolar() - 0.5f; tabD_[i] = r.unipolar(); }
  }

  void start(const HitParams& h) {
    using namespace fmx;
    sr_ = h.sr;
    smooth_.arm(last_, sr_);
    rng_.s = seedState(h.seed);
    const float lvl = hitLevel(h);
    const float bright = clampf(h.p[0], 0.0f, 1.0f);
    const float dens = clampf(h.p[1], 0.0f, 1.0f);
    const float dome = clampf(h.p[2], 0.0f, 1.0f);
    const float atk = clampf(h.p[3], 0.0f, 1.0f);
    const float brush = clampf(h.p[4], 0.0f, 1.0f);
    const float ch = clampf(h.p[5], 0.0f, 1.0f);  // 0 hi-hat .. 1 crash/ride
    const float tf = std::exp2(h.tune / 12.0f);
    const float hb = hitBright(h);
    const float tilt = 0.6f + (bright - 0.5f) * 2.4f + (hb - 0.4f) * 0.5f - 0.6f * brush;
    const float cut = 7000.0f * std::pow(400.0f / 7000.0f, ch) * (1.0f - 0.5f * brush);
    const float cutE = fmaxf(cut, 800.0f);
    const float cut4 = cutE * cutE * cutE * cutE;
    const int nb = 20 + (int)(12.0f * dens + 0.5f);  // 20..32

    // ---- band layout: log-spaced, jittered, 500 Hz .. 16 kHz
    const float fLo = 500.0f, fHi = 16000.0f;
    const float lnR = std::log(fHi / fLo);
    const float ovl = 0.3f + 0.4f * dens;
    float g[kBands], t60e[kBands], rise[kBands], f[kBands], t60r[kBands];
    int idx[kBands];
    float pw = 0.0f;
    for (int k = 0; k < nb; ++k) {
      const float u = ((float)k + 0.5f + 0.7f * tabJ_[k]) / (float)nb;
      float fk = fLo * std::exp(lnR * u) * tf;
      float gk = 0.0f;
      const float spacing = fk * (std::exp(lnR / (float)nb) - 1.0f);
      if (fk < 0.45f * sr_ && fk > 20.0f) {
        const float f2 = fk * fk;
        gk = std::pow(fk / 4000.0f, tilt) * f2 / std::sqrt(f2 * f2 + cut4);
        gk *= 1.0f / (1.0f + std::pow(fk / (14000.0f * tf), 4.0f));  // air absorption / sheet roll-off
      } else {
        fk = 1000.0f;
      }
      const float bw = spacing * ovl;
      t60r[k] = fminf(0.04f, fmaxf(0.0015f, 2.2f / fmaxf(bw, 1.0f)));
      float te = h.decay * (0.65f + 0.35f * ch) * (0.8f + 0.2f * tabD_[k]);
      te /= 1.0f + 0.5f * fk / (8000.0f + 4000.0f * ch);
      t60e[k] = fmaxf(te, 0.008f);
      rise[k] = (0.003f + 0.010f * fk / 8000.0f) * (0.3f + 0.7f * ch) * (1.0f + 2.0f * atk);
      f[k] = fk;
      // equal-power per band: input gain sqrt(2(1-r^2)) * amplitude
      g[k] = gk;
      pw += gk * gk;
      idx[k] = k;
    }
    for (int i = 1; i < nb; ++i) {  // longest envelope first
      const int v = idx[i];
      int j = i - 1;
      while (j >= 0 && t60e[idx[j]] < t60e[v]) { idx[j + 1] = idx[j]; --j; }
      idx[j + 1] = v;
    }
    // Level match to the old model over the 30 factory cymbal tracks: +0.6 dB overall, and brushed short
    // hats come down (they measured up to +4.3 dB louder than before).
    const float kcomp = 1.07f * (1.0f - 1.1f * brush * (1.0f - ch) * (0.3f + 0.7f * fmaxf(0.0f, 1.0f - 2.0f * h.decay)));
    const float wash = kcomp * kWashLevel * lvl * (1.0f - 0.33f * brush) * (1.0f - 0.15f * dome) * 1.04f * (1.0f + (1.0f - ch) * (0.15f + 0.6f * fmaxf(0.0f, 1.0f - 2.0f * h.decay))) / std::sqrt(pw > 1e-9f ? pw : 1e-9f);
    float t60Max = 0.0f;
    for (int j = 0; j < kBands; ++j) {
      if (j < nb) {
        const int k = idx[j];
        const float r = t60Coef(t60r[k], sr_);
        const float w = kTwoPi * f[k] / sr_;
        c_[j] = r * std::cos(w); s_[j] = r * std::sin(w);
        re_[j] = im_[j] = 0.0f;
        ng_[j] = (tabD_[k] < 0.5f ? -1.0f : 1.0f) * g[k] * wash * 1.7320508f * std::sqrt(2.0f * (1.0f - r * r));  // sqrt(3): rng std is 1/sqrt(3)
        env_[j] = 1.0f; envR_[j] = t60Coef(t60e[k], sr_ / (float)kBlock);
        rs_[j] = 1.0f; rsR_[j] = std::exp(-(float)kBlock / (rise[k] * sr_));
        nz_[j] = rng_.next() | 1u;
        endN_[j] = (int)((t60e[k] * 1.35f + t60r[k]) * sr_);
        if (t60e[k] > t60Max) t60Max = t60e[k];
      } else {
        c_[j] = s_[j] = re_[j] = im_[j] = ng_[j] = amp_[j] = 0.0f; nz_[j] = 1u;
        env_[j] = 0.0f; envR_[j] = 0.0f; rs_[j] = 0.0f; rsR_[j] = 0.0f;
        endN_[j] = 0;
      }
    }
    nAct_ = nb;

    // ---- ping (stick definition) and bell (dome) modes: few, lightly damped, inharmonic, low weight
    static const float kPingHz[kPing] = {1530.f, 2210.f, 3050.f, 4380.f, 5870.f, 7340.f, 843.f, 1218.f, 1790.f};
    static const float kPingA[kPing] = {1.0f, 0.8f, 0.7f, 0.6f, 0.5f, 0.4f, 1.0f, 0.8f, 0.5f};
    static const float kPingT[kPing] = {1.0f, 0.9f, 0.8f, 0.7f, 0.6f, 0.5f, 1.0f, 0.8f, 0.6f};
    const float pingW = kPingLevel * lvl * dome * (1.0f - 0.6f * brush) * (0.4f + 0.6f * hb);
    const float bellW = kBellLevel * lvl * dome * dome;
    const float pingT = fminf(0.5f, 0.2f * h.decay) * (1.0f - 0.3f * brush);
    const float bellT = fminf(0.5f, 0.2f * h.decay);
    nPing_ = dome > 0.02f ? kPing : 0;
    for (int j = 0; j < kPing; ++j) {
      const bool bell = j >= 6;
      const float fp = kPingHz[j] * tf;
      const float amp = (bell ? bellW : pingW) * kPingA[j];
      if (j >= nPing_ || fp > 0.45f * sr_) { pc_[j] = ps_[j] = pre_[j] = pim_[j] = 0.0f; continue; }
      const float r = t60Coef(fmaxf(0.01f, (bell ? bellT : pingT) * kPingT[j]), sr_);
      const float w = kTwoPi * fp / sr_;
      pc_[j] = r * std::cos(w); ps_[j] = r * std::sin(w);
      pre_[j] = amp; pim_[j] = 0.0f;
    }
    pingEnd_ = nPing_ ? (int)((fmaxf(pingT, bellT) * 1.35f + 0.01f) * sr_) : 0;

    // ---- stick transient: a short high-passed noise tick
    const float hpc = 3500.0f;
    hpG_ = 1.0f - std::exp(-kTwoPi * hpc / sr_);
    hp1_ = hp2_ = 0.0f;
    tickEnv_ = 1.0f; tickR_ = std::exp(-1.0f / (0.0015f * sr_));
    tickAmt_ = kTickLevel * lvl * (0.4f + 0.6f * hb) * (1.0f - brush) * (0.5f + 0.25f * (1.0f - ch));
    swell_ = atk * 0.85f;
    swellR_ = std::exp(-1.0f / ((0.002f + 0.03f * atk) * sr_));
    swellEnv_ = 1.0f;
    brushOn_ = brush > 0.02f;
    brushR_ = std::exp(-1.0f / ((0.0005f + 0.04f * brush) * sr_));
    brushEnv_ = 1.0f;
    age_ = 0;
    endAll_ = (int)((fmaxf(t60Max * 1.35f + 0.05f, (float)pingEnd_ / sr_) + 0.005f) * sr_);
    fol_ = 0.0f;
    run_ = true;
  }

  float tick() {
    using namespace fmx;
    if (!run_) return 0.0f;
    if ((age_ & 15) == 0) {
      while (nAct_ > 0 && age_ >= endN_[nAct_ - 1]) --nAct_;
    }
    const int n4 = (nAct_ + 3) & ~3;
    if ((age_ & (kBlock - 1)) == 0) {  // control rate: band amplitudes follow decay x rise
      for (int k = 0; k < n4; ++k) {
        amp_[k] = ng_[k] * env_[k] * (1.0f - 0.85f * rs_[k]);
        env_[k] *= envR_[k];
        rs_[k] = rs_[k] > 1e-4f ? rs_[k] * rsR_[k] : 0.0f;  // no denormals
      }
    }
    const float nIn = rng_.bipolar();  // one noise sample feeds every band; the band gains carry random signs
    float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f;
    for (int j = 0; j < n4; j += 4) {
      const float i0 = s_[j] * re_[j] + c_[j] * im_[j];
      const float i1 = s_[j + 1] * re_[j + 1] + c_[j + 1] * im_[j + 1];
      const float i2 = s_[j + 2] * re_[j + 2] + c_[j + 2] * im_[j + 2];
      const float i3 = s_[j + 3] * re_[j + 3] + c_[j + 3] * im_[j + 3];
      re_[j] = c_[j] * re_[j] - s_[j] * im_[j] + amp_[j] * nIn;
      re_[j + 1] = c_[j + 1] * re_[j + 1] - s_[j + 1] * im_[j + 1] + amp_[j + 1] * nIn;
      re_[j + 2] = c_[j + 2] * re_[j + 2] - s_[j + 2] * im_[j + 2] + amp_[j + 2] * nIn;
      re_[j + 3] = c_[j + 3] * re_[j + 3] - s_[j + 3] * im_[j + 3] + amp_[j + 3] * nIn;
      im_[j] = i0; im_[j + 1] = i1; im_[j + 2] = i2; im_[j + 3] = i3;
      s0 += i0; s1 += i1; s2 += i2; s3 += i3;
    }
    float y = (s0 + s1) + (s2 + s3);
    if (nPing_ && age_ < pingEnd_) {
      for (int j = 0; j < kPing; ++j) {
        const float re = pc_[j] * pre_[j] - ps_[j] * pim_[j];
        const float im = ps_[j] * pre_[j] + pc_[j] * pim_[j];
        pre_[j] = re; pim_[j] = im;
        y += im;
      }
    }
    // stick tick
    const float n = rng_.bipolar();
    hp1_ += hpG_ * (n - hp1_);
    const float a = n - hp1_;
    hp2_ += hpG_ * (a - hp2_);
    y += (a - hp2_) * tickEnv_ * tickAmt_;
    tickEnv_ = tickEnv_ > 1e-5f ? tickEnv_ * tickR_ : 0.0f;
    y *= 1.0f - swell_ * swellEnv_;
    swellEnv_ = swellEnv_ > 1e-5f ? swellEnv_ * swellR_ : 0.0f;
    if (brushOn_) { y *= 1.0f - brushEnv_; brushEnv_ = brushEnv_ > 1e-5f ? brushEnv_ * brushR_ : 0.0f; }
    y = clampf(smooth_.process(y), -1.0f, 1.0f);
    last_ = y;
    ++age_;
    const float ay = std::fabs(y);
    fol_ = ay > fol_ ? ay : fol_ * 0.9995f;
    if (age_ >= endAll_ || (age_ > 2400 && fol_ < 5e-5f && smooth_.settled())) run_ = false;
    return y;
  }

  bool done() const { return !run_; }

 private:
  static float fmaxf(float a, float b) { return a > b ? a : b; }
  static float fminf(float a, float b) { return a < b ? a : b; }
  static constexpr float kWashLevel = 0.5f, kPingLevel = 0.8f, kBellLevel = 0.3f, kTickLevel = 0.5f;
  float sr_ = 48000.0f;
  float tabJ_[kBands] = {}, tabD_[kBands] = {};
  float re_[kBands] = {}, im_[kBands] = {}, c_[kBands] = {}, s_[kBands] = {}, ng_[kBands] = {};
  float env_[kBands] = {}, envR_[kBands] = {}, rs_[kBands] = {}, rsR_[kBands] = {}, amp_[kBands] = {};
  uint32_t nz_[kBands] = {};
  int endN_[kBands] = {};
  float pre_[kPing] = {}, pim_[kPing] = {}, pc_[kPing] = {}, ps_[kPing] = {};
  int nAct_ = 0, nPing_ = 0, pingEnd_ = 0, age_ = 0, endAll_ = 0;
  float hpG_ = 0.0f, hp1_ = 0.0f, hp2_ = 0.0f, tickEnv_ = 0.0f, tickR_ = 0.0f, tickAmt_ = 0.0f;
  float swell_ = 0.0f, swellR_ = 0.0f, swellEnv_ = 0.0f, brushR_ = 0.0f, brushEnv_ = 0.0f;
  float last_ = 0.0f, fol_ = 0.0f;
  bool brushOn_ = false, run_ = false;
  fmx::Smooth smooth_;
  Rng rng_;
};

}  // namespace volt::drums
