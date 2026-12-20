#include "drums/drum_machine.h"
#include <cstring>

// STUB from the spine commit: the integration front implements this file (render, voices, bus,
// state publishing). The stub keeps the parameter values and the sequencer so everything links.
namespace volt::drums {

struct DrumMachine::Impl {
  float value[kNumDrumParams];
  float staged[kNumDrumParams];
  bool stagedSet[kNumDrumParams] = {};
  Sequencer seq;
  PatternMailbox mailbox;
};

DrumMachine::DrumMachine() : impl_(std::make_unique<Impl>()) {
  const ParamInfo* p = drumParams();
  for (int i = 0; i < kNumDrumParams; ++i) impl_->value[i] = impl_->staged[i] = p[i].def;
  setSampleRate(48000.0f);
}

DrumMachine::~DrumMachine() = default;

void DrumMachine::setSampleRate(float sr) { impl_->seq.setSampleRate(sr); }

void DrumMachine::setParam(int id, float n) {
  if (id >= 0 && id < kNumDrumParams) { impl_->value[id] = drumDenorm(id, n); impl_->stagedSet[id] = false; }
}
void DrumMachine::kitParam(int id, float n) {
  if (id >= 0 && id < kNumDrumParams) { impl_->staged[id] = drumDenorm(id, n); impl_->stagedSet[id] = true; }
}
void DrumMachine::kitCommit() {
  for (int i = 0; i < kNumDrumParams; ++i)
    if (impl_->stagedSet[i]) { impl_->value[i] = impl_->staged[i]; impl_->stagedSet[i] = false; }
}
void DrumMachine::trigger(int track, float velocity) { (void)track; (void)velocity; }
void DrumMachine::setPlaying(bool on) { if (on) impl_->seq.start(); else impl_->seq.stop(); }
void DrumMachine::setBpm(float bpm) { impl_->seq.setBpm(bpm); }
void DrumMachine::setScopeTrack(int track) { (void)track; }
void DrumMachine::render(float* l, float* r, int n) {
  std::memset(l, 0, sizeof(float) * n);
  std::memset(r, 0, sizeof(float) * n);
}
bool DrumMachine::playing() const { return impl_->seq.playing(); }
float DrumMachine::bpm() const { return impl_->seq.bpm(); }

bool DrumMachine::postPattern(const int32_t* data, int n, bool atBarEnd) {
  std::lock_guard<std::mutex> lock(postMutex_);
  PatternMsg& m = impl_->mailbox.back();
  if (!decodePattern(data, n, m.pattern)) return false;
  m.atBarEnd = atBarEnd;
  impl_->mailbox.publish();
  return true;
}

void DrumMachine::readState(int32_t* out) const {
  std::memset(out, 0, sizeof(int32_t) * kStateInts);
  out[1] = -1;
  out[3] = 1200;
  for (int t = 0; t < kTracks; ++t) out[4 + t] = -1;
}
int DrumMachine::scope(float* out, int n) const { (void)out; (void)n; return 0; }
float DrumMachine::value(int id) const { return impl_->value[id]; }
Sequencer& DrumMachine::sequencer() { return impl_->seq; }

}  // namespace volt::drums
