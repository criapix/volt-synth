#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include "drums/bus.h"
#include "drums/drum_params.h"
#include "drums/drum_voice.h"
#include "drums/era.h"
#include "drums/mailbox.h"
#include "drums/sequencer.h"
#include "drums/style.h"
#include "util.h"

// The drum machine (design section 3): arranger, sequencer, 16 voices, digital-era stages, drum bus.
// Lives inside volt::Engine, which forwards the drum events and calls render() once per block.
// Nothing here allocates after the constructor.
namespace volt::drums {

// Layout of readState() (also read by Kotlin, DrumState; arranger design 5.1):
//   [0] playing 0/1   [1] step inside the playing part (-1 stopped)   [2] stepPhase * 1000   [3] bpm * 10
//   [4 .. 19]  current step of each of the 16 tracks (-1 stopped)
//   [20 .. 35] hit counter of each track (grows by one on every hit, sequencer or pad)
//   [36 .. 51] current level of each voice * 1000 (0..1000, for the pads' glow)
//   [52] part playing (Part 0..7, -1 stopped)   [53] pending part (-1 none)   [54] bar inside the part (0..)
//   [55] current variation (kPartA = 1 / kPartB = 2)   [56] armed: bit 0 intro, bit 1 sync
//   [57] fill target (kPartA / kPartB, -1 none)   [58] serial of the style playing (Style::serial)
//   [59 .. 63] reserved (0)
constexpr int kStateInts = 64;
constexpr int kStSteps = 4, kStHits = 20, kStLevels = 36;
constexpr int kStPart = 52, kStPending = 53, kStBar = 54, kStVariation = 55, kStArmed = 56, kStFillTarget = 57, kStSerial = 58;
constexpr int kScopeSamples = 512;  // the last hit of the scope track, decimated to this many points

class DrumMachine {
 public:
  DrumMachine();
  ~DrumMachine();
  void setSampleRate(float sr);  // not concurrent with render()

  // ---- audio thread (Engine::handle forwards the events) ----
  void setParam(int id, float normalized);  // a single change, applied now
  void kitParam(int id, float normalized);  // staged, applied by kitCommit()
  void kitCommit();                         // applies the staged kit; sounding voices fade out in about 5 ms, the sequencer keeps going
  void trigger(int track, float velocity, int artic = 0);  // pad or MIDI, at the start of the next block; velocity 0..1, artic 0..3
  void setPlaying(bool on);                 // start (from the intro when armed, else the current variation, step 0) / stop now
  void arranger(int command);               // an ArrCommand (style.h; arranger design 5)
  void noteStart();                         // a synth note-on: starts the drums when sync is armed and they are stopped
  void setBpm(float bpm);
  void setScopeTrack(int track);
  void render(float* l, float* r, int n);   // writes (not adds) n <= 64 samples of the drum bus output
  // Audio thread, after render(): the steps that started inside that render() span, in time order (acomp design 7.5).
  // Copies at most `max` and returns the count. Each tick's `tonal` stays valid until the next render().
  static constexpr int kMaxTicks = 8;
  int ticks(StepTick* out, int max) const;

  bool playing() const;  // audio thread: for the arpeggiator's tempo
  float bpm() const;     // audio thread

  // ---- producer side (any one non-audio thread at a time; serialised inside) ----
  // Decodes and publishes a pattern. atBarEnd = false: replace now, keep position (an edit);
  // true: switch at the end of the current bar. Returns false when the data does not decode.
  bool postPattern(const int32_t* data, int n, bool atBarEnd);
  // Decodes and publishes a rhythm (style.h). atBarEnd = false: replace now, keep the part and the
  // position (an edit); true: switch at the next bar line, keeping the variation (a rhythm change).
  // While a bar-end switch is pending, a later "now" post replaces the pending style instead (the
  // app keeps sending edits as bar-end until readState()[58] shows the new serial). False when the
  // data does not decode.
  bool postStyle(const int32_t* data, int n, bool atBarEnd);

  // ---- any thread ----
  void readState(int32_t* out) const;      // kStateInts values, layout above
  float peak() const { return peak_.load(std::memory_order_relaxed); }  // last block's peak of the drum output
  int scope(float* out, int n) const;      // copies min(n, kScopeSamples) points of the last hit on the scope track; returns the count

  // Tests only, not thread-safe.
  float value(int id) const;
  Sequencer& sequencer();

 private:
  // The integration front owns everything below this line.
  struct Impl;
  std::unique_ptr<Impl> impl_;
  std::mutex postMutex_;
  std::atomic<float> peak_{0.0f};
};

}  // namespace volt::drums
