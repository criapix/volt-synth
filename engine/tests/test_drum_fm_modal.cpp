#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>
#include "drums/models.h"
#include "drums/models_fm.h"
#include "drums/models_modal.h"
#include "dsp_probe.h"
#include "test.h"

using namespace volt::drums;

namespace {

constexpr double kSr = 48000.0;

HitParams makeHit(float p, float tune, float vel, float decay = 0.5f) {
  HitParams h;
  h.sr = (float)kSr;
  h.tune = tune;
  h.decay = decay;
  h.velocity = vel;
  for (float& v : h.p) v = p;
  return h;
}

// Renders `seconds` of one hit; `doneAt` receives the sample where done() first became true (or -1).
template <class M>
std::vector<float> render(M& m, const HitParams& h, double seconds, int* doneAt = nullptr) {
  const int n = (int)(seconds * kSr);
  std::vector<float> out((size_t)n, 0.0f);
  m.start(h);
  int d = -1;
  for (int i = 0; i < n; ++i) {
    out[(size_t)i] = m.tick();
    if (d < 0 && m.done()) d = i + 1;
  }
  if (doneAt) *doneAt = d;
  return out;
}

std::vector<float> slice(const std::vector<float>& x, double from, double to) {
  const size_t a = (size_t)(from * kSr), b = (size_t)(to * kSr);
  return std::vector<float>(x.begin() + (long)a, x.begin() + (long)(b < x.size() ? b : x.size()));
}

// The general checks every model must satisfy.
template <class M>
void generalChecks() {
  for (float p : {0.0f, 0.5f, 1.0f})
    for (float tune : {-12.0f, 0.0f, 12.0f}) {
      double peakLoud = 0, peakSoft = 0;
      for (float vel : {0.3f, 1.0f}) {
        M m;
        const HitParams h = makeHit(p, tune, vel);
        const double limit = h.decay * 2.0 + 0.3;
        int doneAt = -1;
        const std::vector<float> x = render(m, h, limit + 0.1, &doneAt);
        const double pk = probe::peak(x);
        CHECK(probe::finite(x));
        CHECK(pk <= 1.0);
        if (vel == 1.0f) { CHECK(pk > 0.05); peakLoud = pk; } else { peakSoft = pk; }
        CHECK(doneAt > 0 && doneAt <= (int)(limit * kSr));
        if (doneAt > 480) {
          const std::vector<float> tail(x.begin() + (doneAt - 480), x.begin() + doneAt);
          CHECK(probe::rms(tail) < 1e-3);
        }
        // Energy decays: the last 50 ms are quieter than the first 50 ms.
        CHECK(probe::rms(slice(x, limit + 0.05, limit + 0.1)) < probe::rms(slice(x, 0.0, 0.05)));
      }
      CHECK(peakSoft < peakLoud);
    }
}

// Retrigger 5 ms after the first hit: no step above 0.3 between samples at the restart.
template <class M>
void retriggerCheck() {
  for (float p : {0.0f, 0.5f, 1.0f}) {
    M m;
    HitParams h = makeHit(p, 0.0f, 1.0f);
    m.start(h);
    const int split = (int)(0.005 * kSr);
    std::vector<float> x;
    for (int i = 0; i < split; ++i) x.push_back(m.tick());
    h.seed = 7;
    m.start(h);
    for (int i = 0; i < (int)(0.05 * kSr); ++i) x.push_back(m.tick());
    double worst = 0;
    // Only the restart itself (the following samples are the new hit's own, legitimately busy, waveform).
    for (int i = split - 1; i < split + 3; ++i)
      worst = std::fmax(worst, std::fabs((double)x[(size_t)i] - x[(size_t)i - 1]));
    CHECK(worst <= 0.3);
    CHECK(probe::finite(x));
  }
}

template <class M>
void deterministicCheck() {
  M a, b;
  HitParams h = makeHit(0.6f, 0.0f, 0.8f);
  h.seed = 42;
  const std::vector<float> x = render(a, h, 0.2);
  const std::vector<float> y = render(b, h, 0.2);
  CHECK(x == y);
  h.seed = 43;
  M c;
  const std::vector<float> z = render(c, h, 0.2);
  CHECK(x != z);
}

template <class M>
void decayCheck() {
  M m;
  int shortAt = -1, longAt = -1;
  render(m, makeHit(0.5f, 0.0f, 1.0f, 0.05f), 1.0, &shortAt);
  CHECK(shortAt > 0 && shortAt <= (int)((0.05 * 2 + 0.3) * kSr));
  render(m, makeHit(0.5f, 0.0f, 1.0f, 1.5f), 4.0, &longAt);
  CHECK(longAt > 0 && longAt <= (int)((1.5 * 2 + 0.3) * kSr));
  CHECK(longAt > shortAt * 3);
}

// Scans [lo, hi] Hz in 0.5 Hz steps and returns the frequency with the highest Goertzel amplitude.
double peakHz(const std::vector<float>& x, double lo, double hi) {
  double best = 0, bestHz = lo;
  for (double f = lo; f <= hi; f += 0.5) {
    const double a = probe::tone(x, f, kSr);
    if (a > best) { best = a; bestHz = f; }
  }
  return bestHz;
}

}  // namespace

// ---------------------------------------------------------------- FM

TEST(drum_fm_general) { generalChecks<FmPerc>(); }
TEST(drum_fm_retrigger_no_step) { retriggerCheck<FmPerc>(); }
TEST(drum_fm_deterministic_from_seed) { deterministicCheck<FmPerc>(); }
TEST(drum_fm_honours_decay) { decayCheck<FmPerc>(); }

TEST(drum_fm_zero_index_is_a_pure_200hz_sine) {
  FmPerc m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 2.0f);
  h.p[1] = 0.0f;  // index
  h.p[4] = 0.0f;  // noise
  h.p[7] = 0.0f;  // pair B mix
  const std::vector<float> x = render(m, h, 0.8);
  const std::vector<float> w = slice(x, 0.1, 0.7);
  CHECK_NEAR(probe::zeroCrossHz(w, kSr), 200.0, 2.0);
  // Pure: the 400 Hz and 600 Hz partials are negligible against the fundamental.
  const double f0 = probe::tone(w, 200.0, kSr);
  CHECK(f0 > 0.2);
  CHECK(probe::tone(w, 400.0, kSr) < 0.02 * f0);
  CHECK(probe::tone(w, 600.0, kSr) < 0.02 * f0);
}

TEST(drum_fm_index_adds_sidebands_and_tune_moves_pitch) {
  FmPerc m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 2.0f);
  h.p[0] = 0.2f;  // ratio 2
  h.p[1] = 0.0f; h.p[4] = 0.0f; h.p[5] = 0.0f; h.p[7] = 0.0f;
  const double pure = probe::tone(slice(render(m, h, 0.5), 0.05, 0.25), 600.0, kSr);
  h.p[1] = 0.6f; h.p[2] = 1.0f;
  const double bright = probe::tone(slice(render(m, h, 0.5), 0.05, 0.25), 600.0, kSr);
  CHECK(bright > pure + 0.02);
  h.p[1] = 0.0f; h.tune = 12.0f;
  CHECK_NEAR(probe::zeroCrossHz(slice(render(m, h, 0.8), 0.1, 0.7), kSr), 400.0, 4.0);
}

TEST(drum_fm_pitch_drop_starts_higher) {
  FmPerc m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 1.0f);
  h.p[1] = 0.0f; h.p[4] = 0.0f; h.p[7] = 0.0f;
  h.p[5] = 1.0f;
  const std::vector<float> x = render(m, h, 0.6);
  CHECK(probe::zeroCrossHz(slice(x, 0.0, 0.02), kSr) > probe::zeroCrossHz(slice(x, 0.3, 0.5), kSr) * 1.3);
}

// ---------------------------------------------------------------- modal drum

TEST(drum_modal_drum_general) { generalChecks<ModalDrum>(); }
TEST(drum_modal_drum_retrigger_no_step) { retriggerCheck<ModalDrum>(); }
TEST(drum_modal_drum_deterministic_from_seed) { deterministicCheck<ModalDrum>(); }
TEST(drum_modal_drum_honours_decay) { decayCheck<ModalDrum>(); }

TEST(drum_modal_drum_fundamental_and_first_overtone) {
  ModalDrum m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 1.5f);
  h.p[0] = 0.0f;  // ideal membrane
  h.p[4] = 0.0f;  // no pitch drop
  h.p[5] = 0.0f;  // stick, not brush
  const std::vector<float> w = slice(render(m, h, 0.6), 0.1, 0.5);
  CHECK_NEAR(peakHz(w, 40.0, 85.0), 60.0, 5.0);
  const double over = probe::tone(w, 60.0 * 1.593, kSr);
  const double off = probe::tone(w, 80.0, kSr);
  CHECK(over > 0.01);
  CHECK(over > 3.0 * off);
}

TEST(drum_modal_drum_harder_stick_is_brighter) {
  ModalDrum m;
  HitParams h = makeHit(0.5f, 12.0f, 1.0f, 0.6f);
  h.p[1] = 0.0f;
  const std::vector<float> soft = render(m, h, 0.3);
  h.p[1] = 1.0f;
  const std::vector<float> hard = render(m, h, 0.3);
  CHECK(probe::zeroCrossHz(slice(hard, 0, 0.1), kSr) > 0.0);
  // Normalised high-mode content (ratio ~4.2) relative to the fundamental.
  auto ratio = [](const std::vector<float>& x) {
    return probe::tone(x, 120.0 * 4.23, kSr) / (probe::tone(x, 120.0, kSr) + 1e-9);
  };
  CHECK(ratio(slice(hard, 0.0, 0.1)) > ratio(slice(soft, 0.0, 0.1)));
}

TEST(drum_modal_drum_brush_attack_is_softer) {
  ModalDrum m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 0.8f);
  h.p[5] = 0.0f;
  const double stick = probe::peak(slice(render(m, h, 0.2), 0.0, 0.005));
  h.p[5] = 1.0f;
  const double brush = probe::peak(slice(render(m, h, 0.2), 0.0, 0.005));
  CHECK(brush < stick);
}

TEST(drum_modal_drum_pitch_drop_lowers_pitch) {
  ModalDrum m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 1.0f);
  h.p[0] = 0.0f; h.p[5] = 0.0f; h.p[3] = 0.0f;
  h.p[4] = 0.0f;
  const std::vector<float> flat = render(m, h, 0.4);
  h.p[4] = 1.0f;
  const std::vector<float> drop = render(m, h, 0.4);
  const std::vector<float> a = slice(drop, 0.0, 0.06), b = slice(flat, 0.0, 0.06);
  // Early on the dropping drum has more energy above 60 Hz than the flat one.
  CHECK(probe::tone(a, 75.0, kSr) / (probe::tone(a, 60.0, kSr) + 1e-9) >
        probe::tone(b, 75.0, kSr) / (probe::tone(b, 60.0, kSr) + 1e-9));
  CHECK_NEAR(peakHz(slice(drop, 0.2, 0.4), 40.0, 85.0), 60.0, 5.0);
}

// ---------------------------------------------------------------- modal snare

TEST(drum_modal_snare_general) { generalChecks<ModalSnare>(); }
TEST(drum_modal_snare_retrigger_no_step) { retriggerCheck<ModalSnare>(); }
TEST(drum_modal_snare_deterministic_from_seed) { deterministicCheck<ModalSnare>(); }
TEST(drum_modal_snare_honours_decay) { decayCheck<ModalSnare>(); }

TEST(drum_modal_snare_wires_add_high_noise) {
  ModalSnare m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 0.4f);
  h.p[1] = 0.0f;
  const std::vector<float> dry = slice(render(m, h, 0.4), 0.0, 0.15);
  h.p[1] = 1.0f;
  const std::vector<float> wet = slice(render(m, h, 0.4), 0.0, 0.15);
  CHECK(probe::zeroCrossHz(wet, kSr) > probe::zeroCrossHz(dry, kSr) * 2.0);
  CHECK(probe::rms(wet) > probe::rms(dry));
}

TEST(drum_modal_snare_brush_attack_is_softer) {
  ModalSnare m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 0.5f);
  h.p[4] = 0.0f;
  const double stick = probe::peak(slice(render(m, h, 0.2), 0.0, 0.005));
  h.p[4] = 1.0f;
  const double brush = probe::peak(slice(render(m, h, 0.2), 0.0, 0.005));
  CHECK(brush < stick);
}

TEST(drum_modal_snare_rimshot_adds_a_high_crack) {
  ModalSnare m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 0.4f);
  h.p[1] = 0.0f; h.p[5] = 0.0f;
  const double plain = probe::tone(slice(render(m, h, 0.3), 0.0, 0.1), 1900.0, kSr);
  h.p[5] = 1.0f;
  const double rim = probe::tone(slice(render(m, h, 0.3), 0.0, 0.1), 1900.0, kSr);
  CHECK(rim > plain * 2.0);
}

// ---------------------------------------------------------------- cymbal

TEST(drum_modal_cymbal_general) { generalChecks<Cymbal>(); }
TEST(drum_modal_cymbal_retrigger_no_step) { retriggerCheck<Cymbal>(); }
TEST(drum_modal_cymbal_deterministic_from_seed) { deterministicCheck<Cymbal>(); }
TEST(drum_modal_cymbal_honours_decay) { decayCheck<Cymbal>(); }

TEST(drum_modal_cymbal_is_bright) {
  Cymbal m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 1.0f);
  const std::vector<float> x = slice(render(m, h, 0.6), 0.0, 0.3);
  // Rice's formula: the upward zero-crossing rate is the RMS-weighted mean frequency.
  CHECK(probe::zeroCrossHz(x, kSr) > 4000.0);
  // The energy above 3 kHz dominates the energy below it.
  double hi = 0, lo = 0;
  for (double f = 300; f < 12000; f += 100) {
    const double a = probe::tone(x, f, kSr);
    (f < 3000 ? lo : hi) += a * a;
  }
  CHECK(hi > lo);
}

TEST(drum_modal_cymbal_hat_is_shorter_and_brighter_than_crash) {
  Cymbal m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 0.4f);
  h.p[5] = 0.0f;
  const std::vector<float> hat = render(m, h, 0.5);
  h.p[5] = 1.0f;
  const std::vector<float> crash = render(m, h, 0.5);
  CHECK(probe::zeroCrossHz(slice(hat, 0, 0.2), kSr) > probe::zeroCrossHz(slice(crash, 0, 0.2), kSr));
  CHECK(probe::rms(slice(hat, 0.3, 0.5)) < probe::rms(slice(crash, 0.3, 0.5)));
}

TEST(drum_modal_cymbal_brush_attack_is_softer) {
  Cymbal m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 0.8f);
  h.p[4] = 0.0f;
  const double stick = probe::peak(slice(render(m, h, 0.2), 0.0, 0.005));
  h.p[4] = 1.0f;
  const double brush = probe::peak(slice(render(m, h, 0.2), 0.0, 0.005));
  CHECK(brush < stick);
}

TEST(drum_modal_cymbal_density_changes_mode_count) {
  Cymbal m;
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 0.5f);
  h.p[1] = 0.0f;
  const std::vector<float> a = render(m, h, 0.2);
  h.p[1] = 1.0f;
  const std::vector<float> b = render(m, h, 0.2);
  CHECK(a != b);
}

// Share of the 200..16000 Hz power (Hann window, 8192 samples) held by the `top` strongest bins.
// A bell is a handful of sustained sines (share near 1); a cymbal is a dense wash (share small).
double topBinShare(const std::vector<float>& x, int top) {
  const int n = (int)x.size();
  const int k0 = (int)(200.0 * n / kSr), k1 = (int)(16000.0 * n / kSr);
  std::vector<float> w((size_t)n);
  for (int i = 0; i < n; ++i)
    w[(size_t)i] = x[(size_t)i] * (0.5f - 0.5f * (float)std::cos(2.0 * 3.14159265358979323846 * i / n));
  std::vector<double> pw;
  double total = 0;
  for (int k = k0; k <= k1; ++k) {
    const double ang = 2.0 * 3.14159265358979323846 * k / n;
    const double cs = std::cos(ang), sn = std::sin(ang);
    double cr = 1.0, ci = 0.0, re = 0.0, im = 0.0;  // rotating phasor
    for (int i = 0; i < n; ++i) {
      re += w[(size_t)i] * cr; im -= w[(size_t)i] * ci;
      const double nr = cr * cs - ci * sn;
      ci = cr * sn + ci * cs; cr = nr;
    }
    pw.push_back(re * re + im * im);
    total += pw.back();
  }
  std::nth_element(pw.begin(), pw.begin() + top, pw.end(), [](double a, double b) { return a > b; });
  double s = 0;
  for (int i = 0; i < top; ++i) s += pw[(size_t)i];
  return total > 0 ? s / total : 1.0;
}

TEST(drum_modal_cymbal_is_not_tonal) {
  Cymbal m;
  HitParams crash = makeHit(0.0f, 0.0f, 0.79f, 2.5f);
  const float pc[8] = {0.6f, 0.8f, 0.0f, 0.3f, 0.0f, 1.0f, 0.5f, 0.5f};
  for (int i = 0; i < 8; ++i) crash.p[i] = pc[i];
  HitParams ride = makeHit(0.0f, 0.0f, 0.79f, 2.0f);
  const float pr[8] = {0.5f, 0.6f, 0.4f, 0.3f, 0.0f, 0.9f, 0.5f, 0.5f};
  for (int i = 0; i < 8; ++i) ride.p[i] = pr[i];
  for (const HitParams* h : {&crash, &ride}) {
    const std::vector<float> x = render(m, *h, 0.3 + 8192.0 / kSr + 0.01);
    const std::vector<float> win(x.begin() + (long)(0.3 * kSr), x.begin() + (long)(0.3 * kSr) + 8192);
    const double share = topBinShare(win, 40);
    std::printf("    top-40-bin share = %.3f\n", share);
    CHECK(share < 0.4);
  }
}

TEST(drum_modal_cymbal_cpu_cost) {
  constexpr int kVoices = 12;
  std::vector<Cymbal> v((size_t)kVoices);
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 2.0f);
  h.p[1] = 1.0f;  // densest
  h.p[5] = 1.0f;  // crash: every mode lives the whole second
  for (int i = 0; i < kVoices; ++i) { h.seed = (uint32_t)(i + 1); v[(size_t)i].start(h); }
  const int n = (int)kSr;
  double acc = 0;
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < n; ++i)
    for (auto& c : v) acc += c.tick();
  const auto t1 = std::chrono::steady_clock::now();
  const double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
  std::printf("    cymbal cost: 12 voices x 1 s = %.1f ms (checksum %g)\n", ms, acc);
  CHECK(std::isfinite(acc));
  CHECK(ms < 200.0);
}
