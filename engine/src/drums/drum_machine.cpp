#include "drums/drum_machine.h"
#include <algorithm>
#include <cmath>
#include <cstring>

// The drum machine (design 3.1, 3.4, 3.6): style/pattern mailbox -> arranger + sequencer -> 16 voices
// (model -> era -> level -> pan) -> room send + dry mix -> bus -> volume. Everything is sized in the
// constructor; render() never allocates, locks or blocks.
namespace volt::drums {

namespace {

constexpr int kMaxChunk = DrumBus::kMaxBlock;  // 64: the bus' own limit
constexpr int kMaxHits = kTracks + Sequencer::kMaxHits;
constexpr float kPi = 3.14159265358979f;
constexpr float kChokeSeconds = 0.003f;   // closed hat cuts the open one
constexpr float kCommitSeconds = 0.005f;  // kit change fades the sounding voices
constexpr float kSmoothSeconds = 0.010f;  // level / pan / send / volume / room level
constexpr float kScopeSeconds = 0.5f;

struct Hit {
  int voice;
  int offset;
  float velocity;
  bool accent;
  int artic;
};

inline int tp(int track, int param) { return trackParam(track, param); }

}  // namespace

struct DrumMachine::Impl {
  float sr = 48000.0f;

  // Parameter values (real units) and the staged kit.
  float value[kNumDrumParams];
  float staged[kNumDrumParams];
  bool stagedSet[kNumDrumParams] = {};

  // Smoothed mix controls and the linear gains applied at the end of the previous chunk.
  float levelS[kTracks], panS[kTracks], sendS[kTracks];
  float gL0[kTracks], gR0[kTracks], gS0[kTracks];
  float volS = 0.0f, vol0 = 0.0f, roomS = 0.0f;

  DrumVoice voices[kTracks];
  EraStage era[kTracks];
  float fadeGain[kTracks];  // 1 normally; a choke or a kit commit ramps it down, then kills the voice
  float fadeStep[kTracks];  // 0 = not fading
  float env[kTracks];       // level follower of each voice's output

  Sequencer seq;
  DrumBus bus;
  PatternMailbox mailbox;
  StyleMailbox styleBox;  // rhythms from postStyle()
  float pad[kTracks];  // pending pad velocity, 0 = none
  int padArtic[kTracks] = {};

  uint32_t hitSeed = 0;
  Hit hits[kMaxHits];
  SeqHit seqHits[Sequencer::kMaxHits];
  float dryL[kMaxChunk], dryR[kMaxChunk], send[kMaxChunk];
  float peakEnv = 0.0f;

  // The steps that started in the last render() (acomp design 7.5); `tonal` points into the sequencer's snapshot ring.
  StepTick tickBuf[kMaxTicks];
  int tickN = 0;
  int tickBase = 0;  // sample offset of the chunk being rendered inside the render() span

  std::atomic<int32_t> state[kStateInts];
  std::atomic<float> scope[kScopeSamples];
  int scopeTrack = 0;
  bool scopeOn = false;
  int scopeIdx = 0, scopeCnt = 0;
  float scopeBest = 0.0f;

  Impl() {
    const ParamInfo* p = drumParams();
    for (int i = 0; i < kNumDrumParams; ++i) value[i] = staged[i] = p[i].def;
    for (int v = 0; v < kTracks; ++v) {
      levelS[v] = value[tp(v, kTpLevel)];
      panS[v] = value[tp(v, kTpPan)];
      sendS[v] = value[tp(v, kTpSend)];
      gL0[v] = gR0[v] = gS0[v] = 0.0f;
      fadeGain[v] = 1.0f;
      fadeStep[v] = 0.0f;
      env[v] = 0.0f;
      pad[v] = 0.0f;
    }
    // The gains the first block ramps from are the ones its parameters imply (no fade-in from zero).
    for (int v = 0; v < kTracks; ++v) {
      const float lvl = levelS[v] * levelS[v];
      const float ang = (panS[v] + 1.0f) * (kPi * 0.25f);
      gL0[v] = std::cos(ang) * lvl;
      gR0[v] = std::sin(ang) * lvl;
      gS0[v] = sendS[v] * lvl;
    }
    volS = value[kDrumVolume];
    vol0 = volS * volS * 2.0f;
    roomS = value[kRoomLevel];
    for (auto& s : state) s.store(0, std::memory_order_relaxed);
    for (auto& s : scope) s.store(0.0f, std::memory_order_relaxed);
    publishIdle();
  }

  void publishIdle() {
    state[1].store(-1, std::memory_order_relaxed);
    state[3].store(1200, std::memory_order_relaxed);
    for (int t = 0; t < kTracks; ++t) state[kStSteps + t].store(-1, std::memory_order_relaxed);
    state[kStPart].store(-1, std::memory_order_relaxed);
    state[kStPending].store(-1, std::memory_order_relaxed);
    state[kStVariation].store(kPartA, std::memory_order_relaxed);
    state[kStFillTarget].store(-1, std::memory_order_relaxed);
  }

  void setSampleRate(float s) {
    sr = s > 1000.0f ? s : 1000.0f;
    seq.setSampleRate(sr);
    bus.setSampleRate(sr);
    for (int v = 0; v < kTracks; ++v) {
      voices[v].kill();
      era[v].reset();
      fadeGain[v] = 1.0f;
      fadeStep[v] = 0.0f;
      env[v] = 0.0f;
    }
    scopeOn = false;
  }

  void commit() {
    for (int i = 0; i < kNumDrumParams; ++i)
      if (stagedSet[i]) { value[i] = staged[i]; stagedSet[i] = false; }
    const float step = 1.0f / (kCommitSeconds * sr);
    for (int v = 0; v < kTracks; ++v)
      if (voices[v].active()) fadeStep[v] = step;
  }

  void fire(const Hit& h) {
    const int v = h.voice;
    HitParams hp;
    hp.sr = sr;
    hp.tune = value[tp(v, kTpTune)];
    hp.decay = value[tp(v, kTpDecay)];
    for (int k = 0; k < kModelParams; ++k) hp.p[k] = value[tp(v, kTpP1 + k)];
    hp.velocity = h.velocity;
    hp.accent = h.accent;
    hp.artic = h.artic;
    ++hitSeed;
    hp.seed = ((hitSeed * 2654435761u) ^ ((uint32_t)(v + 1) * 0x9E3779B9u)) | 1u;
    voices[v].trigger((int)value[tp(v, kTpModel)], hp);
    fadeGain[v] = 1.0f;
    fadeStep[v] = 0.0f;
    if (v == kTrHatClosed && voices[kTrHatOpen].active()) {
      const float step = 1.0f / (kChokeSeconds * sr);
      if (step > fadeStep[kTrHatOpen]) fadeStep[kTrHatOpen] = step;
    }
    state[kStHits + v].store(state[kStHits + v].load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    if (v == scopeTrack) {
      for (auto& s : scope) s.store(0.0f, std::memory_order_relaxed);
      scopeOn = true;
      scopeIdx = scopeCnt = 0;
      scopeBest = 0.0f;
    }
    bus.hit(h.offset);
  }

  // The newest pattern / rhythm from the producer, if any. Also called before a command, so a command that
  // follows a post in the same block sees the new rhythm (e.g. SYNC or INTRO right after loading it).
  void pull() {
    if (const PatternMsg* m = mailbox.take()) {
      if (m->atBarEnd || seq.hasQueued()) seq.queuePattern(m->pattern);  // a pending switch takes the edit
      else seq.setPattern(m->pattern);
    }
    if (const StyleMsg* m = styleBox.take()) {
      // A rhythm change (atBarEnd) waits for the bar line, keeping the variation; an edit replaces the style now,
      // keeping part and position, unless a switch is pending: then the edit replaces the pending style.
      if (m->atBarEnd || seq.hasQueued()) seq.queueStyle(m->style);
      else seq.setStyle(m->style);
    }
  }

  // Renders n <= kMaxChunk samples into l/r (overwrites). Returns the peak of the output.
  float renderChunk(float* l, float* r, int n) {
    // (1) newest pattern / rhythm from the producer.
    pull();

    // (2) pad hits at offset 0, then (3) the sequencer's, in time order.
    int nh = 0;
    for (int v = 0; v < kTracks; ++v)
      if (pad[v] > 0.0f) { hits[nh++] = {v, 0, pad[v], false, padArtic[v]}; pad[v] = 0.0f; }
    const int ns = seq.advance(n, seqHits, Sequencer::kMaxHits);
    {
      StepTick tk[Sequencer::kMaxTicks];
      const int nt = seq.ticks(tk, Sequencer::kMaxTicks);
      for (int i = 0; i < nt && tickN < kMaxTicks; ++i) {
        tickBuf[tickN] = tk[i];
        tickBuf[tickN].offset += tickBase;
        ++tickN;
      }
    }
    for (int i = 0; i < ns; ++i) {
      int v = seqHits[i].voice;
      v = v < 0 ? 0 : (v >= kTracks ? kTracks - 1 : v);
      hits[nh++] = {v, seqHits[i].offset, seqHits[i].velocity, seqHits[i].accent, seqHits[i].artic};
    }

    // Smooth the mix controls once per chunk (one pole), then ramp the gains across the chunk.
    const float a = 1.0f - std::exp(-(float)n / (kSmoothSeconds * sr));
    float gL1[kTracks], gR1[kTracks], gS1[kTracks], dL[kTracks], dR[kTracks], dS[kTracks];
    bool eraOn[kTracks];
    const float inv = 1.0f / (float)n;
    for (int v = 0; v < kTracks; ++v) {
      levelS[v] += (value[tp(v, kTpLevel)] - levelS[v]) * a;
      panS[v] += (value[tp(v, kTpPan)] - panS[v]) * a;
      sendS[v] += (value[tp(v, kTpSend)] - sendS[v]) * a;
      const float lvl = levelS[v] * levelS[v];
      const float ang = (clampf(panS[v], -1.0f, 1.0f) + 1.0f) * (kPi * 0.25f);
      gL1[v] = std::cos(ang) * lvl;
      gR1[v] = std::sin(ang) * lvl;
      gS1[v] = sendS[v] * lvl;
      dL[v] = (gL1[v] - gL0[v]) * inv;
      dR[v] = (gR1[v] - gR0[v]) * inv;
      dS[v] = (gS1[v] - gS0[v]) * inv;
      eraOn[v] = value[tp(v, kTpEra)] > 0.5f;
      if (eraOn[v]) era[v].set(sr, value[kEraRate], (int)value[kEraBits], value[kEraLaw] > 0.5f);
    }

    // (4) the voices.
    const float rel = std::exp(-1.0f / (0.1f * sr));  // level follower release, ~100 ms
    const int dec = std::max(1, (int)(kScopeSeconds * sr / (float)kScopeSamples));
    int h = 0;
    for (int i = 0; i < n; ++i) {
      while (h < nh && hits[h].offset <= i) fire(hits[h++]);
      const float k = (float)(i + 1);
      float dl = 0.0f, dr = 0.0f, sd = 0.0f, sx = 0.0f;
      for (int v = 0; v < kTracks; ++v) {
        float x = 0.0f;
        if (voices[v].active()) {
          x = voices[v].tick();
          if (eraOn[v]) x = era[v].process(x);
          if (fadeStep[v] > 0.0f) {
            fadeGain[v] -= fadeStep[v];
            if (fadeGain[v] <= 0.0f) { fadeGain[v] = 0.0f; fadeStep[v] = 0.0f; voices[v].kill(); x = 0.0f; }
            else x *= fadeGain[v];
          }
        }
        const float ax = std::fabs(x);
        if (ax == 0.0f && env[v] == 0.0f) continue;  // a silent voice with nothing left to follow
        env[v] = ax > env[v] ? ax : env[v] * rel;
        if (v == scopeTrack) sx = x;
        if (ax != 0.0f) {
          dl += x * (gL0[v] + dL[v] * k);
          dr += x * (gR0[v] + dR[v] * k);
          sd += x * (gS0[v] + dS[v] * k);
        }
      }
      dryL[i] = dl; dryR[i] = dr; send[i] = sd;
      if (scopeOn) {
        if (std::fabs(sx) > std::fabs(scopeBest)) scopeBest = sx;
        if (++scopeCnt >= dec) {
          scope[scopeIdx++].store(scopeBest, std::memory_order_relaxed);
          scopeCnt = 0;
          scopeBest = 0.0f;
          if (scopeIdx >= kScopeSamples) scopeOn = false;
        }
      }
    }
    for (int v = 0; v < kTracks; ++v) { gL0[v] = gL1[v]; gR0[v] = gR1[v]; gS0[v] = gS1[v]; }
    for (int v = 0; v < kTracks; ++v) if (env[v] < 1e-9f) env[v] = 0.0f;

    // (5) the bus: room (fed by the sends), drive, compressor.
    roomS += (value[kRoomLevel] - roomS) * a;
    if (value[kRoomLevel] == 0.0f && roomS < 1e-4f) roomS = 0.0f;
    BusSettings bs;
    bs.roomSize = value[kRoomSize];
    bs.roomDecay = value[kRoomDecay];
    bs.roomDamp = value[kRoomDamp];
    bs.roomPredelay = value[kRoomPredelay];
    bs.gate = value[kRoomGate] > 0.5f;
    bs.gateTime = value[kRoomGateTime];
    bs.roomLevel = roomS;
    bs.drive = value[kBusDrive];
    bs.compOn = value[kCompOn] > 0.5f;
    bs.compThresholdDb = value[kCompThreshold];
    bs.compRatio = value[kCompRatio];
    bs.compAttack = value[kCompAttack];
    bs.compRelease = value[kCompRelease];
    bs.compMakeupDb = value[kCompMakeup];
    bus.process(bs, dryL, dryR, send, n);

    // (6) volume (v*v*2, ramped), peak.
    volS += (value[kDrumVolume] - volS) * a;
    const float vol1 = volS * volS * 2.0f;
    const float dv = (vol1 - vol0) * inv;
    float pk = 0.0f;
    for (int i = 0; i < n; ++i) {
      const float g = vol0 + dv * (float)(i + 1);
      const float ol = dryL[i] * g, orr = dryR[i] * g;
      l[i] = ol;
      r[i] = orr;
      const float m = std::fabs(ol) > std::fabs(orr) ? std::fabs(ol) : std::fabs(orr);
      if (m > pk) pk = m;
    }
    vol0 = vol1;

    publish();
    return pk;
  }

  void publish() {
    const bool playing = seq.playing();
    state[0].store(playing ? 1 : 0, std::memory_order_relaxed);
    state[1].store(seq.globalStep(), std::memory_order_relaxed);
    state[2].store(playing ? (int32_t)(seq.stepPhase() * 1000.0f) : 0, std::memory_order_relaxed);
    state[3].store((int32_t)std::lround(seq.bpm() * 10.0f), std::memory_order_relaxed);
    const Arranger& ar = seq.arranger();
    state[kStPart].store(seq.part(), std::memory_order_relaxed);  // what sounds, not what is scheduled ahead
    state[kStPending].store(playing ? ar.pending() : -1, std::memory_order_relaxed);
    state[kStBar].store(seq.bar(), std::memory_order_relaxed);
    state[kStVariation].store(ar.variation(), std::memory_order_relaxed);
    state[kStArmed].store(ar.armed(), std::memory_order_relaxed);
    state[kStFillTarget].store(playing ? ar.fillTarget() : -1, std::memory_order_relaxed);
    state[kStSerial].store(seq.style().serial, std::memory_order_relaxed);
    int cur[kTracks];
    for (int t = 0; t < kTracks; ++t) cur[t] = -1;
    if (playing) {
      const Pattern& p = seq.pattern();
      for (int t = 0; t < p.trackCount; ++t)
        if (p.tracks[t].kind == kDrumTrack && cur[p.tracks[t].voice] < 0) cur[p.tracks[t].voice] = seq.trackStep(t);
    }
    for (int t = 0; t < kTracks; ++t) {
      state[kStSteps + t].store(cur[t], std::memory_order_relaxed);
      int lv = (int)(env[t] * 1000.0f);
      state[kStLevels + t].store(lv < 0 ? 0 : (lv > 1000 ? 1000 : lv), std::memory_order_relaxed);
    }
  }
};

DrumMachine::DrumMachine() : impl_(std::make_unique<Impl>()) { setSampleRate(48000.0f); }

DrumMachine::~DrumMachine() = default;

void DrumMachine::setSampleRate(float sr) { impl_->setSampleRate(sr); }

void DrumMachine::setParam(int id, float n) {
  if (id < 0 || id >= kNumDrumParams || !std::isfinite(n)) return;
  impl_->value[id] = drumDenorm(id, n);
  impl_->stagedSet[id] = false;
}

void DrumMachine::kitParam(int id, float n) {
  if (id < 0 || id >= kNumDrumParams || !std::isfinite(n)) return;
  impl_->staged[id] = drumDenorm(id, n);
  impl_->stagedSet[id] = true;
}

void DrumMachine::kitCommit() { impl_->commit(); }

void DrumMachine::trigger(int track, float velocity, int artic) {
  if (track < 0 || track >= kTracks || !(velocity > 0.0f)) return;
  impl_->pad[track] = velocity > 1.0f ? 1.0f : velocity;
  impl_->padArtic[track] = artic < 0 ? 0 : (artic > 3 ? 3 : artic);
}

void DrumMachine::arranger(int command) {
  impl_->pull();
  impl_->seq.arranger().command(command, impl_->seq.playing());
}

void DrumMachine::noteStart() {
  impl_->pull();
  Sequencer& s = impl_->seq;
  if (s.playing() || !s.arranger().syncArmed()) return;
  setPlaying(true);  // the first step's hits land at offset 0 of this block's render: the same block as the note
}

bool DrumMachine::postStyle(const int32_t* data, int n, bool atBarEnd) {
  std::lock_guard<std::mutex> lock(postMutex_);
  StyleMsg& m = impl_->styleBox.back();
  if (!decodeStyle(data, n, m.style)) return false;
  m.atBarEnd = atBarEnd;
  impl_->styleBox.publish();
  return true;
}

void DrumMachine::setPlaying(bool on) {
  impl_->pull();
  if (on) {
    impl_->seq.arranger().disarmSync();  // a start of any kind uses the sync arm up
    impl_->seq.start();
  } else {
    impl_->seq.stop();
  }
}

void DrumMachine::setBpm(float bpm) { if (std::isfinite(bpm)) impl_->seq.setBpm(bpm); }

void DrumMachine::setScopeTrack(int track) {
  if (track < 0 || track >= kTracks) return;
  impl_->scopeTrack = track;
  impl_->scopeOn = false;
}

void DrumMachine::render(float* l, float* r, int n) {
  float pk = 0.0f;
  impl_->tickN = 0;
  impl_->tickBase = 0;
  const float rel = std::exp(-(float)(n > 0 ? n : 0) / (0.05f * impl_->sr));  // peak hold release, ~50 ms
  while (n > 0) {
    const int m = n < kMaxChunk ? n : kMaxChunk;
    const float p = impl_->renderChunk(l, r, m);
    if (p > pk) pk = p;
    l += m; r += m; n -= m;
    impl_->tickBase += m;
  }
  impl_->peakEnv = pk > impl_->peakEnv * rel ? pk : impl_->peakEnv * rel;
  if (impl_->peakEnv < 1e-9f) impl_->peakEnv = 0.0f;
  peak_.store(impl_->peakEnv, std::memory_order_relaxed);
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
  for (int i = 0; i < kStateInts; ++i) out[i] = impl_->state[i].load(std::memory_order_relaxed);
}

int DrumMachine::scope(float* out, int n) const {
  if (n > kScopeSamples) n = kScopeSamples;
  if (n < 0) n = 0;
  for (int i = 0; i < n; ++i) out[i] = impl_->scope[i].load(std::memory_order_relaxed);
  return n;
}

float DrumMachine::value(int id) const { return impl_->value[id]; }
Sequencer& DrumMachine::sequencer() { return impl_->seq; }

int DrumMachine::ticks(StepTick* out, int max) const {
  const int c = max < impl_->tickN ? max : impl_->tickN;
  for (int i = 0; i < c; ++i) out[i] = impl_->tickBuf[i];
  return c < 0 ? 0 : c;
}

}  // namespace volt::drums
