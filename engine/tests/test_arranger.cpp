#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>
#include "drums/arranger.h"
#include "drums/drum_machine.h"
#include "drums/sequencer.h"
#include "drums/style.h"
#include "dsp_probe.h"
#include "engine.h"
#include "rig.h"
#include "test.h"

using namespace volt;
using namespace volt::drums;

// Tests of the arranger state machine (arranger design 5): the pure logic first, then the sequencer's
// timing, then the DrumMachine and Engine integration (rhythm switches, edits, SYNC, serial).
namespace {

constexpr float kSr = 48000.0f;

// A style whose parts have the given lengths (0 = an empty part). Pure-logic tests only look at lengths.
std::unique_ptr<Style> lenStyle(const int (&lens)[kParts], int barSteps = 16) {
  auto s = std::make_unique<Style>();
  s->barSteps = barSteps;
  for (int p = 0; p < kParts; ++p) {
    s->has[p] = lens[p] > 0;
    s->parts[p].length = (uint8_t)(lens[p] > 0 ? lens[p] : 16);
  }
  return s;
}

// intro, A, B, AA, AB, BA, BB, final
std::unique_ptr<Style> full(int intro = 16, int a = 16, int b = 16, int fill = 16, int fin = 16, int bar = 16) {
  const int l[kParts] = {intro, a, b, fill, fill, fill, fill, fin};
  return lenStyle(l, bar);
}

struct Arr {
  std::unique_ptr<Style> st;
  Arranger a;
  explicit Arr(std::unique_ptr<Style> s) : st(std::move(s)) { a.setStyle(st.get()); }
  ArrStep next() { return a.next(); }
  // Consumes n steps and returns the last one.
  ArrStep skip(int n) {
    ArrStep s;
    for (int i = 0; i < n; ++i) s = a.next();
    return s;
  }
  // Expects the next steps to be part p, steps from..from+count-1.
  bool run(int p, int from, int count) {
    for (int i = 0; i < count; ++i) {
      const ArrStep s = a.next();
      if (s.part != p || s.step != from + i) return false;
    }
    return true;
  }
};

}  // namespace

TEST(arranger_stopped_a_b_choose_the_starting_variation) {
  Arr r(full());
  CHECK(r.a.variation() == kPartA);
  r.a.command(kCmdB, false);
  CHECK(r.a.variation() == kPartB);
  r.a.start();
  CHECK(r.run(kPartB, 0, 16));
  CHECK(r.run(kPartB, 0, 16));  // loops
  CHECK(r.a.part() == kPartB && r.a.variation() == kPartB);
  r.a.stop();
  CHECK(r.a.part() == -1);
  r.a.command(kCmdA, false);
  r.a.start();
  CHECK(r.run(kPartA, 0, 4));
}

TEST(arranger_intro_arms_when_stopped_and_plays_first_then_the_variation) {
  Arr r(full(32));  // a 2-bar intro
  CHECK(r.a.armed() == 0);
  r.a.command(kCmdIntro, false);
  CHECK(r.a.armed() == 1);
  r.a.command(kCmdIntro, false);  // again: disarms
  CHECK(r.a.armed() == 0);
  r.a.command(kCmdIntro, false);
  r.a.start();
  CHECK(r.a.armed() == 0);  // the start uses the arm up
  CHECK(r.run(kPartIntro, 0, 32));
  CHECK(r.run(kPartA, 0, 16));  // then the variation
  r.a.stop();
  r.a.start();  // not armed any more: straight to A
  CHECK(r.run(kPartA, 0, 2));
}

TEST(arranger_empty_parts_are_skipped) {
  // No intro: it cannot be armed, the start goes to the variation.
  const int noIntro[kParts] = {0, 16, 16, 16, 16, 16, 16, 16};
  Arr a(lenStyle(noIntro));
  a.a.command(kCmdIntro, false);
  CHECK(a.a.armed() == 0);
  a.a.start();
  CHECK(a.run(kPartA, 0, 3));

  // Only B present: start on B.
  const int onlyB[kParts] = {0, 0, 16, 0, 0, 0, 0, 0};
  Arr b(lenStyle(onlyB));
  b.a.start();
  CHECK(b.run(kPartB, 0, 3));
  CHECK(b.a.variation() == kPartB);

  // Empty B: B requests are ignored (no fill, nothing pending), and the stopped choice stays A.
  const int noB[kParts] = {16, 16, 0, 16, 16, 16, 16, 16};
  Arr c(lenStyle(noB));
  c.a.command(kCmdB, false);
  CHECK(c.a.variation() == kPartA);
  c.a.start();
  c.skip(5);
  c.a.command(kCmdB, true);
  CHECK(c.a.pending() == -1 && c.a.fillTarget() == -1);
  CHECK(c.run(kPartA, 5, 11));
  CHECK(c.run(kPartA, 0, 3));

  // Nothing at all: still a blank loop, so the clock runs.
  const int none[kParts] = {0, 0, 0, 0, 0, 0, 0, 0};
  Arr d(lenStyle(none));
  d.a.start();
  CHECK(d.next().part == kPartA);
}

TEST(arranger_intro_while_playing_starts_at_the_next_bar_line_then_returns) {
  Arr r(full(16, 32));  // A is 2 bars
  r.a.start();
  r.skip(5);  // the next step is A5
  r.a.command(kCmdIntro, true);
  CHECK(r.a.pending() == kPartIntro);
  CHECK(r.run(kPartA, 5, 11));       // A5..A15, the bar line is at 16
  CHECK(r.run(kPartIntro, 0, 16));
  CHECK(r.a.pending() == -1);
  CHECK(r.run(kPartA, 0, 20));       // back to the variation, from its step 0
  // asking for the intro inside the intro does nothing
  r.a.stop();
  r.a.command(kCmdIntro, false);
  r.a.start();
  r.skip(3);
  r.a.command(kCmdIntro, true);
  CHECK(r.a.pending() == -1);
  CHECK(r.run(kPartIntro, 3, 13));
}

TEST(arranger_a_b_while_playing_enter_the_fill_at_the_next_step_in_the_bar_position) {
  Arr r(full(16, 32));  // A is 2 bars: the position in the bar is step % 16
  r.a.start();
  r.skip(20);  // the next step is A20: position 4 of the bar
  r.a.command(kCmdB, true);
  CHECK(r.a.fillTarget() == kPartB && r.a.pending() == kPartB);
  CHECK(r.a.variation() == kPartA);       // until the fill completes
  CHECK(r.run(kPartFillAB, 4, 12));        // fill steps 4..15
  CHECK(r.a.fillTarget() == kPartB);
  CHECK(r.run(kPartB, 0, 16));             // then B from its step 0
  CHECK(r.a.variation() == kPartB);
  CHECK(r.a.pending() == -1 && r.a.fillTarget() == -1);

  // B -> A and the other two fills
  r.a.command(kCmdA, true);
  CHECK(r.run(kPartFillBA, 0, 16));
  CHECK(r.run(kPartA, 0, 1));
  r.a.command(kCmdA, true);                // the current variation: the fill back to it
  CHECK(r.run(kPartFillAA, 1, 15));
  CHECK(r.run(kPartA, 0, 1));
  r.a.command(kCmdB, true);
  CHECK(r.run(kPartFillAB, 1, 15));
  CHECK(r.run(kPartB, 0, 1));
  r.a.command(kCmdFill, true);             // VIRADA = the current variation again
  CHECK(r.run(kPartFillBB, 1, 15));
  CHECK(r.run(kPartB, 0, 3));
}

TEST(arranger_fill_position_is_step_of_bar_modulo_fill_length) {
  // A 4-bar part of 16-step bars and a half-bar fill of 8 steps: position (ns % 16) % 8.
  Arr r(full(16, 64, 16, 8));
  r.a.start();
  r.skip(37);  // next is A37: 37 % 16 = 5
  r.a.command(kCmdB, true);
  CHECK(r.run(kPartFillAB, 5, 3));
  CHECK(r.run(kPartB, 0, 2));
  Arr q(full(16, 64, 16, 8));
  q.a.start();
  q.skip(13);  // 13 % 16 = 13, % 8 = 5
  q.a.command(kCmdB, true);
  CHECK(q.run(kPartFillAB, 5, 3));
  Arr z(full(16, 64, 16, 8));
  z.a.start();
  z.skip(8);  // 8 % 16 = 8, % 8 = 0
  z.a.command(kCmdB, true);
  CHECK(z.run(kPartFillAB, 0, 8));
}

TEST(arranger_an_empty_fill_makes_the_change_pending_for_the_next_bar_line) {
  const int l[kParts] = {16, 32, 16, 16, 0, 16, 16, 16};  // A->B is empty
  Arr r(lenStyle(l));
  r.a.start();
  r.skip(21);  // next is A21 (bar 2 of A)
  r.a.command(kCmdB, true);
  CHECK(r.a.pending() == kPartB && r.a.fillTarget() == kPartB);
  CHECK(r.a.variation() == kPartA);
  CHECK(r.run(kPartA, 21, 11));  // A21..A31
  CHECK(r.run(kPartB, 0, 16));   // the bar line (the wrap of A): B
  CHECK(r.a.variation() == kPartB && r.a.pending() == -1);

  // exactly on a bar line: the change applies at the very next step
  Arr q(lenStyle(l));
  q.a.start();
  q.skip(16);  // next is A16: a bar line inside the part
  q.a.command(kCmdB, true);
  CHECK(q.run(kPartB, 0, 2));

  // asking for the variation already playing, with an empty fill, does nothing
  Arr z(lenStyle(l));
  z.a.start();
  z.skip(3);
  z.a.command(kCmdA, true);  // the A->A fill exists here, so this is a fill; use B->B (exists too): ask B from B is not possible
  CHECK(z.a.fillTarget() == kPartA);
  const int l2[kParts] = {16, 16, 16, 0, 16, 16, 16, 16};  // A->A is empty
  Arr y(lenStyle(l2));
  y.a.start();
  y.skip(3);
  y.a.command(kCmdA, true);
  CHECK(y.a.pending() == -1 && y.a.fillTarget() == -1);
  CHECK(y.run(kPartA, 3, 13));
  // a pending change is cancelled by asking for the current variation again (empty fill)
  Arr w(lenStyle(l));
  w.a.start();
  w.skip(3);
  w.a.command(kCmdB, true);
  CHECK(w.a.pending() == kPartB);
  const int l3[kParts] = {16, 32, 16, 0, 0, 16, 16, 16};  // A->A and A->B empty
  Arr v(lenStyle(l3));
  v.a.start();
  v.skip(3);
  v.a.command(kCmdB, true);
  CHECK(v.a.pending() == kPartB);
  v.a.command(kCmdA, true);
  CHECK(v.a.pending() == -1);
  CHECK(v.run(kPartA, 3, 13));
}

TEST(arranger_a_b_during_a_fill_change_only_the_target) {
  Arr r(full());
  r.a.start();
  r.skip(2);
  r.a.command(kCmdB, true);
  CHECK(r.run(kPartFillAB, 2, 4));
  r.a.command(kCmdA, true);                  // the fill goes on, but it now leads to A
  CHECK(r.a.fillTarget() == kPartA);
  CHECK(r.run(kPartFillAB, 6, 10));          // the same fill, unbroken
  CHECK(r.run(kPartA, 0, 3));
  CHECK(r.a.variation() == kPartA);

  Arr q(full());
  q.a.start();
  q.a.command(kCmdB, true);
  q.skip(3);
  q.a.command(kCmdB, true);                  // the same target: nothing changes
  CHECK(q.run(kPartFillAB, 3, 13));
  CHECK(q.run(kPartB, 0, 2));
}

TEST(arranger_a_b_during_intro_or_final_take_effect_at_the_end_of_the_part) {
  Arr r(full());
  r.a.command(kCmdIntro, false);
  r.a.start();
  r.skip(4);
  r.a.command(kCmdB, true);                   // no fill: B is chosen for the end of the intro
  CHECK(r.a.pending() == kPartB && r.a.fillTarget() == -1);
  CHECK(r.run(kPartIntro, 4, 12));
  CHECK(r.run(kPartB, 0, 3));
  CHECK(r.a.variation() == kPartB);

  // during FINAL they cancel the ending: the final plays out, then the variation goes on
  Arr q(full());
  q.a.start();
  q.skip(2);
  q.a.command(kCmdFinal, true);
  CHECK(q.run(kPartA, 2, 14));
  CHECK(q.run(kPartFinal, 0, 4));
  q.a.command(kCmdB, true);
  CHECK(q.run(kPartFinal, 4, 12));
  CHECK(q.run(kPartB, 0, 16));                // not stopped
  CHECK(q.run(kPartB, 0, 4));
  CHECK(q.a.part() == kPartB);
}

TEST(arranger_final_plays_from_the_next_bar_line_then_stops) {
  Arr r(full(16, 32, 16, 16, 32));  // A 2 bars, FINAL 2 bars
  r.a.start();
  r.skip(5);
  r.a.command(kCmdFinal, true);
  CHECK(r.a.pending() == kPartFinal);
  CHECK(r.run(kPartA, 5, 11));
  CHECK(r.run(kPartFinal, 0, 32));
  CHECK(r.a.part() == kPartFinal);
  const ArrStep s = r.next();
  CHECK(s.part == -1);
  CHECK(r.a.part() == -1 && !r.a.running());
  CHECK(r.next().part == -1);  // and it stays stopped

  // restart from the variation
  r.a.start();
  CHECK(r.run(kPartA, 0, 2));

  // no FINAL: stops at the next bar line
  const int noFinal[kParts] = {16, 32, 16, 16, 16, 16, 16, 0};
  Arr q(lenStyle(noFinal));
  q.a.start();
  q.skip(20);
  q.a.command(kCmdFinal, true);
  CHECK(q.run(kPartA, 20, 12));
  CHECK(q.next().part == -1);

  // FINAL during a fill: the fill finishes, then the ending (not the target)
  Arr z(full());
  z.a.start();
  z.skip(3);
  z.a.command(kCmdB, true);
  z.skip(2);
  z.a.command(kCmdFinal, true);
  CHECK(z.run(kPartFillAB, 5, 11));
  CHECK(z.run(kPartFinal, 0, 16));
  CHECK(z.next().part == -1);

  // FINAL in the final does nothing; A/B before the bar line cancels a pending FINAL
  Arr y(full());
  y.a.start();
  y.skip(3);
  y.a.command(kCmdFinal, true);
  y.a.command(kCmdB, true);   // changes its mind
  CHECK(y.a.pending() == kPartB);
  CHECK(y.run(kPartFillAB, 3, 13));
  CHECK(y.run(kPartB, 0, 16));
  CHECK(y.a.part() == kPartB);
}

TEST(arranger_sync_arm_toggles_when_stopped_and_disarms_when_playing) {
  Arr r(full());
  CHECK(!r.a.syncArmed());
  r.a.command(kCmdSync, false);
  CHECK(r.a.syncArmed() && (r.a.armed() & 2));
  r.a.command(kCmdSync, false);
  CHECK(!r.a.syncArmed());
  r.a.command(kCmdSync, false);
  r.a.start();
  CHECK(r.a.syncArmed());  // the arranger does not disarm; DrumMachine does when it starts the run
  r.a.command(kCmdSync, true);
  CHECK(!r.a.syncArmed());
  r.a.command(kCmdIntro, false);
  r.a.command(kCmdSync, false);
  CHECK(r.a.armed() == 3);
}

TEST(arranger_run_counter_grows_across_loops_and_starts_at_the_fill_entry_step) {
  Arr r(full());
  r.a.start();
  ArrStep s;
  for (int i = 0; i < 40; ++i) {
    s = r.next();
    CHECK(s.run == i && s.step == i % 16);
  }
  r.a.command(kCmdB, true);  // the next step is 40 -> position 8
  s = r.next();
  CHECK(s.part == kPartFillAB && s.step == 8 && s.run == 8);
  s = r.next();
  CHECK(s.run == 9);
}

TEST(arranger_edit_in_place_keeps_part_and_position_and_clamps_to_new_lengths) {
  Arr r(full(16, 32));
  r.a.start();
  r.skip(20);
  r.st->parts[kPartA].length = 24;  // an edit: the same pointer, new content
  r.a.setStyle(r.st.get());
  CHECK(r.run(kPartA, 20, 4));
  CHECK(r.run(kPartA, 0, 2));       // wraps at the new length
  r.skip(10);                        // now at A12
  r.st->parts[kPartA].length = 8;
  r.a.setStyle(r.st.get());
  CHECK(r.next().part == kPartA);    // still A, position clamped
  CHECK(r.a.part() == kPartA);
}

TEST(arranger_swap_style_keeps_the_variation_and_restarts_it) {
  Arr r(full());
  r.a.command(kCmdB, false);
  r.a.start();
  r.skip(7);
  auto other = full(16, 16, 32);
  r.a.swapStyle(other.get());
  CHECK(r.run(kPartB, 0, 32));
  CHECK(r.a.variation() == kPartB);

  // a fill in progress counts as completed (its target is the variation); a pending FINAL survives
  Arr q(full());
  q.a.start();
  q.skip(3);
  q.a.command(kCmdB, true);
  q.skip(2);
  q.a.command(kCmdFinal, true);
  auto o2 = full();
  q.a.swapStyle(o2.get());
  CHECK(q.a.variation() == kPartB);
  CHECK(q.run(kPartFinal, 0, 16));

  // the new style lacks the variation: it falls back to the other one
  Arr z(full());
  z.a.command(kCmdB, false);
  z.a.start();
  z.skip(2);
  const int noB[kParts] = {16, 16, 0, 16, 16, 16, 16, 16};
  auto o3 = lenStyle(noB);
  z.a.swapStyle(o3.get());
  CHECK(z.run(kPartA, 0, 2));
}

// ---------------------------------------------------------------- sequencer timing

namespace {

// A style whose part p has one track on voice p, every step on: the voice tells which part sounded.
std::unique_ptr<Style> voiceStyle(int bar = 16, int swing = 50) {
  auto s = std::make_unique<Style>();
  s->barSteps = bar;
  for (int p = 0; p < kParts; ++p) {
    Pattern& pat = s->parts[p];
    pat.length = (uint8_t)bar;
    pat.stepsPerBeat = 4;
    pat.swing = (uint8_t)swing;
    pat.trackCount = 1;
    pat.tracks[0].voice = (uint8_t)p;
    pat.tracks[0].length = (uint8_t)bar;
    for (int i = 0; i < bar; ++i) { pat.tracks[0].steps[i].on = 1; pat.tracks[0].steps[i].velocity = 100; }
    s->has[p] = true;
  }
  return s;
}

struct Hit {
  int64_t at;
  int voice;
};

struct SeqRun {
  Sequencer seq;
  int64_t pos = 0;
  std::vector<Hit> got;
  SeqRun(float bpm = 120.0f) {
    seq.setSampleRate(kSr);
    seq.setBpm(bpm);
    seq.setSeed(7);
  }
  void step(int n = 16) {
    SeqHit h[Sequencer::kMaxHits];
    const int c = seq.advance(n, h, Sequencer::kMaxHits);
    for (int i = 0; i < c; ++i) got.push_back({pos + h[i].offset, h[i].voice});
    pos += n;
  }
  void until(int64_t s) { while (pos < s) step(); }
};

int64_t rnd(double x) { return (int64_t)std::floor(x + 0.5); }

// The hits of `voice`, in order.
std::vector<int64_t> times(const std::vector<Hit>& g, int voice) {
  std::vector<int64_t> t;
  for (const Hit& h : g) if (h.voice == voice) t.push_back(h.at);
  return t;
}

}  // namespace

TEST(arranger_seq_fill_enters_at_the_next_scheduled_step_on_the_grid_with_swing_parity) {
  for (int sw : {50, 66}) {
    auto st = voiceStyle(16, sw);
    SeqRun r;
    r.seq.setStyle(*st);
    r.seq.start();
    const double sps = r.seq.samplesPerStep();  // 6000
    const double swd = (2.0 * sw / 100.0 - 1.0) * sps;
    // Stop mid-way through step 5 and press B: the look-ahead has scheduled step 6 (half a step + 20 ms early).
    const int64_t T = rnd(5.5 * sps);
    r.until(T);
    r.seq.arranger().command(kCmdB, true);
    r.until(rnd(16 * sps * 3));
    // which step was the next one to schedule? the first one whose (start - look) is not before T
    const double look = 0.5 * sps + 0.020 * kSr + 2.0;
    // The steps scheduled by the time of the command are those with start - look < pos at the last advance (T).
    int first = 0;
    while ((double)first * sps - look < (double)T) ++first;  // first not yet scheduled
    const int64_t bAt = times(r.got, kPartB).empty() ? -1 : times(r.got, kPartB)[0];
    const std::vector<int64_t> a = times(r.got, kPartA), f = times(r.got, kPartFillAB), b = times(r.got, kPartB);
    CHECK((int)a.size() == first);             // A until the step before the entry
    CHECK((int)f.size() == 16 - first % 16);   // fill steps first%16 .. 15
    CHECK(!b.empty() && bAt == b[0]);
    // every hit sits on the grid of the single timeline, delayed by the swing when the step in the part is odd
    for (size_t i = 0; i < a.size(); ++i) CHECK(a[i] == rnd(i * sps + ((i & 1) ? swd : 0.0)));
    for (size_t j = 0; j < f.size(); ++j) {
      const int idx = first + (int)j;            // timeline index; the fill step is idx % 16 (A started at 0)
      CHECK(f[j] == rnd(idx * sps + ((idx & 1) ? swd : 0.0)));
    }
    const int bStart = first + (int)f.size();    // a multiple of 16
    CHECK(bStart % 16 == 0);
    for (size_t j = 0; j < 20 && j < b.size(); ++j) {
      const int idx = bStart + (int)j;
      CHECK(b[j] == rnd(idx * sps + ((j & 1) ? swd : 0.0)));
    }
  }
}

TEST(arranger_seq_readback_describes_the_step_that_sounds_not_the_one_scheduled) {
  auto st = voiceStyle(16, 50);
  SeqRun r;
  r.seq.setStyle(*st);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until(rnd(5.5 * sps));
  r.seq.arranger().command(kCmdB, true);
  const double look = 0.5 * sps + 0.020 * kSr + 2.0;
  int first = 0;
  while ((double)first * sps - look < (double)r.pos) ++first;
  CHECK(first == 7);                       // step 6 (6 - 0.5 - 0.16 = 5.34 steps) is announced already, step 7 is the next to schedule
  // Walk chunk by chunk: the part reads A until the fill's first step starts, then the fill; steps follow the clock.
  bool sawFill = false;
  for (int i = 0; i < 6000 / 16 * 3; ++i) {
    r.step();
    const double now = (double)r.pos;
    const int part = r.seq.part(), stepNow = r.seq.globalStep();
    const int sounding = (int)std::floor(now / sps);  // the step whose nominal start is the latest one <= now
    if (sounding < first) CHECK(part == kPartA && stepNow == sounding);
    else if (sounding < 16) CHECK(part == kPartFillAB && stepNow == sounding);
    else CHECK(part == kPartB && stepNow == sounding - 16);
    if (part == kPartFillAB) sawFill = true;
    CHECK(r.seq.bar() == 0);
  }
  CHECK(sawFill);
  r.seq.stop();
  CHECK(r.seq.part() == -1 && r.seq.globalStep() == -1);
}

TEST(arranger_seq_final_plays_to_the_end_of_the_bar_and_stops_by_itself) {
  auto st = voiceStyle(16, 50);
  SeqRun r;
  r.seq.setStyle(*st);
  r.seq.start();
  const double sps = r.seq.samplesPerStep();
  r.until(rnd(5.5 * sps));
  r.seq.arranger().command(kCmdFinal, true);
  r.until(rnd(16 * sps) - 16);
  CHECK(r.seq.playing());
  CHECK(r.seq.part() == kPartA);
  r.until(rnd(16 * sps) + 32);
  CHECK(r.seq.part() == kPartFinal);
  r.until(rnd(31 * sps));
  CHECK(r.seq.playing());
  r.until(rnd(32 * sps) - 16);
  CHECK(r.seq.playing());
  r.until(rnd(32 * sps) + 64);
  CHECK(!r.seq.playing());                   // stopped itself at the end of the final
  CHECK(r.seq.part() == -1 && r.seq.globalStep() == -1);
  const std::vector<int64_t> fin = times(r.got, kPartFinal);
  CHECK(fin.size() == 16);
  for (size_t i = 0; i < fin.size(); ++i) CHECK(fin[i] == rnd((16.0 + i) * sps));
  const size_t n = r.got.size();
  r.until(r.pos + 48000);
  CHECK(r.got.size() == n);                  // nothing after the ending

  // and it can start again, from the variation
  r.seq.start();
  const size_t k = r.got.size();
  r.step();
  CHECK(r.got.size() == k + 1 && r.got.back().voice == kPartA);
}

TEST(arranger_seq_changing_steps_per_beat_re_anchors_the_timeline) {
  auto st = voiceStyle(4, 50);   // bars of 4 steps
  st->parts[kPartA].length = 16;
  st->parts[kPartA].tracks[0].length = 16;
  st->parts[kPartB].length = 12;
  st->parts[kPartB].tracks[0].length = 12;
  st->parts[kPartB].stepsPerBeat = 3;           // triplet steps
  for (int i = 0; i < 12; ++i) { st->parts[kPartB].tracks[0].steps[i].on = 1; st->parts[kPartA].tracks[0].steps[i].on = 1; }
  for (int i = 0; i < 16; ++i) st->parts[kPartA].tracks[0].steps[i].on = 1;
  st->parts[kPartFillAB].length = 4;
  st->parts[kPartFillAB].tracks[0].length = 4;
  SeqRun r;
  r.seq.setStyle(*st);
  r.seq.start();
  const double s4 = r.seq.samplesPerStep();     // 6000
  r.until(rnd(5.5 * s4));
  r.seq.arranger().command(kCmdB, true);
  r.until(rnd(40 * s4));
  const std::vector<int64_t> f = times(r.got, kPartFillAB), b = times(r.got, kPartB), a = times(r.got, kPartA);
  CHECK(!f.empty() && !b.empty());
  // the fill is on the 4-per-beat grid, B on the 3-per-beat grid starting where the fill ends
  const double s3 = s4 * 4.0 / 3.0;             // 8000
  const double bStart = (double)(a.size() + f.size()) * s4;
  for (size_t j = 0; j < b.size() && j < 24; ++j) CHECK(b[j] == rnd(bStart + (double)j * s3));
}

// ---------------------------------------------------------------- DrumMachine and Engine

namespace {

bool postStyleDm(DrumMachine& dm, const Style& s, bool atBarEnd) {
  std::vector<int32_t> v(styleInts(s));
  encodeStyle(s, v.data());
  return dm.postStyle(v.data(), (int)v.size(), atBarEnd);
}

void renderDm(DrumMachine& dm, int n) {
  float bl[16], br[16];
  for (int done = 0; done < n; done += 16) dm.render(bl, br, 16);
}

}  // namespace

TEST(arranger_dm_style_posts_play_arrange_and_publish_the_arranger_state) {
  DrumMachine dm;
  auto s = voiceStyle(16, 50);
  s->serial = 41;
  CHECK(postStyleDm(dm, *s, false));
  dm.setBpm(120.0f);
  int32_t st[kStateInts];
  renderDm(dm, 160);
  dm.readState(st);
  CHECK(st[0] == 0 && st[kStPart] == -1 && st[kStPending] == -1 && st[kStVariation] == kPartA && st[kStFillTarget] == -1);
  CHECK(st[kStSerial] == 41);
  dm.arranger(kCmdIntro);           // arm
  dm.arranger(kCmdSync);
  renderDm(dm, 16);
  dm.readState(st);
  CHECK(st[kStArmed] == 3);
  dm.setPlaying(true);
  renderDm(dm, 16);
  dm.readState(st);
  CHECK(st[0] == 1 && st[kStPart] == kPartIntro && st[1] == 0);
  CHECK(st[kStArmed] == 0);          // the start used both arms up
  renderDm(dm, 6000 * 3);            // 3 steps later
  dm.readState(st);
  CHECK(st[1] == 3 && st[kStBar] == 0);
  dm.arranger(kCmdB);                // not allowed to fill in the intro: B is chosen for its end
  renderDm(dm, 16);
  dm.readState(st);
  CHECK(st[kStPending] == kPartB && st[kStFillTarget] == -1 && st[kStVariation] == kPartA);
  renderDm(dm, 6000 * 13 + 600);     // the intro ends (16 steps): B plays
  dm.readState(st);
  CHECK(st[kStPart] == kPartB && st[kStVariation] == kPartB && st[kStPending] == -1);
  dm.arranger(kCmdA);                // a fill to A
  renderDm(dm, 16);
  dm.readState(st);
  CHECK(st[kStPart] == kPartFillBA || st[kStFillTarget] == kPartA);
  CHECK(st[kStFillTarget] == kPartA && st[kStPending] == kPartA);
  renderDm(dm, 6000 * 17);
  dm.readState(st);
  CHECK(st[kStPart] == kPartA && st[kStVariation] == kPartA);
  dm.arranger(kCmdFinal);
  renderDm(dm, 16);
  dm.readState(st);
  CHECK(st[kStPending] == kPartFinal);
  renderDm(dm, 6000 * 40);           // bar line + 16 steps of final
  dm.readState(st);
  CHECK(st[0] == 0 && st[kStPart] == -1 && st[kStPending] == -1);  // the arranger stopped the drums
  CHECK(!dm.playing());
}

TEST(arranger_dm_rhythm_switch_waits_for_the_bar_line_and_keeps_the_variation) {
  DrumMachine dm;
  auto a = voiceStyle(16, 50);
  a->serial = 1;
  auto b = voiceStyle(16, 50);
  b->serial = 2;
  b->parts[kPartB].length = 32;      // tell the styles apart: B of the new one is two bars
  b->parts[kPartB].tracks[0].length = 32;
  for (int i = 0; i < 32; ++i) { b->parts[kPartB].tracks[0].steps[i].on = 1; b->parts[kPartB].tracks[0].steps[i].velocity = 100; }
  CHECK(postStyleDm(dm, *a, false));
  dm.setBpm(120.0f);
  dm.arranger(kCmdB);                // stopped: B is the starting variation
  dm.setPlaying(true);
  renderDm(dm, 6000 * 4 + 100);      // 4 steps into B
  int32_t st[kStateInts];
  dm.readState(st);
  CHECK(st[kStPart] == kPartB && st[kStSerial] == 1);
  CHECK(postStyleDm(dm, *b, true));  // a rhythm change at the bar end
  renderDm(dm, 6000 * 8);
  dm.readState(st);
  CHECK(st[kStSerial] == 1 && st[kStPart] == kPartB);   // still the old one
  // an edit while the switch is pending replaces the pending style, not the playing one
  auto b2 = voiceStyle(16, 50);
  b2->serial = 3;
  b2->parts[kPartB].length = 32;
  b2->parts[kPartB].tracks[0].length = 32;
  CHECK(postStyleDm(dm, *b2, false));
  renderDm(dm, 6000 * 3);
  dm.readState(st);
  CHECK(st[kStSerial] == 1);
  renderDm(dm, 6000 * 2);            // past the bar line (step 16)
  dm.readState(st);
  CHECK(st[kStSerial] == 3);         // the edited pending style
  CHECK(st[kStPart] == kPartB && st[kStVariation] == kPartB);
  CHECK(st[1] >= 0 && st[1] < 4);    // started from step 0 of the variation
  // two bars of the new B before it loops: steps count past 16
  renderDm(dm, 6000 * 20);
  dm.readState(st);
  CHECK(st[1] >= 16 || st[kStBar] == 1);

  // stopped: applies at once
  dm.setPlaying(false);
  renderDm(dm, 160);
  CHECK(postStyleDm(dm, *a, true));
  renderDm(dm, 160);
  dm.readState(st);
  CHECK(st[kStSerial] == 1);
}

TEST(arranger_dm_style_edit_keeps_the_position) {
  DrumMachine dm;
  auto a = voiceStyle(16, 50);
  a->serial = 5;
  CHECK(postStyleDm(dm, *a, false));
  dm.setBpm(120.0f);
  dm.setPlaying(true);
  renderDm(dm, 6000 * 9 + 600);
  int32_t st[kStateInts];
  dm.readState(st);
  CHECK(st[1] == 9 && st[kStPart] == kPartA);
  auto e = voiceStyle(16, 60);
  e->serial = 6;
  e->parts[kPartA].tracks[0].steps[10].velocity = 50;
  CHECK(postStyleDm(dm, *e, false));
  renderDm(dm, 16);
  dm.readState(st);
  CHECK(st[1] == 9 && st[kStPart] == kPartA);     // no restart
  CHECK(st[kStSerial] == 6);
  CHECK(dm.sequencer().pattern().swing == 60);
  renderDm(dm, 6000);
  dm.readState(st);
  CHECK(st[1] == 10);
}

TEST(arranger_dm_garbage_styles_are_rejected) {
  DrumMachine dm;
  int32_t junk[64];
  for (int i = 0; i < 64; ++i) junk[i] = i * 7919;
  CHECK(!dm.postStyle(junk, 64, false));
  CHECK(!dm.postStyle(junk, 2, true));
  junk[0] = kStyleVersion; junk[1] = 16; junk[2] = kParts; junk[3] = 1;
  CHECK(!dm.postStyle(junk, 4, false));  // header only
  auto s = voiceStyle();
  std::vector<int32_t> v(styleInts(*s));
  encodeStyle(*s, v.data());
  CHECK(!dm.postStyle(v.data(), (int)v.size() - 10, false));  // truncated
  CHECK(dm.postStyle(v.data(), (int)v.size(), false));
}

TEST(arranger_engine_sync_starts_the_drums_on_the_first_note_in_the_same_block) {
  Rig r;
  auto s = voiceStyle(16, 50);
  // a loud kick on every step of every part
  for (int p = 0; p < kParts; ++p) s->parts[p].tracks[0].voice = (uint8_t)kTrKick;
  s->serial = 9;
  std::vector<int32_t> v(styleInts(*s));
  encodeStyle(*s, v.data());
  CHECK(r.e.postStyle(v.data(), (int)v.size(), false));
  r.e.post({Event::DrumBpm, 0, 120.0f});
  r.e.post({Event::DrumArr, kCmdSync, 0.0f});
  r.play(0.2f);
  int32_t st[kStateInts];
  r.e.drumState(st);
  CHECK(st[0] == 0 && (st[kStArmed] & 2));
  CHECK(r.e.drumPeak() == 0.0f);
  // a note-off does not start it
  r.e.post({Event::NoteOff, 60, 0.0f});
  r.play(0.05f);
  r.e.drumState(st);
  CHECK(st[0] == 0);
  // the first note-on does, in that very block
  r.on(60);
  float buf[2 * 96];
  r.e.render(buf, 96);
  r.e.drumState(st);
  CHECK(st[0] == 1);
  CHECK(!(st[kStArmed] & 2));
  CHECK(r.e.drumPeak() > 0.001f);               // the first step's kick sounded in the block of the note
  r.play(0.3f);
  r.e.drumState(st);
  CHECK(st[1] == 2 || st[1] == 3);              // 0.3 s = 2.4 steps at 120 BPM
  // later notes do not restart the run
  r.on(64);
  r.play(0.05f);
  r.e.drumState(st);
  CHECK(st[1] >= 2);
  // with the sync disarmed nothing happens
  r.e.post({Event::DrumPlay, 0, 0.0f});
  r.play(0.05f);
  r.on(67);
  r.play(0.1f);
  r.e.drumState(st);
  CHECK(st[0] == 0);
  // disarmed by a second SYNC press
  r.e.post({Event::DrumArr, kCmdSync, 0.0f});
  r.e.post({Event::DrumArr, kCmdSync, 0.0f});
  r.play(0.05f);
  r.on(69);
  r.play(0.1f);
  r.e.drumState(st);
  CHECK(st[0] == 0);
}

TEST(arranger_engine_intro_armed_then_play_starts_with_the_intro) {
  Rig r;
  auto s = voiceStyle(16, 50);
  CHECK(r.e.postStyle([&] { static std::vector<int32_t> v; v.resize(styleInts(*s)); encodeStyle(*s, v.data()); return v.data(); }(), styleInts(*s), false));
  r.e.post({Event::DrumArr, kCmdIntro, 0.0f});
  r.e.post({Event::DrumPlay, 1, 0.0f});
  r.play(0.1f);
  int32_t st[kStateInts];
  r.e.drumState(st);
  CHECK(st[kStPart] == kPartIntro && st[kStArmed] == 0);
}
