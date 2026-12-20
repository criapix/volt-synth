#include "accomp/accomp.h"
#include <cmath>

namespace volt::accomp {

namespace {
inline bool bitGet(const uint64_t* b, int k) { return (b[k >> 6] >> (k & 63)) & 1u; }
inline void bitSet(uint64_t* b, int k, bool on) {
  if (on) b[k >> 6] |= 1ull << (k & 63); else b[k >> 6] &= ~(1ull << (k & 63));
}
}  // namespace

Accompaniment::Accompaniment() {
  setSampleRate(48000.0f);
  harm_.reset();
  keys_.reset();
}

void Accompaniment::setSampleRate(float sr) {
  sr_ = sr;
  recog_.setSampleRate(sr);
  stepSamples_ = sr * 0.125f;  // 120 BPM, 4 steps a beat, until the ticks say otherwise
  beatSamples_ = stepSamples_ * 4.0f;
  keys_.setBarSamples(beatSamples_ * 4.0f);
}

void Accompaniment::setMode(int m) {
  if (m == mode_) return;
  mode_ = m;
  recog_.reset();
  harm_.reset();
  chord_ = Chord{};
  startPending_ = false;
  graceOn_ = false;
}

void Accompaniment::command(int cmd, int layer, float value) {
  switch (cmd) {
    case kAccMode: setMode((int)value < kManual ? kManual : ((int)value > kSplit ? kSplit : (int)value)); break;
    case kAccSplit: split_ = (int)value < 0 ? 0 : ((int)value > 127 ? 127 : (int)value); break;
    case kAccLearnSplit: learning_ = !learning_; break;
    case kAccMemory: memory_ = value > 0.5f; break;
    case kAccKey: lockedKey_ = (int)value >= 0 && (int)value < 24 ? (int)value : -1; break;
    case kAccLayerOctave:
      if (layer >= 0 && layer < drums::kLayers) players_.setOctave(layer, (int)value);
      break;
    default: break;
  }
}

bool Accompaniment::noteOn(int note, float) {
  if (note < 0 || note > 127) return false;
  if (learning_) {
    learning_ = false;
    split_ = note;
    bitSet(consumed_, note, true);
    return true;
  }
  if (mode_ == kSplit && note < split_) {
    bitSet(consumed_, note, true);
    recog_.noteOn(note, now_);
    return true;
  }
  if (mode_ == kAuto) {
    keys_.noteOn(note % 12);
    if (graceOn_ && now_ <= graceEnd_) {
      // A late note inside the grace window: redo the decision with it, as on a strong beat, from the chord
      // before the change point. The players pick the revised chord up at the next step.
      graceHarm_.noteOn(note, true, beatSamples_);
      harm_ = graceHarm_;
      chord_ = decideAuto(graceFrom_);
    } else {
      harm_.noteOn(note, strongNow_, beatSamples_);
    }
  }
  return false;
}

bool Accompaniment::noteOff(int note) {
  if (note < 0 || note > 127) return false;
  if (bitGet(consumed_, note)) {
    bitSet(consumed_, note, false);
    recog_.noteOff(note, now_);
    return true;
  }
  if (mode_ == kAuto) {
    harm_.noteOff(note);
    if (graceOn_) graceHarm_.noteOff(note);
  }
  return false;
}

bool Accompaniment::takeStart() {
  bool s = startPending_;
  startPending_ = false;
  return s;
}

int Accompaniment::effectiveKey() const { return lockedKey_ >= 0 ? lockedKey_ : keys_.key(); }

bool Accompaniment::isChangePoint(const drums::StepTick& t) const {
  const int spb = t.stepsPerBeat < 1 ? 1 : t.stepsPerBeat;
  const int bar = t.barSteps < 1 ? 1 : t.barSteps;
  const int pos = (t.step < 0 ? 0 : t.step) % bar;
  if (pos % spb != 0) return false;
  const int beat = pos / spb;
  const int beats = bar / spb < 1 ? 1 : bar / spb;
  int mask = t.changeMask;
  if (mask == 0) mask = beats == 4 ? 0x5 : 0x1;  // default: beats 1 and 3 of a 4 beat bar, else the downbeat
  return beat < 31 && ((mask >> beat) & 1);
}

void Accompaniment::advance(int samples) {
  if (samples <= 0) return;
  now_ += samples;
  if (mode_ == kAuto) {
    harm_.advance(samples);
    if (graceOn_) {
      if (now_ > graceEnd_) graceOn_ = false; else graceHarm_.advance(samples);
    }
    keys_.advance(samples, lockedKey_ >= 0 ? (uint16_t)0 : harm_.heldPcs());
  }
  if (mode_ == kSplit && recog_.update(now_, memory_, chord_)) {
    if (chord_.valid() && !playing_) startPending_ = true;
  }
}

// The AUTO decision from `from` over the current state of harm_: a full chord on the keys wins, else the harmonizer.
Chord Accompaniment::decideAuto(const Chord& from) {
  const int key = effectiveKey();
  if (harm_.heldCount() >= 3) {
    uint8_t notes[Harmonizer::kMaxHeld];
    const int n = harm_.heldNotes(notes);
    const Chord c = recognizeChord(notes, n, false);
    if (c.valid()) {
      harm_.decide(from, -1, graceSevenths_, beatSamples_);  // consume the window
      return c;
    }
  }
  return harm_.decide(from, key, graceSevenths_, beatSamples_);
}

void Accompaniment::onTick(const drums::StepTick& t, Sink& s) {
  // Tempo: the spacing of consecutive steps.
  if (lastTickTime_ >= 0 && t.part == lastPart_ && t.run == lastRun_ + 1 && now_ > lastTickTime_) {
    const float d = (float)(now_ - lastTickTime_);
    stepSamples_ += (d - stepSamples_) * 0.25f;
    const int spb = t.stepsPerBeat < 1 ? 1 : t.stepsPerBeat;
    beatSamples_ = stepSamples_ * (float)spb;
    keys_.setBarSamples(stepSamples_ * (float)(t.barSteps < 1 ? 1 : t.barSteps));
  }
  lastTickTime_ = now_;
  lastPart_ = t.part;
  lastRun_ = t.run;

  const bool changePoint = isChangePoint(t);
  strongNow_ = changePoint;
  if (mode_ == kAuto && changePoint) {
    graceHarm_ = harm_;  // the state before the decision, for a late note
    graceFrom_ = chord_;
    graceSevenths_ = t.sevenths;
    float g = 0.08f * sr_;
    if (g > stepSamples_) g = stepSamples_;
    graceEnd_ = now_ + (int64_t)g;
    graceOn_ = true;
    chord_ = decideAuto(chord_);
  }
  players_.tick(t, chord_, s);
}

void Accompaniment::emitAllOff(Sink& s) {
  for (int l = 0; l < drums::kLayers; ++l) s.push(LayerNote::kAllOff, l, 0, 0, 0.0f);
}

int Accompaniment::process(const drums::StepTick* ticks, int nTicks, bool playing, int frames, LayerNote* out, int max) {
  Sink s;
  s.out = out;
  s.max = max;
  playing_ = playing;
  const bool active = playing && mode_ != kManual;

  int cursor = 0;
  for (int i = 0; i < nTicks; ++i) {
    int off = ticks[i].offset;
    if (off < cursor) off = cursor;
    if (off > frames) off = frames;
    advance(off - cursor);
    cursor = off;
    if (active) onTick(ticks[i], s);
  }
  advance(frames - cursor);

  if (!active) {
    if (!silenced_) {
      emitAllOff(s);
      players_.reset();
      silenced_ = true;
    }
  } else {
    silenced_ = false;
    if (!chord_.valid()) players_.releaseAll(s);  // the memory is off and the keys are up
  }
  return s.n;
}

Chord Accompaniment::chord() const { return chord_; }
int Accompaniment::mode() const { return mode_; }

void Accompaniment::readState(int32_t* out) const {
  out[kAsRoot] = chord_.valid() ? chord_.root : -1;
  out[kAsType] = chord_.valid() ? chord_.type : 0;
  out[kAsKey] = effectiveKey();
  out[kAsFlags] = (lockedKey_ >= 0 ? 1 : 0) | (learning_ ? 2 : 0) | (memory_ ? 4 : 0);
  out[kAsMode] = mode_;
  out[kAsSplit] = split_;
}

}  // namespace volt::accomp
