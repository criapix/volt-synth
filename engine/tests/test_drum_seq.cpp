#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>
#include "drums/pattern.h"
#include "drums/sequencer.h"
#include "test.h"

using namespace volt;
using namespace volt::drums;

namespace {

constexpr float kSr = 48000.0f;

struct Got {
  int64_t at;  // absolute sample
  int track, voice;
  float vel;
  bool accent;
};

// Drives the sequencer exactly like the engine does: 16-sample chunks. Checks the contract on every
// call (offsets inside [0, n), time order) and collects hits with absolute sample positions.
struct Run {
  Sequencer seq;
  int64_t pos = 0;
  std::vector<Got> got;
  bool orderOk = true, rangeOk = true;

  Run(float bpm = 120.0f) {
    seq.setSampleRate(kSr);
    seq.setBpm(bpm);
    seq.setSeed(12345);
  }
  void step(int n = 16) {
    SeqHit h[Sequencer::kMaxHits];
    const int c = seq.advance(n, h, Sequencer::kMaxHits);
    int prev = -1;
    for (int i = 0; i < c; ++i) {
      if (h[i].offset < 0 || h[i].offset >= n) rangeOk = false;
      if (h[i].offset < prev) orderOk = false;
      prev = h[i].offset;
      got.push_back({pos + h[i].offset, h[i].track, h[i].voice, h[i].velocity, h[i].accent});
    }
    pos += n;
  }
  void until(int64_t samples) { while (pos < samples) step(); }
};

Pattern makePattern(int tracks, int length = 16) {
  Pattern p;
  p.length = (uint8_t)length;
  p.trackCount = (uint8_t)tracks;
  for (int t = 0; t < tracks; ++t) {
    p.tracks[t].kind = kDrumTrack;
    p.tracks[t].voice = (uint8_t)t;
    p.tracks[t].length = (uint8_t)length;
  }
  return p;
}

void allOn(Pattern& p, int t) {
  for (int i = 0; i < kMaxSteps; ++i) p.tracks[t].steps[i].on = 1;
}

int64_t rnd(double x) { return (int64_t)std::floor(x + 0.5); }

std::vector<Got> ofTrack(const std::vector<Got>& g, int t) {
  std::vector<Got> r;
  for (const Got& x : g) if (x.track == t) r.push_back(x);
  return r;
}

}  // namespace

TEST(seq_steps_land_on_exact_samples_at_60_120_240_bpm) {
  for (float bpm : {60.0f, 120.0f, 240.0f, 137.0f}) {
    Run r(bpm);
    Pattern p = makePattern(1);
    allOn(p, 0);
    r.seq.setPattern(p);
    r.seq.start();
    const double sps = r.seq.samplesPerStep();
    CHECK_NEAR(sps, 60.0 * 48000.0 / bpm / 4.0, 1e-9);
    r.until(rnd(15 * sps) + 200);
    const std::vector<Got> h = ofTrack(r.got, 0);
    CHECK(h.size() >= 16);
    for (int k = 0; k < 16 && k < (int)h.size(); ++k) CHECK(h[k].at == rnd(k * sps));
    CHECK(r.orderOk && r.rangeOk);
    CHECK(h.size() > 0 && h[0].at == 0);  // step 0 lands at offset 0 of the first advance
  }
}

TEST(seq_swing_delays_odd_steps) {
  Run r;
  Pattern p = makePattern(1);
  allOn(p, 0);
  p.swing = 66;
  r.seq.setPattern(p);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until(rnd(8 * sps));
  const std::vector<Got> h = ofTrack(r.got, 0);
  CHECK(h.size() >= 8);
  for (int k = 0; k < 8 && k < (int)h.size(); ++k) {
    const double expect = (k & 1) ? sps * (k + 0.32) : sps * k;
    CHECK_NEAR((double)h[k].at, (double)rnd(expect), 1.0);
  }
  CHECK(h.size() > 1 && h[1].at == rnd(sps * 1.32));
  CHECK(r.orderOk && r.rangeOk);
}

TEST(seq_micro_moves_steps_both_ways) {
  Run r;
  Pattern p = makePattern(1);
  p.tracks[0].steps[0].on = 1;  p.tracks[0].steps[0].micro = -25;
  p.tracks[0].steps[4].on = 1;  p.tracks[0].steps[4].micro = 25;
  p.tracks[0].steps[8].on = 1;  p.tracks[0].steps[8].micro = -25;
  r.seq.setPattern(p);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();  // 6000
  r.until(rnd(16 * sps) + 2000);
  const std::vector<Got> h = ofTrack(r.got, 0);
  CHECK(h.size() >= 4);
  if (h.size() >= 4) {
    CHECK(h[0].at == 0);                         // -25 % on the very first step: cannot go before the start
    CHECK(h[1].at == rnd(4 * sps + 0.25 * sps)); // later
    CHECK(h[2].at == rnd(8 * sps - 0.25 * sps)); // earlier
    CHECK(h[3].at == rnd(16 * sps - 0.25 * sps)); // step 0 of the 2nd bar, announced by the look-ahead
  }
  CHECK(r.orderOk && r.rangeOk);
}

TEST(seq_ratchet_and_flam_counts_and_times) {
  Run r;
  Pattern p = makePattern(1);
  p.tracks[0].steps[0].on = 1;  p.tracks[0].steps[0].ratchet = 3;  p.tracks[0].steps[0].velocity = 100;
  p.tracks[0].steps[4].on = 1;  p.tracks[0].steps[4].flam = 1;     p.tracks[0].steps[4].velocity = 80;
  p.tracks[0].steps[8].on = 1;  p.tracks[0].steps[8].flam = 1;  p.tracks[0].steps[8].ratchet = 2;
  p.tracks[0].steps[8].accent = 1;
  r.seq.setPattern(p);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();  // 6000
  const int64_t grace = rnd(0.020 * kSr);     // 960
  r.until(rnd(12 * sps));
  const std::vector<Got> h = ofTrack(r.got, 0);
  CHECK(h.size() == 3 + 2 + 3);
  if (h.size() == 8) {
    for (int i = 0; i < 3; ++i) {
      CHECK(h[i].at == rnd(i * sps / 3.0));
      CHECK_NEAR(h[i].vel, 100.0 / 127.0, 1e-6);
    }
    CHECK(h[3].at == rnd(4 * sps) - grace);
    CHECK_NEAR(h[3].vel, 0.5 * 80.0 / 127.0, 1e-6);
    CHECK(h[4].at == rnd(4 * sps));
    CHECK_NEAR(h[4].vel, 80.0 / 127.0, 1e-6);
    CHECK(h[5].at == rnd(8 * sps) - grace);
    CHECK(h[6].at == rnd(8 * sps));
    CHECK(h[7].at == rnd(8 * sps + sps / 2.0));
    CHECK(h[6].accent && h[7].accent);
  }
  CHECK(r.orderOk && r.rangeOk);
}

TEST(seq_probability_half_is_about_half) {
  Run r(240.0f);
  r.seq.setSeed(987654321u);
  Pattern p = makePattern(1, 1);  // one step per bar: 10 000 bars = 10 000 rolls
  p.tracks[0].steps[0].on = 1;
  p.tracks[0].steps[0].probability = 50;
  r.seq.setPattern(p);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until((int64_t)(10000 * sps) - 100);
  const double frac = (double)r.got.size() / 10000.0;
  CHECK(frac > 0.45 && frac < 0.55);

  // probability 0 never plays, 100 always plays
  Run z;
  Pattern q = makePattern(1, 1);
  q.tracks[0].steps[0].on = 1;
  q.tracks[0].steps[0].probability = 0;
  z.seq.setPattern(q);
  z.seq.start();
  z.until(48000 * 10);
  CHECK(z.got.empty());
}

TEST(seq_polyrhythm_16_and_12_realign_at_48) {
  Run r;
  Pattern p = makePattern(2, 16);
  p.tracks[0].length = 16;
  p.tracks[1].length = 12;
  p.tracks[0].steps[0].on = 1;
  p.tracks[1].steps[0].on = 1;
  r.seq.setPattern(p);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until(rnd(48.5 * sps));
  const std::vector<Got> a = ofTrack(r.got, 0), b = ofTrack(r.got, 1);
  CHECK(a.size() == 4);  // steps 0, 16, 32, 48
  CHECK(b.size() == 5);  // steps 0, 12, 24, 36, 48
  for (size_t i = 0; i < a.size(); ++i) CHECK(a[i].at == rnd(16.0 * i * sps));
  for (size_t i = 0; i < b.size(); ++i) CHECK(b[i].at == rnd(12.0 * i * sps));
  int coincide = 0;
  for (const Got& x : a) for (const Got& y : b) if (x.at == y.at) ++coincide;
  CHECK(coincide == 2);  // only at 0 and 48

  CHECK(r.seq.globalStep() == 0);  // the step inside the part (a 16-step bar); the tracks wrap the run counter (48)
  CHECK(r.seq.trackStep(0) == 0);
  CHECK(r.seq.trackStep(1) == 0);
  Run s;
  s.seq.setPattern(p);
  s.seq.start();
  s.until(rnd(20.5 * sps));
  CHECK(s.seq.globalStep() == 4);
  CHECK(s.seq.trackStep(0) == 4);
  CHECK(s.seq.trackStep(1) == 8);
  CHECK(s.seq.trackStep(5) == -1);
}

TEST(seq_queue_pattern_switches_at_bar_end) {
  Run r;
  Pattern a = makePattern(1, 4);
  allOn(a, 0);
  a.tracks[0].voice = 0;
  Pattern b = makePattern(1, 8);
  allOn(b, 0);
  b.tracks[0].voice = 5;
  r.seq.setPattern(a);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until(rnd(1.5 * sps));
  r.seq.queuePattern(b);
  CHECK(r.seq.pattern().length == 4);  // not yet: the bar is still running
  r.until(rnd(12 * sps));
  const std::vector<Got> h = ofTrack(r.got, 0);
  CHECK(h.size() >= 12);
  for (int k = 0; k < 4 && k < (int)h.size(); ++k) CHECK(h[k].voice == 0);
  for (int k = 4; k < 12 && k < (int)h.size(); ++k) {
    CHECK(h[k].voice == 5);
    CHECK(h[k].at == rnd(k * sps));
  }
  CHECK(r.seq.pattern().length == 8);

  // the new pattern starts from its step 0, and its own bar ends after 8 steps
  Run s;
  s.seq.setPattern(a);
  s.seq.start();
  s.until(rnd(1.5 * sps));
  s.seq.queuePattern(b);
  s.until(rnd(4.2 * sps));
  CHECK(s.seq.globalStep() == 0);

  // stopped: switches at once
  Run z;
  z.seq.setPattern(a);
  z.seq.queuePattern(b);
  CHECK(z.seq.pattern().length == 8);
}

TEST(seq_set_pattern_keeps_position) {
  Run r;
  Pattern a = makePattern(1, 16);
  allOn(a, 0);
  a.tracks[0].voice = 0;
  Pattern b = a;
  b.tracks[0].voice = 7;
  r.seq.setPattern(a);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until(rnd(5.5 * sps));
  const int before = r.seq.globalStep();
  CHECK(before == 5);
  r.seq.setPattern(b);
  CHECK(r.seq.globalStep() == before);
  r.until(rnd(9.5 * sps));
  const std::vector<Got> h = ofTrack(r.got, 0);
  CHECK(h.size() >= 9);
  // no restart: the hits stay on the original grid; steps already announced may keep the old voice,
  // but every step from 7 on must come from the new pattern
  for (int k = 0; k < (int)h.size() && k < 10; ++k) {
    CHECK(h[k].at == rnd(k * sps));
    if (k >= 7) CHECK(h[k].voice == 7);
    if (k <= 5) CHECK(h[k].voice == 0);
  }
}

TEST(seq_mute_and_solo) {
  auto voices = [](Pattern p) {
    Run r;
    r.seq.setPattern(p);
    r.seq.start();
    r.until(rnd(4 * r.seq.samplesPerStep()) - 20);
    int seen[16] = {0};
    for (const Got& g : r.got) ++seen[g.track];
    return std::vector<int>(seen, seen + 4);
  };
  Pattern p = makePattern(3, 16);
  for (int t = 0; t < 3; ++t) allOn(p, t);
  std::vector<int> v = voices(p);
  CHECK(v[0] == 4 && v[1] == 4 && v[2] == 4);

  p.tracks[0].mute = 1;
  v = voices(p);
  CHECK(v[0] == 0 && v[1] == 4 && v[2] == 4);

  p.tracks[0].mute = 0;
  p.tracks[1].solo = 1;
  v = voices(p);
  CHECK(v[0] == 0 && v[1] == 4 && v[2] == 0);

  p.tracks[2].solo = 1;
  p.tracks[2].mute = 1;  // solo and mute together: mute wins
  v = voices(p);
  CHECK(v[0] == 0 && v[1] == 4 && v[2] == 0);

  // note tracks never play
  Pattern n = makePattern(2, 16);
  for (int t = 0; t < 2; ++t) allOn(n, t);
  n.tracks[1].kind = kNoteTrack;
  v = voices(n);
  CHECK(v[0] == 4 && v[1] == 0);
}

TEST(seq_triplet_mode_step_length) {
  Run r;
  Pattern p = makePattern(1, 12);
  p.stepsPerBeat = 3;
  p.swing = 66;  // swing is a 4-steps-per-beat feature: ignored here
  allOn(p, 0);
  r.seq.setPattern(p);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  CHECK_NEAR(sps, 60.0 * 48000.0 / 120.0 / 3.0, 1e-9);  // 8000
  r.until(rnd(8 * sps));
  const std::vector<Got> h = ofTrack(r.got, 0);
  CHECK(h.size() >= 8);
  for (int k = 0; k < 8 && k < (int)h.size(); ++k) CHECK(h[k].at == rnd(k * sps));
}

TEST(seq_bpm_change_mid_step_has_no_jump) {
  Run r(120.0f);
  Pattern p = makePattern(1);
  allOn(p, 0);
  r.seq.setPattern(p);
  r.seq.start();
  r.until(9008);  // 6000 per step: 9008 is 50.13 % into step 1
  const int64_t now = r.pos;
  r.seq.setBpm(240.0f);  // steps become 3000 samples long
  CHECK_NEAR(r.seq.samplesPerStep(), 3000.0, 1e-9);
  r.until(30000);
  const std::vector<Got> h = ofTrack(r.got, 0);
  CHECK(h.size() >= 6);
  if (h.size() >= 6) {
    CHECK(h[0].at == 0);
    CHECK(h[1].at == 6000);
    // the rest of step 1 shrinks proportionally: no jump, no repeat
    const double boundary = now + (12000.0 - now) * 0.5;
    CHECK_NEAR((double)h[2].at, boundary, 1.0);
    for (size_t k = 3; k < h.size(); ++k) CHECK_NEAR((double)(h[k].at - h[k - 1].at), 3000.0, 1.0);
  }
  CHECK(r.orderOk && r.rangeOk);

  // slowing down is symmetric
  Run s(240.0f);
  s.seq.setPattern(p);
  s.seq.start();
  s.until(1504);  // half of step 0 (3000)
  s.seq.setBpm(120.0f);
  s.until(20000);
  const std::vector<Got> g = ofTrack(s.got, 0);
  CHECK(g.size() >= 3);
  if (g.size() >= 3) {
    CHECK_NEAR((double)g[1].at, 1504.0 + (3000.0 - 1504.0) * 2.0, 1.0);
    CHECK_NEAR((double)(g[2].at - g[1].at), 6000.0, 1.0);
  }
}

TEST(seq_stop_silences_and_reports_minus_one) {
  Run r;
  Pattern p = makePattern(1);
  allOn(p, 0);
  r.seq.setPattern(p);
  CHECK(r.seq.globalStep() == -1);
  r.seq.start();
  r.until(10000);
  CHECK(r.seq.playing());
  CHECK(r.seq.globalStep() >= 0);
  r.seq.stop();
  const size_t n = r.got.size();
  r.until(r.pos + 48000);
  CHECK(r.got.size() == n);
  CHECK(r.seq.globalStep() == -1);
  CHECK(r.seq.trackStep(0) == -1);
  // start again: from step 0 at offset 0
  r.seq.start();
  const int64_t at = r.pos;
  r.step();
  CHECK(r.got.size() == n + 1 && r.got.back().at == at);
}

TEST(seq_stop_applies_a_pending_queued_switch) {
  Run r;
  Pattern a = makePattern(1), b = makePattern(1);
  a.tracks[0].voice = 1; b.tracks[0].voice = 2;
  allOn(a, 0); allOn(b, 0);
  r.seq.setPattern(a);
  r.seq.start();
  r.until(10000);
  r.seq.queuePattern(b);
  CHECK(r.seq.hasQueued());
  r.seq.stop();
  CHECK(!r.seq.hasQueued());
  r.seq.start();
  const size_t n = r.got.size();
  r.step();
  CHECK(r.got.size() == n + 1 && r.got.back().voice == 2);
}

TEST(seq_worst_case_pattern_loses_no_hit) {
  // 16 tracks, ratchet 4 + flam + micro +50 % at 240 BPM (3000 samples a step): 80 hits per step.
  Run r(240.0f);
  Pattern p = makePattern(16);
  for (int t = 0; t < 16; ++t) {
    allOn(p, t);
    for (int i = 0; i < kMaxSteps; ++i) { p.tracks[t].steps[i].ratchet = 4; p.tracks[t].steps[i].flam = 1; p.tracks[t].steps[i].micro = 50; }
  }
  r.seq.setPattern(p);
  r.seq.start();
  const int64_t T = 3000 * 400 + 1600;
  r.until(T);
  int64_t expect = 0;
  for (int i = 0; i < 1000; ++i) {
    const int64_t base = 3000LL * i + 1500;
    if (base - 960 < r.pos) ++expect;
    for (int k = 0; k < 4; ++k) if (base + 750LL * k < r.pos) ++expect;
  }
  CHECK((int64_t)r.got.size() == expect * 16);
  CHECK(r.orderOk && r.rangeOk);
}

TEST(seq_non_finite_bpm_is_ignored) {
  Run r;
  Pattern p = makePattern(1);
  allOn(p, 0);
  r.seq.setPattern(p);
  r.seq.setBpm(NAN);
  r.seq.setBpm(INFINITY);
  CHECK_NEAR(r.seq.bpm(), 120.0, 1e-6);
  r.seq.start();
  r.until(12000);  // must return
  CHECK(r.got.size() >= 2);
}

// ---------------------------------------------------------------------------------------------------------
// Steps reported to the accompaniment (StepTick; acomp design 7.5)

namespace {

// A style whose 8 parts all have `len` steps and one kick on step 0. Every part's bass track carries a marker:
// step 0 is a note whose degree is `marker` (1..9), so a tick says which part and which style it came from.
std::unique_ptr<Style> tickStyle(int marker, int len = 16, bool partMarkers = false) {
  auto s = std::make_unique<Style>();
  s->barSteps = 16;
  for (int p = 0; p < kParts; ++p) {
    Pattern& pat = s->parts[p];
    pat.length = (uint8_t)len; pat.trackCount = 1; pat.stepsPerBeat = 4; pat.swing = 50;
    pat.tracks[0].voice = 0; pat.tracks[0].length = (uint8_t)len;
    pat.tracks[0].steps[0].on = 1;
    s->has[p] = true;
    TonalTrack& b = s->tonal[p][kLayerBass];
    b.length = (uint8_t)len;
    b.steps[0].kind = kTonNote;
    b.steps[0].degree = (uint8_t)(partMarkers ? p + 1 : marker);
  }
  return s;
}

struct TickGot {
  int64_t at;
  StepTick tk;
  int bassDegree;  // tonal[bass].steps[0].degree read when the tick was handed out
};

struct TickRun {
  Sequencer seq;
  int64_t pos = 0;
  std::vector<TickGot> got;
  bool rangeOk = true, orderOk = true, tonalOk = true;
  TickRun(float bpm = 120.0f) { seq.setSampleRate(kSr); seq.setBpm(bpm); seq.setSeed(7); }
  void step(int n = 16) {
    SeqHit h[Sequencer::kMaxHits];
    seq.advance(n, h, Sequencer::kMaxHits);
    StepTick tk[Sequencer::kMaxTicks];
    const int c = seq.ticks(tk, Sequencer::kMaxTicks);
    int prev = -1;
    for (int i = 0; i < c; ++i) {
      if (tk[i].offset < 0 || tk[i].offset >= n) rangeOk = false;
      if (tk[i].offset < prev) orderOk = false;
      prev = tk[i].offset;
      if (!tk[i].tonal) tonalOk = false;
      got.push_back({pos + tk[i].offset, tk[i], tk[i].tonal ? tk[i].tonal[kLayerBass].steps[0].degree : -1});
    }
    pos += n;
  }
  void until(int64_t samples) { while (pos < samples) step(); }
};

}  // namespace

TEST(seq_tick_one_per_step_at_the_exact_sample) {
  for (float bpm : {60.0f, 120.0f, 240.0f, 137.0f}) {
    TickRun r(bpm);
    r.seq.setStyle(*tickStyle(3));
    r.seq.start();
    const double sps = r.seq.samplesPerStep();
    r.until(rnd(40 * sps) + 100);
    CHECK(r.got.size() >= 40);
    for (int k = 0; k < 40 && k < (int)r.got.size(); ++k) {
      const StepTick& t = r.got[k].tk;
      CHECK(r.got[k].at == rnd(k * sps));
      CHECK(t.part == kPartA && t.step == k % 16 && t.run == k);
      CHECK(t.stepsPerBeat == 4 && t.barSteps == 16 && t.changeMask == 0 && !t.sevenths);
      CHECK(r.got[k].bassDegree == 3);
    }
    CHECK(r.got.size() <= 42);
    CHECK(r.rangeOk && r.orderOk && r.tonalOk);
  }
}

TEST(seq_tick_carries_the_style_fields) {
  TickRun r;
  auto s = tickStyle(2);
  s->changeMask = 0b0101;
  s->sevenths = true;
  s->barSteps = 12;
  for (int p = 0; p < kParts; ++p) s->parts[p].stepsPerBeat = 3;
  r.seq.setStyle(*s);
  r.seq.start();
  r.until(30000);
  CHECK(r.got.size() > 3);
  for (const TickGot& g : r.got) {
    CHECK(g.tk.changeMask == 0b0101 && g.tk.sevenths && g.tk.barSteps == 12 && g.tk.stepsPerBeat == 3);
  }
  // 3 steps per beat: 120 BPM -> 8000 samples a step
  CHECK(r.got.size() > 2 && r.got[2].at == 16000);
}

TEST(seq_tick_swing_moves_the_odd_ticks_only) {
  TickRun r;
  auto s = tickStyle(1);
  for (int p = 0; p < kParts; ++p) s->parts[p].swing = 66;
  r.seq.setStyle(*s);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until(rnd(10 * sps));
  CHECK(r.got.size() >= 9);
  for (int k = 0; k < 9 && k < (int)r.got.size(); ++k) {
    const double expect = (k & 1) ? sps * (k + 0.32) : sps * k;
    CHECK(r.got[k].at == rnd(expect));
  }
  CHECK(r.rangeOk && r.orderOk);
}

TEST(seq_tick_ignores_mute_solo_micro_and_probability) {
  TickRun r;
  auto s = tickStyle(1);
  for (int p = 0; p < kParts; ++p) {
    s->parts[p].tracks[0].mute = 1;
    s->parts[p].tracks[0].steps[0].micro = 40;
    s->parts[p].tracks[0].steps[0].probability = 0;
  }
  r.seq.setStyle(*s);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until(rnd(16 * sps));
  CHECK(r.got.size() >= 16);
  for (int k = 0; k < 16 && k < (int)r.got.size(); ++k) CHECK(r.got[k].at == rnd(k * sps));
}

TEST(seq_tick_fills_and_final_report_their_part) {
  TickRun r;
  r.seq.setStyle(*tickStyle(1, 16, true));
  r.seq.arranger().command(kCmdIntro, false);  // arm the intro
  r.seq.start();
  const double bar = 16 * r.seq.samplesPerStep();
  auto runTo = [&](double t) { r.until(rnd(t)); };
  const double sps = r.seq.samplesPerStep();
  runTo(3.0 * bar - 1.5 * sps);           // intro, 2 bars of A; commands go in just before the bar line they are meant for
  r.seq.arranger().command(kCmdB, true);  // the fill A->B, then B
  runTo(7.0 * bar - 1.5 * sps);
  r.seq.arranger().command(kCmdFinal, true);
  for (int i = 0; i < 6 * 3000 && r.seq.playing(); ++i) r.step();

  std::vector<int> order;  // part of each tick, run-length compressed
  int count[kParts] = {};
  for (const TickGot& g : r.got) {
    CHECK(g.bassDegree == g.tk.part + 1);  // the tonal tracks are the part's own
    if (order.empty() || order.back() != g.tk.part) order.push_back(g.tk.part);
    ++count[g.tk.part];
  }
  CHECK(order.size() >= 5);
  if (order.size() >= 5) {
    CHECK(order[0] == kPartIntro && order[1] == kPartA && order[2] == kPartFillAB && order[3] == kPartB);
    CHECK(order.back() == kPartFinal);
  }
  CHECK(count[kPartIntro] == 16 && count[kPartFillAB] == 16 && count[kPartFinal] == 16);
  // a part's ticks start at step 0 / run 0
  for (size_t i = 0; i < r.got.size(); ++i)
    if (i == 0 || r.got[i].tk.part != r.got[i - 1].tk.part) CHECK(r.got[i].tk.step == 0 && r.got[i].tk.run == 0);
  CHECK(!r.seq.playing());
}

TEST(seq_tick_a_bar_end_style_switch_ticks_the_new_style) {
  TickRun r;
  r.seq.setStyle(*tickStyle(1));
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until(rnd(5 * sps) + 10);  // mid bar
  r.seq.queueStyle(*tickStyle(2));
  r.until(rnd(40 * sps));
  int firstNew = -1;
  for (int i = 0; i < (int)r.got.size(); ++i) {
    if (r.got[i].bassDegree == 2) { firstNew = i; break; }
  }
  CHECK(firstNew >= 0);
  if (firstNew >= 0) {
    CHECK(r.got[firstNew].tk.step == 0);
    CHECK(r.got[firstNew].at == rnd(16 * sps));  // the next bar line
    for (int i = 0; i < (int)r.got.size(); ++i) CHECK(r.got[i].bassDegree == (i < firstNew ? 1 : 2));
  }
}

TEST(seq_tick_pointers_survive_queue_style_and_the_swap) {
  TickRun r;
  r.seq.setStyle(*tickStyle(1));
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until(rnd(3 * sps) + 10);
  CHECK(!r.got.empty());
  const StepTick held = r.got.back().tk;  // a tick of the playing style
  CHECK(held.tonal && held.tonal[kLayerBass].steps[0].degree == 1);
  // overwrite the pending slot over and over, then cross the bar line where the swap happens
  r.seq.queueStyle(*tickStyle(5));
  r.seq.queueStyle(*tickStyle(6));
  r.seq.queueStyle(*tickStyle(7));
  CHECK(held.tonal[kLayerBass].steps[0].degree == 1);
  r.until(rnd(20 * sps));
  CHECK(held.tonal[kLayerBass].steps[0].degree == 1);  // still the old content: a snapshot, not the live style
  bool sawNew = false;
  for (const TickGot& g : r.got) if (g.bassDegree == 7) sawNew = true;
  CHECK(sawNew);
  // setStyle (an edit in place) does not disturb a tick already handed out either
  const StepTick later = r.got.back().tk;
  const int d = later.tonal[kLayerBass].steps[0].degree;
  r.seq.setStyle(*tickStyle(9));
  CHECK(later.tonal[kLayerBass].steps[0].degree == d);
}

TEST(seq_tick_legacy_pattern_mode_ticks_with_silent_tonal_tracks) {
  TickRun r;
  Pattern p = makePattern(1, 8);
  allOn(p, 0);
  r.seq.setPattern(p);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until(rnd(20 * sps));
  CHECK(r.got.size() >= 20);
  for (int k = 0; k < 20 && k < (int)r.got.size(); ++k) {
    const StepTick& t = r.got[k].tk;
    CHECK(t.part == kPartA && t.step == k % 8 && t.run == k && t.barSteps == 8 && t.tonal);
    for (int l = 0; l < kLayers; ++l) CHECK(t.tonal[l].length == 0);
  }
  // a style with tonal tracks, then a legacy pattern on top of it: the tonal tracks are gone
  TickRun q;
  q.seq.setStyle(*tickStyle(4));
  q.seq.setPattern(p);
  q.seq.start();
  q.until(5000);
  CHECK(!q.got.empty() && q.got[0].tk.tonal[kLayerBass].length == 0);
}

TEST(seq_tick_none_when_stopped_and_a_tempo_change_moves_pending_ticks) {
  TickRun r;
  r.seq.setStyle(*tickStyle(1));
  r.until(5000);
  CHECK(r.got.empty());
  r.seq.start();
  r.until(1000);
  r.seq.setBpm(240.0f);  // the current step stretches/shrinks; ticks keep coming in order
  r.until(40000);
  CHECK(r.got.size() >= 10);
  CHECK(r.orderOk && r.rangeOk);
  r.seq.stop();
  const size_t n = r.got.size();
  r.until(r.pos + 20000);
  CHECK(r.got.size() == n);
}
