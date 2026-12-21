#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <vector>
#include "drums/drum_machine.h"
#include "drums/drum_params.h"
#include "drums/pattern.h"
#include "dsp_probe.h"
#include "engine.h"
#include "rig.h"
#include "test.h"

using namespace volt;
using namespace volt::drums;

namespace {

void dset(Rig& r, int id, float real) { r.e.post({Event::DrumParam, id, drumNorm(id, real)}); }
void trig(Rig& r, int track, float vel = 1.0f) { r.e.post({Event::DrumTrigger, track, vel}); }

// A one-track pattern: `voice` hits on the listed steps of a 16-step bar.
Pattern onePattern(int voice, std::initializer_list<int> steps) {
  Pattern p;
  p.length = 16; p.stepsPerBeat = 4; p.swing = 50; p.trackCount = 1;
  p.tracks[0].voice = (uint8_t)voice;
  p.tracks[0].length = 16;
  for (int s : steps) { p.tracks[0].steps[s].on = 1; p.tracks[0].steps[s].velocity = 110; }
  return p;
}

bool postPat(Rig& r, const Pattern& p, bool atBarEnd) {
  std::vector<int32_t> v(patternInts(p.trackCount));
  encodePattern(p, v.data());
  return r.e.postPattern(v.data(), (int)v.size(), atBarEnd);
}

bool postPatDm(DrumMachine& dm, const Pattern& p, bool atBarEnd) {
  std::vector<int32_t> v(patternInts(p.trackCount));
  encodePattern(p, v.data());
  return dm.postPattern(v.data(), (int)v.size(), atBarEnd);
}

// Starts of sound: the first sample at or above `thr` after at least `quiet` samples below it.
std::vector<int> onsets(const std::vector<float>& x, float thr = 0.02f, int quiet = 480) {
  std::vector<int> o;
  int since = 1 << 30;
  for (size_t i = 0; i < x.size(); ++i) {
    if (std::fabs(x[i]) >= thr) { if (since >= quiet) o.push_back((int)i); since = 0; }
    else ++since;
  }
  return o;
}

// Renders n samples of a bare DrumMachine in 16-sample blocks.
void renderDm(DrumMachine& dm, int n, std::vector<float>* l = nullptr, std::vector<float>* r = nullptr) {
  float bl[16], br[16];
  for (int done = 0; done < n; done += 16) {
    dm.render(bl, br, 16);
    if (l) l->insert(l->end(), bl, bl + 16);
    if (r) r->insert(r->end(), br, br + 16);
  }
}

}  // namespace

TEST(drum_machine_pad_sounds_and_counts_hits) {
  Rig r;
  r.play(0.05f);
  trig(r, kTrKick, 1.0f);
  const auto x = r.play(0.3f);
  CHECK(probe::rms(x) > 0.02);
  CHECK(probe::finite(x));
  int32_t s[kStateInts];
  r.e.drumState(s);
  CHECK(s[kStHits + kTrKick] == 1);
  CHECK(s[kStHits + kTrSnare] == 0);
  CHECK(s[kStLevels + kTrKick] > 0);
  trig(r, kTrKick, 0.5f);
  r.play(0.05f);
  r.e.drumState(s);
  CHECK(s[kStHits + kTrKick] == 2);
  CHECK(r.e.drumPeak() >= 0.0f);
}

TEST(drum_machine_pad_velocity_last_one_wins_and_fires_once) {
  DrumMachine a, b;
  a.trigger(kTrKick, 0.2f);
  a.trigger(kTrKick, 1.0f);
  b.trigger(kTrKick, 1.0f);
  std::vector<float> al, bl;
  renderDm(a, 4800, &al);
  renderDm(b, 4800, &bl);
  int32_t s[kStateInts];
  a.readState(s);
  CHECK(s[kStHits + kTrKick] == 1);
  CHECK(probe::peak(al) > 0.05);
  bool same = al.size() == bl.size();
  for (size_t i = 0; same && i < al.size(); ++i) if (al[i] != bl[i]) same = false;
  CHECK(same);
}

TEST(drum_machine_sequencer_kick_onsets_fall_every_quarter_note) {
  Rig r;
  dset(r, kRoomLevel, 0.0f);
  dset(r, trackParam(kTrKick, kTpDecay), 0.3f);
  r.play(0.1f);
  CHECK(postPat(r, onePattern(kTrKick, {0, 4, 8, 12}), false));
  r.e.post({Event::DrumBpm, 0, 120.0f});
  r.e.post({Event::DrumPlay, 1, 0.0f});
  const auto x = r.play(2.2f);
  const auto o = onsets(x);
  CHECK(o.size() >= 5);
  for (size_t i = 1; i < o.size(); ++i) CHECK_NEAR(o[i] - o[i - 1], 24000, 16);
  int32_t s[kStateInts];
  r.e.drumState(s);
  CHECK(s[kStHits + kTrKick] >= 5);
}

TEST(drum_machine_closed_hat_chokes_the_open_hat) {
  auto run = [](bool choke) {
    Rig r;
    dset(r, kRoomLevel, 0.0f);
    dset(r, trackParam(kTrHatClosed, kTpLevel), 0.0f);
    r.play(0.05f);
    trig(r, kTrHatOpen, 1.0f);
    r.play(0.1f);
    if (choke) trig(r, kTrHatClosed, 1.0f);
    r.play(0.02f);  // the 3 ms ramp
    const auto x = r.play(0.1f);
    return probe::rms(x);
  };
  const double open = run(false), choked = run(true);
  CHECK(open > 0.003);
  CHECK(choked < 0.1 * open);
}

TEST(drum_machine_retrigger_of_the_same_track_has_no_click) {
  Rig r;
  dset(r, kRoomLevel, 0.0f);
  r.play(0.05f);
  trig(r, kTrKick);
  std::vector<float> x = r.play(0.08f);
  trig(r, kTrKick);
  const auto y = r.play(0.08f);
  x.insert(x.end(), y.begin(), y.end());
  double maxStep = 0;
  for (size_t i = 1; i < x.size(); ++i) maxStep = std::max(maxStep, (double)std::fabs(x[i] - x[i - 1]));
  CHECK(maxStep < 0.3);
}

TEST(drum_machine_kit_swap_in_the_middle_has_no_step_above_0_3) {
  Rig r;
  dset(r, kRoomLevel, 0.0f);
  r.play(0.05f);
  trig(r, kTrKick);
  trig(r, kTrTomLo);
  trig(r, kTrHatOpen);
  std::vector<float> x = r.play(0.1f);
  std::vector<float> kit(kNumDrumParams);
  for (int i = 0; i < kNumDrumParams; ++i) kit[i] = drumNorm(i, drumParams()[i].def);
  kit[trackParam(kTrKick, kTpModel)] = drumNorm(trackParam(kTrKick, kTpModel), (float)kModalDrum);
  kit[trackParam(kTrKick, kTpTune)] = drumNorm(trackParam(kTrKick, kTpTune), 9.0f);
  kit[trackParam(kTrKick, kTpLevel)] = drumNorm(trackParam(kTrKick, kTpLevel), 1.0f);
  kit[trackParam(kTrTomLo, kTpModel)] = drumNorm(trackParam(kTrTomLo, kTpModel), (float)kFm);
  CHECK(r.e.postKit(kit.data(), kNumDrumParams));
  auto y = r.play(0.1f);
  x.insert(x.end(), y.begin(), y.end());
  trig(r, kTrKick);
  y = r.play(0.2f);
  x.insert(x.end(), y.begin(), y.end());
  double maxStep = 0;
  for (size_t i = 1; i < x.size(); ++i) maxStep = std::max(maxStep, (double)std::fabs(x[i] - x[i - 1]));
  CHECK(maxStep < 0.3);
  CHECK(probe::finite(x));
  CHECK_NEAR(r.e.drums().value(trackParam(kTrKick, kTpModel)), (double)kModalDrum, 1e-3);
}

TEST(drum_machine_kit_commit_fades_sounding_voices_and_keeps_the_sequencer) {
  DrumMachine dm;
  dm.kitParam(trackParam(kTrHatOpen, kTpDecay), drumNorm(trackParam(kTrHatOpen, kTpDecay), 4.0f));
  dm.kitCommit();
  dm.setParam(kRoomLevel, 0.0f);
  dm.setPlaying(true);
  dm.trigger(kTrHatOpen, 1.0f);
  std::vector<float> l;
  renderDm(dm, 4800, &l);
  CHECK(probe::rms(l) > 0.001);
  dm.kitParam(trackParam(kTrKick, kTpTune), drumNorm(trackParam(kTrKick, kTpTune), 3.0f));
  dm.kitCommit();
  l.clear();
  renderDm(dm, 480, &l);  // ~10 ms: the 5 ms fade is over
  std::vector<float> tail;
  renderDm(dm, 4800, &tail);
  CHECK(probe::peak(tail) < 1e-4);
  CHECK(dm.playing());
  CHECK_NEAR(dm.value(trackParam(kTrKick, kTpTune)), 3.0, 1e-3);
}

TEST(drum_machine_pan_is_constant_power_and_level_is_squared) {
  auto run = [](float pan, float level, std::vector<float>* l, std::vector<float>* r) {
    DrumMachine dm;
    dm.setParam(kRoomLevel, 0.0f);
    dm.setParam(trackParam(kTrKick, kTpPan), drumNorm(trackParam(kTrKick, kTpPan), pan));
    dm.setParam(trackParam(kTrKick, kTpLevel), drumNorm(trackParam(kTrKick, kTpLevel), level));
    renderDm(dm, 9600);  // let the smoothers settle
    dm.trigger(kTrKick, 1.0f);
    renderDm(dm, 2400, l, r);
  };
  std::vector<float> l, r, l2, r2, lc, rc;
  run(-1.0f, 0.5f, &l, &r);
  run(1.0f, 0.5f, &l2, &r2);
  CHECK(probe::peak(l) > 0.02);
  CHECK(probe::peak(r) < 1e-3);
  CHECK(probe::peak(l2) < 1e-3);
  CHECK(probe::peak(r2) > 0.02);
  run(0.0f, 0.5f, &lc, &rc);
  CHECK_NEAR(probe::peak(lc), probe::peak(rc), 1e-5);
  // Centre is -3 dB per side (constant power).
  CHECK_NEAR(probe::peak(lc) / probe::peak(l), 0.7071, 0.02);
  std::vector<float> lf, rf;
  run(-1.0f, 1.0f, &lf, &rf);  // level 1 vs 0.5: 4x
  CHECK_NEAR(probe::peak(lf) / probe::peak(l), 4.0, 0.2);
}

TEST(drum_machine_era_flag_quantizes_only_the_tracks_that_have_it) {
  auto distinct = [](bool era) {
    DrumMachine dm;
    dm.setParam(kRoomLevel, 0.0f);
    dm.setParam(kEraBits, drumNorm(kEraBits, 4.0f));
    dm.setParam(trackParam(kTrKick, kTpEra), era ? 1.0f : 0.0f);
    renderDm(dm, 9600);
    dm.trigger(kTrKick, 1.0f);
    std::vector<float> l;
    renderDm(dm, 4800, &l);
    return (int)std::set<float>(l.begin(), l.end()).size();
  };
  const int on = distinct(true), off = distinct(false);
  CHECK(on < 40);
  CHECK(off > 200);
}

TEST(drum_machine_synth_preset_swap_does_not_drop_the_drums) {
  Rig r;
  dset(r, kRoomLevel, 0.0f);
  r.set(kMasterVolume, 0.0f);  // the synth is silent but its voices still sound (so the swap fades them)
  r.play(0.3f);
  r.on(60);
  r.play(0.1f);
  CHECK(postPat(r, onePattern(kTrKick, {0, 4, 8, 12}), false));
  r.e.post({Event::DrumPlay, 1, 0.0f});
  const auto before = r.play(1.0f);
  std::vector<float> patch = defaultPatch();
  patch[kMasterVolume] = 0.0f;
  CHECK(r.e.postPatch(patch.data(), kNumParams));
  const auto during = r.play(1.0f);
  CHECK(probe::rms(before) > 0.01);
  CHECK(probe::rms(during) > 0.8 * probe::rms(before));
}

TEST(drum_machine_read_state_is_coherent) {
  Rig r;
  int32_t s[kStateInts];
  r.e.drumState(s);
  CHECK(s[0] == 0 && s[1] == -1 && s[3] == 1200);
  for (int t = 0; t < kTracks; ++t) CHECK(s[kStSteps + t] == -1);
  CHECK(postPat(r, onePattern(kTrSnare, {2}), false));
  r.e.post({Event::DrumBpm, 0, 120.0f});
  r.e.post({Event::DrumPlay, 1, 0.0f});
  r.play(0.3f);  // 14400 samples = 2.4 steps of 6000
  r.e.drumState(s);
  CHECK(s[0] == 1);
  CHECK(s[1] == 2);
  CHECK(s[2] > 300 && s[2] < 500);
  CHECK(s[3] == 1200);
  CHECK(s[kStSteps + kTrKick] == -1);  // no pattern track on this voice
  CHECK(s[kStSteps + kTrSnare] == 2);
  CHECK(s[kStHits + kTrSnare] == 1);  // step 2 fired once
  r.e.post({Event::DrumBpm, 0, 90.0f});
  r.play(0.01f);
  r.e.drumState(s);
  CHECK(s[3] == 900);
  r.e.post({Event::DrumPlay, 0, 0.0f});
  r.play(0.01f);
  r.e.drumState(s);
  CHECK(s[0] == 0 && s[1] == -1 && s[kStSteps + kTrSnare] == -1);
  for (int t = 0; t < kTracks; ++t) CHECK(s[kStLevels + t] >= 0 && s[kStLevels + t] <= 1000);
}

TEST(drum_machine_arpeggiator_follows_the_drum_bpm_only_while_playing) {
  auto starts = [](bool drumsPlay) {
    Rig r;
    r.set(kArpOn, 1); r.set(kArpBpm, 60); r.set(kArpDivision, 2);  // 1/16: 4 per second at 60 BPM, 8 at 120
    r.set(kArpGate, 0.5f);
    r.set(kAenvAttack, 0.001f); r.set(kAenvRelease, 0.005f); r.set(kAenvSustain, 1.0f);
    r.e.post({Event::DrumBpm, 0, 120.0f});
    if (drumsPlay) r.e.post({Event::DrumPlay, 1, 0.0f});
    r.play(0.01f);
    r.on(60);
    int n = 0, prev = 0;
    std::vector<float> buf(2 * 16);
    for (int b = 0; b < 48000 / 16; ++b) {
      r.e.render(buf.data(), 16);
      const int v = r.e.activeVoices();
      if (v > 0 && prev == 0) ++n;
      prev = v;
    }
    return n;
  };
  CHECK_NEAR(starts(true), 8, 1);
  CHECK_NEAR(starts(false), 4, 1);
}

TEST(drum_machine_scope_returns_the_last_hit_of_the_scope_track) {
  Rig r;
  float out[kScopeSamples];
  r.e.post({Event::DrumScope, kTrSnare, 0.0f});
  r.play(0.05f);
  trig(r, kTrKick);
  r.play(0.6f);
  CHECK(r.e.drumScope(out, kScopeSamples) == kScopeSamples);
  CHECK(probe::peak(std::vector<float>(out, out + kScopeSamples)) == 0.0);  // the kick is not the scope track
  trig(r, kTrSnare);
  r.play(0.6f);
  CHECK(r.e.drumScope(out, kScopeSamples) == kScopeSamples);
  const std::vector<float> first(out, out + kScopeSamples);
  CHECK(probe::peak(first) > 0.05);
  CHECK(probe::finite(first));
  CHECK(r.e.drumScope(out, 100) == 100);
  trig(r, kTrSnare, 0.3f);
  r.play(0.6f);
  r.e.drumScope(out, kScopeSamples);
  CHECK(probe::peak(std::vector<float>(out, out + kScopeSamples)) < probe::peak(first));  // the new, softer hit replaced it
}

TEST(drum_machine_edit_while_a_switch_is_queued_updates_the_queued_pattern) {
  DrumMachine dm;
  Pattern a = onePattern(kTrKick, {0}); a.swing = 50;
  Pattern b = onePattern(kTrKick, {4}); b.swing = 60;
  Pattern b2 = onePattern(kTrKick, {4, 8}); b2.swing = 70;
  CHECK(postPatDm(dm, a, false));
  dm.setBpm(120.0f);
  dm.setPlaying(true);
  renderDm(dm, 160);
  CHECK(dm.sequencer().pattern().swing == 50);
  CHECK(postPatDm(dm, b, true));   // switch at the bar end
  renderDm(dm, 160);
  CHECK(dm.sequencer().pattern().swing == 50);
  CHECK(postPatDm(dm, b2, false));  // an edit of the new pattern while the switch is pending
  renderDm(dm, 160);
  CHECK(dm.sequencer().pattern().swing == 50);  // still the old one until the bar ends
  renderDm(dm, 96000 + 480);         // past the end of the 2 s bar
  CHECK(dm.sequencer().pattern().swing == 70);
  CHECK(dm.sequencer().pattern().tracks[0].steps[8].on == 1);
  // With nothing queued, an edit replaces the pattern now.
  Pattern c = onePattern(kTrKick, {1}); c.swing = 55;
  CHECK(postPatDm(dm, c, false));
  renderDm(dm, 160);
  CHECK(dm.sequencer().pattern().swing == 55);
}

TEST(drum_machine_garbage_patterns_are_rejected_and_playback_goes_on) {
  Rig r;
  dset(r, kRoomLevel, 0.0f);
  CHECK(postPat(r, onePattern(kTrKick, {0, 4, 8, 12}), false));
  r.e.post({Event::DrumPlay, 1, 0.0f});
  int32_t junk[8] = {7, 1, 2, 3, 4, 5, 6, 7};
  CHECK(!r.e.postPattern(junk, 8, false));
  CHECK(!r.e.postPattern(junk, 0, true));
  CHECK(!r.e.postPattern(nullptr, 0, true));
  const auto x = r.play(1.0f);
  CHECK(probe::rms(x) > 0.01);
  CHECK(probe::finite(x));
}

TEST(drum_machine_volume_scales_the_output_and_stays_finite) {
  auto peakAt = [](float v) {
    DrumMachine dm;
    dm.setParam(kRoomLevel, 0.0f);
    dm.setParam(kDrumVolume, drumNorm(kDrumVolume, v));
    renderDm(dm, 9600);
    dm.trigger(kTrKick, 1.0f);
    std::vector<float> l;
    renderDm(dm, 2400, &l);
    return probe::peak(l);
  };
  const double lo = peakAt(0.25f), hi = peakAt(0.5f);  // v*v*2: 0.125 vs 0.5 -> 4x
  CHECK_NEAR(hi / lo, 4.0, 0.2);
  CHECK(peakAt(0.0f) < 1e-6);
}

TEST(drum_machine_engine_peak_measures_the_synth_and_drum_peak_the_drums) {
  Rig r;
  trig(r, kTrKick);
  r.play(0.05f);
  CHECK(r.e.drumPeak() > 0.05f);
  CHECK(r.e.peak() < 1e-6f);  // no synth voice sounds: the drums do not feed the synth's portrait
  r.on(60);
  r.play(0.2f);
  CHECK(r.e.peak() > 0.01f);
}

// ---------------------------------------------------------------------------------------------------------
// DrumMachine::ticks (acomp design 7.5)

namespace {

std::vector<int32_t> tonalStyleInts(int marker, int len = 16) {
  Style s;
  s.barSteps = 16;
  s.serial = 3;
  s.changeMask = 0b0101;
  s.sevenths = true;
  for (int p = 0; p < kParts; ++p) {
    Pattern& pat = s.parts[p];
    pat.length = (uint8_t)len; pat.trackCount = 1; pat.tracks[0].voice = kTrKick; pat.tracks[0].length = (uint8_t)len;
    pat.tracks[0].steps[0].on = 1;
    s.has[p] = true;
    TonalTrack& b = s.tonal[p][kLayerBass];
    b.length = (uint8_t)len;
    b.steps[0].kind = kTonNote;
    b.steps[0].degree = (uint8_t)marker;
  }
  std::vector<int32_t> v(styleInts(s));
  encodeStyle(s, v.data());
  return v;
}

}  // namespace

TEST(drum_ticks_one_per_step_with_offsets_and_a_valid_pointer) {
  DrumMachine dm;
  dm.setSampleRate(48000.0f);
  dm.setBpm(120.0f);
  const std::vector<int32_t> v = tonalStyleInts(4);
  CHECK(dm.postStyle(v.data(), (int)v.size(), false));
  dm.setPlaying(true);
  float l[128], r[128];
  int64_t pos = 0;
  int total = 0;
  bool ok = true;
  for (int i = 0; i < 400; ++i) {  // 400 blocks of 16 = 6400 samples: steps 0 and 1 (6000)
    dm.render(l, r, 16);
    StepTick tk[DrumMachine::kMaxTicks];
    const int c = dm.ticks(tk, DrumMachine::kMaxTicks);
    for (int k = 0; k < c; ++k) {
      if (tk[k].offset < 0 || tk[k].offset >= 16) ok = false;
      const int64_t at = pos + tk[k].offset;
      if (at != 6000LL * total) ok = false;
      if (tk[k].step != total || tk[k].part != kPartA || !tk[k].tonal || tk[k].tonal[kLayerBass].steps[0].degree != 4) ok = false;
      if (tk[k].changeMask != 5 || !tk[k].sevenths || tk[k].barSteps != 16) ok = false;
      ++total;
    }
    pos += 16;
  }
  CHECK(ok);
  CHECK(total == 2);
}

TEST(drum_ticks_belong_to_the_last_render_only) {
  DrumMachine dm;
  dm.setSampleRate(48000.0f);
  dm.setBpm(120.0f);
  const std::vector<int32_t> v = tonalStyleInts(2);
  dm.postStyle(v.data(), (int)v.size(), false);
  dm.setPlaying(true);
  float l[64], r[64];
  StepTick tk[DrumMachine::kMaxTicks];
  CHECK(dm.ticks(tk, 8) == 1 - 1);  // nothing rendered yet
  dm.render(l, r, 16);
  CHECK(dm.ticks(tk, 8) == 1);      // step 0 at offset 0
  CHECK(dm.ticks(tk, 0) == 0);      // max honoured
  CHECK(dm.ticks(tk, 8) == 1);      // reading does not consume
  dm.render(l, r, 16);
  CHECK(dm.ticks(tk, 8) == 0);      // the next render starts a new list
  dm.setPlaying(false);
  dm.render(l, r, 16);
  CHECK(dm.ticks(tk, 8) == 0);
}

TEST(drum_ticks_offsets_add_up_across_the_chunks_of_one_render) {
  DrumMachine dm;
  dm.setSampleRate(48000.0f);
  dm.setBpm(120.0f);
  const std::vector<int32_t> v = tonalStyleInts(1);
  dm.postStyle(v.data(), (int)v.size(), false);
  dm.setPlaying(true);
  std::vector<float> l(256), r(256);
  StepTick tk[DrumMachine::kMaxTicks];
  int64_t pos = 0;
  bool found = false;
  for (int i = 0; i < 80; ++i) {
    dm.render(l.data(), r.data(), 128);  // two chunks of 64 each
    const int c = dm.ticks(tk, 8);
    for (int k = 0; k < c; ++k) {
      CHECK(tk[k].offset >= 0 && tk[k].offset < 128);
      if (pos + tk[k].offset == 6000) { found = true; CHECK(tk[k].offset == 6000 - 5888); }
    }
    pos += 128;
  }
  CHECK(found);
}

TEST(drum_ticks_follow_a_rhythm_switch_at_the_bar_line) {
  DrumMachine dm;
  dm.setSampleRate(48000.0f);
  dm.setBpm(240.0f);  // 3000 samples a step, a bar is 48000
  const std::vector<int32_t> a = tonalStyleInts(1), b = tonalStyleInts(2);
  dm.postStyle(a.data(), (int)a.size(), false);
  dm.setPlaying(true);
  float l[16], r[16];
  StepTick tk[DrumMachine::kMaxTicks];
  int degreeBefore = 0, degreeAfter = 0;
  int64_t pos = 0, firstNew = -1;
  for (int i = 0; i < 6000 && pos < 110000; ++i) {
    if (pos == 20000 || pos == 20000 - 20000 % 16) {
      static bool posted = false;
      if (!posted) { dm.postStyle(b.data(), (int)b.size(), true); posted = true; }
    }
    dm.render(l, r, 16);
    const int c = dm.ticks(tk, 8);
    for (int k = 0; k < c; ++k) {
      const int d = tk[k].tonal[kLayerBass].steps[0].degree;
      if (d == 2 && firstNew < 0) { firstNew = pos + tk[k].offset; CHECK(tk[k].step == 0); }
      if (firstNew < 0) { if (d == 1) ++degreeBefore; } else if (d == 2) ++degreeAfter;
    }
    pos += 16;
  }
  CHECK(firstNew == 48000);
  CHECK(degreeBefore == 16);
  CHECK(degreeAfter >= 16);
}
