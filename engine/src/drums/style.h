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

constexpr int kStyleVersion = 1;
constexpr int kStyleHeaderInts = 4;  // version, barSteps, partCount (= kParts), serial

struct Style {
  int barSteps = 16;    // steps in a bar, 1..64: "the next bar" is the next multiple of this inside a part
  int serial = 0;       // chosen by the app; readState()[58] echoes the serial of the style playing now
  bool has[kParts] = {};  // false: the part is empty (its button is dark; commands skip it)
  Pattern parts[kParts];
};

// Flat encoding (arranger design 3.1), every value an int32:
//   header (4): version(=1), barSteps, partCount(=8), serial
//   then for each of the 8 parts: n, followed by n ints of a Pattern (pattern.h, v1 or v2); n = 0 is an empty part.
// A part whose pattern has no step on is also treated as empty (has = false).
// Returns false, leaving `out` untouched, when the header or any part does not decode.
bool decodeStyle(const int32_t* data, int n, Style& out);

// Encodes `s` (tests and tools). `out` must hold styleInts(s) ints; returns the count written.
int styleInts(const Style& s);
int encodeStyle(const Style& s, int32_t* out);

// True when some step of the pattern is on (a non-empty part).
bool patternHasSteps(const Pattern& p);

}  // namespace volt::drums
