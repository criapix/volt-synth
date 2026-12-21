#pragma once
#include <cstdint>
#include <cstdlib>
#include "accomp/chord.h"

// Voicing and bass placement (acomp design 4): the chord layer plays a close voicing, the pad an open one, both
// with the inversion and octave of minimal movement; the bass goes to the nearest octave of its note.
namespace volt::accomp {

constexpr int kBassLo = 28, kBassHi = 52;    // E1..E3
constexpr int kChordLo = 48, kChordHi = 72;  // C3..C5
constexpr int kPadLo = 55, kPadHi = 79;      // G3..G5
constexpr int kMaxVoicing = 6;

struct Voicing {
  uint8_t note[kMaxVoicing] = {};
  int n = 0;
};

// Pitch classes of the chord layer's voicing, in order of semitones above the root (root first). Chords of five
// notes or more lose their perfect fifth. Returns the count; `pc` holds absolute pitch classes.
inline int chordLayerPcs(const Chord& c, int* pc) {
  const uint16_t mask = kChords[c.type].mask;
  int cnt = 0;
  for (int i = 0; i < 12; ++i) if (mask & (1u << i)) ++cnt;
  int n = 0;
  for (int i = 0; i < 12; ++i) {
    if (!(mask & (1u << i))) continue;
    if (cnt >= 5 && i == 7) continue;
    pc[n++] = (c.root + i) % 12;
  }
  return n;
}

// The pad's three notes: root, third and seventh (the fifth when the chord has no seventh), as pitch classes.
inline void padPcs(const Chord& c, int* pc) {
  const ChordInfo& ci = kChords[c.type];
  pc[0] = c.root;
  pc[1] = (c.root + ci.third) % 12;
  pc[2] = (c.root + (ci.seventh >= 0 ? ci.seventh : ci.fifth)) % 12;
}

// Cost of moving from `prev` to `cand` (both ascending): the summed distance of the voices matched in order,
// extra voices measured to the nearest old note. Without a previous voicing, the distance to the range centre.
inline int voicingCost(const uint8_t* cand, int n, const Voicing& prev, int centre) {
  int cost = 0;
  if (prev.n == 0) {
    int sum = 0;
    for (int i = 0; i < n; ++i) sum += cand[i];
    return std::abs(sum - centre * n);
  }
  const int m = n < prev.n ? n : prev.n;
  for (int i = 0; i < m; ++i) cost += std::abs((int)cand[i] - (int)prev.note[i]);
  for (int i = m; i < n; ++i) {
    int best = 1000;
    for (int j = 0; j < prev.n; ++j) { int d = std::abs((int)cand[i] - (int)prev.note[j]); if (d < best) best = d; }
    cost += best;
  }
  return cost;
}

// The voicing of `pcs` (n pitch classes, order irrelevant) of minimal movement from `prev` inside [lo, hi].
// `open` = open position for three notes: the middle note of each inversion moves up an octave.
inline Voicing bestVoicing(const int* pcs, int n, bool open, int lo, int hi, const Voicing& prev) {
  Voicing best;
  int bestCost = 1 << 30;
  for (int k = 0; k < n; ++k) {
    // Offsets above pcs[k], ascending around the octave.
    int rel[kMaxVoicing];
    for (int j = 0; j < n; ++j) rel[j] = (pcs[(k + j) % n] - pcs[k] + 12) % 12;
    // Sort ascending (the pcs came in chord order, so after rotation this is nearly sorted).
    for (int i = 1; i < n; ++i) { int v = rel[i], j = i - 1; while (j >= 0 && rel[j] > v) { rel[j + 1] = rel[j]; --j; } rel[j + 1] = v; }
    if (open && n == 3) { int mid = rel[1]; rel[1] = rel[2]; rel[2] = mid + 12; }
    for (int base = lo; base <= hi; ++base) {
      if (base % 12 != pcs[k]) continue;
      if (base + rel[n - 1] > hi) continue;
      uint8_t cand[kMaxVoicing];
      for (int j = 0; j < n; ++j) cand[j] = (uint8_t)(base + rel[j]);
      int cost = voicingCost(cand, n, prev, (lo + hi) / 2);
      if (cost < bestCost) {
        bestCost = cost;
        best.n = n;
        for (int j = 0; j < n; ++j) best.note[j] = cand[j];
      }
    }
  }
  return best;
}

// The pitch of the pitch class `pc` inside [lo, hi] nearest to `ref` (ties go down). -1 when the range has none.
inline int placeNearest(int pc, int ref, int lo, int hi) {
  int best = -1, bestD = 1 << 30;
  for (int p = lo; p <= hi; ++p) {
    if (p % 12 != pc) continue;
    int d = std::abs(p - ref);
    if (d < bestD) { bestD = d; best = p; }
  }
  return best;
}

}  // namespace volt::accomp
