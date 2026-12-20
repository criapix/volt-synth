// Renders 16 held voices for 10 seconds of audio and prints how much faster than real time it ran.
#include <chrono>
#include <cstdio>
#include <vector>
#include "drums/drum_params.h"
#include "drums/pattern.h"
#include "engine.h"

using namespace volt;

int main() {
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
  return 0;
}
