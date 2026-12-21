#include "accomp/accomp.h"
#include "accomp_harness.h"
#include "test.h"
#include <algorithm>
#include <cstdlib>

using namespace volt;
using namespace volt::accomp;
using accharness::Drive;
using accharness::parseTrack;
using drums::kLayerBass;
using drums::kLayerChord;
using drums::kLayerPad;

namespace {

struct Log {
  LayerNote e[512];
  int n = 0;
  void clear() { n = 0; }
  int count(int kind, int layer) const {
    int c = 0;
    for (int i = 0; i < n; ++i) if (e[i].kind == kind && e[i].layer == layer) ++c;
    return c;
  }
  // The notes of the kOn events of a layer, ascending.
  int ons(int layer, int* out) const {
    int c = 0;
    for (int i = 0; i < n; ++i) if (e[i].kind == LayerNote::kOn && e[i].layer == layer) out[c++] = e[i].note;
    std::sort(out, out + c);
    return c;
  }
};

void splitMode(Drive& d) {
  d.acc.command(kAccMode, 0, kSplit);
  d.acc.command(kAccSplit, 0, 90);
}

void runStep(Drive& d, Log& log) {
  log.clear();
  d.step(log.e, &log.n, 512);
}

}  // namespace

TEST(player_bass_degrees_transpose_over_every_type) {
  for (int t = 0; t < kChordTypes; ++t) {
    for (int r = 0; r < 12; ++r) {
      for (int deg = 1; deg <= 9; ++deg) {
        Drive d;
        splitMode(d);
        char s[2] = {(char)('0' + deg), 0};
        parseTrack(d.silent[kLayerBass], s, true);
        d.setChord(r, t);
        Log log;
        runStep(d, log);
        int notes[8];
        int n = log.ons(kLayerBass, notes);
        CHECK(n == 1);
        if (n != 1) continue;
        CHECK(notes[0] >= kBassLo && notes[0] <= kBassHi);
        const int want = (r + degreeSemis(t, deg)) % 12;
        CHECK(notes[0] % 12 == want);
      }
    }
  }
}

TEST(player_bass_stays_in_range_without_big_leaps) {
  // I-IV-V-I, a bar of "1 . 5 ." each, looped: no leap above a sixth, always E1..E3.
  Drive d;
  splitMode(d);
  parseTrack(d.silent[kLayerBass], "1...5...", true);
  static const int roots[4] = {0, 5, 7, 0};
  int last = -1, leaps = 0, maxLeap = 0, played = 0;
  for (int loop = 0; loop < 6; ++loop) {
    for (int c = 0; c < 4; ++c) {
      d.setChord(roots[c], kMaj);
      d.run = 0;
      for (int s = 0; s < 8; ++s) {
        Log log;
        runStep(d, log);
        int notes[4];
        if (log.ons(kLayerBass, notes) == 1) {
          CHECK(notes[0] >= kBassLo && notes[0] <= kBassHi);
          if (last >= 0) { int leap = std::abs(notes[0] - last); if (leap > maxLeap) maxLeap = leap; if (leap > 9) ++leaps; }
          last = notes[0];
          ++played;
        }
      }
    }
  }
  CHECK(played == 6 * 4 * 2);
  CHECK(leaps == 0);
  CHECK(maxLeap <= 9);
}

TEST(player_bass_octave_command_shifts_the_range) {
  Drive d;
  splitMode(d);
  parseTrack(d.silent[kLayerBass], "1", true);
  d.setChord(0, kMaj);
  Log a, b;
  runStep(d, a);
  d.acc.command(kAccLayerOctave, kLayerBass, 1);
  runStep(d, b);
  int na[4], nb[4];
  CHECK(a.ons(kLayerBass, na) == 1 && b.ons(kLayerBass, nb) == 1);
  CHECK(nb[0] >= kBassLo + 12 && nb[0] <= kBassHi + 12);
  CHECK(nb[0] % 12 == na[0] % 12 && nb[0] > na[0]);
}

TEST(player_bass_approach_ghost_and_ties) {
  Drive d;
  splitMode(d);
  d.setChord(0, kMaj);
  // '^': a semitone below the next note, then the note.
  parseTrack(d.silent[kLayerBass], "^1", true);
  Log a, b;
  runStep(d, a);
  runStep(d, b);
  int na[4], nb[4];
  CHECK(a.ons(kLayerBass, na) == 1 && b.ons(kLayerBass, nb) == 1);
  CHECK(nb[0] % 12 == 0);
  CHECK(na[0] == nb[0] - 1);
  CHECK(b.count(LayerNote::kOff, kLayerBass) == 1);  // the approach note is released by the next note

  // 'v': a semitone above.
  Drive e;
  splitMode(e);
  e.setChord(7, kMaj);
  parseTrack(e.silent[kLayerBass], "v5", true);
  runStep(e, a);
  runStep(e, b);
  CHECK(a.ons(kLayerBass, na) == 1 && b.ons(kLayerBass, nb) == 1);
  CHECK(nb[0] % 12 == 2);  // the fifth of G
  CHECK(na[0] == nb[0] + 1);

  // The approach looks ahead and wraps around the track: "1^" leads into the 1 of the next loop.
  Drive f;
  splitMode(f);
  f.setChord(0, kMaj);
  parseTrack(f.silent[kLayerBass], "1^", true);
  runStep(f, a);
  runStep(f, b);
  CHECK(a.ons(kLayerBass, na) == 1 && b.ons(kLayerBass, nb) == 1);
  CHECK(nb[0] == na[0] - 1 || nb[0] == na[0] + 11);  // a semitone under the root of the next loop

  // Ghost: velocity 45; tie: nothing happens on the tied step.
  Drive g;
  splitMode(g);
  g.setChord(0, kMaj);
  parseTrack(g.silent[kLayerBass], "g-.", true);
  runStep(g, a);
  CHECK(a.count(LayerNote::kOn, kLayerBass) == 1);
  for (int i = 0; i < a.n; ++i) if (a.e[i].kind == LayerNote::kOn) CHECK_NEAR(a.e[i].velocity, 45.0f / 127.0f, 1e-4);
  runStep(g, b);
  CHECK(b.n == 0);
  runStep(g, b);
  CHECK(b.count(LayerNote::kOff, kLayerBass) == 1);  // the rest releases
}

TEST(player_chord_change_reattacks_bass_and_chord_at_a_tie) {
  Drive d;
  splitMode(d);
  parseTrack(d.silent[kLayerBass], "1-----..", true);
  parseTrack(d.silent[kLayerChord], "x-----..", false);
  d.setChord(0, kMaj);
  Log log;
  runStep(d, log);  // the attack
  CHECK(log.count(LayerNote::kOn, kLayerBass) == 1);
  runStep(d, log);  // the tie: nothing
  CHECK(log.n == 0);
  d.setChord(5, kMaj);  // F
  runStep(d, log);  // still a tie, but the harmony changed: release and re-attack on F at this very step
  int notes[8];
  CHECK(log.count(LayerNote::kOff, kLayerBass) == 1 && log.count(LayerNote::kOff, kLayerChord) >= 3);
  CHECK(log.ons(kLayerBass, notes) == 1 && notes[0] % 12 == 5);
  int nc = log.ons(kLayerChord, notes);
  CHECK(nc >= 3);
  bool hasF = false;
  for (int i = 0; i < nc; ++i) if (notes[i] % 12 == 5) hasF = true;
  CHECK(hasF);
  runStep(d, log);  // the tie goes on
  CHECK(log.n == 0);

  // A change over a rest: released at the change, and nothing new until the next note step.
  Drive e;
  splitMode(e);
  parseTrack(e.silent[kLayerBass], "1.1.", true);
  e.setChord(0, kMaj);
  runStep(e, log);
  e.setChord(7, kMaj);
  runStep(e, log);  // rest
  CHECK(log.count(LayerNote::kOff, kLayerBass) == 1 && log.count(LayerNote::kOn, kLayerBass) == 0);
  runStep(e, log);  // the next note, on G
  CHECK(log.ons(kLayerBass, notes) == 1 && notes[0] % 12 == 7);
}

namespace {
// Plays "x" voicings over a chord progression and checks the movement and the range.
void checkVoicings(int layer, int lo, int hi, bool open, int maxVoices, int minVoices) {
  Drive d;
  splitMode(d);
  parseTrack(d.silent[layer], "x", false);
  static const int roots[8] = {0, 5, 7, 0, 7, 5, 0, 0};
  int prev[8], nPrev = 0;
  for (int c = 0; c < 8; ++c) {
    d.setChord(roots[c], kMaj);
    Log log;
    runStep(d, log);
    int cur[8];
    int n = log.ons(layer, cur);
    CHECK(n >= minVoices && n <= maxVoices);
    CHECK(cur[0] >= lo && cur[n - 1] <= hi);
    const int span = cur[n - 1] - cur[0];
    if (open) CHECK(span > 12); else CHECK(span < 12);
    if (nPrev == n) for (int i = 0; i < n; ++i) CHECK(std::abs(cur[i] - prev[i]) <= 4);
    nPrev = n;
    for (int i = 0; i < n; ++i) prev[i] = cur[i];
  }
}
}  // namespace

TEST(player_chord_voicing_is_close_and_moves_little) {
  checkVoicings(kLayerChord, kChordLo, kChordHi, false, 4, 3);
}

TEST(player_pad_voicing_is_open_and_moves_little) {
  checkVoicings(kLayerPad, kPadLo, kPadHi, true, 3, 3);
}

TEST(player_voicing_covers_every_type_in_range) {
  for (int t = 0; t < kChordTypes; ++t) {
    for (int r = 0; r < 12; ++r) {
      Drive d;
      splitMode(d);
      parseTrack(d.silent[kLayerChord], "x", false);
      parseTrack(d.silent[kLayerPad], "x", false);
      d.setChord(r, t);
      Log log;
      runStep(d, log);
      int notes[8];
      int n = log.ons(kLayerChord, notes);
      CHECK(n >= 3 && n <= 5);
      CHECK(notes[0] >= kChordLo && notes[n - 1] <= kChordHi);
      int pcs = 0;
      for (int i = 0; i < n; ++i) pcs |= 1 << (notes[i] % 12);
      CHECK(pcs & (1 << r));                                           // the root is there
      CHECK(pcs & (1 << ((r + kChords[t].third) % 12)));               // and the third
      int full = 0;
      for (int i = 0; i < 12; ++i) if (kChords[t].mask & (1 << i)) full |= 1 << ((r + i) % 12);
      CHECK((pcs & ~full) == 0);                                       // nothing foreign
      int count = 0;
      for (int i = 0; i < 12; ++i) if (full & (1 << i)) ++count;
      if (count >= 5) CHECK((pcs & (1 << ((r + 7) % 12))) == 0);       // five-note chords lose the fifth
      int p = log.ons(kLayerPad, notes);
      CHECK(p == 3);
      CHECK(notes[0] >= kPadLo && notes[2] <= kPadHi);
      const ChordInfo& ci = kChords[t];
      CHECK(((notes[0] % 12 == r) || (notes[1] % 12 == r) || (notes[2] % 12 == r)));
      int seventh = (r + (ci.seventh >= 0 ? ci.seventh : ci.fifth)) % 12;
      bool has7 = false;
      for (int i = 0; i < 3; ++i) if (notes[i] % 12 == seventh) has7 = true;
      CHECK(has7);
    }
  }
}

TEST(player_pad_glides_on_a_chord_change_and_holds_through_rests) {
  Drive d;
  splitMode(d);
  parseTrack(d.silent[kLayerPad], "w.......", false);
  d.setChord(0, kMaj);
  Log log;
  runStep(d, log);
  int before[8];
  CHECK(log.ons(kLayerPad, before) == 3);
  runStep(d, log);  // a rest inside the hold: nothing
  CHECK(log.n == 0);
  d.setChord(5, kMaj);
  runStep(d, log);  // a rest again, but the chord changed: legato, no new attack, no release
  CHECK(log.count(LayerNote::kGlide, kLayerPad) >= 1);
  CHECK(log.count(LayerNote::kOn, kLayerPad) == 0 && log.count(LayerNote::kOff, kLayerPad) == 0);
  int glidesInRange = 0;
  for (int i = 0; i < log.n; ++i) {
    if (log.e[i].kind != LayerNote::kGlide) continue;
    CHECK(std::abs((int)log.e[i].note - (int)log.e[i].from) <= 5);
    bool known = false;
    for (int k = 0; k < 3; ++k) if (before[k] == log.e[i].from) known = true;
    CHECK(known);
    ++glidesInRange;
  }
  CHECK(glidesInRange >= 1);
  runStep(d, log);  // and then nothing again
  CHECK(log.n == 0);
  // The hold ends with its part: the next tick belongs to a part with no pad line.
  d.tonal = nullptr;
  runStep(d, log);
  CHECK(log.count(LayerNote::kOff, kLayerPad) == 3);
}

TEST(player_plain_rest_releases_and_x_retriggers) {
  Drive d;
  splitMode(d);
  parseTrack(d.silent[kLayerChord], "x.xX", false);
  d.setChord(0, kMaj);
  Log log;
  runStep(d, log);
  int n = log.count(LayerNote::kOn, kLayerChord);
  CHECK(n >= 3);
  runStep(d, log);
  CHECK(log.count(LayerNote::kOff, kLayerChord) == n && log.count(LayerNote::kOn, kLayerChord) == 0);
  runStep(d, log);
  CHECK(log.count(LayerNote::kOn, kLayerChord) == n);
  runStep(d, log);  // 'X' on top of the sounding chord: released, then struck harder
  CHECK(log.count(LayerNote::kOff, kLayerChord) == n && log.count(LayerNote::kOn, kLayerChord) == n);
  for (int i = 0; i < log.n; ++i) if (log.e[i].kind == LayerNote::kOn) CHECK_NEAR(log.e[i].velocity, 124.0f / 127.0f, 1e-4);
}

TEST(player_tracks_wrap_at_their_own_length) {
  Drive d;
  splitMode(d);
  parseTrack(d.silent[kLayerBass], "1.5.", true);  // length 4
  d.setChord(0, kMaj);
  Log a, b;
  d.run = 0; runStep(d, a);
  d.run = 4; runStep(d, b);
  int na[4], nb[4];
  CHECK(a.ons(kLayerBass, na) == 1);
  CHECK(b.ons(kLayerBass, nb) == 1 && na[0] == nb[0]);
  d.run = 6;  // index 2: the fifth
  Log c;
  runStep(d, c);
  int nc[4];
  CHECK(c.ons(kLayerBass, nc) == 1 && nc[0] % 12 == 7);
}

TEST(player_empty_layer_track_is_silent_and_releases) {
  Drive d;
  splitMode(d);
  parseTrack(d.silent[kLayerChord], "x...", false);
  d.setChord(0, kMaj);
  Log log;
  runStep(d, log);
  CHECK(log.count(LayerNote::kOn, kLayerChord) >= 3);
  d.silent[kLayerChord].length = 0;  // the next part has no chord line
  runStep(d, log);
  CHECK(log.count(LayerNote::kOff, kLayerChord) >= 3);
  runStep(d, log);
  CHECK(log.n == 0);
}

TEST(player_no_chord_no_notes) {
  Drive d;
  splitMode(d);
  parseTrack(d.silent[kLayerBass], "1111", true);
  parseTrack(d.silent[kLayerChord], "xxxx", false);
  parseTrack(d.silent[kLayerPad], "wwww", false);
  Log log;
  for (int s = 0; s < 8; ++s) { runStep(d, log); CHECK(log.n == 0); }
  // MANUAL: the layers stay silent even with a chord left in memory.
  Drive m;
  parseTrack(m.silent[kLayerBass], "1111", true);
  for (int s = 0; s < 8; ++s) { runStep(m, log); CHECK(log.n == 0); }
}

TEST(player_all_off_when_the_drums_stop_or_the_mode_turns_manual) {
  Drive d;
  splitMode(d);
  parseTrack(d.silent[kLayerBass], "1111", true);
  parseTrack(d.silent[kLayerChord], "xxxx", false);
  parseTrack(d.silent[kLayerPad], "wwww", false);
  d.setChord(0, kMaj);
  Log log;
  runStep(d, log);
  CHECK(log.count(LayerNote::kOn, kLayerBass) == 1);
  d.playing = false;
  runStep(d, log);  // the drums stopped: kAllOff for every layer, once
  for (int l = 0; l < 3; ++l) CHECK(log.count(LayerNote::kAllOff, l) == 1);
  CHECK(log.n == 3);
  runStep(d, log);
  CHECK(log.n == 0);
  d.playing = true;
  runStep(d, log);  // plays again
  CHECK(log.count(LayerNote::kOn, kLayerBass) == 1);
  d.acc.command(kAccMode, 0, kManual);
  runStep(d, log);
  for (int l = 0; l < 3; ++l) CHECK(log.count(LayerNote::kAllOff, l) == 1);
  runStep(d, log);
  CHECK(log.n == 0);
}

TEST(player_memory_off_releases_the_layers_when_the_keys_go_up) {
  Drive d;
  splitMode(d);
  d.acc.command(kAccMemory, 0, 0);
  parseTrack(d.silent[kLayerChord], "x---", false);
  d.setChord(0, kMaj);
  Log log;
  runStep(d, log);
  CHECK(log.count(LayerNote::kOn, kLayerChord) >= 3);
  for (int i = 0; i < d.nHeld; ++i) d.acc.noteOff(d.held[i]);
  d.nHeld = 0;
  // The release comes with the block in which the debounce ends, no tick needed.
  log.clear();
  for (int done = 0; done < 4800; done += accharness::kBlock) {
    LayerNote buf[Accompaniment::kMaxEvents];
    int k = d.acc.process(nullptr, 0, true, accharness::kBlock, buf, Accompaniment::kMaxEvents);
    for (int i = 0; i < k; ++i) log.e[log.n++] = buf[i];
  }
  CHECK(log.count(LayerNote::kOff, kLayerChord) >= 3);
  runStep(d, log);
  CHECK(log.n == 0);
}
