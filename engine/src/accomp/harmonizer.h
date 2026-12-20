#pragma once
#include <cstdint>
#include "accomp/chord.h"

// Harmonizer of the AUTO mode (acomp design 6.2 and 6.3): at every change point of the rhythm it scores the
// candidate chords of the key against the melody played since the previous point and picks the best.
namespace volt::accomp {

class Harmonizer {
 public:
  // The five terms of design 6.3. Window durations are in beats.
  struct Weights {
    // Tuned on tests/melodies.h by a grid search; a plateau: every melody stays >= 80 % when any one weight moves 25 %.
    float in = 0.25f;      // wPertence: duration of the notes that are in the chord (x2 on strong beats)
    float out = 0.25f;     // wFora: duration of the notes that are not
    float now = 4.0f;      // wSoando: the note sounding at the decision is in the chord
    float trans = 2.0f;    // wTransicao: T[current][candidate]
    float inertia = 2.0f;  // wInercia: the candidate is the current chord
  };
  Weights w;

  static constexpr int kMaxHeld = 16;
  static constexpr int kMaxCands = 10;
  static constexpr float kOnsetBeats = 0.25f;  // a note counts at least this much at its onset

  void reset() {
    nHeld_ = 0;
    clearWindow();
    lastNote_ = -1;
    sinceRelease_ = 1e9f;
  }

  void noteOn(int note, bool strong, float beatSamples) {
    int idx = -1;
    for (int i = 0; i < nHeld_; ++i) if (held_[i].note == note) idx = i;
    if (idx >= 0) {  // retrigger: move to the end (most recent)
      for (int i = idx; i + 1 < nHeld_; ++i) held_[i] = held_[i + 1];
      --nHeld_;
    } else if (nHeld_ == kMaxHeld) {
      for (int i = 0; i + 1 < nHeld_; ++i) held_[i] = held_[i + 1];
      --nHeld_;
    }
    held_[nHeld_++] = {(uint8_t)note, strong};
    win_[note % 12] += (strong ? 2.0f : 1.0f) * kOnsetBeats * beatSamples;
    lastNote_ = note;
  }

  void noteOff(int note) {
    for (int i = 0; i < nHeld_; ++i) {
      if (held_[i].note != note) continue;
      for (int j = i; j + 1 < nHeld_; ++j) held_[j] = held_[j + 1];
      --nHeld_;
      if (note == lastNote_) sinceRelease_ = 0.0f;
      return;
    }
  }

  // Time passes: the held notes add their duration to the window.
  void advance(int samples) {
    float n = (float)samples;
    for (int i = 0; i < nHeld_; ++i) win_[held_[i].note % 12] += n * (held_[i].strong ? 2.0f : 1.0f);
    sinceRelease_ += n;
  }

  int heldCount() const { return nHeld_; }
  uint16_t heldPcs() const {
    uint16_t m = 0;
    for (int i = 0; i < nHeld_; ++i) m |= (uint16_t)(1u << (held_[i].note % 12));
    return m;
  }
  // The held notes ascending; returns the count.
  int heldNotes(uint8_t* out) const {
    for (int i = 0; i < nHeld_; ++i) out[i] = held_[i].note;
    for (int i = 1; i < nHeld_; ++i) {
      uint8_t v = out[i];
      int j = i - 1;
      while (j >= 0 && out[j] > v) { out[j + 1] = out[j]; --j; }
      out[j + 1] = v;
    }
    return nHeld_;
  }

  struct Cand { int root; int type; };

  // The candidate chords of a key (design 6.2): the diatonic ones, then V7/V, V7/ii and the borrowed iv in major.
  // Returns the count; roles: major 0 I, 1 ii, 2 iii, 3 IV, 4 V, 5 vi, 6 vii, 7 V/V, 8 V/ii, 9 iv;
  // minor 0 i, 1 ii, 2 III, 3 iv, 4 V, 5 VI, 6 VII.
  static int candidates(int key, bool sevenths, Cand* out) {
    const bool minor = key >= 12;
    const int t = key % 12;
    int n = 0;
    auto add = [&](int semis, int triad, int seventh) {
      out[n++] = {(t + semis) % 12, sevenths ? seventh : triad};
    };
    if (!minor) {
      add(0, kMaj, kMaj7);
      add(2, kMin, kMin7);
      add(4, kMin, kMin7);
      add(5, kMaj, kMaj7);
      add(7, kMaj, kDom7);
      add(9, kMin, kMin7);
      add(11, kDim, kMin7b5);
      out[n++] = {(t + 2) % 12, kDom7};  // V7/V
      out[n++] = {(t + 9) % 12, kDom7};  // V7/ii
      add(5, kMin, kMin7);               // iv (borrowed)
    } else {
      add(0, kMin, kMin7);
      add(2, kDim, kMin7b5);
      add(3, kMaj, kMaj7);
      add(5, kMin, kMin7);
      add(7, kMaj, kDom7);  // harmonic minor V
      add(8, kMaj, kMaj7);
      add(10, kMaj, kDom7);
    }
    return n;
  }

  // The transition prior T[from][to] (0..1) between candidate roles; the same chord scores 0 (the inertia term
  // covers it), unlisted moves between diatonic chords 0.2 and moves to a chord outside the key 0.
  static float transition(bool minor, int from, int to) {
    struct E { int8_t from, to; float v; };
    static const E kMajor[] = {
      {0, 3, .7f}, {0, 4, .7f}, {0, 5, .6f}, {0, 1, .5f}, {0, 2, .3f}, {0, 7, .3f}, {0, 8, .3f},
      {1, 4, 1.f}, {1, 0, .3f}, {1, 6, .3f},
      {2, 5, .8f}, {2, 3, .6f}, {2, 1, .4f},
      {3, 4, .9f}, {3, 0, .7f}, {3, 1, .6f}, {3, 9, .5f}, {3, 6, .3f}, {3, 7, .3f},
      {4, 0, 1.f}, {4, 5, .8f}, {4, 3, .5f}, {4, 2, .3f}, {4, 8, .3f},
      {5, 3, .8f}, {5, 1, .7f}, {5, 4, .6f}, {5, 2, .4f},
      {6, 0, 1.f}, {6, 2, .4f},
      {7, 4, 1.f}, {8, 1, 1.f}, {9, 0, .8f}, {9, 4, .4f},
    };
    static const E kMinor[] = {
      {0, 3, .8f}, {0, 5, .7f}, {0, 4, .6f}, {0, 6, .6f}, {0, 2, .5f}, {0, 1, .3f},
      {1, 4, 1.f}, {1, 0, .3f},
      {2, 5, .8f}, {2, 3, .6f}, {2, 6, .5f},
      {3, 4, 1.f}, {3, 0, .6f}, {3, 6, .5f}, {3, 1, .5f},
      {4, 0, 1.f}, {4, 5, .7f},
      {5, 4, .8f}, {5, 6, .7f}, {5, 3, .6f}, {5, 2, .5f}, {5, 0, .5f},
      {6, 2, 1.f}, {6, 0, .8f}, {6, 5, .5f},
    };
    if (from == to) return 0.0f;
    const E* tab = minor ? kMinor : kMajor;
    int cnt = minor ? (int)(sizeof(kMinor) / sizeof(E)) : (int)(sizeof(kMajor) / sizeof(E));
    for (int i = 0; i < cnt; ++i) if (tab[i].from == from && tab[i].to == to) return tab[i].v;
    return to < 7 && from < 10 ? 0.2f : 0.0f;
  }

  // The decision at a change point. `cur` is the chord now (invalid before the first decision: the tonic is the
  // initial chord). Consumes the window. Returns the new chord (the current one when nothing was played).
  Chord decide(const Chord& cur, int key, bool sevenths, float beatSamples) {
    Chord result = cur;
    if (key < 0) { clearWindow(); return result; }
    Cand cands[kMaxCands];
    const int n = candidates(key, sevenths, cands);
    const bool minor = key >= 12;

    float total = 0.0f;
    for (float v : win_) total += v;
    const bool hasNotes = nHeld_ > 0 || total > 1e-3f * beatSamples;
    if (!hasNotes) {
      if (!cur.valid()) { result.root = cands[0].root; result.type = cands[0].type; }
      clearWindow();
      return result;
    }

    // The role of the current chord (exact match first, then the root alone); the tonic before the first decision.
    int curRole = -1;
    Chord ref = cur;
    const bool first = !ref.valid();  // before the first decision the tonic is the chord, with no transition bonus
    if (first) { ref.root = cands[0].root; ref.type = cands[0].type; }
    for (int i = 0; i < n && curRole < 0; ++i) if (cands[i].root == ref.root && cands[i].type == ref.type) curRole = i;
    for (int i = 0; i < n && curRole < 0; ++i) if (cands[i].root == ref.root) curRole = i;

    int nowPc = -1;
    if (nHeld_ > 0) nowPc = held_[nHeld_ - 1].note % 12;
    else if (lastNote_ >= 0 && sinceRelease_ < 0.3f * beatSamples) nowPc = lastNote_ % 12;

    float beats[12];
    for (int i = 0; i < 12; ++i) beats[i] = win_[i] / beatSamples;

    int bestIdx = 0;
    float bestScore = -1e30f;
    for (int i = 0; i < n; ++i) {
      const uint16_t mask = kChords[cands[i].type].mask;
      float in = 0.0f, outside = 0.0f;
      for (int pc = 0; pc < 12; ++pc) {
        int rel = (pc - cands[i].root + 12) % 12;
        if (mask & (1u << rel)) in += beats[pc]; else outside += beats[pc];
      }
      float s = w.in * in - w.out * outside;
      if (nowPc >= 0 && (mask & (1u << ((nowPc - cands[i].root + 12) % 12)))) s += w.now;
      if (curRole >= 0 && !first) s += w.trans * transition(minor, curRole, i);
      if (cands[i].root == ref.root && cands[i].type == ref.type) s += w.inertia;
      else if (cands[i].root == ref.root && curRole == i) s += w.inertia;
      if (s > bestScore) { bestScore = s; bestIdx = i; }
    }
    result.root = cands[bestIdx].root;
    result.type = cands[bestIdx].type;
    clearWindow();
    return result;
  }

 private:
  struct Held { uint8_t note; bool strong; };
  void clearWindow() { for (float& v : win_) v = 0.0f; }

  Held held_[kMaxHeld] = {};
  int nHeld_ = 0;
  float win_[12] = {};
  int lastNote_ = -1;
  float sinceRelease_ = 1e9f;
};

}  // namespace volt::accomp
