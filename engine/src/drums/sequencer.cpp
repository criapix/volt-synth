#include "drums/sequencer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace volt::drums {

namespace {
constexpr double kFlamSeconds = 0.020;
inline int64_t roundSample(double t) { return (int64_t)std::floor(t + 0.5); }
}  // namespace

void Sequencer::setSampleRate(float sr) { sr_ = sr > 1000.0f ? sr : 1000.0f; }

void Sequencer::setBpm(float bpm) {
  if (!std::isfinite(bpm)) return;  // NaN/inf would stall advance(): ignore
  const double before = samplesPerStep();
  bpm_ = clampf(bpm, 40.0f, 240.0f);
  if (playing_) retime(samplesPerStep() / before);
}

void Sequencer::setSeed(uint32_t seed) { rng_.s = seed ? seed : 1; }

void Sequencer::setPattern(const Pattern& p) {
  const double before = samplesPerStep();
  cur_ = p;
  if (playing_) retime(samplesPerStep() / before);
}

void Sequencer::queuePattern(const Pattern& p) {
  if (!playing_) {
    cur_ = p;
    hasNext_ = false;
    return;
  }
  next_ = p;
  hasNext_ = true;
}

void Sequencer::start() {
  playing_ = true;
  pos_ = 0;
  base_ = 0.0;
  baseIdx_ = 0;
  idx_ = 0;
  gs_ = 0;
  dispStart_ = 0.0;
  dispGs_ = 0;
  qn_ = 0;
  recHead_ = recCount_ = 0;
}

void Sequencer::stop() {
  if (hasNext_) { cur_ = next_; hasNext_ = false; }  // a pending switch applies now, so the next start plays it
  playing_ = false;
  qn_ = 0;
  recHead_ = recCount_ = 0;
}

double Sequencer::samplesPerStep() const {
  const int spb = cur_.stepsPerBeat == 3 ? 3 : 4;
  return (double)sr_ * 60.0 / (double)bpm_ / (double)spb;
}

void Sequencer::retime(double ratio) {
  if (ratio == 1.0) return;
  const double now = (double)pos_;
  auto map = [&](double x) { return now + (x - now) * ratio; };
  base_ = map(base_);
  dispStart_ = map(dispStart_);
  for (int i = 0; i < qn_; ++i) q_[i].t = map(q_[i].t);
  for (int i = 0; i < recCount_; ++i) {
    StepRec& r = recs_[(recHead_ + i) % kRecs];
    r.start = map(r.start);
  }
}

void Sequencer::push(double t, int track, int voice, float velocity, bool accent, int artic) {
  if (qn_ >= kQueue) return;  // kQueue covers the worst pattern; never allocate
  // Descending order: the new entry goes before every entry that is not later than it, so entries
  // with equal times keep their insertion order when popped from the back.
  int i = 0;
  while (i < qn_ && q_[i].t > t) ++i;
  std::memmove(&q_[i + 1], &q_[i], sizeof(Queued) * (size_t)(qn_ - i));
  q_[i].t = t;
  q_[i].h = SeqHit{track, voice, 0, velocity, accent, artic};
  ++qn_;
}

void Sequencer::scheduleStep(double nominalStart) {
  int g = gs_;
  const int barLen = std::max<int>(1, cur_.length);
  if (g > 0 && g % barLen == 0 && hasNext_) {  // end of the bar: switch patterns
    cur_ = next_;
    hasNext_ = false;
    g = 0;
    gs_ = 0;
    base_ = nominalStart;  // the new pattern's step length counts from here
    baseIdx_ = idx_;
  }

  StepRec rec{nominalStart, g};
  if (recCount_ == kRecs) {  // overflow: drop the oldest
    recHead_ = (recHead_ + 1) % kRecs;
    --recCount_;
  }
  recs_[(recHead_ + recCount_) % kRecs] = rec;
  ++recCount_;

  const double sps = samplesPerStep();
  const bool swingOn = cur_.stepsPerBeat != 3 && (g & 1);
  const double swingDelay = swingOn ? (2.0 * clampf((float)cur_.swing, 50.0f, 75.0f) / 100.0 - 1.0) * sps : 0.0;
  const double flam = kFlamSeconds * (double)sr_;

  bool anySolo = false;
  const int tc = std::min<int>(cur_.trackCount, kMaxPatternTracks);
  for (int t = 0; t < tc; ++t)
    if (cur_.tracks[t].kind == kDrumTrack && cur_.tracks[t].solo) anySolo = true;

  for (int t = 0; t < tc; ++t) {
    const PatternTrack& tr = cur_.tracks[t];
    if (tr.kind != kDrumTrack) continue;
    const int len = std::min<int>(kMaxSteps, std::max<int>(1, tr.length));
    const Step& s = tr.steps[g % len];
    if (!s.on) continue;
    // one roll per played step, even for muted tracks, so muting does not shift the random stream
    const bool pass = rng_.unipolar() * 100.0f < (float)s.probability;
    if (!pass) continue;
    if (tr.mute || (anySolo && !tr.solo)) continue;

    const int micro = std::min(50, std::max(-50, (int)s.micro));
    const double t0 = nominalStart + swingDelay + (double)micro / 100.0 * sps;
    const float vel = clampf((float)s.velocity, 0.0f, 127.0f) / 127.0f;
    const int r = std::min<int>(4, std::max<int>(1, s.ratchet));
    if (s.flam) push(t0 - flam, t, tr.voice, vel * 0.5f, s.accent != 0, s.artic);
    for (int i = 0; i < r; ++i) push(t0 + (double)i * sps / (double)r, t, tr.voice, vel, s.accent != 0, s.artic);
  }

  ++idx_;
  ++gs_;
}

int Sequencer::advance(int n, SeqHit* out, int maxOut) {
  if (!playing_ || n <= 0) return 0;
  const int64_t endPos = pos_ + n;
  const double sps = samplesPerStep();
  // Schedule every step whose earliest possible hit (half a step early for micro, plus the flam
  // grace) falls before the end of this span.
  const double look = 0.5 * sps + kFlamSeconds * (double)sr_ + 2.0;
  for (;;) {
    const double ts = base_ + (double)(idx_ - baseIdx_) * sps;
    if (ts - look >= (double)endPos) break;
    scheduleStep(ts);
  }

  int count = 0;
  while (qn_ > 0 && count < maxOut) {
    const Queued& e = q_[qn_ - 1];
    const int64_t at = roundSample(e.t);
    if (at >= endPos) break;
    SeqHit h = e.h;
    h.offset = (int)std::min<int64_t>(n - 1, std::max<int64_t>(0, at - pos_));
    out[count++] = h;
    --qn_;
  }
  pos_ = endPos;

  // The step playing now is the latest scheduled one that has started.
  while (recCount_ > 0 && recs_[recHead_].start <= (double)pos_) {
    dispStart_ = recs_[recHead_].start;
    dispGs_ = recs_[recHead_].gs;
    recHead_ = (recHead_ + 1) % kRecs;
    --recCount_;
  }
  return count;
}

int Sequencer::globalStep() const { return playing_ ? dispGs_ : -1; }

int Sequencer::trackStep(int t) const {
  if (!playing_ || t < 0 || t >= std::min<int>(cur_.trackCount, kMaxPatternTracks)) return -1;
  const int len = std::min<int>(kMaxSteps, std::max<int>(1, cur_.tracks[t].length));
  return dispGs_ % len;
}

float Sequencer::stepPhase() const {
  if (!playing_) return 0.0f;
  const double ph = ((double)pos_ - dispStart_) / samplesPerStep();
  return (float)(ph < 0.0 ? 0.0 : (ph > 1.0 ? 1.0 : ph));
}

}  // namespace volt::drums
