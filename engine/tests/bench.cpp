// Renders 16 held voices for 10 seconds of audio and prints how much faster than real time it ran.
#include <chrono>
#include <memory>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "drums/drum_params.h"
#include "drums/pattern.h"
#include "drums/style.h"
#include "engine.h"
#include "preset_file.h"

using namespace volt;

int main(int argc, char** argv) {
  // Optional argument: a hex mask of the drum tracks the arranger case plays (default ffff), to find a heavy voice.
  const unsigned drumMask = argc > 1 ? (unsigned)std::strtoul(argv[1], nullptr, 16) : 0xffffu;
  for (int model = 0; model < 4; ++model) {
    Engine e;
    e.setSampleRate(48000.0f);
    e.post({Event::SetParam, kFilterModel, norm(kFilterModel, (float)model)});
    e.post({Event::SetParam, kOsc2Level, 1.0f});
    e.post({Event::SetParam, kOsc3Level, 1.0f});
    e.post({Event::SetParam, kFilterCutoff, norm(kFilterCutoff, 2000.0f)});
    for (int n = 0; n < 16; ++n) e.post({Event::NoteOn, 36 + 3 * n, 0.8f});
    static float buf[2 * 96];
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 5000; ++i) e.render(buf, 96);  // 10 s
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("model %d: %d voices, %.1fx real time, %.1f %% of one core\n", model, e.activeVoices(), 10.0 / sec, 100.0 * sec / 10.0);
  }
  {
    Engine e;
    e.setSampleRate(48000.0f);
    e.post({Event::SetParam, kFilterModel, norm(kFilterModel, 0.0f)});
    e.post({Event::SetParam, kOsc2Level, 1.0f});
    e.post({Event::SetParam, kOsc3Level, 1.0f});
    e.post({Event::SetParam, kFilterCutoff, norm(kFilterCutoff, 2000.0f)});
    const int on[] = {kFxDistOn, kFxPhaserOn, kFxFlangerOn, kFxChorusOn, kFxDelayOn, kFxReverbOn};
    const int mix[] = {kFxDistMix, kFxPhaserMix, kFxFlangerMix, kFxChorusMix, kFxDelayMix, kFxReverbMix};
    for (int k = 0; k < 6; ++k) {
      e.post({Event::SetParam, on[k], 1.0f});
      e.post({Event::SetParam, mix[k], norm(mix[k], 0.5f)});
    }
    for (int n = 0; n < 16; ++n) e.post({Event::NoteOn, 36 + 3 * n, 0.8f});
    static float buf[2 * 96];
    e.render(buf, 96);
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 5000; ++i) e.render(buf, 96);  // 10 s
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("model 0 + all effects: %d voices, %.1fx real time, %.1f %% of one core\n", e.activeVoices(), 10.0 / sec, 100.0 * sec / 10.0);
  }
  {
    // FM: INIT VOICE defaults, every operator at level 99, algorithm 32, feedback 7.
    Engine e;
    e.setSampleRate(48000.0f);
    e.post({Event::SetParam, kEngineType, 1.0f});
    e.post({Event::SetParam, kFmAlgorithm, norm(kFmAlgorithm, 32.0f)});
    e.post({Event::SetParam, kFmFeedback, norm(kFmFeedback, 7.0f)});
    const int level[] = {kFmOp1Level, kFmOp2Level, kFmOp3Level, kFmOp4Level, kFmOp5Level, kFmOp6Level};
    for (int id : level) e.post({Event::SetParam, id, norm(id, 99.0f)});
    for (int n = 0; n < 16; ++n) e.post({Event::NoteOn, 36 + 3 * n, 0.8f});
    static float buf[2 * 96];
    e.render(buf, 96);
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 5000; ++i) e.render(buf, 96);  // 10 s
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("fm: %d voices, algorithm 32, feedback 7, %.1fx real time, %.1f %% of one core\n", e.activeVoices(), 10.0 / sec, 100.0 * sec / 10.0);
  }
  {
    // Drums: all 12 voices fire on every 16th at 120 BPM, room (gated off) and compressor on.
    Engine e;
    e.setSampleRate(48000.0f);
    drums::Pattern p;
    p.length = 16; p.stepsPerBeat = 4; p.swing = 50; p.trackCount = 12;
    for (int t = 0; t < 12; ++t) {
      p.tracks[t].voice = (uint8_t)t;
      p.tracks[t].length = 16;
      for (int s = 0; s < 16; ++s) { p.tracks[t].steps[s].on = 1; p.tracks[t].steps[s].velocity = 110; }
    }
    std::vector<int32_t> pat(drums::patternInts(12));
    drums::encodePattern(p, pat.data());
    e.postPattern(pat.data(), (int)pat.size(), false);
    e.post({Event::DrumParam, drums::kCompOn, 1.0f});
    e.post({Event::DrumParam, drums::kRoomLevel, 0.6f});
    for (int t = 0; t < 12; ++t) e.post({Event::DrumParam, drums::trackParam(t, drums::kTpSend), 0.5f});
    e.post({Event::DrumBpm, 0, 120.0f});
    e.post({Event::DrumPlay, 1, 0.0f});
    static float buf[2 * 96];
    for (int i = 0; i < 500; ++i) e.render(buf, 96);
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 5000; ++i) e.render(buf, 96);  // 10 s
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("drums: 12 voices every 16th at 120 BPM, room + compressor, %.1fx real time, %.1f %% of one core\n", 10.0 / sec, 100.0 * sec / 10.0);
  }
  {
    // Arranger: a full rhythm (16 tracks in every one of the 8 parts, every step on), room + compressor, and a
    // command every half second so fills, the intro and the variations all run. The whole drum machine must stay under 6 %.
    Engine e;
    e.setSampleRate(48000.0f);
    auto st = std::make_unique<drums::Style>();
    st->barSteps = 16;
    st->serial = 1;
    for (int p = 0; p < drums::kParts; ++p) {
      drums::Pattern& pat = st->parts[p];
      pat.length = (p == drums::kPartIntro || p == drums::kPartFinal || p == drums::kPartA || p == drums::kPartB) ? 32 : 16;
      pat.stepsPerBeat = 4; pat.swing = 54; pat.trackCount = 16;
      for (int t = 0; t < 16; ++t) {
        pat.tracks[t].voice = (uint8_t)t;
        pat.tracks[t].length = pat.length;
        for (int s = 0; s < pat.length; ++s) { pat.tracks[t].steps[s].on = (drumMask >> t) & 1; pat.tracks[t].steps[s].velocity = 110; }
      }
      st->has[p] = true;
    }
    std::vector<int32_t> v(drums::styleInts(*st));
    drums::encodeStyle(*st, v.data());
    e.postStyle(v.data(), (int)v.size(), false);
    e.post({Event::DrumParam, drums::kCompOn, 1.0f});
    e.post({Event::DrumParam, drums::kRoomLevel, 0.6f});
    for (int t = 0; t < 16; ++t) e.post({Event::DrumParam, drums::trackParam(t, drums::kTpSend), 0.5f});
    e.post({Event::DrumBpm, 0, 120.0f});
    e.post({Event::DrumPlay, 1, 0.0f});
    static float buf[2 * 96];
    for (int i = 0; i < 500; ++i) e.render(buf, 96);
    auto t0 = std::chrono::steady_clock::now();
    const int cmds[] = {drums::kCmdB, drums::kCmdA, drums::kCmdFill, drums::kCmdB, drums::kCmdIntro, drums::kCmdA};
    for (int i = 0; i < 5000; ++i) {  // 10 s
      if (i % 250 == 125) e.post({Event::DrumArr, cmds[(i / 250) % 6], 0.0f});
      e.render(buf, 96);
    }
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("arranger: 16 tracks every 16th in a full 8-part rhythm, commands, room + compressor, %.1fx real time, %.1f %% of one core\n", 10.0 / sec, 100.0 * sec / 10.0);
  }
  {
    // Accompaniment (plan 9 / acomp design 7.7): the main synth with 16 voices + the drums playing a Samba-like
    // style + the three layers full (bass 2, chord 6, pad 6 voices) with the factory presets baixo-redondo,
    // piano-eletrico and cordas-suaves. The whole thing must stay under 25 % of one core.
    auto run = [&](bool withLayers, bool withDrums) {
      Engine e;
      e.setSampleRate(48000.0f);
      e.post({Event::SetParam, kFilterModel, norm(kFilterModel, 0.0f)});
      e.post({Event::SetParam, kOsc2Level, 1.0f});
      e.post({Event::SetParam, kOsc3Level, 1.0f});
      e.post({Event::SetParam, kFilterCutoff, norm(kFilterCutoff, 2000.0f)});
      for (int n = 0; n < 16; ++n) e.post({Event::NoteOn, 36 + 3 * n, 0.8f});
      if (withDrums) {
        auto st = std::make_unique<drums::Style>();
        st->barSteps = 16; st->serial = 1;
        const int density[8] = {4, 8, 1, 2, 4, 16, 3, 5};  // kick, snare, ... a busy samba-like bar
        for (int p = 0; p < drums::kParts; ++p) {
          drums::Pattern& pat = st->parts[p];
          pat.length = 16; pat.stepsPerBeat = 4; pat.swing = 54; pat.trackCount = 8;
          for (int t = 0; t < 8; ++t) {
            pat.tracks[t].voice = (uint8_t)t; pat.tracks[t].length = 16;
            for (int i = 0; i < 16; ++i) if (i % (16 / (density[t] > 16 ? 16 : density[t])) == 0 || (t == 1 && i % 3 == 0)) { pat.tracks[t].steps[i].on = 1; pat.tracks[t].steps[i].velocity = 105; }
          }
          st->has[p] = true;
          for (int l = 0; l < drums::kLayers; ++l) {
            drums::TonalTrack& tt = st->tonal[p][l];
            tt.length = 16;
            for (int i = 0; i < 16; ++i) { tt.steps[i].kind = (i % 4 == 0) ? drums::kTonNote : drums::kTonRest; tt.steps[i].velocity = 100; tt.steps[i].degree = 1; }
          }
        }
        std::vector<int32_t> v(drums::styleInts(*st));
        drums::encodeStyle(*st, v.data());
        e.postStyle(v.data(), (int)v.size(), false);
        e.post({Event::DrumParam, drums::kCompOn, 1.0f});
        e.post({Event::DrumParam, drums::kRoomLevel, 0.6f});
        e.post({Event::DrumBpm, 0, 100.0f});
        e.post({Event::DrumPlay, 1, 0.0f});
      }
      if (withLayers) {
        const char* stems[3] = {"011-baixo-redondo", "071-piano-eletrico", "050-cordas-suaves"};
        const int notes[3][6] = {{36, 43, 0, 0, 0, 0}, {60, 64, 67, 71, 74, 76}, {55, 59, 62, 65, 69, 72}};
        const int counts[3] = {2, 6, 6};
        for (int l = 0; l < 3; ++l) {
          PresetFile pf;
          if (!readPreset(std::string(VOLT_PRESETS_DIR) + "/" + stems[l] + ".json", pf)) { std::printf("bench: preset %s not found\n", stems[l]); continue; }
          std::vector<float> v(kNumParams);
          for (int i = 0; i < kNumParams; ++i) v[i] = norm(i, kParams[i].def);
          for (auto& [k, val] : pf.params) { const int id = paramIndex(k.c_str()); if (id >= 0) v[id] = norm(id, (float)val); }
          e.postLayerPatch(l, v.data(), kNumParams);
        }
        static float warm[2 * 96];
        e.render(warm, 96);
        for (int l = 0; l < 3; ++l)
          for (int n = 0; n < counts[l]; ++n) {
            accomp::LayerNote ln; ln.layer = (uint8_t)l; ln.note = (uint8_t)notes[l][n]; ln.velocity = 0.8f;
            e.applyLayerNote(ln);
          }
      }
      static float buf[2 * 96];
      for (int i = 0; i < 500; ++i) e.render(buf, 96);
      auto t0 = std::chrono::steady_clock::now();
      for (int i = 0; i < 5000; ++i) e.render(buf, 96);  // 10 s
      return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    };
    const double base = run(false, true), full = run(true, true);
    std::printf("accompaniment: synth 16 voices + samba-like drums, %.1f %% of one core; + three layers full (bass 2, chord 6, pad 6), %.1f %% of one core (layers add %.1f %%, budget 25 %%)\n",
                100.0 * base / 10.0, 100.0 * full / 10.0, 100.0 * (full - base) / 10.0);
  }
  return 0;
}
