// End to end (plan 9 integration): a style with tonal tracks -> sequencer ticks -> Accompaniment -> layers -> audio,
// through the real Engine and its event queue, in SPLIT and AUTO.
#include <algorithm>
#include <memory>
#include <vector>
#include "accomp/accomp.h"
#include "drums/drum_machine.h"
#include "drums/style.h"
#include "engine.h"
#include "rig.h"
#include "test.h"

using namespace volt;

namespace {

// One bar of 4/4: kick on the beats; bass '1' on the beats, chord 'x' on the off-beats, pad 'w' at step 0.
std::unique_ptr<drums::Style> tonalStyle() {
  using namespace drums;
  auto st = std::make_unique<Style>();
  st->barSteps = 16;
  st->serial = 3;
  for (int part : {(int)kPartA, (int)kPartFillAA}) {
    Pattern& p = st->parts[part];
    p.length = 16; p.stepsPerBeat = 4; p.swing = 50; p.trackCount = 1;
    p.tracks[0].voice = 0; p.tracks[0].length = 16;
    for (int i = 0; i < 16; i += 4) p.tracks[0].steps[i].on = 1;
    st->has[part] = true;
    TonalTrack& b = st->tonal[part][kLayerBass];
    TonalTrack& c = st->tonal[part][kLayerChord];
    TonalTrack& d = st->tonal[part][kLayerPad];
    b.length = c.length = d.length = 16;
    for (int i = 0; i < 16; i += 4) { b.steps[i].kind = kTonNote; b.steps[i].degree = 1; }
    for (int i = 2; i < 16; i += 4) c.steps[i].kind = kTonNote;
    d.steps[0].kind = kTonHold;
  }
  return st;
}

struct E2E {
  Engine e;
  float buf[2 * 96];
  int32_t st[accomp::kAccStateInts];
  int maxLevel[3] = {0, 0, 0};

  E2E() {
    e.setSampleRate(48000.0f);
    auto s = tonalStyle();
    std::vector<int32_t> v(drums::styleInts(*s));
    drums::encodeStyle(*s, v.data());
    CHECK(e.postStyle(v.data(), (int)v.size(), false));
    const std::vector<float> patch = defaultPatch();
    for (int l = 0; l < drums::kLayers; ++l) CHECK(e.postLayerPatch(l, patch.data(), (int)patch.size()));
    e.post({Event::DrumBpm, 0, 120.0f});
    run(0.05);
  }
  void cmd(int c, float v) { e.post({Event::AccompCmd, c, v}); }
  void run(double seconds) {
    for (int i = 0; i < (int)(seconds * 48000.0 / 96.0); ++i) {
      e.render(buf, 96);
      e.accompState(st);
      for (int l = 0; l < 3; ++l) if (st[accomp::kAsLevels + l] > maxLevel[l]) maxLevel[l] = st[accomp::kAsLevels + l];
    }
  }
  void resetLevels() { for (int& m : maxLevel) m = 0; }
};

}  // namespace

TEST(e2e_split_chord_starts_the_drums_and_the_layers_follow_the_chord) {
  E2E r;
  r.cmd(accomp::kAccMode, (float)accomp::kSplit);
  r.e.post({Event::DrumArr, drums::kCmdSync, 0.0f});
  r.run(0.02);
  // C major below the split: consumed, recognized, and it starts the drums (sync).
  for (int n : {36, 40, 43}) r.e.post({Event::NoteOn, n, 0.8f});
  r.run(1.0);
  int32_t ds[drums::kStateInts];
  r.e.drumState(ds);
  CHECK(ds[0] == 1);                        // playing
  CHECK(r.st[accomp::kAsRoot] == 0);        // C
  CHECK(r.st[accomp::kAsType] == accomp::kMaj);
  for (int l = 0; l < 3; ++l) CHECK(r.maxLevel[l] > 0);  // bass, chord and pad all sounded
  CHECK(r.e.activeVoices() == 0);           // the left hand did not play the synth
  // Change to F minor: the readout follows.
  for (int n : {36, 40, 43}) r.e.post({Event::NoteOff, n, 0.0f});
  for (int n : {41, 44, 48}) r.e.post({Event::NoteOn, n, 0.8f});
  r.run(0.5);
  CHECK(r.st[accomp::kAsRoot] == 5);
  CHECK(r.st[accomp::kAsType] == accomp::kMin);
  // Stop: the layers go quiet.
  r.e.post({Event::DrumPlay, 0, 0.0f});
  r.run(3.0);
  r.resetLevels();
  r.run(0.2);
  for (int l = 0; l < 3; ++l) CHECK(r.maxLevel[l] == 0);
}

TEST(e2e_manual_mode_plays_only_the_drums) {
  E2E r;
  r.cmd(accomp::kAccMode, (float)accomp::kManual);
  r.e.post({Event::DrumPlay, 1, 0.0f});
  for (int n : {36, 40, 43}) r.e.post({Event::NoteOn, n, 0.8f});
  r.run(1.0);
  for (int l = 0; l < 3; ++l) CHECK(r.maxLevel[l] == 0);
  CHECK(r.e.activeVoices() > 0);  // the keys play the synth
}

TEST(e2e_auto_mode_finds_a_chord_from_the_melody_and_the_layers_play) {
  E2E r;
  r.cmd(accomp::kAccMode, (float)accomp::kAuto);
  r.e.post({Event::DrumPlay, 1, 0.0f});
  // A C-major melody: C E G C, a beat each (0.5 s at 120 BPM).
  for (int n : {60, 64, 67, 72}) {
    r.e.post({Event::NoteOn, n, 0.8f});
    r.run(0.45);
    r.e.post({Event::NoteOff, n, 0.0f});
    r.run(0.05);
  }
  r.run(1.0);
  CHECK(r.st[accomp::kAsRoot] >= 0);
  CHECK(r.st[accomp::kAsKey] == 0);  // C major
  CHECK(r.maxLevel[drums::kLayerBass] > 0);
}

#include <cstdio>
#include "melodies.h"

namespace {

// Plays melody `m` into AUTO through the whole engine (drums ticking a plain style of its meter) and returns how many
// change points end up with the expected chord. The chord at a change point is read one step after it.
// `bpm` is the tempo; `jitter` shifts each note (on and off together) by a pseudo-random -25..+40 ms (deterministic).
int engineScore(const melodies::Melody& m, double bpm, bool jitter, bool print) {
  Engine e;
  e.setSampleRate(48000.0f);
  auto st = tonalStyle();
  const int bar = 4 * m.beatsPerBar;
  st->barSteps = bar;
  st->sevenths = m.sevenths;
  for (int part : {(int)drums::kPartA, (int)drums::kPartFillAA}) {
    st->parts[part].length = (uint8_t)bar;
    st->parts[part].tracks[0].length = (uint8_t)bar;
    for (int l = 0; l < drums::kLayers; ++l) st->tonal[part][l].length = (uint8_t)bar;
  }
  std::vector<int32_t> v(drums::styleInts(*st));
  drums::encodeStyle(*st, v.data());
  e.postStyle(v.data(), (int)v.size(), false);
  e.post({Event::DrumBpm, 0, (float)bpm});
  e.post({Event::AccompCmd, accomp::kAccMode, (float)accomp::kAuto});
  float buf[2 * 16];
  e.render(buf, 16);
  e.post({Event::DrumPlay, 1, 0.0f});
  const double beatS = 60.0 / bpm;
  struct Ev { double t; int note; bool on; };
  std::vector<Ev> ev;
  uint32_t rng = 12345u;
  for (int i = 0; i < m.nNotes; ++i) {
    double shift = 0.0;
    if (jitter) {
      rng = rng * 1664525u + 1013904223u;
      shift = (-25.0 + 65.0 * ((rng >> 8) / 16777216.0)) * 0.001;
    }
    double on = m.notes[i].start * beatS + shift;
    if (on < 0.0) on = 0.0;
    ev.push_back({on, m.notes[i].note, true});
    ev.push_back({on + m.notes[i].len * 0.9 * beatS, m.notes[i].note, false});
  }
  std::stable_sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });
  const int beatsPerPoint = m.beatsPerBar == 4 ? 2 : m.beatsPerBar;
  int good = 0, point = 0;
  size_t next = 0;
  int32_t acc[accomp::kAccStateInts];
  for (long s = 0; point < m.nExpect; s += 16) {
    const double t = s / 48000.0;
    while (next < ev.size() && ev[next].t <= t) {
      e.post(ev[next].on ? Event{Event::NoteOn, ev[next].note, 0.8f} : Event{Event::NoteOff, ev[next].note, 0.0f});
      ++next;
    }
    e.render(buf, 16);
    const double probe = (point * beatsPerPoint + 0.25) * beatS;  // a step after the change point
    if (t >= probe) {
      e.accompState(acc);
      const melodies::Expect x = m.expect[point];
      const bool ok = acc[accomp::kAsRoot] == x.root && (acc[accomp::kAsType] == x.type || !m.sevenths);
      if (ok) ++good;
      if (print) std::printf("    %s point %d: got %d/%d want %d/%d%s\n", m.name, point, acc[accomp::kAsRoot], acc[accomp::kAsType], x.root, x.type, ok ? "" : "  <--");
      ++point;
    }
  }
  return good;
}

}  // namespace

TEST(e2e_harmonizer_melodies_through_the_whole_engine) {
  struct Run { double bpm; bool jitter; };
  const Run runs[] = {{120, false}, {104, false}, {92, false}, {137, false}, {104, true}};
  for (const Run& r : runs) {
    for (int i = 0; i < melodies::kMelodyCount; ++i) {
      const melodies::Melody& m = melodies::kMelodies[i];
      const int good = engineScore(m, r.bpm, r.jitter, false);
      std::printf("    %3.0f BPM%s %-16s %d/%d\n", r.bpm, r.jitter ? " jitter" : "       ", m.name, good, m.nExpect);
      CHECK(good * 10 >= m.nExpect * 8);
    }
  }
}

namespace {

// A full 8-part style where each part sounds its own set of layers, so the layers show which part drives them:
// INTRO bass; A bass + chord; B bass + chord + pad; the four fills chord; FINAL pad. One bar of 4/4 each.
std::unique_ptr<drums::Style> arrangerStyle() {
  using namespace drums;
  auto st = std::make_unique<Style>();
  st->barSteps = 16;
  st->serial = 9;
  const int layersOf[kParts] = {1, 3, 7, 2, 2, 2, 2, 4};  // bit 0 bass, 1 chord, 2 pad; indexed by Part
  for (int part = 0; part < kParts; ++part) {
    Pattern& p = st->parts[part];
    p.length = 16; p.stepsPerBeat = 4; p.swing = 50; p.trackCount = 1;
    p.tracks[0].voice = 0; p.tracks[0].length = 16;
    for (int i = 0; i < 16; i += 4) p.tracks[0].steps[i].on = 1;
    st->has[part] = true;
    const int m = layersOf[part];
    if (m & 1) { TonalTrack& b = st->tonal[part][kLayerBass]; b.length = 16; for (int i = 0; i < 16; i += 4) { b.steps[i].kind = kTonNote; b.steps[i].degree = 1; } }
    if (m & 2) { TonalTrack& c = st->tonal[part][kLayerChord]; c.length = 16; for (int i = 2; i < 16; i += 4) c.steps[i].kind = kTonNote; }
    if (m & 4) { TonalTrack& d = st->tonal[part][kLayerPad]; d.length = 16; d.steps[0].kind = kTonHold; }
  }
  return st;
}

struct ArrRun {
  Engine e;
  float buf[2 * 96];
  int32_t st[accomp::kAccStateInts];
  int32_t ds[drums::kStateInts];
  int partMax[drums::kParts][3] = {};  // max level of each layer in the second half of each part's bar
  std::vector<int> parts;              // the parts played, in order (-1 = stopped)

  ArrRun() {
    e.setSampleRate(48000.0f);
    auto s = arrangerStyle();
    std::vector<int32_t> v(drums::styleInts(*s));
    drums::encodeStyle(*s, v.data());
    CHECK(e.postStyle(v.data(), (int)v.size(), false));
    const std::vector<float> patch = defaultPatch();
    for (int l = 0; l < drums::kLayers; ++l) CHECK(e.postLayerPatch(l, patch.data(), (int)patch.size()));
    e.post({Event::DrumBpm, 0, 120.0f});
    run(0.05);
  }
  void run(double seconds) {
    for (int i = 0; i < (int)(seconds * 48000.0 / 96.0); ++i) {
      e.render(buf, 96);
      e.accompState(st);
      e.drumState(ds);
      const int part = ds[0] ? ds[52] : -1;
      if (parts.empty() || parts.back() != part) parts.push_back(part);
      if (part >= 0 && ds[1] >= 8)
        for (int l = 0; l < 3; ++l) partMax[part][l] = std::max(partMax[part][l], (int)st[accomp::kAsLevels + l]);
    }
  }
  // Runs to the last step of the bar, so a command posted next lands on the bar line: a fill then plays a whole bar.
  void toBarEnd() { for (int i = 0; i < 2000 && !(ds[0] && ds[1] == 15); ++i) run(96.0 / 48000.0); }
  bool sounds(int part, int layer) const { return partMax[part][layer] > 0; }
};

}  // namespace

// The arranger with the accompaniment (SPLIT): INTRO -> A -> fill A->B -> B -> fill B->B -> B -> FINAL -> stop.
// Each part's tonal tracks decide which layers sound; the chord held in memory carries through every part; a chord
// change in B follows; after the FINAL the layers go quiet with the drums.
TEST(e2e_arranger_parts_drive_the_layers_in_split) {
  using namespace drums;
  ArrRun r;
  r.e.post({Event::AccompCmd, accomp::kAccMode, (float)accomp::kSplit});
  r.e.post({Event::AccompCmd, accomp::kAccMemory, 1.0f});
  r.e.post({Event::DrumArr, kCmdIntro, 0.0f});
  r.e.post({Event::DrumArr, kCmdSync, 0.0f});
  r.run(0.02);
  for (int n : {36, 40, 43}) r.e.post({Event::NoteOn, n, 0.8f});   // C: starts the intro
  r.run(0.3);
  for (int n : {36, 40, 43}) r.e.post({Event::NoteOff, n, 0.0f});  // memory keeps C
  r.run(2.0 + 1.5);                                                // intro bar, then 1.5 bars of A
  CHECK(r.ds[52] == kPartA);
  CHECK(r.st[accomp::kAsRoot] == 0);
  r.toBarEnd();
  r.e.post({Event::DrumArr, kCmdB, 0.0f});
  r.run(2.0 + 2.0);                                                // a bar of the fill A->B, then B
  CHECK(r.ds[52] == kPartB);
  for (int n : {43, 47, 50}) r.e.post({Event::NoteOn, n, 0.8f});   // G in B
  r.run(0.2);
  for (int n : {43, 47, 50}) r.e.post({Event::NoteOff, n, 0.0f});
  r.run(1.0);
  CHECK(r.st[accomp::kAsRoot] == 7);
  CHECK(r.st[accomp::kAsType] == accomp::kMaj);
  r.toBarEnd();
  r.e.post({Event::DrumArr, kCmdFill, 0.0f});
  r.run(4.0);                                                      // fill B->B, back to B
  r.e.post({Event::DrumArr, kCmdFinal, 0.0f});
  r.run(6.0);                                                      // the final bar, then stopped
  CHECK(r.ds[0] == 0);

  std::vector<int> want = {-1, kPartIntro, kPartA, kPartFillAB, kPartB, kPartFillBB, kPartB, kPartFinal, -1};
  CHECK(r.parts == want);
  if (r.parts != want) { for (int p : r.parts) std::printf(" %d", p); std::printf("  <- parts played\n"); }
  // Which layers sound in each part (second half of its bar, past the release tails of the part before).
  const int layersOf[kParts] = {1, 3, 7, 2, 2, 2, 2, 4};
  for (int part : {(int)kPartIntro, (int)kPartA, (int)kPartB, (int)kPartFillAB, (int)kPartFillBB, (int)kPartFinal})
    for (int l = 0; l < 3; ++l) {
      const bool want1 = (layersOf[part] >> l) & 1;
      if (r.sounds(part, l) != want1) std::printf("  part %d layer %d: level %d, expected %s\n", part, l, r.partMax[part][l], want1 ? "sound" : "silence");
      CHECK(r.sounds(part, l) == want1);
    }
  // Stopped after the final: quiet.
  int quiet = 0;
  for (int i = 0; i < 50; ++i) { r.e.render(r.buf, 96); r.e.accompState(r.st); for (int l = 0; l < 3; ++l) quiet = std::max(quiet, (int)r.st[accomp::kAsLevels + l]); }
  CHECK(quiet == 0);
}
