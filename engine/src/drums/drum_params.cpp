#include "drums/drum_params.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include "drums/models.h"

namespace volt::drums {

const char* const kTrackKeys[kTracks] = {"kick", "snare", "clap", "tomlo", "tommid", "tomhi", "hhc", "hho", "crash", "ride",
                                           "perc1", "perc2", "perc3", "perc4", "perc5", "perc6"};

namespace {

// Defaults of the empty kit (an 808-like starting point; factory kits override everything).
struct TrackDefaults { int model; float tune, decay; };
const TrackDefaults kTrackDefaults[] = {
  {kKick808, 0, 0.5f}, {kSnareAnalog, 0, 0.25f}, {kClap, 0, 0.3f},
  {kTomAnalog, 0, 0.4f}, {kTomAnalog, 5, 0.35f}, {kTomAnalog, 10, 0.3f},
  {kMetal, 0, 0.06f}, {kMetal, 0, 0.5f}, {kCymbal, 0, 1.5f}, {kCymbal, 0, 1.2f},
  {kCowbell, 0, 0.2f}, {kRim, 0, 0.08f},
  {kModalDrum, 7, 0.3f}, {kModalDrum, 14, 0.2f}, {kChocalho, 0, 0.12f}, {kFm, 0, 0.3f},
};
static_assert(sizeof(kTrackDefaults) / sizeof(kTrackDefaults[0]) == kTracks, "defaults for every track");

const char* const kTrackParamNames[kTrackParams] = {"model", "level", "pan", "tune", "decay", "send", "era",
                                                    "p1", "p2", "p3", "p4", "p5", "p6", "p7", "p8"};

char gNames[kTracks * kTrackParams][24];

ParamInfo trackInfo(int t, int k) {
  std::snprintf(gNames[t * kTrackParams + k], sizeof(gNames[0]), "%s.%s", kTrackKeys[t], kTrackParamNames[k]);
  const char* n = gNames[t * kTrackParams + k];
  const TrackDefaults& d = kTrackDefaults[t];
  switch (k) {
    case kTpModel: return {n, 0, (float)(kModelCount - 1), (float)d.model, Curve::Step};
    case kTpLevel: return {n, 0, 1, 0.8f, Curve::Lin};
    case kTpPan:   return {n, -1, 1, 0, Curve::Lin};
    case kTpTune:  return {n, -24, 24, d.tune, Curve::Lin};
    case kTpDecay: return {n, 0.01f, 8, d.decay, Curve::Exp};
    case kTpSend:  return {n, 0, 1, 0.2f, Curve::Lin};
    case kTpEra:   return {n, 0, 1, 0, Curve::Step};
    default:       return {n, 0, 1, 0.5f, Curve::Lin};
  }
}

struct Table {
  ParamInfo p[kNumDrumParams];
  Table() {
    for (int t = 0; t < kTracks; ++t)
      for (int k = 0; k < kTrackParams; ++k) p[trackParam(t, k)] = trackInfo(t, k);
    p[kEraRate]       = {"era.rate", 4000, 48000, 48000, Curve::Exp};
    p[kEraBits]       = {"era.bits", 4, 16, 16, Curve::Step};
    p[kEraLaw]        = {"era.law", 0, 1, 0, Curve::Step};
    p[kRoomSize]      = {"room.size", 0, 1, 0.4f, Curve::Lin};
    p[kRoomDecay]     = {"room.decay", 0.1f, 10, 0.8f, Curve::Exp};
    p[kRoomDamp]      = {"room.damp", 0, 1, 0.5f, Curve::Lin};
    p[kRoomPredelay]  = {"room.predelay", 0, 0.1f, 0.01f, Curve::Lin};
    p[kRoomGate]      = {"room.gate", 0, 1, 0, Curve::Step};
    p[kRoomGateTime]  = {"room.gatetime", 0.05f, 1, 0.25f, Curve::Exp};
    p[kRoomLevel]     = {"room.level", 0, 1, 0.5f, Curve::Lin};
    p[kBusDrive]      = {"bus.drive", 0, 1, 0, Curve::Lin};
    p[kCompOn]        = {"comp.on", 0, 1, 0, Curve::Step};
    p[kCompThreshold] = {"comp.threshold", -40, 0, -12, Curve::Lin};
    p[kCompRatio]     = {"comp.ratio", 1, 20, 3, Curve::Exp};
    p[kCompAttack]    = {"comp.attack", 0.0005f, 0.1f, 0.005f, Curve::Exp};
    p[kCompRelease]   = {"comp.release", 0.01f, 1, 0.15f, Curve::Exp};
    p[kCompMakeup]    = {"comp.makeup", 0, 24, 0, Curve::Lin};
    p[kDrumVolume]    = {"drum.volume", 0, 1, 0.8f, Curve::Lin};
  }
};

const Table& table() { static const Table t; return t; }

}  // namespace

const ParamInfo* drumParams() { return table().p; }

float drumDenorm(int id, float n) {
  const ParamInfo& p = drumParams()[id];
  n = n < 0 ? 0 : (n > 1 ? 1 : n);
  switch (p.curve) {
    case Curve::Exp: return p.min * std::pow(p.max / p.min, n);
    case Curve::Step: return std::round(p.min + (p.max - p.min) * n);
    default: return p.min + (p.max - p.min) * n;
  }
}

float drumNorm(int id, float v) {
  const ParamInfo& p = drumParams()[id];
  v = v < p.min ? p.min : (v > p.max ? p.max : v);
  if (p.curve == Curve::Exp) return std::log(v / p.min) / std::log(p.max / p.min);
  return (v - p.min) / (p.max - p.min);
}

int drumParamIndex(const char* name) {
  for (int i = 0; i < kNumDrumParams; ++i)
    if (std::strcmp(drumParams()[i].name, name) == 0) return i;
  return -1;
}

}  // namespace volt::drums
