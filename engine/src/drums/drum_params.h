#pragma once
#include "params.h"

// The drum machine's own parameter table. It is separate from the synth's (params.def) on purpose:
// a synth preset (postPatch, SynthState, PresetCodec, PanelTest) covers only the synth table, so
// loading one never touches the kit, and a kit never touches the synth.
//
// Layout: 16 tracks x kTrackParams, then the kit-wide parameters (era, room, bus, volume).
// Names are permanent (kit files use them): "<track>.<param>", e.g. "kick.tune", "room.size".
namespace volt::drums {

constexpr int kTracks = 16;  // 10 drum tracks + P1..P6 percussion (arranger design 4)
constexpr int kModelParams = 8;  // p1..p8, meaning depends on the model (see models.h)

// Track order is fixed (design 3.1): the index is the track number - 1.
enum Track : int { kTrKick, kTrSnare, kTrClap, kTrTomLo, kTrTomMid, kTrTomHi, kTrHatClosed, kTrHatOpen, kTrCrash, kTrRide,
                   kTrPerc1, kTrPerc2, kTrPerc3, kTrPerc4, kTrPerc5, kTrPerc6 };
extern const char* const kTrackKeys[kTracks];  // "kick", "snare", "clap", "tomlo", "tommid", "tomhi", "hhc", "hho", "crash", "ride", "perc1" .. "perc6"

// Per-track parameter offsets.
enum TrackParam : int {
  kTpModel,  // Step 0..kModelCount-1
  kTpLevel,  // Lin 0..1
  kTpPan,    // Lin -1..1
  kTpTune,   // Lin -24..24 semitones from the model's base pitch
  kTpDecay,  // Exp 0.01..8 s: the main amplitude decay (time to about -60 dB)
  kTpSend,   // Lin 0..1: send to the drum room
  kTpEra,    // Step 0..1: this track goes through the kit's digital-era stage
  kTpP1, kTpP2, kTpP3, kTpP4, kTpP5, kTpP6, kTpP7, kTpP8,  // Lin 0..1
  kTrackParams
};

constexpr int trackParam(int track, int param) { return track * kTrackParams + param; }

// Kit-wide parameters, after the tracks.
enum GlobalParam : int {
  kEraRate = kTracks * kTrackParams,  // Exp 4000..48000 Hz: sample-and-hold rate, no reconstruction filter
  kEraBits,       // Step 4..16
  kEraLaw,        // Step 0..1: companding (mu-law-like) before the quantizer
  kRoomSize,      // Lin 0..1
  kRoomDecay,     // Exp 0.1..10 s (RT60)
  kRoomDamp,      // Lin 0..1: high-frequency damping in the tail
  kRoomPredelay,  // Lin 0..0.1 s
  kRoomGate,      // Step 0..1: gated reverb (80s)
  kRoomGateTime,  // Exp 0.05..1 s: how long the gate stays open after a hit
  kRoomLevel,     // Lin 0..1: wet return level
  kBusDrive,      // Lin 0..1: saturation (soft clip) before the compressor
  kCompOn,        // Step 0..1
  kCompThreshold, // Lin -40..0 dB
  kCompRatio,     // Exp 1..20
  kCompAttack,    // Exp 0.0005..0.1 s
  kCompRelease,   // Exp 0.01..1 s
  kCompMakeup,    // Lin 0..24 dB
  kDrumVolume,    // Lin 0..1 (output gain = v*v*2, like master.volume)
  kNumDrumParams
};

// The table (same ParamInfo/Curve as the synth's), built on first use. Call it once off the audio
// thread before rendering (DrumMachine's constructor does) so the audio thread never builds it.
const ParamInfo* drumParams();

float drumDenorm(int id, float normalized);  // 0..1 -> real (clamped)
float drumNorm(int id, float value);         // real -> 0..1 (clamped)
int drumParamIndex(const char* name);        // -1 when unknown

}  // namespace volt::drums
