#include "drums/sequencer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace volt::drums {

namespace {
constexpr double kFlamSeconds = 0.020;
inline int64_t roundSample(double t) { return (int64_t)std::floor(t + 0.5); }
}  // namespace

Sequencer::Sequencer() : cur_(std::make_unique<Style>()), next_(std::make_unique<Style>()) {
  cur_->has[kPartA] = true;  // an empty legacy pattern still plays (blank bars), like the sequencer before the arranger
  arr_.setStyle(cur_.get());
}

void Sequencer::setSampleRate(float sr) { sr_ = sr > 1000.0f ? sr : 1000.0f; }

void Sequencer::setBpm(float bpm) {
  if (!std::isfinite(bpm)) return;  // NaN/inf would stall advance(): ignore
  const double before = samplesPerStep();
  bpm_ = clampf(bpm, 40.0f, 240.0f);
  if (playing_) retime(samplesPerStep() / before);
}

void Sequencer::setSeed(uint32_t seed) { rng_.s = seed ? seed : 1; }

namespace {
// A single pattern as a rhythm: only part A, a bar as long as the pattern.
void wrap(Style& st, const Pattern& p) {
  st.parts[kPartA] = p;
  for (int i = 0; i < kParts; ++i) st.has[i] = false;
  st.has[kPartA] = true;
  st.barSteps = p.length < 1 ? 1 : (p.length > kMaxSteps ? kMaxSteps : p.length);
  st.serial = 0;
  st.changeMask = 0;
  st.sevenths = false;
  for (int i = 0; i < kParts; ++i)
    for (int l = 0; l < kLayers; ++l) st.tonal[i][l] = TonalTrack{};  // legacy mode: silent tonal tracks
}
}  // namespace

int Sequencer::partSpb(int part) const { return cur_->parts[part].stepsPerBeat == 3 ? 3 : 4; }

void Sequencer::setPattern(const Pattern& p) {
  const double before = samplesPerStep();
  wrap(*cur_, p);
  arr_.setStyle(cur_.get());
  arr_.forceA();
  if (playing_) {
    if (curSpb_ != 0) curSpb_ = partSpb(schedPart_);
    retime(samplesPerStep() / before);
  }
}

void Sequencer::queuePattern(const Pattern& p) {
  if (!playing_) {
    wrap(*cur_, p);
    hasNext_ = false;
    arr_.setStyle(cur_.get());
    arr_.forceA();
    return;
  }
  wrap(*next_, p);
  hasNext_ = true;
}

void Sequencer::setStyle(const Style& s) {
  const double before = samplesPerStep();
  *cur_ = s;
  arr_.setStyle(cur_.get());
  if (playing_) {
    if (curSpb_ != 0) curSpb_ = partSpb(schedPart_);
    retime(samplesPerStep() / before);
  }
}

void Sequencer::queueStyle(const Style& s) {
  if (!playing_) {
    *cur_ = s;
    hasNext_ = false;
    arr_.setStyle(cur_.get());
    return;
  }
  *next_ = s;
  hasNext_ = true;
}

const Pattern& Sequencer::pattern() const {
  return cur_->parts[playing_ && dispPart_ >= 0 ? dispPart_ : kPartA];
}

void Sequencer::swapQueued() {
  cur_.swap(next_);
  hasNext_ = false;
  arr_.swapStyle(cur_.get());
}

void Sequencer::start() {
  playing_ = true;
  pos_ = 0;
  base_ = 0.0;
  baseIdx_ = 0;
  idx_ = 0;
  curSpb_ = 0;
  schedPart_ = kPartA;
  ending_ = false;
  endAt_ = 0.0;
  dispStart_ = 0.0;
  qn_ = 0;
  tqn_ = 0;
  emittedN_ = 0;
  recHead_ = recCount_ = 0;
  arr_.setStyle(cur_.get());
  arr_.start();
  dispPart_ = arr_.cursorPart();
  dispStep_ = 0;
  dispRun_ = 0;
}

void Sequencer::finishRun() {
  playing_ = false;
  ending_ = false;
  qn_ = 0;
  tqn_ = 0;
  recHead_ = recCount_ = 0;
  arr_.stop();
}

void Sequencer::stop() {
  if (hasNext_) {  // a pending switch applies now, so the next start plays it
    cur_.swap(next_);
    hasNext_ = false;
    arr_.setStyle(cur_.get());
  }
  playing_ = false;
  ending_ = false;
  qn_ = 0;
  tqn_ = 0;
  recHead_ = recCount_ = 0;
  arr_.stop();
}

double Sequencer::samplesPerStep() const {
  int spb = curSpb_;
  if (spb == 0) {
    const int cp = arr_.cursorPart();
    spb = partSpb(cp >= 0 ? cp : kPartA);
  }
  return (double)sr_ * 60.0 / (double)bpm_ / (double)spb;
}

void Sequencer::retime(double ratio) {
  if (ratio == 1.0) return;
  const double now = (double)pos_;
  auto map = [&](double x) { return now + (x - now) * ratio; };
  base_ = map(base_);
  dispStart_ = map(dispStart_);
  endAt_ = map(endAt_);
  for (int i = 0; i < qn_; ++i) q_[i].t = map(q_[i].t);
  for (int i = 0; i < tqn_; ++i) tq_[i].t = map(tq_[i].t);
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
  if (hasNext_ && arr_.atBarLine()) swapQueued();  // a rhythm switch: the new style starts at this bar line

  const ArrStep a = arr_.next();
  if (a.part < 0) {  // the ending finished (or no ending, stopped at the bar line): the run ends when this step would start
    ending_ = true;
    endAt_ = nominalStart;
    return;
  }
  const Pattern& pat = cur_->parts[a.part];

  const int spb = pat.stepsPerBeat == 3 ? 3 : 4;
  if (spb != curSpb_) {  // the step length changes here: the timeline counts from this step
    base_ = nominalStart;
    baseIdx_ = idx_;
    curSpb_ = spb;
  }
  schedPart_ = a.part;

  StepRec rec{nominalStart, a.part, a.step, a.run};
  if (recCount_ == kRecs) {  // overflow: drop the oldest
    recHead_ = (recHead_ + 1) % kRecs;
    --recCount_;
  }
  recs_[(recHead_ + recCount_) % kRecs] = rec;
  ++recCount_;

  const double sps = samplesPerStep();
  const bool swingOn = spb != 3 && (a.step & 1);  // parity of the step inside the part, so a fill entered mid-bar swings right
  const double swingDelay = swingOn ? (2.0 * clampf((float)pat.swing, 50.0f, 75.0f) / 100.0 - 1.0) * sps : 0.0;
  const double flam = kFlamSeconds * (double)sr_;

  // The step's tick: nominal start plus swing, with a snapshot of the part's tonal tracks.
  if (tqn_ < kTickQueue) {
    TonalTrack* snap = snaps_[snapNext_];
    snapNext_ = (snapNext_ + 1) % kSnaps;
    for (int l = 0; l < kLayers; ++l) snap[l] = cur_->tonal[a.part][l];
    StepTick tk;
    tk.part = a.part;
    tk.step = a.step;
    tk.run = a.run;
    tk.stepsPerBeat = spb;
    tk.barSteps = cur_->barSteps;
    tk.changeMask = cur_->changeMask;
    tk.sevenths = cur_->sevenths;
    tk.tonal = snap;
    const double tt = nominalStart + swingDelay;
    int i = 0;
    while (i < tqn_ && tq_[i].t > tt) ++i;
    std::memmove(&tq_[i + 1], &tq_[i], sizeof(QTick) * (size_t)(tqn_ - i));
    tq_[i].t = tt;
    tq_[i].tk = tk;
    ++tqn_;
  }

  bool anySolo = false;
  const int tc = std::min<int>(pat.trackCount, kMaxPatternTracks);
  for (int t = 0; t < tc; ++t)
    if (pat.tracks[t].kind == kDrumTrack && pat.tracks[t].solo) anySolo = true;

  for (int t = 0; t < tc; ++t) {
    const PatternTrack& tr = pat.tracks[t];
    if (tr.kind != kDrumTrack) continue;
    const int len = std::min<int>(kMaxSteps, std::max<int>(1, tr.length));
    const Step& s = tr.steps[a.run % len];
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
}

int Sequencer::advance(int n, SeqHit* out, int maxOut) {
  emittedN_ = 0;
  if (!playing_ || n <= 0) return 0;
  const int64_t endPos = pos_ + n;
  // Schedule every step whose earliest possible hit (half a step early for micro, plus the flam
  // grace) falls before the end of this span.
  while (!ending_) {
    const double sps = samplesPerStep();
    const double look = 0.5 * sps + kFlamSeconds * (double)sr_ + 2.0;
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

  emittedN_ = 0;
  while (tqn_ > 0 && emittedN_ < kMaxTicks) {
    const QTick& e = tq_[tqn_ - 1];
    const int64_t at = roundSample(e.t);
    if (at >= endPos) break;
    StepTick tk = e.tk;
    tk.offset = (int)std::min<int64_t>(n - 1, std::max<int64_t>(0, at - pos_));
    emitted_[emittedN_++] = tk;
    --tqn_;
  }
  pos_ = endPos;

  // The step playing now is the latest scheduled one that has started.
  while (recCount_ > 0 && recs_[recHead_].start <= (double)pos_) {
    dispStart_ = recs_[recHead_].start;
    dispPart_ = recs_[recHead_].part;
    dispStep_ = recs_[recHead_].step;
    dispRun_ = recs_[recHead_].run;
    recHead_ = (recHead_ + 1) % kRecs;
    --recCount_;
  }

  // The ending is over: the run stops once its last hits are out (a late micro or swing hit may trail the step).
  if (ending_ && (double)pos_ >= endAt_ && ((qn_ == 0 && tqn_ == 0) || (double)pos_ >= endAt_ + samplesPerStep())) finishRun();
  return count;
}

int Sequencer::ticks(StepTick* out, int max) const {
  const int c = std::min(emittedN_, max);
  for (int i = 0; i < c; ++i) out[i] = emitted_[i];
  return c;
}

int Sequencer::part() const { return playing_ ? dispPart_ : -1; }
int Sequencer::globalStep() const { return playing_ ? dispStep_ : -1; }

int Sequencer::bar() const {
  const int b = cur_->barSteps < 1 ? 1 : cur_->barSteps;
  return playing_ ? dispStep_ / b : 0;
}

int Sequencer::trackStep(int t) const {
  const Pattern& p = pattern();
  if (!playing_ || t < 0 || t >= std::min<int>(p.trackCount, kMaxPatternTracks)) return -1;
  const int len = std::min<int>(kMaxSteps, std::max<int>(1, p.tracks[t].length));
  return dispRun_ % len;
}

float Sequencer::stepPhase() const {
  if (!playing_) return 0.0f;
  const double ph = ((double)pos_ - dispStart_) / samplesPerStep();
  return (float)(ph < 0.0 ? 0.0 : (ph > 1.0 ? 1.0 : ph));
}

}  // namespace volt::drums
