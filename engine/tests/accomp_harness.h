#pragma once
#include "accomp/accomp.h"
#include "melodies.h"

// Test driver of the accompaniment (no engine, no audio): feeds an Accompaniment hand-built StepTicks and keyboard
// events on a sample clock. 48 kHz, 120 BPM, 4 steps a beat, blocks of 16 samples.
namespace volt::accharness {

constexpr int kSr = 48000;
constexpr int kBlock = 16;
constexpr int kStepSamples = 6000;  // a sixteenth at 120 BPM

struct Drive {
  accomp::Accompaniment acc;
  drums::TonalTrack silent[drums::kLayers];  // length 0: the layers say nothing
  const drums::TonalTrack* tonal = silent;
  int run = 0;
  int barSteps = 16, stepsPerBeat = 4, changeMask = 0;
  bool sevenths = false;
  bool playing = true;
  int part = drums::kPartA;

  int held[16] = {};
  int nHeld = 0;

  Drive() { acc.setSampleRate((float)kSr); }

  // SPLIT helper: releases the keys pressed by the last call, presses the chord in root position from `low`
  // and lets the debounce pass. The split must be above the notes (command kAccSplit).
  void setChord(int root, int type, int low = 36) {
    for (int i = 0; i < nHeld; ++i) acc.noteOff(held[i]);
    nHeld = 0;
    const int mask = accomp::kChords[type].mask;
    for (int i = 0; i < 12; ++i)
      if (mask & (1 << i)) { held[nHeld] = low + root + i; acc.noteOn(held[nHeld++], 0.8f); }
    idle(kSr / 10);
  }

  drums::StepTick tick() const {
    drums::StepTick t;
    t.offset = 0;
    t.part = part;
    t.step = run;
    t.run = run;
    t.stepsPerBeat = stepsPerBeat;
    t.barSteps = barSteps;
    t.changeMask = changeMask;
    t.sevenths = sevenths;
    t.tonal = tonal;
    return t;
  }

  // Plays `samples` of time with no tick.
  void idle(int samples) {
    accomp::LayerNote buf[accomp::Accompaniment::kMaxEvents];
    for (int done = 0; done < samples; done += kBlock) {
      int n = samples - done < kBlock ? samples - done : kBlock;
      acc.process(nullptr, 0, playing, n, buf, accomp::Accompaniment::kMaxEvents);
    }
  }

  // One step of the sequencer: the tick comes with the first block, then the step's remaining time passes.
  // Events produced are appended to `log` when given (up to `cap`).
  void step(accomp::LayerNote* log = nullptr, int* nLog = nullptr, int cap = 0) {
    drums::StepTick t = tick();
    accomp::LayerNote buf[accomp::Accompaniment::kMaxEvents];
    for (int done = 0; done < kStepSamples; done += kBlock) {
      int k = acc.process(done == 0 ? &t : nullptr, done == 0 ? 1 : 0, playing, kBlock, buf, accomp::Accompaniment::kMaxEvents);
      for (int i = 0; i < k && log && *nLog < cap; ++i) log[(*nLog)++] = buf[i];
    }
    ++run;
  }
};

// Fills a tonal track from the notation of the style files (one character a step): BAI `.123456789^vg-`,
// ACO/PAD `.xXg-w`.
inline void parseTrack(drums::TonalTrack& t, const char* s, bool bass) {
  int n = 0;
  for (; s[n] && n < drums::kMaxSteps; ++n) {
    drums::TonalStep& st = t.steps[n];
    st = drums::TonalStep{};
    const char c = s[n];
    if (c == '-') st.kind = drums::kTonTie;
    else if (c == 'w') { st.kind = drums::kTonHold; st.velocity = 100; }
    else if (c == '^' || c == 'v') { st.kind = c == '^' ? drums::kTonApproachUp : drums::kTonApproachDown; st.velocity = 90; }
    else if (c == 'g') { st.kind = drums::kTonNote; st.velocity = 45; st.degree = bass ? 1 : 0; }
    else if (c == 'x' || c == 'X') { st.kind = drums::kTonNote; st.velocity = c == 'X' ? 124 : 100; }
    else if (c >= '1' && c <= '9') { st.kind = drums::kTonNote; st.velocity = 100; st.degree = (uint8_t)(c - '0'); }
  }
  t.length = (uint8_t)n;
}

struct MelodyResult {
  int total = 0, correct = 0;
  accomp::Chord got[64];
  double score() const { return total ? (double)correct / total : 0.0; }
};

// Plays a melody into an AUTO accompaniment and records the chord decided at every change point.
inline MelodyResult runMelody(const melodies::Melody& m, const accomp::Harmonizer::Weights* w = nullptr, int lockKey = -1) {
  Drive d;
  if (w) d.acc.setHarmonizerWeights(*w);
  d.acc.command(accomp::kAccMode, 0, accomp::kAuto);
  if (lockKey >= 0) d.acc.command(accomp::kAccKey, 0, (float)lockKey);
  d.barSteps = 4 * m.beatsPerBar;
  d.sevenths = m.sevenths;
  const int totalSteps = (int)(m.lengthBeats * 4.0f + 0.5f);
  MelodyResult r;
  for (int s = 0; s < totalSteps; ++s) {
    for (int i = 0; i < m.nNotes; ++i)  // offs first, then ons
      if ((int)(m.notes[i].start * 4 + 0.5f) + (int)(m.notes[i].len * 4 + 0.5f) == s) d.acc.noteOff(m.notes[i].note);
    for (int i = 0; i < m.nNotes; ++i)
      if ((int)(m.notes[i].start * 4 + 0.5f) == s) d.acc.noteOn(m.notes[i].note, 0.8f);
    d.step();
    const int pos = s % d.barSteps;
    const bool changePoint = pos % 4 == 0 && (m.beatsPerBar == 4 ? ((pos / 4) % 2 == 0) : pos == 0);
    if (changePoint && r.total < 64) {
      accomp::Chord c = d.acc.chord();
      if (r.total < m.nExpect) {
        if (c.valid() && c.root == m.expect[r.total].root && c.type == m.expect[r.total].type) ++r.correct;
        r.got[r.total] = c;
      }
      ++r.total;
    }
  }
  return r;
}

}  // namespace volt::accharness
