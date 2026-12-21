#pragma once
#include <cstdint>
#include <memory>
#include "drums/arranger.h"
#include "drums/pattern.h"
#include "drums/style.h"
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

  Sequencer();  // allocates the two styles (off the audio thread)

  void setSampleRate(float sr);
  void setBpm(float bpm);  // clamped 40..240; a change keeps the position (the current step stretches)
  float bpm() const { return bpm_; }
  void setSeed(uint32_t seed);  // probability RNG (tests use a fixed seed)

  // A single pattern is a style with only part A (legacy mode: setPattern / queuePattern keep working).
  void setPattern(const Pattern& p);    // now, keeping the position (an edit)
  void queuePattern(const Pattern& p);  // at the next bar line; when stopped, now
  // A rhythm. setStyle: now, keeping part and position (an edit). queueStyle: at the next bar line of the
  // part playing, keeping the variation; when stopped, now.
  void setStyle(const Style& s);
  void queueStyle(const Style& s);
  const Pattern& pattern() const;  // the part that sounds (part A when stopped)
  const Style& style() const { return *cur_; }
  bool hasQueued() const { return hasNext_; }  // a queue*() switch is waiting for the bar line
  Arranger& arranger() { return arr_; }
  const Arranger& arranger() const { return arr_; }

  void start();  // from the arranger's first part; the first step's hits land at offset 0 of the next advance()
  void stop();   // a pending queued switch applies now
  bool playing() const { return playing_; }

  // Advances n samples and writes the hits that start inside them, in time order. Returns the count.
  // Swing delays odd steps (4 steps/beat; odd = odd step index inside the part), micro moves a step by
  // -50..+50 % of a step (negative means earlier: the sequencer looks ahead), ratchet r gives r evenly
  // spaced hits in the step, flam adds a grace hit 20 ms before the main one at half the velocity,
  // probability rolls once per step. Mute/solo: when any track is solo, only solo tracks play.
  // The run ends by itself (playing() turns false) when the arranger finishes the ending.
  int advance(int n, SeqHit* out, int maxOut);

  // The steps that started inside the last advance() span, in time order (acomp design 7.5): one per scheduled
  // step, at its nominal start plus swing (no micro-timing, no ratchets), mute/solo ignored. Copies at most `max`
  // and returns the count (never more than kMaxTicks). Legacy single-pattern mode ticks too, with silent tonal tracks.
  // POINTER VALIDITY: `tonal` does not point into the live Style. Each scheduled step takes a snapshot of its part's
  // 3 tonal tracks into a ring of kSnaps slots, so the pointer survives queueStyle()/setStyle() overwrites and style
  // swaps. A slot is reused after kSnaps further steps were scheduled (a render() span holds at most a few), so a
  // pointer is valid at least until the next render(). The snapshot is taken when the step is scheduled (under a
  // step of look-ahead), so an edit lands one step late at most.
  static constexpr int kMaxTicks = 8;
  int ticks(StepTick* out, int max) const;

  // What SOUNDS now (the look-ahead schedules a step before it starts): part -1 when stopped.
  int part() const;           // Part now playing
  int globalStep() const;     // step inside that part, -1 when stopped
  int bar() const;            // bar inside that part
  int trackStep(int t) const; // index into that track's steps (steps since the part was entered, % track length), -1 when stopped
  float stepPhase() const;    // 0..1 into the current step
  double samplesPerStep() const;  // 60*sr/bpm/stepsPerBeat of the part being scheduled

 private:
  // Timeline: `pos_` counts the samples advanced since start(). The nominal start of step index i
  // (a monotonic counter) is base_ + (i - baseIdx_) * samplesPerStep (double; hit = round(time)).
  // A tempo change rescales the whole timeline around "now" (retime), so the current step stretches.
  // The timeline is re-anchored only when stepsPerBeat changes (a part with another step length).
  // Steps are scheduled into a sorted look-ahead queue before they start (so negative micro-timing
  // and flams can land earlier than the step's nominal start).
  struct Queued {
    double t;  // absolute time in samples since start()
    SeqHit h;
  };
  struct StepRec {
    double start;
    int part, step, run;
  };
  static constexpr int kQueue = 640;  // worst case: 16 tracks x (4 ratchets + flam) = 80 hits a step, a few steps of look-ahead
  static constexpr int kRecs = 16;
  static constexpr int kTickQueue = 16;  // scheduled ticks not yet reached (look-ahead is under two steps)
  static constexpr int kSnaps = 32;      // tonal snapshot ring
  struct QTick {
    double t;
    StepTick tk;
  };

  void retime(double ratio);  // scale future (and current-step) times around now by `ratio`
  void scheduleStep(double nominalStart);
  void push(double t, int track, int voice, float velocity, bool accent, int artic);
  void swapQueued();
  void finishRun();
  int partSpb(int part) const;

  float sr_ = 48000.0f;
  float bpm_ = 120.0f;
  bool playing_ = false;
  std::unique_ptr<Style> cur_, next_;
  Arranger arr_;
  bool hasNext_ = false;
  Rng rng_;

  int64_t pos_ = 0;
  double base_ = 0.0;
  int64_t baseIdx_ = 0;
  int64_t idx_ = 0;  // next step to schedule (monotonic)
  int curSpb_ = 0;   // stepsPerBeat of the part scheduled last (0 before the first step of a run)
  int schedPart_ = kPartA;
  bool ending_ = false;  // the arranger returned "stop": nothing more is scheduled
  double endAt_ = 0.0;   // when the last step ends
  double dispStart_ = 0.0;  // the step playing now
  int dispPart_ = -1, dispStep_ = 0, dispRun_ = 0;
  Queued q_[kQueue];  // sorted by time, descending: the earliest is at the back
  int qn_ = 0;
  StepRec recs_[kRecs];  // scheduled steps not yet reached by the clock (a FIFO ring)
  int recHead_ = 0, recCount_ = 0;
  QTick tq_[kTickQueue];  // sorted by time, descending (the earliest at the back)
  int tqn_ = 0;
  StepTick emitted_[kMaxTicks];  // the ticks of the last advance()
  int emittedN_ = 0;
  TonalTrack snaps_[kSnaps][kLayers];
  int snapNext_ = 0;
};

}  // namespace volt::drums
