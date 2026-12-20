#include "accomp/accomp.h"

namespace volt::accomp {

// Spine stubs (front E-ACC implements them): no chord, no notes, nothing consumed.
Accompaniment::Accompaniment() {}
void Accompaniment::setSampleRate(float sr) { sr_ = sr; }

void Accompaniment::command(int cmd, int, float value) {
  switch (cmd) {
    case kAccMode: mode_ = (int)value < kManual ? kManual : ((int)value > kSplit ? kSplit : (int)value); break;
    case kAccSplit: split_ = (int)value; break;
    case kAccMemory: memory_ = value > 0.5f; break;
    case kAccKey: lockedKey_ = (int)value; break;
    default: break;
  }
}

bool Accompaniment::noteOn(int, float) { return false; }
bool Accompaniment::noteOff(int) { return false; }
bool Accompaniment::takeStart() { return false; }
int Accompaniment::process(const drums::StepTick*, int, bool, int, LayerNote*, int) { return 0; }
Chord Accompaniment::chord() const { return Chord{}; }
int Accompaniment::mode() const { return mode_; }

void Accompaniment::readState(int32_t* out) const {
  out[kAsRoot] = -1;
  out[kAsType] = 0;
  out[kAsKey] = lockedKey_;
  out[kAsFlags] = (lockedKey_ >= 0 ? 1 : 0) | (memory_ ? 4 : 0);
  out[kAsMode] = mode_;
  out[kAsSplit] = split_;
}

}  // namespace volt::accomp
