#include "engine.h"
#include <cstring>

namespace volt {

namespace {
// Fixed voice limits of the layers (acomp design 7.1), by drums::Layer.
const int kLayerVoices[drums::kLayers] = {2, 6, 6};
const float kLayerDefaultLevel = 0.8f;
const float kLayerDefaultSend = 0.1f;  // reverb send of a layer whose patch has the reverb off
}  // namespace

Engine::Engine() : core_(kMaxVoices, 0) {
  std::memset(blockL_, 0, sizeof(blockL_));
  std::memset(blockR_, 0, sizeof(blockR_));
  std::memset(drumL_, 0, sizeof(drumL_));
  std::memset(drumR_, 0, sizeof(drumR_));
  std::memset(roomSend_, 0, sizeof(roomSend_));
  fx_ = std::make_unique<FxChain>(48000.0f);
  drums_ = std::make_unique<drums::DrumMachine>();
  accomp_ = std::make_unique<accomp::Accompaniment>();
  room_ = std::make_unique<drums::DrumBus>();
  for (int l = 0; l < drums::kLayers; ++l) {
    LayerSlot& s = layers_[l];
    s.maxVoices = kLayerVoices[l];
    s.cap.store(s.maxVoices, std::memory_order_relaxed);
    s.level = kLayerDefaultLevel;
    s.core = std::make_unique<SynthCore>(s.maxVoices, (uint32_t)(l + 1));
    s.core->setForcePoly(true);
    s.core->setVoiceLimit(s.maxVoices);
    std::memset(s.L, 0, sizeof(s.L));
    std::memset(s.R, 0, sizeof(s.R));
  }
  for (auto& a : accState_) a.store(0, std::memory_order_relaxed);
  accState_[accomp::kAsRoot].store(-1, std::memory_order_relaxed);
  accState_[accomp::kAsKey].store(-1, std::memory_order_relaxed);
  accState_[accomp::kAsSplit].store(accomp::kDefaultSplit, std::memory_order_relaxed);
  setSampleRate(48000.0f);
}

void Engine::setSampleRate(float sr) {
  sr_ = sr;
  blockPos_ = kBlock;
  core_.setSampleRate(sr);
  if (fx_) fx_->setSampleRate(sr);
  arp_.setSampleRate(sr);
  if (drums_) drums_->setSampleRate(sr);
  if (accomp_) accomp_->setSampleRate(sr);
  if (room_) room_->setSampleRate(sr);
  for (auto& s : layers_) {
    if (!s.core) continue;
    s.core->setSampleRate(sr);
    s.dist.setSampleRate(sr);
    s.chorus.setSampleRate(sr);
  }
}

bool Engine::post(const Event& e) {
  std::lock_guard<std::mutex> lock(postMutex_);
  return queue_.push(e);
}

bool Engine::postPatch(const float* n, int count) {
  if (count > kNumParams) count = kNumParams;
  std::lock_guard<std::mutex> lock(postMutex_);
  if (queue_.freeSpace() < count + 1) return false;
  for (int i = 0; i < count; ++i) queue_.push({Event::PatchParam, i, n[i]});
  queue_.push({Event::PatchCommit, 0, 0.0f});
  return true;
}

bool Engine::postLayerPatch(int layer, const float* n, int count) {
  if (layer < 0 || layer >= drums::kLayers || !n || count <= 0) return false;
  if (count > kNumParams) count = kNumParams;
  std::lock_guard<std::mutex> lock(postMutex_);
  if (queue_.freeSpace() < count + 1) return false;
  for (int i = 0; i < count; ++i) queue_.push({Event::LayerParam, (layer << 16) | i, n[i]});
  queue_.push({Event::LayerCommit, layer, 0.0f});
  return true;
}

void Engine::accompState(int32_t* out) const {
  for (int i = 0; i < accomp::kAccStateInts; ++i) out[i] = accState_[i].load(std::memory_order_relaxed);
}

bool Engine::postMix(int bus, float gain) {
  if (bus < 0 || bus >= kMixBuses) return true;  // ignored (nothing to queue); not a "full" condition
  return post({Event::MixLevel, bus, clampf(gain, 0.0f, 4.0f)});
}

void Engine::mixState(int32_t* out) const {
  for (int i = 0; i < kMixStateInts; ++i) out[i] = mixState_[i].load(std::memory_order_relaxed);
}

void Engine::setLayerVoiceCap(int layer, int n) {
  if (layer < 0 || layer >= drums::kLayers) return;
  LayerSlot& s = layers_[layer];
  s.cap.store(n < 1 ? 1 : (n > s.maxVoices ? s.maxVoices : n), std::memory_order_relaxed);
}

int Engine::layerVoiceCap(int layer) const {
  if (layer < 0 || layer >= drums::kLayers) return 0;
  return layers_[layer].cap.load(std::memory_order_relaxed);
}

bool Engine::postKit(const float* n, int count) {
  if (count > drums::kNumDrumParams) count = drums::kNumDrumParams;
  std::lock_guard<std::mutex> lock(postMutex_);
  if (queue_.freeSpace() < count + 1) return false;
  for (int i = 0; i < count; ++i) queue_.push({Event::DrumKitParam, i, n[i]});
  queue_.push({Event::DrumKitCommit, 0, 0.0f});
  return true;
}

void Engine::render(float* out, int frames) {
  Event e;
  while (queue_.pop(e)) handle(e);
  core_.flushFm();
  for (auto& s : layers_) s.core->flushFm();

  int done = 0;
  while (done < frames) {
    if (blockPos_ == kBlock) { renderBlock(); blockPos_ = 0; }
    int n = frames - done;
    if (n > kBlock - blockPos_) n = kBlock - blockPos_;
    for (int i = 0; i < n; ++i) {
      out[2 * (done + i)] = blockL_[blockPos_ + i];
      out[2 * (done + i) + 1] = blockR_[blockPos_ + i];
    }
    blockPos_ += n;
    done += n;
  }
}

void Engine::applyLayerNote(const accomp::LayerNote& n) {
  if (n.layer >= drums::kLayers) return;
  LayerSlot& s = layers_[n.layer];
  switch (n.kind) {
    case accomp::LayerNote::kOn: if (!s.mute) s.core->noteOn(n.note, n.velocity); break;
    case accomp::LayerNote::kOff: s.core->noteOff(n.note); break;
    case accomp::LayerNote::kGlide: if (!s.mute) s.core->glide(n.from, n.note, n.velocity); break;
    case accomp::LayerNote::kAllOff: s.core->allOff(); break;
  }
}

void Engine::handle(const Event& e) {
  switch (e.type) {
    case Event::NoteOn:
      core_.flushFm();
      if (e.b <= 0.0f) {
        if (!accomp_->noteOff(e.a)) keyUp(e.a);
      } else if (!accomp_->noteOn(e.a, e.b)) {
        keyDown(e.a, e.b);
        // In SPLIT only the chord starts the drums (Accompaniment::takeStart), not a right-hand note.
        if (accomp_->mode() != accomp::kSplit) drums_->noteStart();  // sync start (arranger design 5)
      }
      break;
    case Event::NoteOff:
      if (!accomp_->noteOff(e.a)) keyUp(e.a);
      break;
    case Event::SetParam: core_.setParam(e.a, e.b); break;
    case Event::PatchParam: core_.patchParam(e.a, e.b); break;
    case Event::PatchCommit: core_.patchCommit(); break;
    case Event::PitchBend: core_.setBend(e.b); break;
    case Event::ModWheel: core_.setModWheel(e.b); break;
    case Event::Aftertouch: core_.setAftertouch(e.b); break;  // analog ignores it
    case Event::Breath: core_.setBreath(e.b); break;
    case Event::DrumParam: drums_->setParam(e.a, e.b); break;
    case Event::DrumKitParam: drums_->kitParam(e.a, e.b); break;
    case Event::DrumKitCommit: drums_->kitCommit(); break;
    case Event::DrumTrigger: drums_->trigger(e.a & 0xff, clampf(e.b, 0.0f, 1.0f), (e.a >> 8) & 3); break;
    case Event::DrumPlay: drums_->setPlaying(e.a != 0); break;
    case Event::DrumBpm: drums_->setBpm(e.b); break;
    case Event::DrumScope: drums_->setScopeTrack(e.a); break;
    case Event::DrumArr: drums_->arranger(e.a); break;
    case Event::AccompCmd: {
      const int cmd = e.a & 0xff, layer = (e.a >> 8) & 0xff;
      if (layer < drums::kLayers) {
        if (cmd == accomp::kAccLayerLevel) layers_[layer].level = clampf(e.b, 0.0f, 1.0f);
        else if (cmd == accomp::kAccLayerMute) layers_[layer].mute = e.b > 0.5f;
      }
      accomp_->command(cmd, layer, e.b);
      break;
    }
    case Event::LayerParam: {
      const int layer = (e.a >> 16) & 0xff;
      if (layer < drums::kLayers) layers_[layer].core->patchParam(e.a & 0xffff, e.b);
      break;
    }
    case Event::LayerCommit:
      if (e.a >= 0 && e.a < drums::kLayers) layers_[e.a].core->patchCommit();
      break;
    case Event::MixLevel:
      if (e.a >= 0 && e.a < kMixBuses) mixTarget_[e.a] = clampf(e.b, 0.0f, 4.0f);
      break;
    case Event::Sustain: core_.setSustain(e.b > 0.5f); break;  // the layers ignore the pedal
    case Event::AllNotesOff:
      core_.killAll();
      arp_.clear();
      std::memset(keyHeld_, 0, sizeof(keyHeld_));
      for (auto& s : layers_) s.core->allOff();
      break;
  }
}

void Engine::keyDown(int note, float vel) {
  if (note < 0 || note > 127) return;
  keyHeld_[note] = true;
  keyVel_[note] = vel;
  if (arpOn_) arp_.keyDown(note, vel); else core_.noteOn(note, vel);
}

void Engine::keyUp(int note) {
  if (note < 0 || note > 127) return;
  keyHeld_[note] = false;
  if (arpOn_) arp_.keyUp(note); else core_.noteOff(note);
}

// While the drum sequencer plays, it is the master clock: the arpeggiator follows its tempo.
// Stopped, the arpeggiator keeps the preset's own arp.bpm (old presets play as before).
float Engine::arpBpm() const { return drums_->playing() ? drums_->bpm() : core_.value(kArpBpm); }

void Engine::runArp() {
  const bool on = core_.value(kArpOn) > 0.5f;
  if (on != arpOn_) {
    if (on) {
      for (int n = 0; n < 128; ++n) if (keyHeld_[n]) { core_.noteOff(n, true); arp_.keyDown(n, keyVel_[n]); }
    } else {
      const int s = arp_.clear();
      if (s >= 0) core_.noteOff(s, true);
      for (int n = 0; n < 128; ++n) if (keyHeld_[n]) core_.noteOn(n, keyVel_[n]);
    }
    arpOn_ = on;
  }
  if (!arpOn_) return;
  arp_.setHold(core_.value(kArpHold) > 0.5f);
  const ArpSettings s{(int)core_.value(kArpMode), (int)core_.value(kArpOctaves), (int)core_.value(kArpDivision), arpBpm(), core_.value(kArpGate)};
  ArpEvent ev[8];
  const int n = arp_.advance(kBlock, s, ev, 8);
  for (int i = 0; i < n; ++i) {
    if (ev[i].on) core_.noteOn(ev[i].note, ev[i].vel); else core_.noteOff(ev[i].note, true);
  }
}

void Engine::renderBlock() {
  core_.setVoiceLimit(voiceLimitReq_.load(std::memory_order_relaxed));
  core_.beginBlock();
  for (auto& s : layers_) {
    s.core->setVoiceLimit(s.cap.load(std::memory_order_relaxed));
    s.core->beginBlock();
  }

  runArp();

  // 1. The drums render first, so their steps (ticks) are known for this block.
  drums_->render(drumL_, drumR_, kBlock);
  // 2./3. The accompaniment turns the ticks into notes for the layers.
  {
    drums::StepTick ticks[drums::DrumMachine::kMaxTicks];
    const int nt = drums_->ticks(ticks, drums::DrumMachine::kMaxTicks);
    accomp::LayerNote ev[accomp::Accompaniment::kMaxEvents];
    const int ne = accomp_->process(ticks, nt, drums_->playing(), kBlock, ev, accomp::Accompaniment::kMaxEvents);
    for (int i = 0; i < ne; ++i) applyLayerNote(ev[i]);
  }
  // 4. The first chord of SPLIT starts the drums (one block late: 0.33 ms).
  if (accomp_->takeStart()) drums_->noteStart();

  // 5. The main synth and its effect chain, as always.
  std::memset(blockL_, 0, sizeof(blockL_));
  std::memset(blockR_, 0, sizeof(blockR_));
  core_.render(blockL_, blockR_);
  fx_->process(core_.values(), blockL_, blockR_);

  // 6. The layers: voices, then their own cheap distortion and chorus; the room reverb is shared.
  float lgain[drums::kLayers], send[drums::kLayers];
  float peakL[drums::kLayers] = {};
  bool anyLayer = false;
  std::memset(roomSend_, 0, sizeof(roomSend_));
  for (int l = 0; l < drums::kLayers; ++l) {
    LayerSlot& s = layers_[l];
    SynthCore& c = *s.core;
    std::memset(s.L, 0, sizeof(s.L));
    std::memset(s.R, 0, sizeof(s.R));
    const bool sounding = c.anyActive();
    s.idle = sounding ? 0 : (s.idle < (1 << 20) ? s.idle + 1 : s.idle);
    if (sounding) { c.render(s.L, s.R); anyLayer = true; }
    // Effects sleep once the voices are gone and the chorus line is empty (1024 samples = 64 blocks).
    if (s.idle < 80) {
      const float* v = c.values();
      if (v[kFxDistOn] >= 0.5f) s.dist.process(s.L, s.R, v[kFxDistDrive], v[kFxDistTone], v[kFxDistMix]);
      if (v[kFxChorusOn] >= 0.5f) s.chorus.process(s.L, s.R, (int)v[kFxChorusMode], v[kFxChorusMix]);
    }
    const float mv = c.value(kMasterVolume);
    const float target = s.mute ? 0.0f : s.level * mv * mv * 2.0f;
    s.gain += (target - s.gain) * 0.1f;
    lgain[l] = s.gain;
    send[l] = c.value(kFxReverbOn) >= 0.5f ? c.value(kFxReverbMix) : kLayerDefaultSend;
  }
  layersActive_.store(anyLayer, std::memory_order_relaxed);

  // Per-sample: patch fades, gain, reverb send.
  float lsumL[kBlock] = {}, lsumR[kBlock] = {};
  for (int l = 0; l < drums::kLayers; ++l) {
    LayerSlot& s = layers_[l];
    for (int i = 0; i < kBlock; ++i) {
      const float g = lgain[l] * s.core->stepFade();
      const float a = s.L[i] * g, b = s.R[i] * g;
      lsumL[i] += a; lsumR[i] += b;
      roomSend_[i] += 0.5f * (a + b) * send[l];
      const float m = std::fabs(a) > std::fabs(b) ? std::fabs(a) : std::fabs(b);
      if (m > peakL[l]) peakL[l] = m;
    }
  }
  // Room reverb on the layers' sum; it sleeps after its tail has died.
  if (anyLayer) roomHot_ = (int)(sr_ * 4.0f);
  if (roomHot_ > 0) {
    drums::BusSettings bs;
    bs.roomSize = 0.5f;
    bs.roomDecay = clampf(layers_[drums::kLayerPad].core->value(kFxReverbDecay), 0.5f, 3.0f);
    bs.roomLevel = 1.0f;
    bs.drive = 0.0f;
    bs.compOn = false;
    bs.gate = false;
    room_->process(bs, lsumL, lsumR, roomSend_, kBlock);
    roomHot_ -= kBlock;
  }

  // 7. Mix: main synth (master volume, patch fade) + layers + drums, then the soft limiter.
  // Each bus has a global mix gain (postMix), smoothed: per block it moves 10% of the way to its target (like the
  // layer gains) and inside the block it ramps linearly, so there are no steps. At the default 1.0 the ramp is
  // exactly 1.0 and the output is bit-identical to a mix without it.
  float g0[kMixBuses], dg[kMixBuses], bpk[kMixBuses] = {};
  for (int b = 0; b < kMixBuses; ++b) {
    const float t = mixTarget_[b];
    float g1 = mixGain_[b] + (t - mixGain_[b]) * 0.1f;
    if (std::fabs(t - g1) < 1e-4f) g1 = t;
    g0[b] = mixGain_[b];
    dg[b] = (g1 - g0[b]) * (1.0f / (float)kBlock);
    mixGain_[b] = g1;
  }
  const float vol = core_.value(kMasterVolume) * core_.value(kMasterVolume) * 2.0f;
  float pk = 0.0f;
  for (int s = 0; s < kBlock; ++s) {
    const float fadeGain = core_.stepFade();
    const float gs = g0[kMixSynth] + dg[kMixSynth] * (float)(s + 1);
    const float gd = g0[kMixDrums] + dg[kMixDrums] * (float)(s + 1);
    const float ga = g0[kMixAccomp] + dg[kMixAccomp] * (float)(s + 1);
    // The synth's patch fade must not touch the drums or the layers: they join after it, before the limiter.
    // The synth's mix gain comes after its volume and fade (the portrait peak below therefore includes it).
    const float synthL = blockL_[s] * vol * fadeGain * gs, synthR = blockR_[s] * vol * fadeGain * gs;
    const float dL = drumL_[s] * gd, dR = drumR_[s] * gd;
    const float aL = lsumL[s] * ga, aR = lsumR[s] * ga;
    {
      const float ms = std::fabs(synthL) > std::fabs(synthR) ? std::fabs(synthL) : std::fabs(synthR);
      const float md = std::fabs(dL) > std::fabs(dR) ? std::fabs(dL) : std::fabs(dR);
      const float ma = std::fabs(aL) > std::fabs(aR) ? std::fabs(aL) : std::fabs(aR);
      if (ms > bpk[kMixSynth]) bpk[kMixSynth] = ms;
      if (md > bpk[kMixDrums]) bpk[kMixDrums] = md;
      if (ma > bpk[kMixAccomp]) bpk[kMixAccomp] = ma;
    }
    const float l = std::tanh(synthL + aL + dL), r = std::tanh(synthR + aR + dR);
    blockL_[s] = l; blockR_[s] = r;
    // The peak (it feeds the synth's live portrait) measures the synth alone, before the drums and layers join.
    float pl = l, pr = r;
    if (drumL_[s] != 0.0f || drumR_[s] != 0.0f || lsumL[s] != 0.0f || lsumR[s] != 0.0f) { pl = std::tanh(synthL); pr = std::tanh(synthR); }
    const float a = std::fabs(pl) > std::fabs(pr) ? std::fabs(pl) : std::fabs(pr);
    if (a > pk) pk = a;
  }
  peak_.store(pk, std::memory_order_relaxed);
  for (int b = 0; b < kMixBuses; ++b) mixState_[b].store((int32_t)(clampf(bpk[b], 0.0f, 4.0f) * 1000.0f), std::memory_order_relaxed);
  activeVoices_.store(core_.activeVoices(), std::memory_order_relaxed);

  // The accompaniment state: [0..5] from the logic, [6..8] the block peak of each layer * 1000.
  int32_t st[accomp::kAccStateInts] = {};
  accomp_->readState(st);
  for (int l = 0; l < drums::kLayers; ++l) st[accomp::kAsLevels + l] = (int32_t)(clampf(peakL[l], 0.0f, 1.0f) * 1000.0f);
  for (int i = 0; i < accomp::kAccStateInts; ++i) accState_[i].store(st[i], std::memory_order_relaxed);
}

}  // namespace volt
