#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <algorithm>
#include <vector>
#include "drums/drum_params.h"
#include "drums/mailbox.h"
#include "drums/pattern.h"
#include "engine.h"
#include "rig.h"
#include "test.h"

using namespace volt;
using namespace volt::drums;

TEST(drum_params_table_has_unique_names_and_valid_defaults) {
  const ParamInfo* p = drumParams();
  CHECK(kNumDrumParams == kTracks * kTrackParams + 18);
  for (int i = 0; i < kNumDrumParams; ++i) {
    CHECK(p[i].name != nullptr && std::strlen(p[i].name) > 2);
    CHECK(p[i].min < p[i].max);
    CHECK(p[i].def >= p[i].min && p[i].def <= p[i].max);
    CHECK(drumParamIndex(p[i].name) == i);
  }
  CHECK(drumParamIndex("kick.tune") == trackParam(kTrKick, kTpTune));
  CHECK(drumParamIndex("perc2.p8") == trackParam(kTrPerc2, kTpP8));
  CHECK(drumParamIndex("drum.volume") == kDrumVolume);
  CHECK(drumParamIndex("nope") == -1);
}

TEST(drum_params_norm_round_trips) {
  for (int i = 0; i < kNumDrumParams; ++i)
    for (float n : {0.0f, 0.3f, 1.0f}) {
      const float back = drumNorm(i, drumDenorm(i, n));
      if (drumParams()[i].curve != Curve::Step) CHECK_NEAR(back, n, 1e-4);
    }
}

static Pattern samplePattern() {
  Pattern p;
  p.length = 12; p.stepsPerBeat = 3; p.swing = 60; p.trackCount = 2;
  p.tracks[0].voice = 0; p.tracks[0].length = 16;
  p.tracks[0].steps[0] = {1, 127, 1, 2, 1, 50, -25, 2};
  p.tracks[1].voice = 6; p.tracks[1].length = 12; p.tracks[1].mute = 1;
  p.tracks[1].steps[11].on = 1;
  return p;
}

TEST(drum_pattern_encode_decode_round_trip) {
  const Pattern p = samplePattern();
  std::vector<int32_t> v(patternInts(2));
  CHECK(encodePattern(p, v.data()) == patternInts(2));
  // The golden prefix Kotlin's DrumPattern.toInts() must produce for the same pattern.
  const int32_t head[] = {2, 12, 3, 60, 2, 0, 0, 60, 16, 0, 0, 1, 127, 1, 2, 1, 50, -25, 2, 0, 100};
  for (int i = 0; i < 21; ++i) CHECK(v[i] == head[i]);
  Pattern q;
  CHECK(decodePattern(v.data(), (int)v.size(), q));
  CHECK(q.length == 12 && q.stepsPerBeat == 3 && q.swing == 60 && q.trackCount == 2);
  CHECK(q.tracks[0].steps[0].micro == -25 && q.tracks[0].steps[0].ratchet == 2 && q.tracks[0].steps[0].artic == 2);
  CHECK(q.tracks[1].mute == 1 && q.tracks[1].steps[11].on == 1 && q.tracks[1].voice == 6);
}

TEST(drum_pattern_decode_clamps_and_rejects) {
  std::vector<int32_t> v(patternInts(1), 0);
  v[0] = 1; v[1] = 999; v[2] = 7; v[3] = 10; v[4] = 1;
  int32_t* t = v.data() + kPatternHeaderInts;
  t[1] = 40; t[3] = 0;
  t[kTrackHeaderInts + 0] = 1; t[kTrackHeaderInts + 1] = 500; t[kTrackHeaderInts + 3] = 9; t[kTrackHeaderInts + 5] = -3; t[kTrackHeaderInts + 6] = 80;
  Pattern q;
  CHECK(decodePattern(v.data(), (int)v.size(), q));
  CHECK(q.length == 64 && q.stepsPerBeat == 4 && q.swing == 50);
  CHECK(q.tracks[0].voice == kTracks - 1 && q.tracks[0].length == 1);
  CHECK(q.tracks[0].steps[0].artic == 0);  // v1 has no articulation
  CHECK(q.tracks[0].steps[0].velocity == 127 && q.tracks[0].steps[0].ratchet == 4);
  CHECK(q.tracks[0].steps[0].probability == 0 && q.tracks[0].steps[0].micro == 50);
  Pattern r;
  CHECK(!decodePattern(v.data(), 10, r));  // shorter than the header says
  v[0] = 3;
  CHECK(!decodePattern(v.data(), (int)v.size(), r));  // unknown version
}

TEST(drum_pattern_v1_still_decodes_and_v2_clamps_articulation) {
  // v1: 7 ints a step. Step 1 of track 0 is on with micro 10; in v2 the same ints would be misread.
  std::vector<int32_t> v1(kPatternHeaderInts + kTrackHeaderInts + kMaxSteps * kStepIntsV1, 0);
  v1[0] = 1; v1[1] = 16; v1[2] = 4; v1[3] = 50; v1[4] = 1;
  int32_t* t = v1.data() + kPatternHeaderInts;
  t[1] = 13; t[3] = 16;
  int32_t* s1 = t + kTrackHeaderInts + 1 * kStepIntsV1;
  s1[0] = 1; s1[1] = 90; s1[3] = 1; s1[5] = 100; s1[6] = 10;
  Pattern q;
  CHECK(decodePattern(v1.data(), (int)v1.size(), q));
  CHECK(q.tracks[0].voice == 13 && q.tracks[0].steps[1].on && q.tracks[0].steps[1].velocity == 90);
  CHECK(q.tracks[0].steps[1].micro == 10 && q.tracks[0].steps[1].artic == 0 && !q.tracks[0].steps[2].on);
  CHECK(!decodePattern(v1.data(), (int)v1.size() - 1, q));

  Pattern p;
  p.trackCount = 1;
  p.tracks[0].steps[0].on = 1;
  std::vector<int32_t> v2(patternInts(1));
  encodePattern(p, v2.data());
  v2[kPatternHeaderInts + kTrackHeaderInts + 7] = 9;  // artic of step 0
  CHECK(decodePattern(v2.data(), (int)v2.size(), q) && q.tracks[0].steps[0].artic == 3);
}

TEST(drum_track_keys_are_complete_and_unique) {
  for (int t = 0; t < kTracks; ++t) {
    CHECK(kTrackKeys[t] != nullptr);
    for (int u = 0; u < t; ++u) CHECK(std::string(kTrackKeys[t]) != kTrackKeys[u]);
  }
  CHECK(kNumDrumParams == 258);
}

TEST(drum_mailbox_delivers_the_newest_and_only_once) {
  static PatternMailbox m;
  CHECK(m.take() == nullptr);
  m.back().pattern.length = 5; m.back().atBarEnd = true; m.publish();
  m.back().pattern.length = 7; m.back().atBarEnd = false; m.publish();
  const PatternMsg* got = m.take();
  CHECK(got != nullptr && got->pattern.length == 7 && !got->atBarEnd);
  CHECK(m.take() == nullptr);
  m.back().pattern.length = 9; m.publish();
  got = m.take();
  CHECK(got != nullptr && got->pattern.length == 9);
}

TEST(drum_engine_kit_post_is_all_or_nothing_and_leaves_the_synth_alone) {
  Rig r;
  r.set(kOsc1Level, 0.25f);
  r.play(0.3f);
  std::vector<float> kit(kNumDrumParams);
  for (int i = 0; i < kNumDrumParams; ++i) kit[i] = drumNorm(i, drumParams()[i].def);
  kit[trackParam(kTrKick, kTpTune)] = drumNorm(trackParam(kTrKick, kTpTune), 7.0f);
  CHECK(r.e.postKit(kit.data(), kNumDrumParams));
  r.play(0.3f);
  CHECK_NEAR(r.e.drums().value(trackParam(kTrKick, kTpTune)), 7.0, 1e-3);
  CHECK_NEAR(r.e.value(kOsc1Level), 0.25, 1e-3);
}

// The table as the app sees it (Native.drumParamTable's format). Kotlin unit tests read the committed
// copy, app/src/test/resources/drum_params.txt, since they cannot load the native library. When the
// table changes this test fails and writes drum_params.txt.new next to it: review and rename it.
TEST(drum_params_golden_file_matches_the_table) {
  std::string s;
  const ParamInfo* t = drumParams();
  for (int i = 0; i < kNumDrumParams; ++i) {
    const auto& p = t[i];
    const char* curve = p.curve == Curve::Exp ? "exp" : p.curve == Curve::Step ? "step" : "lin";
    s += p.name; s += '|'; s += std::to_string(p.min); s += '|'; s += std::to_string(p.max); s += '|';
    s += std::to_string(p.def); s += '|'; s += curve; s += '\n';
  }
  std::ifstream in(VOLT_DRUM_GOLDEN, std::ios::binary);
  std::stringstream ss;
  if (in) ss << in.rdbuf();
  std::string have = ss.str();
  have.erase(std::remove(have.begin(), have.end(), '\r'), have.end());
  if (have != s) {
    std::ofstream(std::string(VOLT_DRUM_GOLDEN) + ".new", std::ios::binary) << s;
    std::printf("    drum_params.txt is stale: wrote %s.new\n", VOLT_DRUM_GOLDEN);
  }
  CHECK(have == s);
}
