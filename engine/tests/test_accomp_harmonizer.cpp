#include "accomp/accomp.h"
#include "accomp/keyfinder.h"
#include "accomp_harness.h"
#include "melodies.h"
#include "test.h"
#include <cstdio>

using namespace volt;
using namespace volt::accomp;
using accharness::Drive;

namespace {

constexpr int kBar = 96000;

// Plays `semis` above `tonic`, `perBar` notes a bar, for `bars` bars.
void playPattern(KeyFinder& kf, const int* semis, int n, int tonic, int bars) {
  const int len = kBar / n;
  for (int b = 0; b < bars; ++b) {
    for (int i = 0; i < n; ++i) {
      int pc = (tonic + semis[i]) % 12;
      kf.noteOn(pc);
      kf.advance(len, (uint16_t)(1u << pc));
    }
  }
}

}  // namespace

// A scale (from the dominant, so that the first note is not the tonic) and the tonic arpeggio, in all 24 keys.
TEST(keyfinder_scales_and_arpeggios_in_all_24_keys) {
  static const int kMajScale[8] = {7, 9, 11, 12, 14, 16, 17, 19};   // 5 6 7 1 2 3 4 5
  static const int kMinScale[8] = {7, 8, 11, 12, 14, 15, 17, 19};   // harmonic minor from the 5th
  static const int kMajArp[8] = {7, 12, 16, 19, 16, 12, 7, 0};
  static const int kMinArp[8] = {7, 12, 15, 19, 15, 12, 7, 0};
  for (int k = 0; k < 24; ++k) {
    const bool minor = k >= 12;
    const int tonic = k % 12;
    KeyFinder kf;
    kf.reset();
    kf.setBarSamples((float)kBar);
    for (int round = 0; round < 3; ++round) {
      playPattern(kf, minor ? kMinScale : kMajScale, 8, tonic, 1);
      playPattern(kf, minor ? kMinArp : kMajArp, 8, tonic, 1);
    }
    if (kf.key() != k) std::printf("    key %d detected as %d\n", k, kf.key());
    CHECK(kf.key() == k);
  }
}

TEST(keyfinder_first_note_is_the_provisional_tonic) {
  KeyFinder kf;
  kf.reset();
  kf.setBarSamples((float)kBar);
  CHECK(kf.key() == -1);
  kf.noteOn(7);
  CHECK(kf.key() == 7 && kf.provisional());
}

TEST(keyfinder_hysteresis) {
  static const int kMajScale[8] = {0, 2, 4, 5, 7, 9, 11, 12};
  static const int kMajArp[8] = {0, 4, 7, 12, 7, 4, 0, 0};
  KeyFinder kf;
  kf.reset();
  kf.setBarSamples((float)kBar);
  for (int i = 0; i < 4; ++i) { playPattern(kf, kMajScale, 8, 0, 1); playPattern(kf, kMajArp, 8, 0, 1); }
  CHECK(kf.key() == 0);
  // A single bar in a distant key does not move it.
  playPattern(kf, kMajScale, 8, 6, 1);
  CHECK(kf.key() == 0);
  playPattern(kf, kMajArp, 8, 0, 2);
  CHECK(kf.key() == 0);
  // A lasting change does, but not at once: it needs the margin for two bars in a row.
  int switchedAt = -1;
  for (int bar = 1; bar <= 16 && switchedAt < 0; ++bar) {
    playPattern(kf, kMajScale, 8, 6, 1);
    playPattern(kf, kMajArp, 8, 6, 1);
    if (kf.key() == 6) switchedAt = bar;
  }
  CHECK(switchedAt > 0);
  std::printf("    key finder moved to F# major after %d two-bar rounds\n", switchedAt);
}

TEST(harmonizer_melodies_score_at_least_80_percent) {
  for (int i = 0; i < melodies::kMelodyCount; ++i) {
    const melodies::Melody& m = melodies::kMelodies[i];
    accharness::MelodyResult r = accharness::runMelody(m);
    std::printf("    harmonizer %-14s %2d/%2d  %.0f %%  (key detected)\n", m.name, r.correct, r.total, 100.0 * r.score());
    CHECK(r.total == m.nExpect);
    CHECK(r.score() >= 0.80);
    // With the key locked to C the result must not be worse.
    accharness::MelodyResult L = accharness::runMelody(m, nullptr, 0);
    std::printf("    harmonizer %-14s %2d/%2d  %.0f %%  (key locked)\n", m.name, L.correct, L.total, 100.0 * L.score());
    CHECK(L.score() >= 0.80);
  }
}

TEST(harmonizer_weights_are_a_plateau) {
  // The default weights are not a knife edge: a 25 % change of any weight keeps every melody at 80 % or better.
  const Harmonizer::Weights base;
  for (int which = 0; which < 5; ++which) {
    for (float f : {0.75f, 1.25f}) {
      Harmonizer::Weights w = base;
      float* p[5] = {&w.in, &w.out, &w.now, &w.trans, &w.inertia};
      *p[which] *= f;
      for (int i = 0; i < melodies::kMelodyCount; ++i) {
        accharness::MelodyResult r = accharness::runMelody(melodies::kMelodies[i], &w);
        if (r.score() < 0.80) std::printf("    weight %d x%.2f: %s %.0f %%\n", which, f, melodies::kMelodies[i].name, 100.0 * r.score());
        CHECK(r.score() >= 0.80);
      }
    }
  }
}

TEST(harmonizer_initial_chord_is_the_tonic_and_silence_keeps_the_chord) {
  Drive d;
  d.acc.command(kAccMode, 0, kAuto);
  d.acc.command(kAccKey, 0, 7);  // locked to G major
  for (int s = 0; s < 4; ++s) d.step();
  CHECK(d.acc.chord().root == 7 && d.acc.chord().type == kMaj);  // no notes yet: the tonic

  d.acc.command(kAccKey, 0, 12 + 9);  // A minor: still silent, the chord stays
  for (int s = 0; s < 8; ++s) d.step();
  CHECK(d.acc.chord().root == 7);

  // Then a melody in A minor starting on a chord tone of the V: E over silence changes nothing until a point.
  d.acc.noteOn(69, 0.8f);  // A
  for (int s = 0; s < 8; ++s) d.step();
  d.acc.noteOff(69);
  CHECK(d.acc.chord().valid());
  Chord kept = d.acc.chord();
  for (int s = 0; s < 32; ++s) d.step();  // silence: the chord is kept
  CHECK(d.acc.chord() == kept);
}

TEST(harmonizer_full_chord_on_the_keys_wins) {
  Drive d;
  d.acc.command(kAccMode, 0, kAuto);
  d.acc.command(kAccKey, 0, 0);  // C major
  for (int s = 0; s < 4; ++s) d.step();
  CHECK(d.acc.chord().root == 0);
  // Db major (Db F Ab) is nowhere in C: only the recognizer can say it.
  d.acc.noteOn(61, 0.8f); d.acc.noteOn(65, 0.8f); d.acc.noteOn(68, 0.8f);
  for (int s = 0; s < 8; ++s) d.step();
  CHECK(d.acc.chord().root == 1 && d.acc.chord().type == kMaj);
  d.acc.noteOff(61); d.acc.noteOff(65); d.acc.noteOff(68);
}

TEST(harmonizer_without_ticks_detects_the_key_but_changes_no_chord) {
  Drive d;
  d.playing = false;
  d.acc.command(kAccMode, 0, kAuto);
  d.acc.noteOn(67, 0.8f);  // G: the provisional key
  d.idle(48000 * 6);
  int32_t st[kAccStateInts];
  d.acc.readState(st);
  CHECK(st[kAsKey] == 7);
  CHECK(st[kAsRoot] == -1);
  CHECK(!d.acc.takeStart());
}

TEST(harmonizer_change_points_follow_the_mask) {
  // changeMask bit b = beat b: only beat 2 (0-based) of a 4/4 bar here. The decision happens at that tick only.
  Drive d;
  d.acc.command(kAccMode, 0, kAuto);
  d.acc.command(kAccKey, 0, 0);
  d.changeMask = 1 << 2;
  for (int s = 0; s < 16; ++s) {
    if (s == 0) d.acc.noteOn(67, 0.8f);  // G held across
    d.step();
    if (s < 8) CHECK(!d.acc.chord().valid());          // beat 0 is not a change point now
    if (s == 8) CHECK(d.acc.chord().valid());          // beat 2 is
  }
}
