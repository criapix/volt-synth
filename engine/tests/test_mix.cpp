// The 3-bus mixer (Engine::postMix / mixState): global gain per bus (0 synth, 1 drums, 2 accompaniment).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
#include "accomp/accomp.h"
#include "drums/drum_machine.h"
#include "drums/style.h"
#include "engine.h"
#include "rig.h"
#include "test.h"

using namespace volt;

namespace {

// Same one-bar tonal style as the accompaniment e2e tests: kick on the beats, bass/chord/pad tracks.
std::unique_ptr<drums::Style> mixStyle() {
  using namespace drums;
  auto st = std::make_unique<Style>();
  st->barSteps = 16;
  st->serial = 3;
  for (int part : {(int)kPartA, (int)kPartFillAA}) {
    Pattern& p = st->parts[part];
    p.length = 16; p.stepsPerBeat = 4; p.swing = 50; p.trackCount = 1;
    p.tracks[0].voice = 0; p.tracks[0].length = 16;
    for (int i = 0; i < 16; i += 4) p.tracks[0].steps[i].on = 1;
    st->has[part] = true;
    TonalTrack& b = st->tonal[part][kLayerBass];
    TonalTrack& c = st->tonal[part][kLayerChord];
    TonalTrack& d = st->tonal[part][kLayerPad];
    b.length = c.length = d.length = 16;
    for (int i = 0; i < 16; i += 4) { b.steps[i].kind = kTonNote; b.steps[i].degree = 1; }
    for (int i = 2; i < 16; i += 4) c.steps[i].kind = kTonNote;
    d.steps[0].kind = kTonHold;
  }
  return st;
}

// Drums playing, SPLIT chord (the three layers sound) and a synth note above the split: every bus is active.
struct Mix {
  Engine e;
  float buf[2 * 96];
  int32_t peak[kMixBuses] = {0, 0, 0};

  Mix() {
    e.setSampleRate(48000.0f);
    auto s = mixStyle();
    std::vector<int32_t> v(drums::styleInts(*s));
    drums::encodeStyle(*s, v.data());
    CHECK(e.postStyle(v.data(), (int)v.size(), false));
    const std::vector<float> patch = defaultPatch();
    for (int l = 0; l < drums::kLayers; ++l) CHECK(e.postLayerPatch(l, patch.data(), (int)patch.size()));
    e.post({Event::DrumBpm, 0, 120.0f});
    e.post({Event::AccompCmd, accomp::kAccMode, (float)accomp::kSplit});
    e.post({Event::DrumArr, drums::kCmdSync, 0.0f});  // the first chord starts the drums
    run(0.05);
  }
  void start() {
    for (int n : {36, 40, 43}) e.post({Event::NoteOn, n, 0.8f});  // the chord (starts the drums)
    e.post({Event::NoteOn, 76, 0.8f});                            // the synth, above the split
  }
  void run(double seconds) {
    for (int i = 0; i < (int)(seconds * 48000.0 / 96.0); ++i) { e.render(buf, 96); track(); }
  }
  void track() {
    int32_t m[kMixStateInts];
    e.mixState(m);
    for (int b = 0; b < kMixBuses; ++b) if (m[b] > peak[b]) peak[b] = m[b];
  }
  void clearPeaks() { for (int& p : peak) p = 0; }
};

}  // namespace

TEST(mix_defaults_leave_the_output_bit_identical) {
  Mix a, b;
  for (int bus = 0; bus < kMixBuses; ++bus) CHECK(b.e.postMix(bus, 1.0f));
  a.start(); b.start();
  bool same = true;
  for (int i = 0; i < 400; ++i) {
    a.e.render(a.buf, 96); b.e.render(b.buf, 96);
    if (std::memcmp(a.buf, b.buf, sizeof(a.buf)) != 0) same = false;
  }
  CHECK(same);
}

TEST(mix_state_reports_active_buses_and_zero_for_silent_ones) {
  Mix idle;
  idle.run(0.2);
  for (int b = 0; b < kMixBuses; ++b) CHECK(idle.peak[b] == 0);
  Mix r;
  r.start();
  r.run(1.5);
  for (int b = 0; b < kMixBuses; ++b) { CHECK(r.peak[b] > 0); CHECK(r.peak[b] <= 4000); }
  // Only the synth: drums and accompaniment read 0.
  Mix s;
  s.e.post({Event::NoteOn, 76, 0.8f});
  s.run(0.5);
  CHECK(s.peak[kMixSynth] > 0);
  CHECK(s.peak[kMixDrums] == 0);
  CHECK(s.peak[kMixAccomp] == 0);
}

TEST(mix_gain_zero_silences_exactly_that_bus) {
  for (int zero = 0; zero < kMixBuses; ++zero) {
    Mix r;
    r.start();
    r.run(0.5);
    CHECK(r.e.postMix(zero, 0.0f));
    r.run(0.5);  // the smoothing settles (about 90 blocks)
    r.clearPeaks();
    r.run(1.5);
    for (int b = 0; b < kMixBuses; ++b) {
      if (b == zero) CHECK(r.peak[b] == 0);
      else CHECK(r.peak[b] > 0);
    }
  }
}

TEST(mix_gain_two_roughly_doubles_the_bus_peak) {
  for (int bus = 0; bus < kMixBuses; ++bus) {
    Mix base, loud;
    CHECK(loud.e.postMix(bus, 2.0f));
    base.start(); loud.start();
    base.run(0.3); loud.run(0.3);  // let the gain settle in `loud`, the same time in `base`
    base.clearPeaks(); loud.clearPeaks();
    base.run(1.5); loud.run(1.5);
    CHECK(base.peak[bus] > 50);
    const double ratio = (double)loud.peak[bus] / (double)base.peak[bus];
    CHECK(ratio > 1.8 && ratio < 2.2);
    for (int b = 0; b < kMixBuses; ++b) if (b != bus) CHECK(loud.peak[b] == base.peak[b]);  // the others untouched
  }
}

TEST(mix_out_of_range_bus_is_ignored_and_gain_is_clamped) {
  Mix base, r;
  CHECK(r.e.postMix(-1, 0.0f));
  CHECK(r.e.postMix(kMixBuses, 0.0f));
  CHECK(r.e.postMix(99, 0.0f));
  base.start(); r.start();
  bool same = true;
  for (int i = 0; i < 200; ++i) {
    base.e.render(base.buf, 96); r.e.render(r.buf, 96);
    if (std::memcmp(base.buf, r.buf, sizeof(base.buf)) != 0) same = false;
  }
  CHECK(same);
  // 100 clamps to 4: the same as posting 4 (settle first, then compare).
  Mix four, huge, neg, zero;
  CHECK(four.e.postMix(kMixSynth, 4.0f));
  CHECK(huge.e.postMix(kMixSynth, 100.0f));
  CHECK(neg.e.postMix(kMixSynth, -3.0f));
  CHECK(zero.e.postMix(kMixSynth, 0.0f));
  for (Mix* m : {&four, &huge, &neg, &zero}) { m->e.post({Event::NoteOn, 76, 0.8f}); m->run(0.6); m->clearPeaks(); m->run(0.5); }
  CHECK(four.peak[kMixSynth] > 0);
  CHECK(huge.peak[kMixSynth] == four.peak[kMixSynth]);
  CHECK(neg.peak[kMixSynth] == 0);  // negative clamps to 0
  CHECK(zero.peak[kMixSynth] == 0);
}

TEST(mix_gain_changes_do_not_click) {
  // A synth note held while the gain jumps 1 -> 0 -> 4 -> 1. The oscillator has its own steps (a saw's reset), so the
  // reference is the largest sample-to-sample step of the same note at a steady gain 4 (the worst case): ramping
  // through the gains must not exceed it.
  auto worstStep = [](float startGain, const float* targets, int nTargets) {
    Engine e;
    e.setSampleRate(48000.0f);
    if (startGain != 1.0f) e.postMix(kMixSynth, startGain);
    e.post({Event::NoteOn, 69, 0.8f});
    float buf[2 * 16];
    for (int i = 0; i < 400; ++i) e.render(buf, 16);
    float prev = buf[2 * 15];
    float worst = 0.0f;
    for (int t = 0; t < nTargets; ++t) {
      e.postMix(kMixSynth, targets[t]);
      for (int i = 0; i < 300; ++i) {
        e.render(buf, 16);
        for (int k = 0; k < 16; ++k) {
          const float d = std::fabs(buf[2 * k] - prev);
          if (d > worst) worst = d;
          prev = buf[2 * k];
        }
      }
    }
    return worst;
  };
  const float steady[] = {4.0f};
  const float ramps[] = {0.0f, 4.0f, 1.0f, 0.0f, 4.0f};
  const float ref = worstStep(4.0f, steady, 1);
  const float got = worstStep(1.0f, ramps, 5);
  std::printf("    click test: steady gain-4 worst step %.4f, ramped %.4f\n", ref, got);
  CHECK(got <= ref * 1.1f);
}
