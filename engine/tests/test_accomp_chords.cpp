#include "accomp/accomp.h"
#include "accomp/recognizer.h"
#include "accomp_harness.h"
#include "test.h"
#include <type_traits>

using namespace volt;
using namespace volt::accomp;
using accharness::Drive;

// The accompaniment never allocates: it is plain data, so no owning member can hide in it. (The allocation hook
// of test_alloc.cpp is the only global operator new in the binary, so the run-time check lives there.)
static_assert(std::is_trivially_copyable_v<Accompaniment>, "Accompaniment must be plain data");

static int mask12(const Chord& c) { return c.valid() ? (int)kChords[c.type].mask : 0; }
static int playedPcs(const Chord& want, const int* notes, int n) {
  int m = 0;
  for (int i = 0; i < n; ++i) m |= 1 << (notes[i] % 12);
  (void)want;
  return m;
}

// Every chord type, every root, every inversion: the recognizer returns a chord with the same pitch classes; in
// root position it returns exactly the chord; with several readings the lowest key is the root when it can be.
TEST(chord_every_type_root_inversion) {
  for (int t = 0; t < kChordTypes; ++t) {
    for (int r = 0; r < 12; ++r) {
      const uint16_t mask = kChords[t].mask;
      int offs[6], n = 0;
      for (int i = 0; i < 12; ++i) if (mask & (1u << i)) offs[n++] = i;
      for (int inv = 0; inv < n; ++inv) {
        uint8_t notes[6];
        int pcsPlayed[6];
        for (int j = 0; j < n; ++j) {
          int o = offs[(inv + j) % n];
          int semis = o + (j + inv >= n ? 12 : 0);  // wrap the lower notes up an octave
          notes[j] = (uint8_t)(36 + r + semis);
          pcsPlayed[j] = notes[j];
        }
        // notes must ascend
        for (int j = 1; j < n; ++j) CHECK(notes[j] > notes[j - 1]);
        Chord c = recognizeChord(notes, n, true);
        CHECK(c.valid());
        if (!c.valid()) continue;
        // Same pitch classes as played.
        int played = playedPcs(c, pcsPlayed, n);
        int got = 0;
        for (int i = 0; i < 12; ++i) if (mask12(c) & (1 << i)) got |= 1 << ((c.root + i) % 12);
        CHECK(got == played);
        if (inv == 0) { CHECK(c.root == r); CHECK(c.type == t); }
        // The lowest key is the root whenever some chord of the table has it as root.
        bool lowRootExists = false;
        for (int u = 0; u < kChordTypes; ++u) {
          if (kChords[u].mask == (uint16_t)(((played >> (notes[0] % 12)) | (played << (12 - notes[0] % 12))) & 0xFFF)) lowRootExists = true;
        }
        if (lowRootExists) CHECK(c.root == notes[0] % 12);
      }
    }
  }
}

TEST(chord_known_readings) {
  auto rd = [](std::initializer_list<int> ns) {
    uint8_t a[8]; int n = 0;
    for (int v : ns) a[n++] = (uint8_t)v;
    return recognizeChord(a, n, true);
  };
  Chord c = rd({48, 52, 55});            // C E G
  CHECK(c.root == 0 && c.type == kMaj);
  c = rd({52, 55, 60});                  // E G C: C major, first inversion
  CHECK(c.root == 0 && c.type == kMaj);
  c = rd({45, 48, 52, 55});              // A C E G: Am7 (lowest key as the root)
  CHECK(c.root == 9 && c.type == kMin7);
  c = rd({48, 52, 55, 57});              // C E G A: C6 (the lowest key wins over Am7)
  CHECK(c.root == 0 && c.type == kSix);
  c = rd({48, 51, 54, 57});              // dim7: the lowest key is the root
  CHECK(c.root == 0 && c.type == kDim7);
  c = rd({50, 53, 57, 60});              // D F A C
  CHECK(c.root == 2 && c.type == kMin7);
  // 9th chords without the fifth.
  c = rd({48, 52, 58, 62});              // C E Bb D
  CHECK(c.root == 0 && c.type == kNine);
  CHECK(!recognizeChord(nullptr, 0, true).valid());
}

TEST(chord_one_finger_shortcuts) {
  auto rd = [](std::initializer_list<int> ns, bool shortcuts = true) {
    uint8_t a[8]; int n = 0;
    for (int v : ns) a[n++] = (uint8_t)v;
    return recognizeChord(a, n, shortcuts);
  };
  Chord c = rd({48});                 // one key: major
  CHECK(c.root == 0 && c.type == kMaj);
  c = rd({46, 48});                   // black key (A#) left of C: minor
  CHECK(c.root == 0 && c.type == kMin);
  c = rd({43, 48 + 0});               // G left of C is a fourth below: a white key: C7
  CHECK(c.root == 0 && c.type == kDom7);
  c = rd({40, 48});                   // E left of C, white: C7
  CHECK(c.root == 0 && c.type == kDom7);
  c = rd({48, 55});                   // a perfect fifth: C major
  CHECK(c.root == 0 && c.type == kMaj);
  c = rd({43, 46, 48});               // white + black left of C: Cm7
  CHECK(c.root == 0 && c.type == kMin7);
  c = rd({38, 41, 48});               // D F C: two whites and no chord: nothing
  CHECK(!c.valid());
  c = rd({41, 43, 48, 50}, false);    // fingered only: no shortcut
  CHECK(!c.valid() || c.type != kDom7);
  c = rd({48}, false);                // no shortcut: nothing
  CHECK(!c.valid());
}

static void pressChordAt(Drive& d, std::initializer_list<int> notes, int gapSamples) {
  for (int n : notes) { d.acc.noteOn(n, 0.8f); d.idle(gapSamples); }
}

TEST(chord_debounce) {
  // C E G pressed 0..25 ms apart give one chord and no intermediate reading.
  Drive d;
  d.acc.command(kAccMode, 0, kSplit);
  d.acc.command(kAccSplit, 0, 90);
  Chord seen[8]; int nSeen = 0;
  auto poll = [&](int samples) {
    for (int done = 0; done < samples; done += 16) {
      d.idle(16);
      Chord c = d.acc.chord();
      if (c.valid() && (nSeen == 0 || seen[nSeen - 1] != c) && nSeen < 8) seen[nSeen++] = c;
    }
  };
  d.acc.noteOn(48, 0.8f); poll(480);   // 10 ms
  d.acc.noteOn(52, 0.8f); poll(1200);  // 25 ms
  d.acc.noteOn(55, 0.8f); poll(4800);  // 100 ms
  CHECK(nSeen == 1);
  CHECK(seen[0].root == 0 && seen[0].type == kMaj);

  // Two keys, then a third 40 ms later: the pair is read first, then the chord changes.
  Drive e;
  e.acc.command(kAccMode, 0, kSplit);
  e.acc.command(kAccSplit, 0, 90);
  e.acc.noteOn(48, 0.8f); e.acc.noteOn(52, 0.8f);  // C E: E7 (the C is a white key left of the E)
  e.idle(48000 / 25);                               // 40 ms
  CHECK(e.acc.chord().root == 4 && e.acc.chord().type == kDom7);
  e.acc.noteOn(55, 0.8f);
  e.idle(48000 / 20);
  CHECK(e.acc.chord().root == 0 && e.acc.chord().type == kMaj);
}

TEST(chord_memory) {
  Drive d;
  d.acc.command(kAccMode, 0, kSplit);
  d.acc.command(kAccSplit, 0, 90);
  d.setChord(0, kMaj);
  CHECK(d.acc.chord().root == 0);
  for (int i = 0; i < d.nHeld; ++i) d.acc.noteOff(d.held[i]);
  d.nHeld = 0;
  d.idle(4800);
  CHECK(d.acc.chord().root == 0 && d.acc.chord().type == kMaj);  // memory on (default): the chord stays

  d.acc.command(kAccMemory, 0, 0);
  d.setChord(7, kMaj);
  CHECK(d.acc.chord().root == 7);
  for (int i = 0; i < d.nHeld; ++i) d.acc.noteOff(d.held[i]);
  d.nHeld = 0;
  d.idle(4800);
  CHECK(!d.acc.chord().valid());  // memory off: releasing everything silences the chord
  int32_t st[kAccStateInts] = {};
  d.acc.readState(st);
  CHECK(st[kAsRoot] == -1 && (st[kAsFlags] & 4) == 0);
}

TEST(chord_consumed_notes_and_split) {
  Accompaniment a;
  a.command(kAccMode, 0, kSplit);
  CHECK(a.noteOn(40, 0.8f));    // below F#3 (54): consumed
  CHECK(!a.noteOn(60, 0.8f));   // above: the synth
  CHECK(a.noteOff(40));
  CHECK(!a.noteOff(60));
  CHECK(!a.noteOff(40));        // a second off is not ours

  // A key pressed in MANUAL is not consumed when the mode changes under it, and one consumed in SPLIT is
  // released correctly after the switch.
  Accompaniment b;
  CHECK(!b.noteOn(40, 0.8f));
  b.command(kAccMode, 0, kSplit);
  CHECK(!b.noteOff(40));
  CHECK(b.noteOn(41, 0.8f));
  b.command(kAccMode, 0, kAuto);
  CHECK(b.noteOff(41));

  // The split is adjustable.
  Accompaniment c;
  c.command(kAccMode, 0, kSplit);
  c.command(kAccSplit, 0, 60);
  CHECK(c.noteOn(59, 0.8f));
  CHECK(!c.noteOn(60, 0.8f));
}

TEST(chord_learn_split) {
  Accompaniment a;
  a.command(kAccMode, 0, kSplit);
  a.command(kAccLearnSplit, 0, 0);
  int32_t st[kAccStateInts] = {};
  a.readState(st);
  CHECK((st[kAsFlags] & 2) != 0);
  CHECK(a.noteOn(65, 0.8f));  // sets the split, plays nothing
  a.readState(st);
  CHECK(st[kAsSplit] == 65 && (st[kAsFlags] & 2) == 0);
  CHECK(a.noteOff(65));
  CHECK(a.noteOn(64, 0.8f));  // now below the split
  CHECK(!a.noteOn(66, 0.8f));
  // Learning twice cancels.
  a.command(kAccLearnSplit, 0, 0);
  a.command(kAccLearnSplit, 0, 0);
  CHECK(!a.noteOn(70, 0.8f));
}

TEST(chord_start_on_first_chord) {
  Drive d;
  d.playing = false;
  d.acc.command(kAccMode, 0, kSplit);
  d.acc.command(kAccSplit, 0, 90);
  d.acc.noteOn(48, 0.8f); d.acc.noteOn(52, 0.8f); d.acc.noteOn(55, 0.8f);
  CHECK(!d.acc.takeStart());     // not before the debounce
  d.idle(48000 / 10);
  CHECK(d.acc.takeStart());      // the chord starts the drums, once
  CHECK(!d.acc.takeStart());
  // In AUTO and MANUAL the synth note starts the drums: nothing here.
  Drive e;
  e.playing = false;
  e.acc.command(kAccMode, 0, kAuto);
  e.acc.noteOn(60, 0.8f);
  e.idle(48000 / 10);
  CHECK(!e.acc.takeStart());
}

TEST(chord_state_layout) {
  Accompaniment a;
  int32_t st[kAccStateInts];
  for (int& v : st) v = 77;
  a.readState(st);
  CHECK(st[kAsRoot] == -1 && st[kAsKey] == -1 && st[kAsMode] == kManual && st[kAsSplit] == kDefaultSplit);
  CHECK((st[kAsFlags] & 4) != 0);  // memory on
  CHECK(st[6] == 77 && st[11] == 77);  // [6..11] are the engine's
  a.command(kAccKey, 0, 14);       // Dm locked
  a.command(kAccMode, 0, kAuto);
  a.readState(st);
  CHECK(st[kAsKey] == 14 && (st[kAsFlags] & 1) != 0 && st[kAsMode] == kAuto);
  a.command(kAccKey, 0, -1);
  a.readState(st);
  CHECK(st[kAsKey] == -1 && (st[kAsFlags] & 1) == 0);
}

#include "accomp/accomp.h"
#include "accomp_harness.h"

// A short stab in SPLIT: all keys up at 10 ms, before the 30 ms debounce, still reads the chord and starts the drums.
TEST(split_short_stab_is_recognized_and_starts_the_drums) {
  for (int memory = 0; memory <= 1; ++memory) {
    accharness::Drive d;
    d.playing = false;
    d.acc.command(accomp::kAccMode, 0, (float)accomp::kSplit);
    d.acc.command(accomp::kAccMemory, 0, (float)memory);
    const int keys[3] = {36, 40, 43};  // C major
    for (int k : keys) CHECK(d.acc.noteOn(k, 0.8f));
    d.idle(accharness::kSr / 100);     // 10 ms
    for (int k : keys) d.acc.noteOff(k);
    d.idle(accharness::kSr / 10);
    CHECK(d.acc.takeStart());
    if (memory) {
      CHECK(d.acc.chord().root == 0 && d.acc.chord().type == accomp::kMaj);
    } else {
      // With the memory off the chord is released on the update after the debounce.
      CHECK(!d.acc.chord().valid());
    }
  }
}
