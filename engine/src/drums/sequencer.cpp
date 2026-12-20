#include "drums/sequencer.h"

// STUB from the spine commit: the sequencer front implements this file.
namespace volt::drums {

void Sequencer::setSampleRate(float sr) { sr_ = sr; }
void Sequencer::setBpm(float bpm) { bpm_ = clampf(bpm, 40.0f, 240.0f); }
void Sequencer::setSeed(uint32_t seed) { rng_.s = seed ? seed : 1; }
void Sequencer::setPattern(const Pattern& p) { cur_ = p; }
void Sequencer::queuePattern(const Pattern& p) { next_ = p; hasNext_ = true; }
void Sequencer::start() { playing_ = true; }
void Sequencer::stop() { playing_ = false; }
int Sequencer::advance(int n, SeqHit* out, int maxOut) { (void)n; (void)out; (void)maxOut; return 0; }
int Sequencer::globalStep() const { return playing_ ? 0 : -1; }
int Sequencer::trackStep(int t) const { (void)t; return playing_ ? 0 : -1; }
float Sequencer::stepPhase() const { return 0.0f; }
double Sequencer::samplesPerStep() const { return (double)sr_ * 60.0 / (double)bpm_ / (double)cur_.stepsPerBeat; }

}  // namespace volt::drums
