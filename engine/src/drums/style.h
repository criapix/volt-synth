#pragma once
#include <cstdint>
#include "drums/pattern.h"

// A rhythm ("estilo") of the arranger (arranger design 3): eight parts, each an ordinary Pattern.
namespace volt::drums {

enum Part : int {
  kPartIntro, kPartA, kPartB, kPartFillAA, kPartFillAB, kPartFillBA, kPartFillBB, kPartFinal,
  kParts
};

// The fill that leads from variation `from` to variation `to` (kPartA or kPartB).
constexpr int fillPart(int from, int to) {
  return from == kPartA ? (to == kPartA ? kPartFillAA : kPartFillAB) : (to == kPartA ? kPartFillBA : kPartFillBB);
}

// Arranger commands: Event::DrumArr with a = one of these (Kotlin: Ritmo.CMD_*).
enum ArrCommand : int {
  kCmdIntro,  // stopped: arm/disarm the intro; playing: intro from the next bar, then the current variation
  kCmdA,      // stopped: starting variation; playing: fill (current -> A) from the next step, then A
  kCmdB,      // same for B
  kCmdFill,   // playing: the fill back to the current variation
  kCmdFinal,  // playing: the ending from the next bar, then stop
  kCmdSync,   // stopped: arm/disarm sync start (the first synth note starts the drums); playing: disarm
  kArrCommands
};

// ---- Harmonic accompaniment (acomp design 3 and 7.4) ----
// Three tonal layers play with the drums. Their steps are written against the reference chord CM7 and
// adapted to the current chord by the accompaniment (accomp/accomp.h).
enum Layer : int { kLayerBass, kLayerChord, kLayerPad, kLayers };

// One step of a tonal track. Notation (acomp design 3, one character a step):
//   BAI: '.' rest, '1'..'9' chord degree (kind kTonNote, degree 1..9), '^' / 'v' chromatic approach from a
//        semitone below / above the next bass note (kTonApproachUp / kTonApproachDown), '-' tie, 'g' ghost
//        (kTonNote, degree 1, velocity 45)
//   ACO/PAD: '.' rest, 'x' / 'X' / 'g' the voicing (velocity 100 / 124 / 45), '-' tie, 'w' hold (kTonHold)
enum TonalKind : uint8_t {
  kTonRest = 0,
  kTonNote = 1,          // bass: `degree`; chord/pad: the voicing
  kTonTie = 2,           // the previous note keeps sounding
  kTonHold = 3,          // chord/pad 'w': like kTonNote, then rings through rests and ties until the next note or the part's end
  kTonApproachUp = 4,    // bass: a semitone below the next bass note (rises into it)
  kTonApproachDown = 5,  // bass: a semitone above the next bass note (falls into it)
};

struct TonalStep {
  uint8_t kind = kTonRest;
  uint8_t velocity = 100;  // 1..127
  uint8_t degree = 0;      // bass kTonNote: 1..9 (acomp design 4.1); else 0
};

struct TonalTrack {
  uint8_t length = 0;  // 0 = the layer is silent in this part; else 1..64, wraps like a drum track
  TonalStep steps[kMaxSteps];
};

// What one step of the sequencer means to the accompaniment: produced by Sequencer, read by the
// accompaniment in the same audio block (DrumMachine::ticks). `tonal` points into the style that plays
// and stays valid until the next DrumMachine::render() call.
struct StepTick {
  int offset = 0;        // sample offset inside the render() span (swing applied, micro-timing not)
  int part = -1;         // Part that sounds
  int step = 0;          // step inside the part
  int run = 0;           // steps since the part was entered (tracks wrap it at their length)
  int stepsPerBeat = 4;  // of that part
  int barSteps = 16;     // of the style
  int changeMask = 0;    // Style::changeMask
  bool sevenths = false; // Style::sevenths
  const TonalTrack* tonal = nullptr;  // kLayers tracks of that part (never null for a tick from a style)
};

constexpr int kStyleVersion = 2;       // v2 adds the header fields and the tonal tracks; v1 still decodes
constexpr int kStyleHeaderInts = 4;    // v1: version, barSteps, partCount (= kParts), serial
constexpr int kStyleHeaderIntsV2 = 6;  // v2: the same, then changeMask, flags (bit 0 sevenths)
constexpr int kTonalStepInts = 3;      // kind, velocity, degree
constexpr int kTonalTrackInts = 1 + kMaxSteps * kTonalStepInts;  // length + 64 steps: 193

struct Style {
  int barSteps = 16;    // steps in a bar, 1..64: "the next bar" is the next multiple of this inside a part
  int serial = 0;       // chosen by the app; readState()[58] echoes the serial of the style playing now
  // AUTO chord change points (acomp design 6.3): bit b = beat b of the bar (0-based). 0 = the default for the
  // meter: beats 0 and 2 when the bar has 4 beats, beat 0 otherwise.
  int changeMask = 0;
  bool sevenths = false;  // the harmonizer prefers seventh chords
  bool has[kParts] = {};  // false: the part has no drum step on (its button is dark; commands skip it)
  Pattern parts[kParts];
  TonalTrack tonal[kParts][kLayers];  // length 0 = silent layer in that part
};

// Flat encoding (arranger design 3.1, acomp design 7.4), every value an int32:
//   v1 header (4): version(=1), barSteps, partCount(=8), serial
//   v2 header (6): version(=2), barSteps, partCount(=8), serial, changeMask, flags (bit 0 sevenths)
//   then for each of the 8 parts: n, followed by n ints of a Pattern (pattern.h, v1 or v2); n = 0 is an empty part.
//   v2 only, after each part's pattern: t (0 or kLayers * kTonalTrackInts), then t ints: for bass, chord, pad:
//     length, then 64 x (kind, velocity, degree).
// A part whose pattern has no step on is treated as empty (has = false) even when its tonal tracks have notes:
// the arranger skips it.
// Returns false, leaving `out` untouched, when the header or any part does not decode.
bool decodeStyle(const int32_t* data, int n, Style& out);

// Encodes `s` (tests and tools). `out` must hold styleInts(s) ints; returns the count written.
int styleInts(const Style& s);
int encodeStyle(const Style& s, int32_t* out);

// True when some step of the pattern is on (a non-empty part).
bool patternHasSteps(const Pattern& p);

}  // namespace volt::drums
