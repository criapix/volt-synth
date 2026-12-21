#pragma once
#include "accomp/chord.h"

// Test melodies of the AUTO harmonizer (acomp design 10). Each is a list of notes (MIDI note, start and length in
// beats) and the chord a good accompanist plays at every change point, counted from beat 0. The change points are
// the default ones of the meter: beats 1 and 3 of a 4/4 bar (every 2 beats), the downbeat of a 3/4 bar.
// Shared with tests/render.cpp (volt_render --harmonizer).
namespace volt::melodies {

struct Note { int note; float start; float len; };
struct Expect { int root; int type; };

struct Melody {
  const char* name;
  int beatsPerBar;
  bool sevenths;       // Style::sevenths
  float lengthBeats;
  int nNotes;
  const Note* notes;
  int nExpect;         // one chord per change point
  const Expect* expect;
};

using namespace volt::accomp;

// Asa Branca, first phrase, simplified and in C: C | C | C G | G C | C.
inline const Note kAsaNotes[] = {
  {60, 0, 1}, {64, 1, .5f}, {67, 1.5f, .5f}, {67, 2, 1}, {64, 3, 1},
  {67, 4, 1}, {69, 5, .5f}, {67, 5.5f, .5f}, {64, 6, 1}, {60, 7, 1},
  {64, 8, 1}, {67, 9, 1}, {74, 10, 1}, {71, 11, 1},
  {71, 12, 1}, {74, 13, 1}, {72, 14, 2},
  {72, 16, 2}, {67, 18, 2},
};
inline const Expect kAsaExpect[] = {
  {0, kMaj}, {0, kMaj}, {0, kMaj}, {0, kMaj}, {0, kMaj}, {7, kMaj}, {7, kMaj}, {0, kMaj}, {0, kMaj}, {0, kMaj},
};

// Pop I-V-vi-IV (C G Am F), two rounds, a bar each.
inline const Note kPopNotes[] = {
  {72, 0, 1.5f}, {74, 1.5f, .5f}, {76, 2, 1}, {72, 3, 1},
  {71, 4, 1}, {74, 5, 1}, {67, 6, 1}, {71, 7, 1},
  {69, 8, 1.5f}, {71, 9.5f, .5f}, {72, 10, 1}, {76, 11, 1},
  {77, 12, 1}, {72, 13, 1}, {69, 14, 1}, {72, 15, 1},
  {76, 16, 1}, {72, 17, 1}, {67, 18, 1}, {72, 19, 1},
  {74, 20, 1}, {71, 21, 1}, {67, 22, 1}, {74, 23, 1},
  {69, 24, 1}, {72, 25, 1}, {76, 26, 1}, {69, 27, 1},
  {77, 28, 1}, {69, 29, 1}, {72, 30, 1}, {72, 31, 1},
};
inline const Expect kPopExpect[] = {
  {0, kMaj}, {0, kMaj}, {7, kMaj}, {7, kMaj}, {9, kMin}, {9, kMin}, {5, kMaj}, {5, kMaj},
  {0, kMaj}, {0, kMaj}, {7, kMaj}, {7, kMaj}, {9, kMin}, {9, kMin}, {5, kMaj}, {5, kMaj},
};

// A ii-V-I line with sevenths: Cmaj7 | Dm7 G7 | Cmaj7 | Cmaj7, twice.
inline const Note kJazzNotes[] = {
  {72, 0, 1.5f}, {71, 1.5f, .5f}, {67, 2, 1}, {64, 3, 1},
  {69, 4, 1}, {77, 5, 1}, {71, 6, 1}, {74, 7, 1},
  {76, 8, 1.5f}, {74, 9.5f, .5f}, {72, 10, 1}, {71, 11, 1},
  {72, 12, 2}, {67, 14, 2},
  {67, 16, 1}, {72, 17, 1}, {76, 18, 1}, {71, 19, 1},
  {69, 20, 1}, {77, 21, 1}, {71, 22, 1}, {77, 23, 1},
  {76, 24, 1}, {72, 25, 1}, {67, 26, 1}, {71, 27, 1},
  {72, 28, 4},
};
inline const Expect kJazzExpect[] = {
  {0, kMaj7}, {0, kMaj7}, {2, kMin7}, {7, kDom7}, {0, kMaj7}, {0, kMaj7}, {0, kMaj7}, {0, kMaj7},
  {0, kMaj7}, {0, kMaj7}, {2, kMin7}, {7, kDom7}, {0, kMaj7}, {0, kMaj7}, {0, kMaj7}, {0, kMaj7},
};

// A waltz in 3/4, C F C G C F G C, a chord a bar.
inline const Note kWaltzNotes[] = {
  {72, 0, 1}, {76, 1, 1}, {79, 2, 1},
  {65, 3, 1}, {69, 4, 1}, {72, 5, 1},
  {76, 6, 1}, {72, 7, 1}, {67, 8, 1},
  {74, 9, 1}, {71, 10, 1}, {67, 11, 1},
  {72, 12, 1}, {76, 13, 1}, {79, 14, 1},
  {77, 15, 1}, {72, 16, 1}, {69, 17, 1},
  {71, 18, 1}, {74, 19, 1}, {79, 20, 1},
  {72, 21, 3},
};
inline const Expect kWaltzExpect[] = {
  {0, kMaj}, {5, kMaj}, {0, kMaj}, {7, kMaj}, {0, kMaj}, {5, kMaj}, {7, kMaj}, {0, kMaj},
};

#define VOLT_ARR(a) (int)(sizeof(a) / sizeof((a)[0])), a
inline const Melody kMelodies[] = {
  {"asa-branca", 4, false, 20, VOLT_ARR(kAsaNotes), VOLT_ARR(kAsaExpect)},
  {"pop-I-V-vi-IV", 4, false, 32, VOLT_ARR(kPopNotes), VOLT_ARR(kPopExpect)},
  {"ii-V-I", 4, true, 32, VOLT_ARR(kJazzNotes), VOLT_ARR(kJazzExpect)},
  {"valsa-3-4", 3, false, 24, VOLT_ARR(kWaltzNotes), VOLT_ARR(kWaltzExpect)},
};
#undef VOLT_ARR
constexpr int kMelodyCount = (int)(sizeof(kMelodies) / sizeof(kMelodies[0]));

}  // namespace volt::melodies
