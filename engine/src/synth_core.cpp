#include "synth_core.h"
#include <cstring>

namespace volt {

namespace {
enum Mode { kPoly = 0, kMono = 1, kLegato = 2, kUnison = 3 };
const float kVoiceGain = 0.35f;
const float kFmGain = 0.45f;  // calibrated in plan 6 task 7: median of the 256 DX7 factory voices -16.0 dB -> -23 dB
const int kFadeSamples = 256;  // ~5 ms at 48 kHz
}  // namespace

SynthCore::SynthCore(int maxVoices, uint32_t salt) {
  if (maxVoices < 1) maxVoices = 1;
  if (maxVoices > kMaxVoices) maxVoices = kMaxVoices;
  nVoices_ = (maxVoices + 3) & ~3;
  limit_ = maxVoices;
  for (int i = 0; i < kNumParams; ++i) target_[i] = value_[i] = pending_[i] = kParams[i].def;
  for (int i = 0; i < kMaxVoices; ++i) voices_[i].seed(0x9E3779B9u * (uint32_t)(i + 1) + salt * 0x85EBCA6Bu);
  globalLfo_.seed(0xC0FFEEu + salt * 0x27D4EB2Fu);
  std::memset(io_, 0, sizeof(io_));
  std::memset(mono_, 0, sizeof(mono_));
  std::memset(stack_, 0, sizeof(stack_));
  fm_ = std::make_unique<FmBlock>();
  setSampleRate(48000.0f);
  fm_->setPatch(value_);
}

void SynthCore::setSampleRate(float sr) {
  sr_ = sr;
  smooth_ = 1.0f - std::exp(-(float)kBlock / (0.010f * sr));  // 10 ms time constant
  for (auto& f : filters_) f.setSampleRate(sr);
  fm_->setSampleRate(sr);  // tables first; setPatch reads the rate tables
  fm_->setPatch(value_);
}

void SynthCore::setParam(int id, float b) {
  if (id < 0 || id >= kNumParams) return;
  target_[id] = denorm(id, b);
  if (kParams[id].curve == Curve::Step) value_[id] = target_[id];
  pendingSet_[id] = false;  // an explicit change after a patch overrides the patch's value
  if (id == kEngineType) { syncEngineType(); fmDirty_ = true; }  // kills voices now, patch pushed once later
  else if (id >= kFmOp1R1 && fmMode_) fmDirty_ = true;           // analog: the type switch re-syncs
}

void SynthCore::patchParam(int id, float b) {
  if (id >= 0 && id < kNumParams) { pending_[id] = denorm(id, b); pendingSet_[id] = true; }
}

void SynthCore::patchCommit() {
  bool sounding = false;
  for (auto& v : voices_) if (v.active) { sounding = true; break; }
  if (sounding) fade_ = Fade::Out;
  else { applyPending(); fade_ = Fade::None; fadeGain_ = 1.0f; }
}

void SynthCore::applyPending() {
  for (int i = 0; i < kNumParams; ++i)
    if (pendingSet_[i]) { target_[i] = value_[i] = pending_[i]; pendingSet_[i] = false; }
  syncEngineType();
  fm_->setPatch(value_);
  fmDirty_ = false;
}

void SynthCore::killVoice(Voice& v) {
  if (fmMode_) fm_->kill((int)(&v - voices_));
  v.kill();
}

void SynthCore::releaseVoice(Voice& v) {
  if (fmMode_) fm_->noteOff((int)(&v - voices_));
  v.release();
}

void SynthCore::quickReleaseVoice(Voice& v) {
  if (fmMode_) fm_->quickRelease((int)(&v - voices_));
  v.quickRelease();
}

void SynthCore::killAllVoices() {
  // Both renderers, whatever the mode: nothing may sound with the wrong one.
  for (int i = 0; i < kMaxVoices; ++i) { fm_->kill(i); voices_[i].kill(); }
}

void SynthCore::killAll() {
  for (auto& v : voices_) killVoice(v);
  stackSize_ = 0;
}

void SynthCore::syncEngineType() {
  const bool fm = value_[kEngineType] >= 0.5f;
  if (fm == fmMode_) return;
  killAllVoices();
  stackSize_ = 0;
  fmMode_ = fm;
}

void SynthCore::setSustain(bool on) {
  sustain_ = on;
  if (!sustain_)
    for (auto& v : voices_) if (v.active && v.sustained) releaseVoice(v);
}

void SynthCore::setVoiceLimit(int n) {
  if (n < 1) n = 1;
  if (n > nVoices_) n = nVoices_;
  if (n == limit_) return;
  limit_ = n;
  for (int i = n; i < nVoices_; ++i)
    if (voices_[i].active) quickReleaseVoice(voices_[i]);
}

void SynthCore::startVoice(Voice& v, int note, float velocity, float detune, float pan, float gain) {
  const bool glide = value_[kVoiceGlide] > 0.001f && anyNoteYet_ && value_[kVoiceGlideLegato] < 0.5f;
  if (!v.active) {
    const int index = (int)(&v - voices_);
    filters_[index / 4].resetLane(index % 4);
  }
  v.start(note, velocity, glide ? lastPitch_ : (float)note, detune, pan, gain);
  v.age = ++counter_;
  if (fmMode_) fm_->noteOn((int)(&v - voices_), note, velocity, kFmGain);
}

Voice* SynthCore::allocPoly(int note) {
  const int n = limit_;
  for (int i = 0; i < n; ++i) if (voices_[i].active && voices_[i].note == note) return &voices_[i];  // same key: reuse
  for (int i = 0; i < n; ++i) if (!voices_[i].active) return &voices_[i];
  Voice* best = nullptr;
  for (int i = 0; i < n; ++i) if (voices_[i].releasing() && (!best || voices_[i].age < best->age)) best = &voices_[i];
  if (best) return best;
  best = &voices_[0];
  for (int i = 0; i < n; ++i) if (voices_[i].age < best->age) best = &voices_[i];
  return best;
}

void SynthCore::noteOn(int note, float velocity) {
  keyVel_[note & 127] = velocity;
  const int mode = forcePoly_ ? (int)kPoly : (int)value_[kVoiceMode];
  if (mode == kPoly) {
    startVoice(*allocPoly(note), note, velocity, 0.0f, 0.0f, kVoiceGain);
  } else {
    // Mono family: remember the key, play it on the first n voices.
    for (int i = 0; i < stackSize_; ++i)
      if (stack_[i] == note) { std::memmove(stack_ + i, stack_ + i + 1, sizeof(int) * (stackSize_ - i - 1)); --stackSize_; break; }
    if (stackSize_ == 16) { std::memmove(stack_, stack_ + 1, sizeof(int) * 15); --stackSize_; }
    stack_[stackSize_++] = note;

    int n = mode == kUnison && !fmMode_ ? (int)value_[kVoiceUnison] : 1;  // FM: one voice, retriggered
    if (n > limit_) n = limit_;
    const bool legato = !fmMode_ && mode == kLegato && stackSize_ > 1 && voices_[0].active && voices_[0].held;
    const float gain = kVoiceGain / std::sqrt((float)n);
    for (int i = 0; i < kMaxVoices; ++i) {
      Voice& v = voices_[i];
      if (i >= n) { if (v.active && !v.releasing()) releaseVoice(v); continue; }
      const float pos = n > 1 ? 2.0f * (float)i / (float)(n - 1) - 1.0f : 0.0f;  // -1..1
      if (legato) v.retarget(note);
      else startVoice(v, note, velocity, 0.5f * value_[kVoiceDetune] * pos, value_[kVoiceSpread] * pos, gain);
    }
  }
  lastPitch_ = (float)note;
  anyNoteYet_ = true;
}

void SynthCore::releaseOrSustain(Voice& v) {
  if (sustain_) { v.held = false; v.sustained = true; }
  else releaseVoice(v);
}

void SynthCore::noteOff(int note, bool ignoreSustain) {
  const bool pedal = sustain_;
  if (ignoreSustain) sustain_ = false;
  const int mode = forcePoly_ ? (int)kPoly : (int)value_[kVoiceMode];
  if (mode == kPoly) {
    for (auto& v : voices_) if (v.active && v.held && v.note == note) releaseOrSustain(v);
  } else {
    bool wasTop = stackSize_ > 0 && stack_[stackSize_ - 1] == note;
    for (int i = 0; i < stackSize_; ++i)
      if (stack_[i] == note) { std::memmove(stack_ + i, stack_ + i + 1, sizeof(int) * (stackSize_ - i - 1)); --stackSize_; break; }
    if (stackSize_ == 0) {
      for (auto& v : voices_) if (v.active && v.held) releaseOrSustain(v);
    } else if (wasTop) {
      const int top = stack_[stackSize_ - 1];
      for (int i = 0; i < kMaxVoices; ++i) {
        Voice& v = voices_[i];
        if (!(v.active && v.held)) continue;
        if (fmMode_) startVoice(v, top, keyVel_[top & 127] > 0.0f ? keyVel_[top & 127] : 0.7f, 0.0f, 0.0f, kVoiceGain);  // msfa cannot retarget: retrigger
        else v.retarget(top);
      }
      lastPitch_ = (float)stack_[stackSize_ - 1];
    }
  }
  sustain_ = pedal;
}

void SynthCore::glide(int from, int to, float velocity) {
  for (int i = 0; i < nVoices_; ++i) {
    Voice& v = voices_[i];
    if (!(v.active && v.held && v.note == from)) continue;
    if (fmMode_) startVoice(v, to, velocity, 0.0f, 0.0f, kVoiceGain);  // msfa cannot retarget: retrigger
    else v.retarget(to);
    lastPitch_ = (float)to;
    return;
  }
  noteOn(to, velocity);
}

void SynthCore::allOff() {
  for (int i = 0; i < nVoices_; ++i) {
    Voice& v = voices_[i];
    if (v.active && !v.releasing()) releaseVoice(v);
    v.held = false; v.sustained = false;
  }
  stackSize_ = 0;
}

void SynthCore::beginBlock() {
  if (fade_ == Fade::Out && fadeGain_ <= 0.0f) { applyPending(); fade_ = Fade::In; }
  for (int i = 0; i < kNumParams; ++i)
    if (kParams[i].curve != Curve::Step) value_[i] += (target_[i] - value_[i]) * smooth_;

  const int model = (int)value_[kFilterModel];
  if (model != model_) { model_ = model; for (auto& f : filters_) f.setModel(model); }
}

float SynthCore::stepFade() {
  if (fade_ == Fade::Out) { fadeGain_ -= 1.0f / (float)kFadeSamples; if (fadeGain_ < 0.0f) fadeGain_ = 0.0f; }
  else if (fade_ == Fade::In) { fadeGain_ += 1.0f / (float)kFadeSamples; if (fadeGain_ >= 1.0f) { fadeGain_ = 1.0f; fade_ = Fade::None; } }
  return fadeGain_;
}

void SynthCore::render(float* blockL, float* blockR) {
  BlockCtx c;
  c.p = value_;
  c.sr = sr_;
  c.dt = (float)kBlock / sr_;
  c.bend = bend_ * value_[kVoiceBend];
  if (fmMode_) fm_->setBend(bend_, (int)value_[kVoiceBend]);
  c.modWheel = modWheel_;
  c.lfo1Global = globalLfo_.tick((int)value_[kLfo1Wave], value_[kLfo1Rate], 0.0f, c.dt);

  int active = 0;
  if (fmMode_) {
    std::memset(mono_, 0, sizeof(mono_));
    fm_->render(mono_, kBlock);
    for (int s = 0; s < kBlock; ++s) { blockL[s] += mono_[s]; blockR[s] += mono_[s]; }  // mono, centred
    for (int i = 0; i < nVoices_; ++i) {
      Voice& v = voices_[i];
      if (v.active && !fm_->active(i)) v.kill();  // the FM envelope ended
      if (v.active) ++active;
    }
  }
  for (int q = 0; q < (fmMode_ ? 0 : nVoices_ / 4); ++q) {
    bool any = false;
    float cutoff[4] = {1000.0f, 1000.0f, 1000.0f, 1000.0f};
    for (int lane = 0; lane < 4; ++lane) {
      Voice& v = voices_[q * 4 + lane];
      if (v.active) { cutoff[lane] = v.pre(c, io_[q], lane); any = true; }
      else for (int s = 0; s < kBlock; ++s) io_[q][s][lane] = 0.0f;
    }
    if (!any) continue;
    for (int lane = 0; lane < 4; ++lane)
      if (voices_[q * 4 + lane].active) filters_[q].setLane(lane, cutoff[lane], value_[kFilterReso]);
    filters_[q].process(io_[q]);
    filters_[q].endBlock();
    for (int lane = 0; lane < 4; ++lane) {
      Voice& v = voices_[q * 4 + lane];
      if (!v.active) continue;
      v.post(c, io_[q], lane, blockL, blockR);
      if (v.active) ++active;
    }
  }
  active_ = active;
}

}  // namespace volt
