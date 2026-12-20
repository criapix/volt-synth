#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>
#include "drums/era.h"
#include "drums/models.h"
#include "drums/models_analog.h"
#include "dsp_probe.h"
#include "test.h"

using namespace volt::drums;

namespace {

constexpr float kSr = 48000.0f;

struct Render {
  std::vector<float> y;
  int doneAt = -1;  // sample index at which done() first became true (-1: never within the span)
};

// Render a model until done() or maxSec, whichever comes first.
template <class M>
Render renderHit(const HitParams& h, double maxSec) {
  M m;
  m.start(h);
  Render r;
  const int n = (int)(maxSec * h.sr);
  r.y.reserve(n);
  for (int i = 0; i < n; ++i) {
    r.y.push_back(m.tick());
    if (m.done()) { r.doneAt = i + 1; break; }
  }
  return r;
}

HitParams makeHit(float p, float tune, float vel, float decay) {
  HitParams h;
  h.sr = kSr;
  h.tune = tune;
  h.decay = decay;
  for (float& v : h.p) v = p;
  h.velocity = vel;
  h.seed = 7;
  return h;
}

double rmsRange(const std::vector<float>& y, size_t a, size_t b) {
  if (b > y.size()) b = y.size();
  if (a >= b) return 0.0;
  double s = 0;
  for (size_t i = a; i < b; ++i) s += (double)y[i] * y[i];
  return std::sqrt(s / (double)(b - a));
}

double maxStep(const std::vector<float>& y) {
  double m = 0;
  for (size_t i = 1; i < y.size(); ++i) m = std::fmax(m, std::fabs((double)y[i] - y[i - 1]));
  return m;
}

// The general checks every model must pass, for p = 0, 0.5, 1, tune -12/0/+12, velocity 0.3/1.
template <class M>
void checkModel(const char* name, float decay) {
  const float ps[3] = {0.0f, 0.5f, 1.0f};
  const float tunes[3] = {-12.0f, 0.0f, 12.0f};
  for (float p : ps) {
    for (float tune : tunes) {
      Render loud = renderHit<M>(makeHit(p, tune, 1.0f, decay), decay * 2.0 + 0.2);
      Render soft = renderHit<M>(makeHit(p, tune, 0.3f, decay), decay * 2.0 + 0.2);
      const double pk = probe::peak(loud.y);
      bool ok = true;
      ok &= pk > 0.05;
      ok &= probe::finite(loud.y) && probe::finite(soft.y);
      ok &= pk <= 1.0;
      ok &= loud.doneAt > 0;  // done() within decay*2 + 0.2 s
      if (loud.doneAt > 480) {
        // RMS of the last 10 ms before done is below 1e-3
        ok &= rmsRange(loud.y, loud.doneAt - 480, loud.doneAt) < 1e-3;
      }
      // energy falls: last 50 ms against first 50 ms (of what was rendered, padded to the full span)
      std::vector<float> full = loud.y;
      full.resize((size_t)((decay * 2.0 + 0.2) * kSr), 0.0f);
      const size_t n50 = 2400;
      ok &= rmsRange(full, full.size() - n50, full.size()) < rmsRange(full, 0, n50);
      // velocity 0.3 is quieter than velocity 1
      ok &= probe::rms(soft.y) < probe::rms(loud.y);
      ok &= probe::peak(soft.y) < pk;
      if (!ok) {
        std::printf("    %s failed at p=%g tune=%g decay=%g (peak %g, doneAt %d, finite %d, rms soft %g loud %g)\n",
                    name, p, tune, decay, pk, loud.doneAt, (int)probe::finite(loud.y), probe::rms(soft.y),
                    probe::rms(loud.y));
        CHECK(ok);
        return;
      }
    }
  }
  // accent: finite, still within +-1
  HitParams a = makeHit(0.5f, 0.0f, 1.0f, decay);
  a.accent = true;
  Render ra = renderHit<M>(a, decay * 2.0 + 0.2);
  CHECK(probe::finite(ra.y));
  CHECK(probe::peak(ra.y) <= 1.0);
  Render rn = renderHit<M>(makeHit(0.5f, 0.0f, 1.0f, decay), decay * 2.0 + 0.2);
  CHECK(probe::rms(ra.y) > probe::rms(rn.y));
}

// Two starts 5 ms apart must not make a step bigger than 0.3 between samples (0.3 + 4 dB with accent).
template <class M>
void checkRetrigger(const char* name, bool accent) {
  for (float p : {0.0f, 0.5f, 1.0f}) {
    HitParams h = makeHit(p, 0.0f, 1.0f, 0.5f);
    h.accent = accent;
    M m;
    m.start(h);
    std::vector<float> y;
    for (int i = 0; i < 240; ++i) y.push_back(m.tick());
    h.seed = 99;
    m.start(h);
    for (int i = 0; i < 4800; ++i) y.push_back(m.tick());
    const double limit = accent ? 0.3 * 1.585 : 0.3;  // accent is +4 dB
    const double s = maxStep(y);
    if (!(s <= limit)) std::printf("    %s retrigger step %g at p=%g accent=%d\n", name, s, p, (int)accent);
    CHECK(s <= limit);
  }
}

template <class M>
void checkDeterministic(const char* name) {
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 0.3f);
  Render a = renderHit<M>(h, 0.5);
  Render b = renderHit<M>(h, 0.5);
  bool same = a.y.size() == b.y.size();
  for (size_t i = 0; same && i < a.y.size(); ++i) same = a.y[i] == b.y[i];
  if (!same) std::printf("    %s is not deterministic\n", name);
  CHECK(same);
}

// Interpolated upward zero-crossing frequency over [from, to) samples.
double fundamentalHz(const std::vector<float>& y, size_t from, size_t to, double sr) {
  double first = -1, last = -1;
  int count = 0;
  for (size_t i = std::max<size_t>(from, 1); i < to && i < y.size(); ++i) {
    if (y[i - 1] < 0 && y[i] >= 0) {
      const double t = (double)(i - 1) + (double)(-y[i - 1]) / (double)(y[i] - y[i - 1]);
      if (first < 0) first = t;
      last = t;
      ++count;
    }
  }
  if (count < 2) return 0.0;
  return (count - 1) * sr / (last - first);
}

}  // namespace

// ---- general checks, one test per model -------------------------------------------------------

#define GENERAL_TESTS(Type, tag)                                              \
  TEST(drum_analog_##tag##_general_checks) {                                  \
    checkModel<Type>(#Type, 0.3f);                                            \
    checkModel<Type>(#Type, 0.05f);                                           \
    checkModel<Type>(#Type, 1.5f);                                            \
  }                                                                           \
  TEST(drum_analog_##tag##_retrigger_has_no_step) {                           \
    checkRetrigger<Type>(#Type, false);                                       \
    checkRetrigger<Type>(#Type, true);                                        \
  }                                                                           \
  TEST(drum_analog_##tag##_is_deterministic) { checkDeterministic<Type>(#Type); }

GENERAL_TESTS(Kick808, kick808)
GENERAL_TESTS(Kick909, kick909)
GENERAL_TESTS(SnareAnalog, snare)
GENERAL_TESTS(TomAnalog, tom)
GENERAL_TESTS(Clap, clap)
GENERAL_TESTS(Metal, metal)
GENERAL_TESTS(Cowbell, cowbell)
GENERAL_TESTS(Rim, rim)

TEST(drum_analog_not_done_right_after_start) {
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 0.3f);
  Kick808 a; a.start(h); CHECK(!a.done());
  Kick909 b; b.start(h); CHECK(!b.done());
  SnareAnalog c; c.start(h); CHECK(!c.done());
  TomAnalog d; d.start(h); CHECK(!d.done());
  Clap e; e.start(h); CHECK(!e.done());
  Metal f; f.start(h); CHECK(!f.done());
  Cowbell g; g.start(h); CHECK(!g.done());
  Rim r; r.start(h); CHECK(!r.done());
  // never started: silent and done
  Kick808 z; CHECK(z.done()); CHECK(z.tick() == 0.0f);
}

// ---- pitch --------------------------------------------------------------------------------------

TEST(drum_analog_kick808_fundamental_is_55_hz) {
  for (float p : {0.0f, 0.5f, 1.0f}) {
    Render r = renderHit<Kick808>(makeHit(p, 0.0f, 1.0f, 1.0f), 0.5);
    const double hz = fundamentalHz(r.y, 9600, 19200, kSr);  // 200..400 ms
    if (std::fabs(hz - 55.0) > 4.0) std::printf("    p=%g fundamental %g Hz\n", p, hz);
    CHECK_NEAR(hz, 55.0, 4.0);
    // cross-check with the zero-crossing probe on the same span (coarser, +-5 Hz resolution)
    std::vector<float> seg(r.y.begin() + 9600, r.y.begin() + 19200);
    CHECK_NEAR(probe::zeroCrossHz(seg, kSr), 55.0, 6.0);
  }
}

TEST(drum_analog_kick808_pitch_follows_tune_and_drops_at_the_start) {
  Render up = renderHit<Kick808>(makeHit(0.5f, 12.0f, 1.0f, 1.0f), 0.5);
  CHECK_NEAR(fundamentalHz(up.y, 9600, 19200, kSr), 110.0, 8.0);
  // pitch drop: the first 40 ms are higher than the settled pitch
  Render r = renderHit<Kick808>(makeHit(1.0f, 0.0f, 1.0f, 1.0f), 0.5);
  const double early = fundamentalHz(r.y, 0, 1920, kSr);
  CHECK(early > 70.0);
}

TEST(drum_analog_kick909_settles_near_50_hz) {
  Render r = renderHit<Kick909>(makeHit(0.5f, 0.0f, 1.0f, 1.0f), 0.6);
  const double hz = fundamentalHz(r.y, 12000, 24000, kSr);
  if (std::fabs(hz - 50.0) > 5.0) std::printf("    909 settled at %g Hz\n", hz);
  CHECK_NEAR(hz, 50.0, 5.0);
}

TEST(drum_analog_tom_fundamental_is_100_hz) {
  for (float p : {0.0f, 0.5f, 1.0f}) {
    Render r = renderHit<TomAnalog>(makeHit(p, 0.0f, 1.0f, 1.0f), 0.5);
    const double hz = fundamentalHz(r.y, 9600, 19200, kSr);
    if (std::fabs(hz - 100.0) > 6.0) std::printf("    p=%g tom fundamental %g Hz\n", p, hz);
    CHECK_NEAR(hz, 100.0, 6.0);
  }
}

// ---- character ---------------------------------------------------------------------------------

TEST(drum_analog_decay_parameter_sets_the_length) {
  // A longer decay must ring longer: compare the energy of the 300..400 ms window.
  auto tailEnergy = [](auto tag, float decay) {
    using M = decltype(tag);
    Render r = renderHit<M>(makeHit(0.5f, 0.0f, 1.0f, decay), 0.5);
    r.y.resize(24000, 0.0f);
    return rmsRange(r.y, 14400, 19200);
  };
  CHECK(tailEnergy(Kick808{}, 1.0f) > 10.0 * tailEnergy(Kick808{}, 0.1f) + 1e-6);
  CHECK(tailEnergy(SnareAnalog{}, 1.0f) > 10.0 * tailEnergy(SnareAnalog{}, 0.1f) + 1e-6);
  CHECK(tailEnergy(Metal{}, 1.0f) > 10.0 * tailEnergy(Metal{}, 0.1f) + 1e-6);
  CHECK(tailEnergy(Clap{}, 1.0f) > 10.0 * tailEnergy(Clap{}, 0.1f) + 1e-6);
}

TEST(drum_analog_metal_is_bright) {
  // A hat: most energy above 3 kHz (many zero crossings).
  Render r = renderHit<Metal>(makeHit(0.5f, 0.0f, 1.0f, 0.2f), 0.2);
  CHECK(probe::zeroCrossHz(r.y, kSr) > 2000.0);
}

TEST(drum_analog_clap_has_several_bursts) {
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 0.3f);
  h.p[0] = 1.0f;  // widest spacing
  h.p[1] = 1.0f;  // 5 bursts
  h.p[2] = 0.0f;  // little tail
  Render r = renderHit<Clap>(h, 0.2);
  // count envelope peaks in 1 ms RMS windows
  std::vector<double> env;
  for (size_t i = 0; i + 48 <= r.y.size(); i += 48) env.push_back(rmsRange(r.y, i, i + 48));
  int peaks = 0;
  for (size_t i = 1; i + 1 < env.size(); ++i) {
    if (env[i] > env[i - 1] * 1.3 && env[i] >= env[i + 1] && env[i] > 0.02) ++peaks;
  }
  // not exact (noise), but a multi-burst clap shows more than one rise
  CHECK(peaks >= 2);
}

TEST(drum_analog_noise_depends_on_seed) {
  HitParams a = makeHit(0.5f, 0.0f, 1.0f, 0.2f);
  HitParams b = a;
  b.seed = 12345;
  Render ra = renderHit<Clap>(a, 0.1);
  Render rb = renderHit<Clap>(b, 0.1);
  bool differ = false;
  for (size_t i = 0; i < std::min(ra.y.size(), rb.y.size()); ++i) differ |= ra.y[i] != rb.y[i];
  CHECK(differ);
}

TEST(drum_analog_survives_extreme_parameters) {
  HitParams h = makeHit(1.0f, 24.0f, 1.0f, 8.0f);
  h.accent = true;
  Render a = renderHit<Kick808>(h, 0.3);
  Render b = renderHit<Metal>(h, 0.3);
  Render c = renderHit<Clap>(h, 0.3);
  Render d = renderHit<Rim>(h, 0.3);
  CHECK(probe::finite(a.y) && probe::finite(b.y) && probe::finite(c.y) && probe::finite(d.y));
  CHECK(probe::peak(a.y) <= 1.0 && probe::peak(b.y) <= 1.0 && probe::peak(c.y) <= 1.0 && probe::peak(d.y) <= 1.0);
  h.tune = -24.0f;
  h.decay = 0.01f;
  h.sr = 44100.0f;
  Render e = renderHit<Cowbell>(h, 0.1);
  Render f = renderHit<SnareAnalog>(h, 0.1);
  CHECK(probe::finite(e.y) && probe::finite(f.y));
}

// ---- era stage ---------------------------------------------------------------------------------

TEST(drum_era_defaults_pass_through_exactly) {
  EraStage e;
  e.set(kSr, 48000.0f, 16, false);
  bool same = true;
  for (int i = 0; i < 1000; ++i) {
    const float x = std::sin(0.01f * (float)i) * 0.9f + 0.001f * (float)(i % 7);
    same &= e.process(x) == x;
  }
  CHECK(same);
  // a fresh stage is a pass-through too
  EraStage f;
  CHECK(f.process(0.123f) == 0.123f);
  // rate above the output rate is still a pass-through
  e.set(kSr, 96000.0f, 16, false);
  CHECK(e.process(0.5f) == 0.5f);
}

TEST(drum_era_8_bits_has_at_most_256_levels) {
  EraStage e;
  e.set(kSr, 48000.0f, 8, false);
  std::vector<float> seen;
  for (int i = 0; i < 20000; ++i) {
    const float x = std::sin(0.0137f * (float)i) * 1.2f;  // overshoots: clamp must hold
    const float y = e.process(x);
    CHECK(y >= -1.0f && y <= 1.0f);
    seen.push_back(y);
  }
  std::sort(seen.begin(), seen.end());
  seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
  CHECK(seen.size() <= 256);
  CHECK(seen.size() > 100);
  // values sit on the grid k/128
  bool onGrid = true;
  for (float v : seen) onGrid &= std::fabs(v * 128.0f - std::round(v * 128.0f)) < 1e-4f;
  CHECK(onGrid);
}

TEST(drum_era_4_bits_has_at_most_16_levels) {
  EraStage e;
  e.set(kSr, 48000.0f, 4, false);
  std::vector<float> seen;
  for (int i = 0; i < 5000; ++i) seen.push_back(e.process(std::sin(0.02f * (float)i)));
  std::sort(seen.begin(), seen.end());
  seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
  CHECK(seen.size() <= 16);
}

TEST(drum_era_sample_and_hold_repeats_in_blocks) {
  EraStage e;
  e.set(kSr, 12000.0f, 16, false);
  std::vector<float> y;
  for (int i = 0; i < 400; ++i) y.push_back(e.process(std::sin(0.3f * (float)i) * 0.8f));
  bool blocks = true;
  for (size_t b = 0; b + 4 <= y.size(); b += 4) {
    blocks &= y[b] == y[b + 1] && y[b] == y[b + 2] && y[b] == y[b + 3];
  }
  CHECK(blocks);
  // and it does move between blocks
  CHECK(y[0] != y[4] || y[4] != y[8]);
  // a non-integer ratio still holds: 16 kHz on 48 kHz is blocks of 3
  EraStage g;
  g.set(kSr, 16000.0f, 16, false);
  std::vector<float> z;
  for (int i = 0; i < 300; ++i) z.push_back(g.process(std::sin(0.3f * (float)i) * 0.8f));
  int changes = 0;
  for (size_t i = 1; i < z.size(); ++i) changes += z[i] != z[i - 1];
  CHECK(changes >= 90 && changes <= 101);
}

TEST(drum_era_companding_keeps_small_signals_more_accurately) {
  EraStage plain, law;
  plain.set(kSr, 48000.0f, 8, false);
  law.set(kSr, 48000.0f, 8, true);
  double errPlain = 0, errLaw = 0, sig = 0;
  for (int i = 0; i < 4800; ++i) {
    const float x = 0.01f * std::sin(0.05f * (float)i);  // small signal
    const float a = plain.process(x), b = law.process(x);
    errPlain += (double)(a - x) * (a - x);
    errLaw += (double)(b - x) * (b - x);
    sig += (double)x * x;
  }
  CHECK(errLaw < errPlain * 0.25);
  // and the companded path preserves the waveform: SNR above 20 dB
  CHECK(errLaw < sig * 0.01);
  // loud signals pass within one quantization step of the expander
  EraStage l2;
  l2.set(kSr, 48000.0f, 12, true);
  double worst = 0;
  for (int i = 0; i < 4800; ++i) {
    const float x = 0.9f * std::sin(0.03f * (float)i);
    worst = std::fmax(worst, std::fabs(l2.process(x) - x));
  }
  CHECK(worst < 0.05);
  // zero stays zero
  EraStage z;
  z.set(kSr, 48000.0f, 8, true);
  CHECK(z.process(0.0f) == 0.0f);
}

TEST(drum_era_set_every_block_keeps_the_hold_phase) {
  EraStage e;
  std::vector<float> y;
  for (int i = 0; i < 160; ++i) {
    if (i % 16 == 0) e.set(kSr, 12000.0f, 12, false);  // the engine may call set each block
    y.push_back(e.process(std::sin(0.3f * (float)i) * 0.8f));
  }
  bool blocks = true;
  for (size_t b = 0; b + 4 <= y.size(); b += 4) blocks &= y[b] == y[b + 1] && y[b] == y[b + 3];
  CHECK(blocks);
  // reset makes the next sample a fresh capture, finite always
  e.reset();
  CHECK(std::isfinite(e.process(0.5f)));
  // extreme input stays clamped
  EraStage x;
  x.set(kSr, 8000.0f, 6, true);
  for (int i = 0; i < 100; ++i) {
    const float y2 = x.process(i % 2 ? 50.0f : -50.0f);
    CHECK(std::isfinite(y2) && y2 >= -1.0f && y2 <= 1.0f);
  }
}

// ---- cost ----------------------------------------------------------------------------------------

namespace {
template <class M>
double msFor1s(float decay) {
  M m;
  m.start(makeHit(0.5f, 0.0f, 1.0f, decay));
  volatile float sink = 0.0f;
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < 48000; ++i) sink = sink + m.tick();
  const auto t1 = std::chrono::steady_clock::now();
  return std::chrono::duration<double, std::milli>(t1 - t0).count();
}
}  // namespace

TEST(drum_analog_cost_of_one_second_per_model) {
  const double k8 = msFor1s<Kick808>(8.0f), k9 = msFor1s<Kick909>(8.0f), sn = msFor1s<SnareAnalog>(8.0f);
  const double tm = msFor1s<TomAnalog>(8.0f), cl = msFor1s<Clap>(8.0f), mt = msFor1s<Metal>(8.0f);
  const double cb = msFor1s<Cowbell>(8.0f), rm = msFor1s<Rim>(8.0f);
  std::printf("    ms per 1 s of audio: kick808 %.2f kick909 %.2f snare %.2f tom %.2f clap %.2f metal %.2f cowbell %.2f rim %.2f\n",
              k8, k9, sn, tm, cl, mt, cb, rm);
  // Generous ceiling (a 5% core budget for 12 voices is about 4 ms per voice-second); only a
  // runaway cost fails the test.
  CHECK(k8 + k9 + sn + tm + cl + mt + cb + rm < 100.0);
}
