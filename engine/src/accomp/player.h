#pragma once
#include <cstdint>
#include "accomp/layer_note.h"
#include "drums/style.h"
#include "accomp/voicing.h"

// The three layer players (acomp design 4): they read one step of the style's tonal tracks per StepTick and turn it
// into LayerNote events over the current chord.
namespace volt::accomp {

class LayerPlayers {
 public:
  struct Sink {
    LayerNote* out = nullptr;
    int max = 0;
    int n = 0;
    void push(uint8_t kind, int layer, int note, int from, float vel) {
      if (n >= max) return;
      LayerNote& e = out[n++];
      e.kind = kind;
      e.layer = (uint8_t)layer;
      e.note = (uint8_t)(note < 0 ? 0 : (note > 127 ? 127 : note));
      e.from = (uint8_t)(from < 0 ? 0 : (from > 127 ? 127 : from));
      e.velocity = vel;
    }
  };

  void reset() { for (auto& l : layer_) l = LayerState{}; lastBass_ = -1; }
  void setOctave(int layer, int oct) { oct_[layer] = oct < -1 ? -1 : (oct > 1 ? 1 : oct); }

  // One step has started: play every layer over `chord`.
  void tick(const drums::StepTick& t, const Chord& chord, Sink& s) {
    for (int l = 0; l < drums::kLayers; ++l) step(l, t, chord, s);
  }

  // The chord went away (memory off): let go of whatever sounds.
  void releaseAll(Sink& s) { for (int l = 0; l < drums::kLayers; ++l) release(l, s); }

  int sounding(int layer) const { return layer_[layer].n; }

 private:
  struct LayerState {
    uint8_t note[kMaxVoicing] = {};  // sounding notes, ascending for the chord layers
    int n = 0;
    Chord chord;                     // the chord they were built on
    bool holding = false;            // a 'w' is ringing through rests and ties
    int part = -1;
    uint8_t lastVel = 100;
    uint8_t lastDegree = 1;          // bass: the degree of the last note, for a tie re-attack
    Voicing voicing;                 // chord/pad: the last voicing, for minimal movement
  };

  void release(int l, Sink& s) {
    LayerState& st = layer_[l];
    for (int i = 0; i < st.n; ++i) s.push(LayerNote::kOff, l, st.note[i], 0, 0.0f);
    st.n = 0;
    st.holding = false;
  }

  int lo(int l) const {
    return (l == drums::kLayerBass ? kBassLo : (l == drums::kLayerChord ? kChordLo : kPadLo)) + 12 * oct_[l];
  }
  int hi(int l) const {
    return (l == drums::kLayerBass ? kBassHi : (l == drums::kLayerChord ? kChordHi : kPadHi)) + 12 * oct_[l];
  }

  // The bass pitch of `degree` over `chord`, the nearest octave to the last bass note inside the range.
  int bassPitch(const Chord& chord, int degree, int ref) const {
    const int blo = lo(drums::kLayerBass), bhi = hi(drums::kLayerBass);
    if (degree < 1 || degree > 9) degree = 1;
    const int semis = degreeSemis(chord.type, degree);
    if (degree == 8 || degree == 9) {
      // Above the last root: the root nearest to the last note that still leaves room for the octave.
      int rootPc = chord.root;
      int r = placeNearest(rootPc, ref, blo, bhi - 12);
      if (r < 0) r = blo;
      int p = r + 12 + (degree == 9 ? semis : 0);
      if (p > bhi) p -= 12;
      return p;
    }
    return placeNearest((chord.root + semis) % 12, ref, blo, bhi);
  }

  void attack(int l, const drums::TonalStep& st, const Chord& chord, const drums::TonalTrack& tr, int idx, Sink& s) {
    LayerState& ls = layer_[l];
    release(l, s);
    const float vel = (float)st.velocity / 127.0f;
    ls.lastVel = st.velocity;
    ls.chord = chord;
    if (l == drums::kLayerBass) {
      const int ref = lastBass_ >= 0 ? lastBass_ : lo(l) + 7;
      int pitch;
      if (st.kind == drums::kTonApproachUp || st.kind == drums::kTonApproachDown) {
        // A semitone from the next bass note of the track (wrapping).
        int target = -1;
        for (int k = 1; k <= tr.length; ++k) {
          const drums::TonalStep& nx = tr.steps[(idx + k) % tr.length];
          if (nx.kind == drums::kTonNote) { target = bassPitch(chord, nx.degree, ref); break; }
        }
        if (target < 0) return;  // no note to lead into: a rest
        pitch = st.kind == drums::kTonApproachUp ? target - 1 : target + 1;
        if (pitch < lo(l)) pitch += 12;
        if (pitch > hi(l)) pitch -= 12;
      } else {
        ls.lastDegree = st.degree >= 1 && st.degree <= 9 ? st.degree : 1;
        pitch = bassPitch(chord, ls.lastDegree, ref);
      }
      lastBass_ = pitch;
      ls.note[0] = (uint8_t)pitch;
      ls.n = 1;
      s.push(LayerNote::kOn, l, pitch, 0, vel);
      return;
    }
    Voicing v = voicingFor(l, chord, ls.voicing);
    ls.voicing = v;
    for (int i = 0; i < v.n; ++i) { ls.note[i] = v.note[i]; s.push(LayerNote::kOn, l, v.note[i], 0, vel); }
    ls.n = v.n;
  }

  Voicing voicingFor(int l, const Chord& chord, const Voicing& prev) const {
    int pcs[kMaxVoicing];
    if (l == drums::kLayerPad) {
      padPcs(chord, pcs);
      return bestVoicing(pcs, 3, true, lo(l), hi(l), prev);
    }
    int n = chordLayerPcs(chord, pcs);
    return bestVoicing(pcs, n, false, lo(l), hi(l), prev);
  }

  // The pad follows a chord change without a new attack: each voice glides to the nearest new note.
  void glide(int l, const Chord& chord, Sink& s) {
    LayerState& ls = layer_[l];
    Voicing v = voicingFor(l, chord, ls.voicing);
    const int m = v.n < ls.n ? v.n : ls.n;
    for (int i = 0; i < m; ++i) {
      if (v.note[i] != ls.note[i]) s.push(LayerNote::kGlide, l, v.note[i], ls.note[i], 0.0f);
      ls.note[i] = v.note[i];
    }
    for (int i = m; i < v.n; ++i) { ls.note[i] = v.note[i]; s.push(LayerNote::kOn, l, v.note[i], 0, ls.lastVel / 127.0f); }
    for (int i = v.n; i < ls.n; ++i) s.push(LayerNote::kOff, l, ls.note[i], 0, 0.0f);
    ls.n = v.n;
    ls.voicing = v;
    ls.chord = chord;
  }

  void step(int l, const drums::StepTick& t, const Chord& chord, Sink& s) {
    LayerState& ls = layer_[l];
    const drums::TonalTrack* tr = t.tonal ? &t.tonal[l] : nullptr;
    if (!tr || tr->length == 0 || !chord.valid()) { release(l, s); ls.part = t.part; return; }
    if (t.part != ls.part) { ls.holding = false; ls.part = t.part; }  // a hold ends with its part
    const int idx = (t.run < 0 ? 0 : t.run) % tr->length;
    const drums::TonalStep& st = tr->steps[idx];

    const bool changed = ls.n > 0 && ls.chord != chord;
    bool reattack = false;
    const bool newNote = st.kind == drums::kTonNote || st.kind == drums::kTonHold ||
                         (l == drums::kLayerBass && (st.kind == drums::kTonApproachUp || st.kind == drums::kTonApproachDown));
    if (changed && !newNote) {
      if (l == drums::kLayerPad) {
        if (st.kind == drums::kTonTie || ls.holding) glide(l, chord, s);  // legato; a plain rest releases below
      } else {
        // Bass and chord let go; a tie re-attacks on the new chord at this very step.
        reattack = st.kind == drums::kTonTie;
        release(l, s);
      }
    }

    switch (st.kind) {
      case drums::kTonNote:
        ls.holding = false;
        attack(l, st, chord, *tr, idx, s);
        break;
      case drums::kTonApproachUp:
      case drums::kTonApproachDown:
        ls.holding = false;
        if (l == drums::kLayerBass) attack(l, st, chord, *tr, idx, s); else release(l, s);
        break;
      case drums::kTonHold:
        if (ls.holding && ls.n > 0 && ls.chord == chord) break;  // already ringing on this chord
        attack(l, st, chord, *tr, idx, s);
        ls.holding = true;
        break;
      case drums::kTonTie:
        if (reattack) {
          drums::TonalStep again;
          again.kind = drums::kTonNote;
          again.velocity = ls.lastVel;
          again.degree = ls.lastDegree;
          attack(l, again, chord, *tr, idx, s);
        }
        break;
      default:  // rest
        if (!ls.holding) release(l, s);
        break;
    }
  }

  LayerState layer_[drums::kLayers];
  int oct_[drums::kLayers] = {0, 0, 0};
  int lastBass_ = -1;
};

}  // namespace volt::accomp
