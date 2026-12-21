#pragma once
#include <cstdint>
#include "accomp/chord.h"

// Chord recognizer of the SPLIT mode (acomp design 5): fingered chords in any inversion, one-finger shortcuts,
// a 30 ms debounce and the chord memory. Pure logic, no allocation.
namespace volt::accomp {

inline bool isBlackKey(int note) {
  int p = note % 12;
  return p == 1 || p == 3 || p == 6 || p == 8 || p == 10;
}

inline int popcount12(uint32_t v) {
  int n = 0;
  for (; v; v &= v - 1) ++n;
  return n;
}

// The chord of a set of keys. `notes` ascending (MIDI), n >= 1. With `shortcuts` off only fingered chords
// (>= 3 pitch classes) are read (the harmonizer's "full chord" override). Invalid Chord when unrecognized.
//   - fingered: the pitch-class set against kChords in every inversion (9th chords also without the fifth);
//     when several types match, the lowest key as root wins, else the lower type index;
//   - one finger: 1 key = major; the highest key is the root, a black key to its left = minor, a white key = 7,
//     a white and a black = m7; two pitch classes a perfect fifth apart (from the lowest key) = major.
inline Chord recognizeChord(const uint8_t* notes, int n, bool shortcuts) {
  Chord none;
  if (n <= 0) return none;
  uint32_t set = 0;
  for (int i = 0; i < n; ++i) set |= 1u << (notes[i] % 12);
  const int nPcs = popcount12(set);
  const int lowPc = notes[0] % 12;
  const int highPc = notes[n - 1] % 12;

  if (nPcs >= 3) {
    for (int pass = 0; pass < 2; ++pass) {
      int bestRank = 1 << 30;
      Chord best;
      for (int t = 0; t < kChordTypes; ++t) {
        uint32_t m = kChords[t].mask;
        if (pass == 1) {
          if (popcount12(m) < 5) continue;  // only the 9th chords may drop the fifth
          m &= ~(1u << kChords[t].fifth);
        }
        for (int r = 0; r < 12; ++r) {
          if (!(set & (1u << r))) continue;
          uint32_t rel = ((set >> r) | (set << (12 - r))) & 0xFFFu;
          if (rel != m) continue;
          int rank = (r == lowPc ? 0 : 1000) + t;
          if (rank < bestRank) { bestRank = rank; best.root = r; best.type = t; }
        }
      }
      if (best.valid()) return best;
    }
  }
  if (!shortcuts) return none;

  Chord c;
  if (nPcs == 1) { c.root = lowPc; c.type = kMaj; return c; }
  if (nPcs == 2) {
    int other = lowPc;
    for (int p = 0; p < 12; ++p) if ((set & (1u << p)) && p != lowPc) other = p;
    if ((other - lowPc + 12) % 12 == 7) { c.root = lowPc; c.type = kMaj; return c; }
    // The highest key is the root; the other pitch class is the key to its left.
    int left = highPc == lowPc ? other : lowPc;
    c.root = highPc;
    c.type = isBlackKey(left) ? kMin : kDom7;
    return c;
  }
  if (nPcs == 3) {
    int blacks = 0, whites = 0;
    for (int p = 0; p < 12; ++p) {
      if (!(set & (1u << p)) || p == highPc) continue;
      if (isBlackKey(p)) ++blacks; else ++whites;
    }
    if (blacks == 1 && whites == 1) { c.root = highPc; c.type = kMin7; return c; }
  }
  return none;
}

// Held keys below the split + the 30 ms debounce + the memory. Time is counted in samples by the caller.
class ChordRecognizer {
 public:
  void setSampleRate(float sr) { debounce_ = (int64_t)(0.030f * sr + 0.5f); }
  void reset() { held_[0] = held_[1] = 0; dirty_ = false; stabPending_ = false; }

  void noteOn(int note, int64_t now) {
    setBit(note, true);
    stab_[0] = held_[0]; stab_[1] = held_[1];
    lastChange_ = now;
    dirty_ = true;
  }
  void noteOff(int note, int64_t now) {
    if (!bit(note)) return;
    // A stab: the last key goes up before the debounce settled the set. Keep the set so it still counts.
    if (dirty_ && heldCount() == 1) stabPending_ = true;  // stab_ holds the set as it was after the last key press
    setBit(note, false);
    lastChange_ = now;
    dirty_ = true;
  }
  int heldCount() const { return popcount64(held_[0]) + popcount64(held_[1]); }

  // Call as time passes. Returns true when `chord` changed (to a new chord, or to none with the memory off).
  bool update(int64_t now, bool memory, Chord& chord) {
    if (stabPending_) {  // commit the stab as if it had become stable; the release follows with the debounce
      stabPending_ = false;
      uint8_t sn[128];
      int m = 0;
      for (int k = 0; k < 128; ++k) if ((stab_[k >> 6] >> (k & 63)) & 1u) sn[m++] = (uint8_t)k;
      const Chord c = recognizeChord(sn, m, true);
      if (c.valid() && !(c == chord)) { chord = c; return true; }
    }
    if (!dirty_ || now - lastChange_ < debounce_) return false;
    dirty_ = false;
    uint8_t notes[128];
    int n = 0;
    for (int k = 0; k < 128; ++k) if (bit(k)) notes[n++] = (uint8_t)k;
    if (n == 0) {
      if (memory || !chord.valid()) return false;
      chord = Chord{};
      return true;
    }
    Chord c = recognizeChord(notes, n, true);
    if (!c.valid() || c == chord) return false;  // unrecognized sets keep the previous chord
    chord = c;
    return true;
  }

 private:
  static int popcount64(uint64_t v) { int n = 0; for (; v; v &= v - 1) ++n; return n; }
  bool bit(int k) const { return (held_[k >> 6] >> (k & 63)) & 1u; }
  void setBit(int k, bool on) {
    if (k < 0 || k > 127) return;
    if (on) held_[k >> 6] |= 1ull << (k & 63); else held_[k >> 6] &= ~(1ull << (k & 63));
  }
  uint64_t held_[2] = {0, 0};
  int64_t lastChange_ = 0;
  int64_t debounce_ = 1440;
  bool dirty_ = false;
  uint64_t stab_[2] = {0, 0};
  bool stabPending_ = false;
};

}  // namespace volt::accomp
