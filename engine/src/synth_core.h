#pragma once
#include <memory>
#include "filter.h"
#include "fm/fm_block.h"
#include "lfo.h"
#include "params.h"
#include "voice.h"

namespace volt {

// One complete synth without effects: the smoothed parameter table with the patch fade, the voices and
// filters, the FM block, the mono stack with glide, and note on/off with sustain, bend and wheel.
// Engine owns one for the main synth (plus the arpeggiator, MIDI controllers and effects around it) and
// three more for the accompaniment layers (acomp design 7.1).
// Audio thread: everything except the constructor and setSampleRate().
class SynthCore {
 public:
  // maxVoices: how many voices the core can ever use (1..kMaxVoices). salt: 0 for the main synth;
  // other cores use a different one so their noise and drift differ.
  explicit SynthCore(int maxVoices = kMaxVoices, uint32_t salt = 0);

  void setSampleRate(float sr);  // not concurrent with the audio thread

  // Layer cores always play polyphonically, whatever the patch says in voice.mode.
  void setForcePoly(bool on) { forcePoly_ = on; }

  // ---- parameters ----
  void setParam(int id, float normalized);      // Event::SetParam
  void patchParam(int id, float normalized);    // Event::PatchParam: staged
  void patchCommit();                           // Event::PatchCommit: fade out, apply, fade in
  void flushFm() { if (fmDirty_) { fm_->setPatch(value_); fmDirty_ = false; } }
  float value(int id) const { return value_[id]; }
  const float* values() const { return value_; }

  // ---- notes ----
  void noteOn(int note, float velocity);
  void noteOff(int note, bool ignoreSustain = false);
  void setSustain(bool on);
  void setBend(float v) { bend_ = clampf(v, -1.0f, 1.0f); }
  void setModWheel(float v) { modWheel_ = clampf(v, 0.0f, 1.0f); fm_->setModWheel(modWheel_); }
  void setAftertouch(float v) { fm_->setAftertouch(clampf(v, 0.0f, 1.0f)); }
  void setBreath(float v) { fm_->setBreath(clampf(v, 0.0f, 1.0f)); }
  void killAll();                                // panic: silent now, stack cleared
  // Layer API: the voice playing `from` moves to `to` with no new attack (analog: retarget; FM retriggers,
  // because msfa cannot retarget). With no such voice, `to` is a plain note on.
  void glide(int from, int to, float velocity);
  void allOff();                                 // release every sounding voice (sustain ignored)

  // How many voices new notes may use. Voices above a lowered limit fade out in 15 ms.
  void setVoiceLimit(int n);
  int voiceLimit() const { return limit_; }
  int activeVoices() const { return active_; }
  bool anyActive() const { for (int i = 0; i < nVoices_; ++i) if (voices_[i].active) return true; return false; }

  // ---- rendering, once per kBlock ----
  void beginBlock();                             // limit, patch fade, smoothing: before the arpeggiator runs
  void render(float* left, float* right);        // ADDS kBlock samples of the voices (no effects)
  // Per sample: the patch fade gain (1 when no patch change is running).
  float stepFade();

 private:
  void applyPending();
  void releaseOrSustain(Voice& v);
  void releaseVoice(Voice& v);
  void quickReleaseVoice(Voice& v);
  void killVoice(Voice& v);
  void killAllVoices();
  void syncEngineType();
  Voice* allocPoly(int note);
  void startVoice(Voice& v, int note, float velocity, float detune, float pan, float gain);

  float sr_ = 48000.0f;
  float target_[kNumParams];  // real values the parameters are heading to
  float value_[kNumParams];   // smoothed real values the voices read
  float smooth_ = 1.0f;
  float pending_[kNumParams];
  bool pendingSet_[kNumParams] = {};
  enum class Fade { None, Out, In };
  Fade fade_ = Fade::None;
  float fadeGain_ = 1.0f;

  std::unique_ptr<FmBlock> fm_;  // allocated in the constructor, off the audio thread
  bool fmMode_ = false;
  bool fmDirty_ = false;  // fm.* or engine.type changed: setPatch once after the event drain
  bool forcePoly_ = false;
  alignas(16) float mono_[kBlock];
  float keyVel_[128] = {};

  int nVoices_;  // multiple of 4
  Voice voices_[kMaxVoices];
  uint64_t counter_ = 0;
  int stack_[16];  // held keys in mono modes, oldest first
  int stackSize_ = 0;
  float lastPitch_ = 60.0f;
  bool anyNoteYet_ = false;
  bool sustain_ = false;
  float bend_ = 0.0f, modWheel_ = 0.0f;
  Lfo globalLfo_;
  QuadFilter filters_[kMaxVoices / 4];
  int model_ = -1;

  alignas(16) float io_[kMaxVoices / 4][kBlock][4];
  int limit_;
  int active_ = 0;
};

}  // namespace volt
