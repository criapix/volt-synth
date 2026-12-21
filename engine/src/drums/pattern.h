#pragma once
#include <cstdint>

// A pattern (design 3.6) and its flat int encoding, shared with Kotlin (DrumPattern.toInts()).
namespace volt::drums {

constexpr int kMaxSteps = 64;
constexpr int kMaxPatternTracks = 16;  // the 16 drum tracks
constexpr int kPatternVersion = 2;     // v2 adds the articulation; v1 (7 ints a step) still decodes

struct Step {
  uint8_t on = 0;
  uint8_t velocity = 100;  // 1..127
  uint8_t accent = 0;
  uint8_t ratchet = 1;     // 1..4 evenly spaced hits inside the step
  uint8_t flam = 0;        // a grace hit 20 ms before, at half the velocity
  uint8_t probability = 100;  // 0..100 %
  int8_t micro = 0;        // -50..+50 % of a step
  uint8_t artic = 0;       // 0..3 articulation, meaning per model (models.h; arranger design 6.2)
};

enum TrackKind : uint8_t { kDrumTrack = 0, kNoteTrack = 1 /* reserved, ignored for now */ };

struct PatternTrack {
  uint8_t kind = kDrumTrack;
  uint8_t voice = 0;   // drum track 0..kTracks-1 (15)
  uint8_t note = 60;   // reserved for note tracks
  uint8_t length = 16; // 1..64; the track wraps at its own length (polyrhythm)
  uint8_t mute = 0, solo = 0;
  Step steps[kMaxSteps];
};

struct Pattern {
  uint8_t length = 16;        // 1..64 steps: the bar (pattern switches happen at its end)
  uint8_t stepsPerBeat = 4;   // 4 or 3
  uint8_t swing = 50;         // 50..75 %: odd steps are delayed by (2*swing/100 - 1) of a step (4 steps/beat only)
  uint8_t trackCount = 0;     // 0..16
  PatternTrack tracks[kMaxPatternTracks];
};

// Flat encoding (every value an int32):
//   header (5):        version(=2), length, stepsPerBeat, swing, trackCount
//   per track (6+512): kind, voice, note, length, mute, solo,
//                      then 64 steps x 8: on, velocity, accent, ratchet, flam, probability, micro, artic
// Version 1 is the same without `artic` (64 steps x 7); it still decodes, with artic = 0.
constexpr int kPatternHeaderInts = 5;
constexpr int kTrackHeaderInts = 6;
constexpr int kStepInts = 8;
constexpr int kStepIntsV1 = 7;
constexpr int kTrackInts = kTrackHeaderInts + kMaxSteps * kStepInts;  // 518
constexpr int patternInts(int trackCount) { return kPatternHeaderInts + trackCount * kTrackInts; }

// Decodes `n` ints into `out`, clamping every field into range (unknown kinds become drum tracks
// with every step off). Returns false, leaving `out` untouched, when the version is not 1 or 2 or
// `n` is shorter than the header says.
bool decodePattern(const int32_t* data, int n, Pattern& out);

// Encodes `p` as version 2 (for tests and tools). `out` must hold patternInts(p.trackCount) ints. Returns the count.
int encodePattern(const Pattern& p, int32_t* out);

}  // namespace volt::drums
