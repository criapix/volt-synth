#pragma once
#include <cstdint>
#include "drums/pattern.h"
#include "util.h"

// The step sequencer and master clock (design 3.6). Counted in samples, sample-accurate: every hit
// carries its offset inside the advance() span. Allocation-free; audio thread only.
namespace volt::drums {

struct SeqHit {
  int track;      // pattern track index
  int voice;      // drum voice 0..kTracks-1
  int offset;     // sample offset inside the advance() span, 0..n-1
  float velocity; // 0..1 (step velocity / 127; a flam grace hit is half of it)
  bool accent;
  int artic;      // 0..3, the step's articulation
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
  bool hasQueued() const { return hasNext_; }  // a queuePattern() switch is waiting for the end of the bar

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
  // Timeline: `pos_` counts the samples advanced since start(). The nominal start of step index i
  // (a monotonic counter) is base_ + (i - baseIdx_) * samplesPerStep (double; hit = round(time)).
  // A tempo change rescales the whole timeline around "now" (retime), so the current step stretches.
  // Steps are scheduled into a sorted look-ahead queue before they start (so negative micro-timing
  // and flams can land earlier than the step's nominal start).
  struct Queued {
    double t;  // absolute time in samples since start()
    SeqHit h;
  };
  struct StepRec {
    double start;
    int gs;
  };
  static constexpr int kQueue = 512;  // worst case: 16 tracks x (4 ratchets + flam) = 80 hits a step, a few steps of look-ahead
  static constexpr int kRecs = 16;

  void retime(double ratio);  // scale future (and current-step) times around now by `ratio`
  void scheduleStep(double nominalStart);
  void push(double t, int track, int voice, float velocity, bool accent, int artic);

  float sr_ = 48000.0f;
  float bpm_ = 120.0f;
  bool playing_ = false;
  Pattern cur_, next_;
  bool hasNext_ = false;
  Rng rng_;

  int64_t pos_ = 0;
  double base_ = 0.0;
  int64_t baseIdx_ = 0;
  int64_t idx_ = 0;  // next step to schedule (monotonic)
  int gs_ = 0;       // its step number inside the current run of patterns (reset on a pattern switch)
  double dispStart_ = 0.0;  // the step playing now
  int dispGs_ = 0;
  Queued q_[kQueue];  // sorted by time, descending: the earliest is at the back
  int qn_ = 0;
  StepRec recs_[kRecs];  // scheduled steps not yet reached by the clock (a FIFO ring)
  int recHead_ = 0, recCount_ = 0;
};

}  // namespace volt::drums
