// The accompaniment layers in the engine (plan 9, front E-CORE): patches, notes, limits, mix, routing.
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>
#include "dsp_probe.h"
#include "drums/style.h"
#include "engine.h"
#include "rig.h"
#include "test.h"

using namespace volt;

namespace {
constexpr int kBass = drums::kLayerBass, kChord = drums::kLayerChord, kPad = drums::kLayerPad;

accomp::LayerNote on(int layer, int note, float vel = 0.8f) {
  accomp::LayerNote n; n.kind = accomp::LayerNote::kOn; n.layer = (uint8_t)layer; n.note = (uint8_t)note; n.velocity = vel; return n;
}
accomp::LayerNote off(int layer, int note) {
  accomp::LayerNote n; n.kind = accomp::LayerNote::kOff; n.layer = (uint8_t)layer; n.note = (uint8_t)note; return n;
}
accomp::LayerNote glide(int layer, int from, int to) {
  accomp::LayerNote n; n.kind = accomp::LayerNote::kGlide; n.layer = (uint8_t)layer; n.from = (uint8_t)from; n.note = (uint8_t)to; return n;
}
accomp::LayerNote allOff(int layer) {
  accomp::LayerNote n; n.kind = accomp::LayerNote::kAllOff; n.layer = (uint8_t)layer; return n;
}

// A plain sine patch: one oscillator, no drift, a long sustain, effects off.
std::vector<float> sinePatch() {
  std::vector<float> v = defaultPatch();
  v[kOsc1Wave] = norm(kOsc1Wave, 3.0f);
  v[kVoiceDrift] = 0.0f;
  v[kAenvSustain] = 1.0f;
  return v;
}

std::vector<float> render(Engine& e, double seconds, std::vector<float>* right = nullptr) {
  std::vector<float> left, buf(2 * 96);
  int frames = (int)(seconds * 48000.0);
  while (frames > 0) {
    const int n = frames < 96 ? frames : 96;
    e.render(buf.data(), n);
    for (int i = 0; i < n; ++i) { left.push_back(buf[2 * i]); if (right) right->push_back(buf[2 * i + 1]); }
    frames -= n;
  }
  return left;
}

void accCmd(Engine& e, int cmd, int layer, float value) { e.post({Event::AccompCmd, cmd | (layer << 8), value}); }
}  // namespace

TEST(layers_a_patch_loads_into_its_layer_only) {
  Engine e;
  e.setSampleRate(48000.0f);
  std::vector<float> p = defaultPatch();
  p[kFilterCutoff] = norm(kFilterCutoff, 800.0f);
  CHECK(e.postLayerPatch(kChord, p.data(), kNumParams));
  render(e, 0.05);
  CHECK_NEAR(e.layerValue(kChord, kFilterCutoff), 800.0, 1.0);
  CHECK_NEAR(e.layerValue(kBass, kFilterCutoff), kParams[kFilterCutoff].def, 1.0);
  CHECK_NEAR(e.layerValue(kPad, kFilterCutoff), kParams[kFilterCutoff].def, 1.0);
  CHECK_NEAR(e.value(kFilterCutoff), kParams[kFilterCutoff].def, 1.0);  // the main synth is untouched
}

TEST(layers_a_patch_is_all_or_nothing) {
  Engine e;
  e.setSampleRate(48000.0f);
  std::vector<float> p = defaultPatch();
  p[kFilterCutoff] = norm(kFilterCutoff, 800.0f);
  CHECK(!e.postLayerPatch(-1, p.data(), kNumParams));
  CHECK(!e.postLayerPatch(drums::kLayers, p.data(), kNumParams));
  CHECK(!e.postLayerPatch(kBass, nullptr, kNumParams));
  // Fill the queue until fewer than a patch of events fit: the patch is refused whole.
  int posted = 0;
  while (e.post({Event::SetParam, kMasterVolume, 0.7f})) ++posted;
  CHECK(posted > 0);
  CHECK(!e.postLayerPatch(kBass, p.data(), kNumParams));
  render(e, 0.05);  // drains the queue
  CHECK_NEAR(e.layerValue(kBass, kFilterCutoff), kParams[kFilterCutoff].def, 1.0);  // not even a part of it applied
  CHECK(e.postLayerPatch(kBass, p.data(), kNumParams));  // room again
  render(e, 0.05);
  CHECK_NEAR(e.layerValue(kBass, kFilterCutoff), 800.0, 1.0);
}

TEST(layers_three_layer_patches_and_a_main_patch_fit_the_queue_together) {
  Engine e;
  e.setSampleRate(48000.0f);
  const std::vector<float> p = defaultPatch();
  CHECK(e.postPatch(p.data(), kNumParams));
  CHECK(e.postLayerPatch(kBass, p.data(), kNumParams));
  CHECK(e.postLayerPatch(kChord, p.data(), kNumParams));
  CHECK(e.postLayerPatch(kPad, p.data(), kNumParams));
}

TEST(layers_a_patch_with_sounding_voices_fades_then_applies) {
  Engine e;
  e.setSampleRate(48000.0f);
  e.postLayerPatch(kChord, sinePatch().data(), kNumParams);
  e.applyLayerNote(on(kChord, 60));
  render(e, 0.2);
  CHECK(e.layerActiveVoices(kChord) == 1);
  std::vector<float> q = sinePatch();
  q[kFilterCutoff] = norm(kFilterCutoff, 500.0f);
  e.postLayerPatch(kChord, q.data(), kNumParams);
  auto x = render(e, 0.2);
  CHECK(probe::finite(x));
  CHECK_NEAR(e.layerValue(kChord, kFilterCutoff), 500.0, 1.0);
}

TEST(layers_note_on_and_off_play_and_release_a_voice) {
  Engine e;
  e.setSampleRate(48000.0f);
  e.postLayerPatch(kBass, sinePatch().data(), kNumParams);
  render(e, 0.05);
  CHECK(probe::peak(render(e, 0.1)) == 0.0);
  e.applyLayerNote(on(kBass, 45));
  auto x = render(e, 0.3);
  CHECK(probe::rms(x) > 0.02);
  CHECK(e.layerActiveVoices(kBass) == 1);
  e.applyLayerNote(off(kBass, 45));
  render(e, 2.0);
  CHECK(e.layerActiveVoices(kBass) == 0);
  CHECK(probe::peak(render(e, 0.2)) < 1e-4);
}

TEST(layers_the_main_synth_does_not_play_layer_notes) {
  Engine e;
  e.setSampleRate(48000.0f);
  e.applyLayerNote(on(kChord, 60));
  render(e, 0.2);
  CHECK(e.activeVoices() == 0);
  CHECK(e.layerActiveVoices(kChord) == 1);
}

TEST(layers_glide_moves_the_voice_without_a_new_attack) {
  Engine e;
  e.setSampleRate(48000.0f);
  std::vector<float> p = sinePatch();
  p[kFxReverbOn] = 0.0f;
  e.postLayerPatch(kPad, p.data(), kNumParams);
  accCmd(e, accomp::kAccLayerLevel, kPad, 1.0f);
  render(e, 0.05);
  e.applyLayerNote(on(kPad, 48));
  render(e, 0.3);
  const double f1 = probe::zeroCrossHz(render(e, 0.5), 48000.0);
  CHECK_NEAR(f1, noteToHz(48.0f), 2.0);
  e.applyLayerNote(glide(kPad, 48, 55));
  CHECK(e.layerActiveVoices(kPad) == 1);
  render(e, 0.3);
  const double f2 = probe::zeroCrossHz(render(e, 0.5), 48000.0);
  CHECK_NEAR(f2, noteToHz(55.0f), 2.5);
  CHECK(e.layerActiveVoices(kPad) == 1);  // still one voice: nothing was retriggered into a second one
  // The released note is the new one.
  e.applyLayerNote(off(kPad, 55));
  render(e, 2.0);
  CHECK(e.layerActiveVoices(kPad) == 0);
}

TEST(layers_glide_with_no_voice_plays_the_new_note) {
  Engine e;
  e.setSampleRate(48000.0f);
  e.applyLayerNote(glide(kPad, 48, 55));
  render(e, 0.1);
  CHECK(e.layerActiveVoices(kPad) == 1);
}

TEST(layers_all_off_releases_every_voice_of_that_layer_only) {
  Engine e;
  e.setSampleRate(48000.0f);
  for (int n = 0; n < 4; ++n) e.applyLayerNote(on(kChord, 60 + 3 * n));
  e.applyLayerNote(on(kPad, 60));
  render(e, 0.2);
  CHECK(e.layerActiveVoices(kChord) == 4);
  e.applyLayerNote(allOff(kChord));
  render(e, 3.0);
  CHECK(e.layerActiveVoices(kChord) == 0);
  CHECK(e.layerActiveVoices(kPad) == 1);
}

TEST(layers_voice_limits_are_two_six_and_six) {
  Engine e;
  e.setSampleRate(48000.0f);
  const int limits[3] = {2, 6, 6};
  for (int l = 0; l < 3; ++l) {
    for (int n = 0; n < 10; ++n) e.applyLayerNote(on(l, 40 + 3 * n));
    render(e, 0.2);
    CHECK(e.layerActiveVoices(l) == limits[l]);
  }
}

TEST(layers_the_voice_cap_lowers_the_limit) {
  Engine e;
  e.setSampleRate(48000.0f);
  CHECK(e.layerVoiceCap(kPad) == 6);
  e.setLayerVoiceCap(kPad, 3);
  e.setLayerVoiceCap(kChord, 4);
  e.setLayerVoiceCap(kBass, 99);  // clamped to the layer's own 2
  CHECK(e.layerVoiceCap(kBass) == 2);
  for (int n = 0; n < 8; ++n) { e.applyLayerNote(on(kPad, 50 + 2 * n)); e.applyLayerNote(on(kChord, 50 + 2 * n)); }
  render(e, 0.3);
  CHECK(e.layerActiveVoices(kPad) == 3);
  CHECK(e.layerActiveVoices(kChord) == 4);
  e.setLayerVoiceCap(kPad, 6);
  render(e, 0.05);  // the audio thread picks the cap up at the next block
  for (int n = 0; n < 8; ++n) e.applyLayerNote(on(kPad, 70 + 2 * n));
  render(e, 0.2);
  CHECK(e.layerActiveVoices(kPad) == 6);
}

TEST(layers_level_and_mute_set_the_layer_gain) {
  auto level = [](float lvl, bool mute) {
    Engine e;
    e.setSampleRate(48000.0f);
    std::vector<float> p = sinePatch();
    p[kFxReverbOn] = 0.0f;
    e.postLayerPatch(kChord, p.data(), kNumParams);
    accCmd(e, accomp::kAccLayerLevel, kChord, lvl);
    if (mute) accCmd(e, accomp::kAccLayerMute, kChord, 1.0f);
    render(e, 0.05);
    e.applyLayerNote(on(kChord, 60));
    render(e, 0.3);
    return probe::rms(render(e, 0.5));
  };
  const double full = level(0.8f, false), half = level(0.4f, false), zero = level(0.0f, false), muted = level(0.8f, true);
  CHECK(full > 0.02);
  CHECK_NEAR(half / full, 0.5, 0.06);
  CHECK(zero < 1e-4);
  CHECK(muted < 1e-4);
}

TEST(layers_unmuting_brings_the_layer_back) {
  Engine e;
  e.setSampleRate(48000.0f);
  accCmd(e, accomp::kAccLayerMute, kBass, 1.0f);
  render(e, 0.05);
  accCmd(e, accomp::kAccLayerMute, kBass, 0.0f);
  render(e, 0.05);
  e.applyLayerNote(on(kBass, 40));
  CHECK(probe::rms(render(e, 0.4)) > 0.01);
}

TEST(layers_ignore_the_sustain_pedal_bend_and_wheel) {
  Engine e;
  e.setSampleRate(48000.0f);
  std::vector<float> p = sinePatch();
  p[kFxReverbOn] = 0.0f;
  e.postLayerPatch(kChord, p.data(), kNumParams);
  accCmd(e, accomp::kAccLayerLevel, kChord, 1.0f);
  e.post({Event::Sustain, 0, 1.0f});
  e.post({Event::PitchBend, 0, 1.0f});
  e.post({Event::ModWheel, 0, 1.0f});
  render(e, 0.05);
  e.applyLayerNote(on(kChord, 69));
  render(e, 0.3);
  CHECK_NEAR(probe::zeroCrossHz(render(e, 0.5), 48000.0), 440.0, 2.0);  // not bent
  e.applyLayerNote(off(kChord, 69));
  render(e, 2.0);
  CHECK(e.layerActiveVoices(kChord) == 0);  // the pedal did not hold it
}

TEST(layers_all_notes_off_silences_the_layers) {
  Engine e;
  e.setSampleRate(48000.0f);
  for (int l = 0; l < 3; ++l) e.applyLayerNote(on(l, 48 + l));
  e.post({Event::NoteOn, 72, 0.8f});
  render(e, 0.3);
  e.post({Event::AllNotesOff, 0, 0.0f});
  render(e, 3.0);
  for (int l = 0; l < 3; ++l) CHECK(e.layerActiveVoices(l) == 0);
  CHECK(e.activeVoices() == 0);
  CHECK(probe::peak(render(e, 0.2)) < 1e-4);
}

TEST(layers_a_layer_with_fm_patch_plays_and_glides) {
  Engine e;
  e.setSampleRate(48000.0f);
  std::vector<float> p = defaultPatch();
  p[kEngineType] = 1.0f;
  p[kFmAlgorithm] = norm(kFmAlgorithm, 32.0f);
  for (int id : {kFmOp1Level, kFmOp2Level, kFmOp3Level, kFmOp4Level, kFmOp5Level, kFmOp6Level}) p[id] = norm(id, 99.0f);
  CHECK(e.postLayerPatch(kChord, p.data(), kNumParams));
  render(e, 0.05);
  e.applyLayerNote(on(kChord, 60));
  e.applyLayerNote(on(kChord, 64));
  auto x = render(e, 0.3);
  CHECK(probe::rms(x) > 0.005);
  CHECK(e.layerActiveVoices(kChord) == 2);
  e.applyLayerNote(glide(kChord, 60, 62));
  auto y = render(e, 0.3);
  CHECK(probe::finite(y));
  CHECK(e.layerActiveVoices(kChord) == 2);
}

TEST(layers_a_patch_with_mono_mode_still_plays_chords) {
  Engine e;
  e.setSampleRate(48000.0f);
  std::vector<float> p = defaultPatch();
  p[kVoiceMode] = norm(kVoiceMode, 1.0f);  // mono
  e.postLayerPatch(kChord, p.data(), kNumParams);
  render(e, 0.05);
  for (int n = 0; n < 3; ++n) e.applyLayerNote(on(kChord, 60 + 4 * n));
  render(e, 0.2);
  CHECK(e.layerActiveVoices(kChord) == 3);
}

TEST(layers_effects_follow_the_layers_own_patch) {
  auto rmsOf = [](bool dist) {
    Engine e;
    e.setSampleRate(48000.0f);
    std::vector<float> p = defaultPatch();
    p[kFxReverbOn] = 0.0f;
    if (dist) { p[kFxDistOn] = 1.0f; p[kFxDistDrive] = 1.0f; p[kFxDistMix] = 1.0f; }
    e.postLayerPatch(kBass, p.data(), kNumParams);
    render(e, 0.05);
    e.applyLayerNote(on(kBass, 40));
    render(e, 0.2);
    return render(e, 0.5);
  };
  auto a = rmsOf(false), b = rmsOf(true);
  CHECK(probe::finite(a) && probe::finite(b));
  double diff = 0.0;
  for (size_t i = 0; i < a.size(); ++i) diff += std::fabs(a[i] - b[i]);
  CHECK(diff > 1.0);  // the distortion changed the signal
  // And a distorted bass does not distort the main synth.
  Engine e;
  e.setSampleRate(48000.0f);
  std::vector<float> p = defaultPatch();
  p[kFxDistOn] = 1.0f; p[kFxDistDrive] = 1.0f;
  e.postLayerPatch(kBass, p.data(), kNumParams);
  render(e, 0.05);
  CHECK(e.value(kFxDistOn) < 0.5f);
}

TEST(layers_the_state_reports_the_layer_levels_and_the_mode) {
  Engine e;
  e.setSampleRate(48000.0f);
  accCmd(e, accomp::kAccMode, 0, (float)accomp::kAuto);
  render(e, 0.05);
  int32_t st[accomp::kAccStateInts];
  e.accompState(st);
  CHECK(st[accomp::kAsMode] == accomp::kAuto);
  CHECK(st[accomp::kAsLevels + kPad] == 0);
  e.applyLayerNote(on(kPad, 60));
  render(e, 0.3);
  e.accompState(st);
  CHECK(st[accomp::kAsLevels + kPad] > 0);
  CHECK(st[accomp::kAsLevels + kPad] <= 1000);
  CHECK(st[accomp::kAsLevels + kBass] == 0);
}

TEST(layers_the_main_synth_peak_ignores_the_layers) {
  Engine e;
  e.setSampleRate(48000.0f);
  e.applyLayerNote(on(kChord, 60));
  render(e, 0.4);
  CHECK(e.peak() == 0.0f);
}

TEST(layers_manual_mode_routes_every_note_to_the_synth) {
  Engine e;
  e.setSampleRate(48000.0f);
  accCmd(e, accomp::kAccMode, 0, (float)accomp::kManual);
  e.post({Event::NoteOn, 40, 0.8f});
  e.post({Event::NoteOn, 80, 0.8f});
  render(e, 0.2);
  CHECK(e.activeVoices() == 2);
}

TEST(layers_a_note_consumed_by_the_accompaniment_does_not_sound_on_the_synth) {
  Engine e;
  e.setSampleRate(48000.0f);
  accCmd(e, accomp::kAccMode, 0, (float)accomp::kSplit);
  accCmd(e, accomp::kAccSplit, 0, 54.0f);
  render(e, 0.05);
  // While Accompaniment is the spine stub it consumes nothing: skip until the recognizer lands.
  if (!e.accomp().noteOn(40, 0.8f)) { std::printf("    (skipped: accomp::Accompaniment is still a stub)\n"); return; }
  e.accomp().noteOff(40);
  e.post({Event::NoteOn, 40, 0.8f});   // left hand: below the split
  render(e, 0.2);
  CHECK(e.activeVoices() == 0);
  e.post({Event::NoteOn, 72, 0.8f});   // right hand
  render(e, 0.2);
  CHECK(e.activeVoices() == 1);
  e.post({Event::NoteOff, 40, 0.0f});  // a consumed key's release does not reach the synth either
  e.post({Event::NoteOff, 72, 0.0f});
  render(e, 2.0);
  CHECK(e.activeVoices() == 0);
}

namespace {
// A one-bar style with a kick on every beat, so the sequencer has something to play.
std::vector<int32_t> kickStyle() {
  auto s = std::make_unique<drums::Style>();
  s->barSteps = 16;
  s->serial = 1;
  for (int p = 0; p < drums::kParts; ++p) {
    drums::Pattern& pat = s->parts[p];
    pat.length = 16; pat.stepsPerBeat = 4; pat.swing = 50; pat.trackCount = 1;
    pat.tracks[0].voice = 0; pat.tracks[0].length = 16;
    for (int i = 0; i < 16; i += 4) { pat.tracks[0].steps[i].on = 1; pat.tracks[0].steps[i].velocity = 110; }
    s->has[p] = true;
  }
  std::vector<int32_t> v(drums::styleInts(*s));
  drums::encodeStyle(*s, v.data());
  return v;
}
int32_t drumPlaying(Engine& e) { int32_t st[drums::kStateInts]; e.drumState(st); return st[0]; }
}  // namespace

TEST(layers_a_synth_note_starts_the_armed_drums_except_in_split) {
  for (int mode : {accomp::kManual, accomp::kAuto, accomp::kSplit}) {
    Engine e;
    e.setSampleRate(48000.0f);
    const auto v = kickStyle();
    e.postStyle(v.data(), (int)v.size(), false);
    accCmd(e, accomp::kAccMode, 0, (float)mode);
    e.post({Event::DrumArr, drums::kCmdSync, 0.0f});
    render(e, 0.05);
    CHECK(drumPlaying(e) == 0);
    e.post({Event::NoteOn, 80, 0.8f});  // above any split: a right-hand note
    render(e, 0.1);
    // Manual and auto: the synth note starts the drums. Split: only a chord does.
    CHECK(drumPlaying(e) == (mode == accomp::kSplit ? 0 : 1));
  }
}

TEST(layers_the_accompaniment_takes_part_in_a_full_block_without_a_style) {
  // process() is called every block even with the drums stopped; nothing may go wrong.
  Engine e;
  e.setSampleRate(48000.0f);
  accCmd(e, accomp::kAccMode, 0, (float)accomp::kAuto);
  e.post({Event::NoteOn, 60, 0.8f});
  auto x = render(e, 0.5);
  CHECK(probe::finite(x));
  CHECK(e.layerActiveVoices(kBass) == 0);
}
