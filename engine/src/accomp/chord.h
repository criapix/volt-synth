#pragma once
#include <cstdint>

// Chord types of the accompaniment (acomp design 4). The order is a contract: Kotlin mirrors it
// (accomp/Accomp.kt, ChordTypes.SUFFIX) to print chord names, and the recognizer's tie-breaking
// prefers the lower index.
namespace volt::accomp {

enum ChordType : int {
  kMaj, kMin, kDom7, kMin7, kMaj7, kMinMaj7, kSix, kMin6, kNine, kMin9, kMaj9, kAdd9,
  kSus4, kSevenSus4, kSus2, kDim, kDim7, kMin7b5, kAug, kSevenSharp5, kSevenFlat9,
  kChordTypes
};

struct ChordInfo {
  const char* suffix;  // "", "m", "7", "m7", "M7", ...
  uint16_t mask;       // pitch classes relative to the root, bit i = i semitones above (ninths folded: 14 -> 2, 13 -> 1)
  int8_t third;        // semitones of the "3" degree: 4, 3, or 5 (sus4) / 2 (sus2)
  int8_t fifth;        // 7, 6 (dim) or 8 (aug)
  int8_t seventh;      // 10, 11, 9 (dim7) or -1 (none)
  int8_t sixth;        // 9 when the chord has a sixth, else -1
  int8_t ninth;        // 2 (9), 1 (b9) when the chord has a ninth, else -1
};

constexpr uint16_t pcs(int a, int b, int c, int d = -1, int e = -1) {
  return (uint16_t)((1u << a) | (1u << b) | (1u << c) | (d >= 0 ? 1u << d : 0u) | (e >= 0 ? 1u << e : 0u));
}

inline constexpr ChordInfo kChords[kChordTypes] = {
  {"",     pcs(0, 4, 7),         4, 7, -1, -1, -1},  // kMaj
  {"m",    pcs(0, 3, 7),         3, 7, -1, -1, -1},  // kMin
  {"7",    pcs(0, 4, 7, 10),     4, 7, 10, -1, -1},  // kDom7
  {"m7",   pcs(0, 3, 7, 10),     3, 7, 10, -1, -1},  // kMin7
  {"M7",   pcs(0, 4, 7, 11),     4, 7, 11, -1, -1},  // kMaj7
  {"mM7",  pcs(0, 3, 7, 11),     3, 7, 11, -1, -1},  // kMinMaj7
  {"6",    pcs(0, 4, 7, 9),      4, 7, -1,  9, -1},  // kSix
  {"m6",   pcs(0, 3, 7, 9),      3, 7, -1,  9, -1},  // kMin6
  {"9",    pcs(0, 4, 7, 10, 2),  4, 7, 10, -1,  2},  // kNine
  {"m9",   pcs(0, 3, 7, 10, 2),  3, 7, 10, -1,  2},  // kMin9
  {"M9",   pcs(0, 4, 7, 11, 2),  4, 7, 11, -1,  2},  // kMaj9
  {"add9", pcs(0, 4, 7, 2),      4, 7, -1, -1,  2},  // kAdd9
  {"sus4", pcs(0, 5, 7),         5, 7, -1, -1, -1},  // kSus4
  {"7sus4",pcs(0, 5, 7, 10),     5, 7, 10, -1, -1},  // kSevenSus4
  {"sus2", pcs(0, 2, 7),         2, 7, -1, -1, -1},  // kSus2
  {"dim",  pcs(0, 3, 6),         3, 6, -1, -1, -1},  // kDim
  {"dim7", pcs(0, 3, 6, 9),      3, 6,  9, -1, -1},  // kDim7
  {"m7b5", pcs(0, 3, 6, 10),     3, 6, 10, -1, -1},  // kMin7b5
  {"aug",  pcs(0, 4, 8),         4, 8, -1, -1, -1},  // kAug
  {"7#5",  pcs(0, 4, 8, 10),     4, 8, 10, -1, -1},  // kSevenSharp5
  {"7b9",  pcs(0, 4, 7, 10, 1),  4, 7, 10, -1,  1},  // kSevenFlat9
};

struct Chord {
  int root = -1;  // pitch class 0..11 (0 = C); -1 = no chord
  int type = kMaj;
  bool valid() const { return root >= 0; }
  bool operator==(const Chord& o) const { return root == o.root && (root < 0 || type == o.type); }
  bool operator!=(const Chord& o) const { return !(*this == o); }
};

// Semitones above the root (0..11) of a bass degree '1'..'9' (acomp design 4.1, plan 9 E-ACC):
//   1 root, 2 the ninth (or a major second), 3 the third, 4 a perfect fourth, 5 the fifth, 6 a major sixth,
//   7 the seventh (else the sixth, else the octave = 0), 8 the octave (0; the player puts it above the last root),
//   9 the ninth (2 or 1; above the last root).
constexpr int degreeSemis(int type, int degree) {
  const ChordInfo& c = kChords[type];
  switch (degree) {
    case 1: case 8: return 0;
    case 2: case 9: return c.ninth >= 0 ? c.ninth : 2;
    case 3: return c.third;
    case 4: return 5;
    case 5: return c.fifth;
    case 6: return 9;
    case 7: return c.seventh >= 0 ? c.seventh : (c.sixth >= 0 ? c.sixth : 0);
    default: return 0;
  }
}

}  // namespace volt::accomp
