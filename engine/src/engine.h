#pragma once
#include <atomic>
#include <mutex>
#include <memory>
#include "accomp/accomp.h"
#include "arp.h"
#include "drums/bus.h"
#include "drums/drum_machine.h"
#include "event_queue.h"
#include "fx/chorus.h"
#include "fx/distortion.h"
#include "fx/fx_chain.h"
#include "params.h"
#include "synth_core.h"
#include "voice.h"

namespace volt {

// Mixer buses (Engine::postMix / mixState).
constexpr int kMixBuses = 3;
constexpr int kMixStateInts = 3;
enum MixBus : int { kMixSynth = 0, kMixDrums = 1, kMixAccomp = 2 };

class Engine {
 public:
  Engine();

  // Not concurrent with render(): call before the stream starts or after it stopped.
  void setSampleRate(float sr);

  // Any non-audio thread. Returns false when the queue is full (the event is dropped).
  bool post(const Event& e);

  // Audio thread only. Writes `frames` interleaved stereo float frames.
  void render(float* out, int frames);

  // Any thread.
  int activeVoices() const { return activeVoices_.load(std::memory_order_relaxed); }
  // Any thread. How many voices new notes may use (4..16). Voices above a lowered limit fade out in 15 ms.
  void setVoiceLimit(int n) { voiceLimitReq_.store(n < 4 ? 4 : (n > kMaxVoices ? kMaxVoices : n), std::memory_order_relaxed); }
  int voiceLimit() const { return voiceLimitReq_.load(std::memory_order_relaxed); }
  float peak() const { return peak_.load(std::memory_order_relaxed); }  // last block's peak, 0..1

  // Any non-audio thread. Loads a whole patch (normalized values for ids 0..count-1) as one unit:
  // either every value is queued or none is (returns false). Sounding voices fade out, the patch
  // snaps into place, and they fade back in. A later post() of the same parameter wins.
  bool postPatch(const float* normalized, int count);

  // Any non-audio thread. Loads a whole drum kit (normalized values for drum ids 0..count-1) as one
  // unit, like postPatch: all queued or none (false). Sounding drum voices fade in about 5 ms; the
  // sequencer keeps going. Never touches the synth.
  bool postKit(const float* normalized, int count);
  // Any non-audio thread: a pattern in the flat encoding of drums/pattern.h (see DrumMachine::postPattern).
  bool postPattern(const int32_t* data, int n, bool atBarEnd) { return drums_->postPattern(data, n, atBarEnd); }
  // Any non-audio thread: a rhythm in the flat encoding of drums/style.h (see DrumMachine::postStyle).
  bool postStyle(const int32_t* data, int n, bool atBarEnd) { return drums_->postStyle(data, n, atBarEnd); }
  // Any thread.
  void drumState(int32_t* out) const { drums_->readState(out); }
  float drumPeak() const { return drums_->peak(); }
  int drumScope(float* out, int n) const { return drums_->scope(out, n); }

  // ---- accompaniment (acomp design 7) ----
  // Any non-audio thread. Loads a whole patch (normalized values for synth ids 0..count-1) into layer
  // `layer` (drums::Layer), like postPatch: all queued or none (false, also for a bad layer). The layer's
  // sounding voices fade out, the patch snaps in, they fade back in.
  bool postLayerPatch(int layer, const float* normalized, int count);
  // Any thread: accomp::kAccStateInts values, layout in accomp/accomp.h.
  void accompState(int32_t* out) const;
  // ---- 3-bus mixer: a global gain per bus, independent of presets, kits and rhythms ----
  // Any non-audio thread. Linear gain 0..4 (clamped) for bus 0 synth, 1 drums, 2 accompaniment (3 layers + room).
  // Smoothed in the engine. Out-of-range bus: ignored (returns true). False only when the queue is full.
  bool postMix(int bus, float gain);
  // Any thread: kMixStateInts ints, the block peak of each bus after its mix gain and before the final limiter, *1000, 0..4000.
  void mixState(int32_t* out) const;
  // Any thread. Caps how many voices a layer may use (1..its fixed limit: bass 2, chord 6, pad 6). The audio
  // callback's load governor lowers it under load (governor.h).
  void setLayerVoiceCap(int layer, int n);
  int layerVoiceCap(int layer) const;
  // Any thread: true while some layer has a sounding voice (the governor sheds layer voices first only then).
  bool layersActive() const { return layersActive_.load(std::memory_order_relaxed); }

  // Tests only, not thread-safe: the smoothed real value the main synth's voices read.
  float value(int id) const { return core_.value(id); }
  // Tests only: the smoothed real value of a layer's synth, and its sounding voice count.
  float layerValue(int layer, int id) const { return layers_[layer].core->value(id); }
  int layerActiveVoices(int layer) const { return layers_[layer].core->activeVoices(); }
  // Audio thread (renderBlock applies the accompaniment's events with it); tests call it between renders.
  void applyLayerNote(const accomp::LayerNote& n);
  drums::DrumMachine& drums() { return *drums_; }
  accomp::Accompaniment& accomp() { return *accomp_; }

 private:
  void renderBlock();
  void handle(const Event& e);
  void keyDown(int note, float vel);
  void keyUp(int note);
  void runArp();
  float arpBpm() const;

  struct LayerSlot {
    std::unique_ptr<SynthCore> core;
    int maxVoices = 6;
    std::atomic<int> cap{6};
    float level = 0.8f;   // kAccLayerLevel
    bool mute = false;
    float gain = 0.0f;    // smoothed output gain
    int idle = 1 << 20;   // blocks since the last sounding voice (effects sleep after the tails)
    Distortion dist;
    Chorus chorus;
    alignas(16) float L[kBlock], R[kBlock];
  };

  EventQueue queue_;
  std::mutex postMutex_;  // serialises producers; never taken by the audio thread

  float sr_ = 48000.0f;
  SynthCore core_;               // the main synth
  std::unique_ptr<FxChain> fx_;  // allocated in the constructor (~17 MB), off the audio thread
  std::unique_ptr<drums::DrumMachine> drums_;  // allocated in the constructor, off the audio thread
  std::unique_ptr<accomp::Accompaniment> accomp_;
  std::atomic<int32_t> accState_[accomp::kAccStateInts];  // published once per block for accompState()
  float mixTarget_[kMixBuses] = {1.0f, 1.0f, 1.0f};  // audio thread only
  float mixGain_[kMixBuses] = {1.0f, 1.0f, 1.0f};    // smoothed
  std::atomic<int32_t> mixState_[kMixStateInts] = {};
  LayerSlot layers_[drums::kLayers];
  std::unique_ptr<drums::DrumBus> room_;  // one room reverb shared by the three layers
  float roomSend_[kBlock];
  int roomHot_ = 0;  // samples of reverb tail left to render after the layers went quiet
  std::atomic<bool> layersActive_{false};
  alignas(16) float drumL_[kBlock], drumR_[kBlock];
  Arp arp_;
  bool arpOn_ = false;
  bool keyHeld_[128] = {};
  float keyVel_[128] = {};

  alignas(16) float blockL_[kBlock], blockR_[kBlock];  // aligned: the sst effects load them with SIMD
  int blockPos_ = kBlock;  // kBlock = nothing buffered

  std::atomic<int> voiceLimitReq_{kMaxVoices};
  std::atomic<int> activeVoices_{0};
  std::atomic<float> peak_{0.0f};
};

}  // namespace volt
