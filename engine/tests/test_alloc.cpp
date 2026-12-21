#include "engine.h"
#include "drums/pattern.h"
#include "drums/style.h"
#include "accomp/accomp.h"
#include "test.h"
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <new>
#include <vector>

// Counts every heap allocation in the test binary.
static std::atomic<long> g_allocs{0};
void* operator new(std::size_t n) { ++g_allocs; if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[](std::size_t n) { ++g_allocs; if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

using namespace volt;

TEST(alloc_render_never_touches_the_heap) {
  Engine e;
  e.setSampleRate(48000.0f);
  static float buf[2 * 512];
  Rng rng;
  e.render(buf, 512);  // warm-up
  // Second warm-up with every effect on, so lazy first-block work in the sst effects happens before counting.
  for (int id : {kFxDistOn, kFxPhaserOn, kFxFlangerOn, kFxChorusOn, kFxDelayOn, kFxReverbOn})
    e.post({Event::SetParam, id, 1.0f});
  e.render(buf, 512);
  e.render(buf, 512);
  long before = g_allocs.load();
  for (int round = 0; round < 400; ++round) {
    // post() is a non-audio call but must not allocate either.
    e.post({Event::SetParam, (int)(rng.next() % kNumParams), rng.unipolar()});
    e.post({(rng.next() & 1) ? Event::NoteOn : Event::NoteOff, 30 + (int)(rng.next() % 70), 0.7f});
    if (round % 50 == 0) {
      static float patch[kNumParams];
      for (int i = 0; i < kNumParams; ++i) patch[i] = rng.unipolar();
      e.postPatch(patch, kNumParams);
    }
    if (round % 50 == 25) {
      static const int kOn[] = {kFxDistOn, kFxPhaserOn, kFxFlangerOn, kFxChorusOn, kFxDelayOn, kFxReverbOn, kArpOn};
      e.post({Event::SetParam, kOn[rng.next() % 7], 1.0f});
    }
    e.render(buf, 1 + (int)(rng.next() % 512));
  }
  CHECK(g_allocs.load() == before);
}

TEST(alloc_render_fm_never_touches_the_heap) {
  Engine e;
  e.setSampleRate(48000.0f);
  static float buf[2 * 512];
  e.post({Event::SetParam, kEngineType, 1.0f});
  e.render(buf, 512);  // warm-up
  long before = g_allocs.load();
  for (int n = 0; n < 16; ++n) e.post({Event::NoteOn, 40 + n * 3, 0.8f});
  for (int round = 0; round < 200; ++round) {
    if (round == 20) e.post({Event::ModWheel, 0, 0.8f});
    if (round == 40) e.post({Event::Aftertouch, 0, 0.6f});
    if (round == 60) e.post({Event::Breath, 0, 0.5f});
    if (round % 25 == 10) e.post({Event::SetParam, kFmOp1Level, norm(kFmOp1Level, (float)(20 + round % 70))});
    if (round == 100) for (int n = 0; n < 16; ++n) e.post({Event::NoteOff, 40 + n * 3, 0.0f});
    e.render(buf, 1 + (round * 37) % 512);
  }
  CHECK(g_allocs.load() == before);
}

TEST(alloc_drums_never_touch_the_heap) {
  Engine e;
  e.setSampleRate(48000.0f);
  static float buf[2 * 512];
  Rng rng;
  static int32_t pat[drums::patternInts(drums::kMaxPatternTracks)];
  static float kit[drums::kNumDrumParams];
  // Warm-up: every model once, the bus with room, gate and compressor on, a playing pattern.
  e.post({Event::DrumParam, drums::kCompOn, 1.0f});
  e.post({Event::DrumParam, drums::kRoomGate, 1.0f});
  e.post({Event::DrumPlay, 1, 0.0f});
  for (int t = 0; t < drums::kTracks; ++t) e.post({Event::DrumTrigger, t, 0.9f});
  e.render(buf, 512);
  e.render(buf, 512);
  long before = g_allocs.load();
  for (int round = 0; round < 600; ++round) {
    for (int k = 0; k < 4; ++k) {
      const int id = (int)(rng.next() % drums::kNumDrumParams);
      e.post({Event::DrumParam, id, rng.unipolar()});  // model switches included
    }
    if (rng.next() % 3 == 0) e.post({Event::DrumTrigger, (int)(rng.next() % drums::kTracks) | (int)((rng.next() % 4) << 8), rng.unipolar()});  // any artic
    if (round % 40 == 0) {
      for (int i = 0; i < drums::kNumDrumParams; ++i) kit[i] = rng.unipolar();
      e.postKit(kit, drums::kNumDrumParams);
    }
    if (round % 30 == 5) {
      // A random pattern (all 12 tracks), at the bar end or now.
      drums::Pattern p;
      p.length = (uint8_t)(1 + rng.next() % 64);
      p.stepsPerBeat = (rng.next() & 1) ? 3 : 4;
      p.swing = (uint8_t)(50 + rng.next() % 26);
      p.trackCount = 12;
      for (int t = 0; t < 12; ++t) {
        p.tracks[t].voice = (uint8_t)t;
        p.tracks[t].length = (uint8_t)(1 + rng.next() % 64);
        p.tracks[t].mute = (rng.next() % 9) == 0;
        p.tracks[t].solo = (rng.next() % 12) == 0;
        for (int s = 0; s < drums::kMaxSteps; ++s) {
          drums::Step& st = p.tracks[t].steps[s];
          st.on = (rng.next() % 3) == 0;
          st.velocity = (uint8_t)(1 + rng.next() % 127);
          st.accent = (rng.next() % 4) == 0;
          st.ratchet = (uint8_t)(1 + rng.next() % 4);
          st.flam = (rng.next() % 4) == 0;
          st.probability = (uint8_t)(rng.next() % 101);
          st.micro = (int8_t)((int)(rng.next() % 101) - 50);
        }
      }
      const int n = drums::encodePattern(p, pat);
      e.postPattern(pat, n, (rng.next() & 1) != 0);
    }
    if (round % 30 == 20) {
      // Garbage: must be rejected without allocating or disturbing playback.
      for (int i = 0; i < 64; ++i) pat[i] = (int32_t)rng.next();
      e.postPattern(pat, 64, false);
      pat[0] = 1; pat[4] = 16;
      e.postPattern(pat, 100, true);
    }
    if (round % 70 == 0) e.post({Event::DrumPlay, (int32_t)(rng.next() & 1), 0.0f});
    if (round % 25 == 0) e.post({Event::DrumBpm, 0, 20.0f + (float)(rng.next() % 260)});
    if (round % 50 == 3) e.post({Event::DrumScope, (int)(rng.next() % drums::kTracks), 0.0f});
    if (round % 15 == 0) e.post({Event::NoteOn, 40 + (int)(rng.next() % 40), 0.8f});
    e.render(buf, 1 + (int)(rng.next() % 512));
    int32_t st[drums::kStateInts];
    e.drumState(st);
    float sc[drums::kScopeSamples];
    e.drumScope(sc, drums::kScopeSamples);
  }
  CHECK(g_allocs.load() == before);
  e.render(buf, 512);
  bool finite = true;
  for (int i = 0; i < 1024; ++i) if (!std::isfinite(buf[i])) finite = false;
  CHECK(finite);
}

TEST(alloc_arranger_styles_and_commands_never_touch_the_heap) {
  Engine e;
  e.setSampleRate(48000.0f);
  static float buf[2 * 512];
  Rng rng;
  // Three full rhythms (16 tracks, 8 parts), encoded before counting.
  std::vector<std::vector<int32_t>> styles;
  for (int k = 0; k < 3; ++k) {
    auto s = std::make_unique<drums::Style>();
    s->barSteps = k == 1 ? 12 : 16;
    s->serial = 10 + k;
    for (int p = 0; p < drums::kParts; ++p) {
      drums::Pattern& pat = s->parts[p];
      pat.length = (uint8_t)(p == drums::kPartIntro || p == drums::kPartFinal ? 2 * s->barSteps : (p >= drums::kPartFillAA ? s->barSteps : (k == 2 ? s->barSteps * 2 : s->barSteps)));
      pat.stepsPerBeat = (uint8_t)(k == 1 ? 3 : 4);
      pat.swing = (uint8_t)(50 + rng.next() % 26);
      pat.trackCount = drums::kMaxPatternTracks;
      for (int t = 0; t < drums::kMaxPatternTracks; ++t) {
        pat.tracks[t].voice = (uint8_t)t;
        pat.tracks[t].length = (uint8_t)(1 + rng.next() % pat.length);
        for (int i = 0; i < drums::kMaxSteps; ++i) {
          drums::Step& st = pat.tracks[t].steps[i];
          st.on = (rng.next() % 3) == 0;
          st.velocity = (uint8_t)(1 + rng.next() % 127);
          st.ratchet = (uint8_t)(1 + rng.next() % 4);
          st.flam = (rng.next() % 5) == 0;
          st.artic = (uint8_t)(rng.next() % 4);
        }
      }
      s->has[p] = drums::patternHasSteps(pat);
    }
    styles.emplace_back(drums::styleInts(*s));
    drums::encodeStyle(*s, styles.back().data());
  }
  e.post({Event::DrumPlay, 1, 0.0f});
  for (auto& v : styles) e.postStyle(v.data(), (int)v.size(), false);
  e.post({Event::DrumBpm, 0, 200.0f});
  e.render(buf, 512);
  e.render(buf, 512);
  long before = g_allocs.load();
  for (int round = 0; round < 800; ++round) {
    if (round % 11 == 0) {
      auto& v = styles[rng.next() % styles.size()];
      e.postStyle(v.data(), (int)v.size(), (rng.next() & 1) != 0);
    }
    if (round % 7 == 3) e.post({Event::DrumArr, (int)(rng.next() % drums::kArrCommands), 0.0f});
    if (round % 97 == 0) e.post({Event::DrumPlay, (int32_t)(rng.next() & 1), 0.0f});
    if (round % 13 == 0) e.post({Event::NoteOn, 40 + (int)(rng.next() % 40), 0.8f});
    if (round % 13 == 6) e.post({Event::NoteOff, 40 + (int)(rng.next() % 40), 0.0f});
    if (round % 40 == 5) {  // garbage is rejected without allocating
      static int32_t junk[64];
      for (int i = 0; i < 64; ++i) junk[i] = (int32_t)rng.next();
      e.postStyle(junk, 64, false);
    }
    e.render(buf, 1 + (int)(rng.next() % 512));
    int32_t st[drums::kStateInts];
    e.drumState(st);
  }
  CHECK(g_allocs.load() == before);
  e.render(buf, 512);
  bool finite = true;
  for (int i = 0; i < 1024; ++i) if (!std::isfinite(buf[i])) finite = false;
  CHECK(finite);
}

TEST(alloc_layers_styles_with_tonal_tracks_and_accomp_commands_never_touch_the_heap) {
  Engine e;
  e.setSampleRate(48000.0f);
  static float buf[2 * 512];
  Rng rng;
  // A rhythm whose three tonal tracks play in every part, encoded before counting.
  auto s = std::make_unique<drums::Style>();
  s->barSteps = 16;
  s->serial = 5;
  s->sevenths = true;
  for (int p = 0; p < drums::kParts; ++p) {
    drums::Pattern& pat = s->parts[p];
    pat.length = 16; pat.stepsPerBeat = 4; pat.swing = 54; pat.trackCount = 4;
    for (int t = 0; t < 4; ++t) {
      pat.tracks[t].voice = (uint8_t)t; pat.tracks[t].length = 16;
      for (int i = 0; i < 16; i += 2 + t) { pat.tracks[t].steps[i].on = 1; pat.tracks[t].steps[i].velocity = 100; }
    }
    s->has[p] = true;
    for (int l = 0; l < drums::kLayers; ++l) {
      drums::TonalTrack& tt = s->tonal[p][l];
      tt.length = 16;
      for (int i = 0; i < 16; ++i) {
        drums::TonalStep& st = tt.steps[i];
        st.kind = (uint8_t)(i % 4 == 0 ? drums::kTonNote : (i % 8 == 6 ? drums::kTonTie : drums::kTonRest));
        st.velocity = 100;
        st.degree = (uint8_t)(l == drums::kLayerBass ? 1 + (i / 4) : 0);
      }
    }
  }
  std::vector<int32_t> style(drums::styleInts(*s));
  drums::encodeStyle(*s, style.data());
  static float patch[kNumParams];
  for (int i = 0; i < kNumParams; ++i) patch[i] = norm(i, kParams[i].def);
  patch[kFxChorusOn] = patch[kFxDistOn] = patch[kFxReverbOn] = 1.0f;
  for (int l = 0; l < drums::kLayers; ++l) e.postLayerPatch(l, patch, kNumParams);
  e.postStyle(style.data(), (int)style.size(), false);
  e.post({Event::AccompCmd, accomp::kAccMode, (float)accomp::kAuto});
  e.post({Event::DrumPlay, 1, 0.0f});
  e.post({Event::DrumBpm, 0, 200.0f});
  for (int l = 0; l < drums::kLayers; ++l)
    for (int n = 0; n < 8; ++n) { accomp::LayerNote ln; ln.layer = (uint8_t)l; ln.note = (uint8_t)(40 + 3 * n); e.applyLayerNote(ln); }
  e.render(buf, 512); e.render(buf, 512); e.render(buf, 512);  // warm-up
  long before = g_allocs.load();
  for (int round = 0; round < 800; ++round) {
    if (round % 9 == 0) {
      const int cmd = (int)(rng.next() % accomp::kAccCommands), layer = (int)(rng.next() % drums::kLayers);
      float value = rng.unipolar();
      if (cmd == accomp::kAccMode) value = (float)(rng.next() % 3);
      if (cmd == accomp::kAccSplit) value = (float)(30 + rng.next() % 50);
      if (cmd == accomp::kAccKey) value = (float)((int)(rng.next() % 25) - 1);
      if (cmd == accomp::kAccLayerOctave) value = (float)((int)(rng.next() % 3) - 1);
      e.post({Event::AccompCmd, cmd | (layer << 8), value});
    }
    if (round % 40 == 3) {
      for (int i = 0; i < kNumParams; ++i) patch[i] = rng.unipolar();
      e.postLayerPatch((int)(rng.next() % drums::kLayers), patch, kNumParams);
    }
    if (round % 17 == 0) e.setLayerVoiceCap((int)(rng.next() % drums::kLayers), 1 + (int)(rng.next() % 6));
    if (round % 11 == 0) {
      accomp::LayerNote ln;
      ln.kind = (uint8_t)(rng.next() % 4); ln.layer = (uint8_t)(rng.next() % drums::kLayers);
      ln.note = (uint8_t)(30 + rng.next() % 60); ln.from = (uint8_t)(30 + rng.next() % 60);
      e.applyLayerNote(ln);
    }
    if (round % 13 == 0) e.post({Event::NoteOn, 30 + (int)(rng.next() % 50), 0.8f});
    if (round % 13 == 6) e.post({Event::NoteOff, 30 + (int)(rng.next() % 50), 0.0f});
    if (round % 120 == 100) e.post({Event::AllNotesOff, 0, 0.0f});
    if (round % 7 == 2) e.postMix((int)(rng.next() % 4), rng.unipolar() * 4.0f);
    if (round % 19 == 0) e.postStyle(style.data(), (int)style.size(), (rng.next() & 1) != 0);
    e.render(buf, 1 + (int)(rng.next() % 512));
    int32_t st[accomp::kAccStateInts];
    e.accompState(st);
    int32_t ms[kMixStateInts];
    e.mixState(ms);
  }
  CHECK(g_allocs.load() == before);
  e.render(buf, 512);
  bool finite = true;
  for (int i = 0; i < 1024; ++i) if (!std::isfinite(buf[i])) finite = false;
  CHECK(finite);
}
