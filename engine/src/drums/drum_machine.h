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
#include "util.h"

// The drum machine (design section 3): sequencer, 12 voices, digital-era stages, drum bus.
// Lives inside volt::Engine, which forwards the drum events and calls render() once per block.
// Nothing here allocates after the constructor.
namespace volt::drums {

// Layout of readState() (also read by Kotlin, DrumState):
//   [0] playing 0/1   [1] globalStep (-1 stopped)   [2] stepPhase * 1000   [3] bpm * 10
//   [4 .. 15]  current step of each of the 12 tracks (-1 stopped)
//   [16 .. 27] hit counter of each track (grows by one on every hit, sequencer or pad)
//   [28 .. 39] current level of each voice * 1000 (0..1000, for the pads' glow)
constexpr int kStateInts = 40;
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
  void trigger(int track, float velocity);  // pad or MIDI, at the start of the next block; velocity 0..1
  void setPlaying(bool on);                 // start from step 0 / stop (voices ring out)
  void setBpm(float bpm);
  void setScopeTrack(int track);
  void render(float* l, float* r, int n);   // writes (not adds) n <= 64 samples of the drum bus output

  bool playing() const;  // audio thread: for the arpeggiator's tempo
  float bpm() const;     // audio thread

  // ---- producer side (any one non-audio thread at a time; serialised inside) ----
  // Decodes and publishes a pattern. atBarEnd = false: replace now, keep position (an edit);
  // true: switch at the end of the current bar. Returns false when the data does not decode.
  bool postPattern(const int32_t* data, int n, bool atBarEnd);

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
