#include <cstdint>
#include <memory>
#include <vector>
#include "drums/style.h"
#include "test.h"

using namespace volt::drums;

namespace {

std::unique_ptr<Style> sample() {
  auto s = std::make_unique<Style>();
  s->barSteps = 16;
  s->serial = 77;
  s->changeMask = 0b0101;
  s->sevenths = true;
  for (int p : {(int)kPartA, (int)kPartB}) {
    Pattern& pat = s->parts[p];
    pat.length = 16; pat.trackCount = 1; pat.tracks[0].voice = 1; pat.tracks[0].length = 16;
    pat.tracks[0].steps[0].on = 1;
    s->has[p] = true;
  }
  TonalTrack& b = s->tonal[kPartA][kLayerBass];
  b.length = 8;
  b.steps[0] = {kTonNote, 100, 1};
  b.steps[2] = {kTonNote, 90, 5};
  b.steps[4] = {kTonApproachUp, 90, 0};
  b.steps[5] = {kTonTie, 100, 0};
  b.steps[6] = {kTonApproachDown, 80, 0};
  b.steps[7] = {kTonNote, 45, 9};
  TonalTrack& c = s->tonal[kPartA][kLayerChord];
  c.length = 16;
  c.steps[4] = {kTonNote, 124, 0};
  c.steps[8] = {kTonNote, 100, 0};
  TonalTrack& pad = s->tonal[kPartB][kLayerPad];
  pad.length = 16;
  pad.steps[0] = {kTonHold, 100, 0};
  return s;
}

std::vector<int32_t> encode(const Style& s) {
  std::vector<int32_t> v(styleInts(s));
  encodeStyle(s, v.data());
  return v;
}

bool sameTrack(const TonalTrack& a, const TonalTrack& b) {
  if (a.length != b.length) return false;
  for (int i = 0; i < kMaxSteps; ++i)
    if (a.steps[i].kind != b.steps[i].kind || a.steps[i].velocity != b.steps[i].velocity || a.steps[i].degree != b.steps[i].degree) return false;
  return true;
}

// Start of part p's tonal block (the `t` int) in an encoded style.
int tonalAt(const std::vector<int32_t>& v, int part) {
  int at = kStyleHeaderIntsV2;
  for (int p = 0; p < part; ++p) {
    at += 1 + v[at];       // n + pattern
    at += 1 + v[at];       // t + tonal
  }
  return at + 1 + v[at];   // after this part's pattern
}

}  // namespace

TEST(style_v2_round_trip_with_tonal_tracks) {
  auto s = sample();
  const std::vector<int32_t> v = encode(*s);
  CHECK(v[0] == 2 && v[2] == kParts && v[3] == 77 && v[4] == 0b0101 && v[5] == 1);
  CHECK((int)v.size() == styleInts(*s));
  auto d = std::make_unique<Style>();
  CHECK(decodeStyle(v.data(), (int)v.size(), *d));
  CHECK(d->barSteps == 16 && d->serial == 77 && d->changeMask == 0b0101 && d->sevenths);
  for (int p = 0; p < kParts; ++p) {
    CHECK(d->has[p] == s->has[p]);
    for (int l = 0; l < kLayers; ++l) CHECK(sameTrack(d->tonal[p][l], s->tonal[p][l]));
  }
  // re-encoding gives the same ints
  CHECK(encode(*d) == v);
  // a part without tonal notes costs one int, one with them 1 + 3 * 193
  const int t0 = tonalAt(v, kPartIntro), tA = tonalAt(v, kPartA);
  CHECK(v[t0] == 0);
  CHECK(v[tA] == kLayers * kTonalTrackInts && kTonalTrackInts == 193);
}

TEST(style_v1_still_decodes_with_empty_tonal_tracks) {
  // v1: header 4, then 8 x (n, pattern); only part A has a pattern
  Style a;
  a.parts[kPartA].length = 16; a.parts[kPartA].trackCount = 1; a.parts[kPartA].tracks[0].steps[0].on = 1;
  std::vector<int32_t> pat(patternInts(1));
  encodePattern(a.parts[kPartA], pat.data());
  std::vector<int32_t> v = {1, 16, kParts, 5};
  for (int p = 0; p < kParts; ++p) {
    if (p == kPartA) { v.push_back((int32_t)pat.size()); v.insert(v.end(), pat.begin(), pat.end()); }
    else v.push_back(0);
  }
  Style d;
  d.changeMask = 99; d.sevenths = true;  // must be reset
  d.tonal[kPartA][kLayerBass].length = 5;
  CHECK(decodeStyle(v.data(), (int)v.size(), d));
  CHECK(d.serial == 5 && d.has[kPartA] && !d.has[kPartB]);
  CHECK(d.changeMask == 0 && !d.sevenths);
  for (int p = 0; p < kParts; ++p)
    for (int l = 0; l < kLayers; ++l) CHECK(d.tonal[p][l].length == 0 && d.tonal[p][l].steps[0].kind == kTonRest);
}

TEST(style_v2_rejects_truncated_tonal_blocks) {
  auto s = sample();
  const std::vector<int32_t> v = encode(*s);
  Style d;
  d.serial = 1234;
  CHECK(!decodeStyle(v.data(), (int)v.size() - 1, d));        // last tonal int missing
  CHECK(!decodeStyle(v.data(), tonalAt(v, kPartA) + 1 + 100, d));  // cut inside part A's tonal block
  CHECK(!decodeStyle(v.data(), tonalAt(v, kPartA) + 1, d));        // cut right after t
  CHECK(!decodeStyle(v.data(), tonalAt(v, kPartA), d));            // t itself missing
  CHECK(!decodeStyle(v.data(), kStyleHeaderIntsV2 - 1, d));        // header cut
  CHECK(d.serial == 1234);  // `out` untouched on failure
  CHECK(decodeStyle(v.data(), (int)v.size(), d));
}

TEST(style_v2_rejects_t_other_than_0_and_579) {
  auto s = sample();
  for (int bad : {-1, 1, 3, 100, 578, 580, 1000}) {
    std::vector<int32_t> v = encode(*s);
    v.resize(v.size() + 1000, 0);  // enough room: only the value must be refused
    v[tonalAt(v, kPartA)] = bad;
    Style d;
    CHECK(!decodeStyle(v.data(), (int)v.size(), d));
  }
  std::vector<int32_t> ok = encode(*s);
  Style d;
  CHECK(decodeStyle(ok.data(), (int)ok.size(), d));
}

TEST(style_v2_clamps_kind_velocity_and_degree) {
  auto s = sample();
  std::vector<int32_t> v = encode(*s);
  const int base = tonalAt(v, kPartA) + 1;  // bass track: length, then 64 x (kind, velocity, degree)
  v[base] = 99;                              // length -> 64
  int at = base + 1;
  v[at + 0] = 9;  v[at + 1] = 0;   v[at + 2] = 15;   // step 0: kind 9 -> rest, velocity 0 -> 1, degree 15 -> 9
  at += 3;
  v[at + 0] = -3; v[at + 1] = 500; v[at + 2] = -4;   // step 1: kind -3 -> rest, velocity 500 -> 127, degree -4 -> 0
  at += 3;
  v[at + 0] = kTonApproachDown; v[at + 1] = 127; v[at + 2] = 9;  // step 2: all legal, kept
  Style d;
  CHECK(decodeStyle(v.data(), (int)v.size(), d));
  const TonalTrack& b = d.tonal[kPartA][kLayerBass];
  CHECK(b.length == kMaxSteps);
  CHECK(b.steps[0].kind == kTonRest && b.steps[0].velocity == 1 && b.steps[0].degree == 9);
  CHECK(b.steps[1].kind == kTonRest && b.steps[1].velocity == 127 && b.steps[1].degree == 0);
  CHECK(b.steps[2].kind == kTonApproachDown && b.steps[2].velocity == 127 && b.steps[2].degree == 9);
  // header: changeMask is limited to 16 bits (beats), flags only read bit 0
  v[4] = 0x1ffff; v[5] = 2;
  CHECK(decodeStyle(v.data(), (int)v.size(), d));
  CHECK(d.changeMask == 0xffff && !d.sevenths);
  // barSteps is clamped too
  v[1] = 500;
  CHECK(decodeStyle(v.data(), (int)v.size(), d) && d.barSteps == kMaxSteps);
}

TEST(style_v2_decodes_the_array_kotlin_builds) {
  // Exactly the layout of Ritmo.toStyleInts: header 6; per part n, the pattern, t, then the tonal ints.
  // Part A: one drum track (kick on step 0), tonal bass "1...5..." in 8 steps, chord "x.......", pad empty.
  Pattern a;
  a.length = 16; a.stepsPerBeat = 4; a.swing = 50; a.trackCount = 1;
  a.tracks[0].voice = 0; a.tracks[0].length = 16; a.tracks[0].steps[0].on = 1; a.tracks[0].steps[0].velocity = 110;
  std::vector<int32_t> pat(patternInts(1));
  encodePattern(a, pat.data());

  std::vector<int32_t> v;
  v.push_back(2); v.push_back(16); v.push_back(kParts); v.push_back(42);  // version, barSteps, partCount, serial
  v.push_back(0b0011);                                                    // changeMask: beats 1 and 2
  v.push_back(1);                                                         // flags: sevenths
  for (int p = 0; p < kParts; ++p) {
    if (p != kPartA) { v.push_back(0); v.push_back(0); continue; }        // empty part: n = 0, t = 0
    v.push_back((int32_t)pat.size());
    v.insert(v.end(), pat.begin(), pat.end());
    v.push_back(3 * 193);                                                 // t
    auto track = [&](int length, std::initializer_list<std::initializer_list<int>> steps) {
      v.push_back(length);
      int n = 0;
      for (auto st : steps) { for (int x : st) v.push_back(x); ++n; }
      for (; n < 64; ++n) { v.push_back(0); v.push_back(100); v.push_back(0); }
    };
    track(8, {{1, 100, 1}, {0, 100, 0}, {0, 100, 0}, {0, 100, 0}, {1, 100, 5}, {2, 100, 0}});
    track(8, {{1, 124, 0}});
    track(0, {});
  }
  Style d;
  CHECK(decodeStyle(v.data(), (int)v.size(), d));
  CHECK(d.serial == 42 && d.barSteps == 16 && d.changeMask == 3 && d.sevenths);
  CHECK(d.has[kPartA] && !d.has[kPartB]);
  const TonalTrack& b = d.tonal[kPartA][kLayerBass];
  CHECK(b.length == 8);
  CHECK(b.steps[0].kind == kTonNote && b.steps[0].degree == 1 && b.steps[0].velocity == 100);
  CHECK(b.steps[1].kind == kTonRest);
  CHECK(b.steps[4].kind == kTonNote && b.steps[4].degree == 5);
  CHECK(b.steps[5].kind == kTonTie);
  const TonalTrack& c = d.tonal[kPartA][kLayerChord];
  CHECK(c.length == 8 && c.steps[0].kind == kTonNote && c.steps[0].velocity == 124 && c.steps[1].kind == kTonRest);
  CHECK(d.tonal[kPartA][kLayerPad].length == 0);
  CHECK(d.tonal[kPartB][kLayerBass].length == 0);
}

TEST(style_v2_a_part_without_drum_steps_is_empty_even_with_tonal_notes) {
  auto s = sample();
  s->has[kPartB] = false;  // the encoder then writes n = 0 for B, but the pad track still goes out
  s->parts[kPartB] = Pattern{};
  const std::vector<int32_t> v = encode(*s);
  Style d;
  CHECK(decodeStyle(v.data(), (int)v.size(), d));
  CHECK(!d.has[kPartB]);
  CHECK(d.tonal[kPartB][kLayerPad].length == 16);  // kept: the arranger skips the part, the data survives
}
