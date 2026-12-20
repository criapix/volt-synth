#pragma once
#include <cstdint>
#include "drums/pattern.h"
#include "util.h"

// The step sequencer and master clock (design 3.6). Counted in samples, sample-accurate: every hit
// carries its offset inside the advance() span. Allocation-free; audio thread only.
// STUB from the spine commit: the sequencer front implements it (sequencer.cpp).
namespace volt::drums {

struct SeqHit {
  int track;      // pattern track index
  int voice;      // drum voice 0..11
  int offset;     // sample offset inside the advance() span, 0..n-1
  float velocity; // 0..1 (step velocity / 127; a flam grace hit is half of it)
  bool accent;
};

class Sequencer {
 public:
  static constexpr int kMaxHits = 64;  // per advance() call, more than enough for one 16-sample block

  void setSampleRate(float sr);
  void setBpm(float bpm);  // clamped 40..240; a change keeps the position (the current step stretches)
  float bpm() const { return bpm_; }
  void setSeed(uint32_t seed);  // probability RNG (tests use a fixed seed)

  void setPattern(const Pattern& p);    // now, keeping the position (an edit)
  void queuePattern(const Pattern& p);  // at the end of the current bar; when stopped, now
  const Pattern& pattern() const { return cur_; }

  void start();  // from step 0 of the bar; the first step's hits land at offset 0 of the next advance()
  void stop();
  bool playing() const { return playing_; }

  // Advances n samples and writes the hits that start inside them, in time order. Returns the count.
  // Swing delays odd steps (4 steps/beat), micro moves a step by -50..+50 % of a step (negative
  // means earlier: the sequencer looks ahead), ratchet r gives r evenly spaced hits in the step,
  // flam adds a grace hit 20 ms before the main one at half the velocity, probability rolls once
  // per step. Mute/solo: when any track is solo, only solo tracks play.
  int advance(int n, SeqHit* out, int maxOut);

  int globalStep() const;     // steps since start() (the step now playing), -1 when stopped
  int trackStep(int t) const; // index into that track's steps (globalStep % track length), -1 when stopped
  float stepPhase() const;    // 0..1 into the current step
  double samplesPerStep() const;  // 60*sr/bpm/stepsPerBeat

 private:
  // The front owns everything below this line; it may add, rename or remove private members.
  float sr_ = 48000.0f;
  float bpm_ = 120.0f;
  bool playing_ = false;
  Pattern cur_, next_;
  bool hasNext_ = false;
  Rng rng_;
};

}  // namespace volt::drums
