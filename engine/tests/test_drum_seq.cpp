#include <cmath>
#include <cstdint>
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
