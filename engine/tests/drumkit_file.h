#pragma once
// Factory drum kits on the PC: a reader for the kit JSON the app ships, applyKit() through the
// engine's postKit, the reference groove each kit is auditioned with, and helpers that play a kit
// (the whole groove, or one track alone) and measure it. Tests and tools only.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "drums/drum_params.h"
#include "drums/pattern.h"
#include "preset_file.h"

namespace volt {

struct DrumKitFile {
  std::string file;      // "01-ritmo-808" (no folder, no extension)
  std::string name;      // UTF-8, as written
  std::string category;  // "Eletrônica" or "Acústica"
  std::vector<std::pair<std::string, double>> values;  // permanent drum parameter name -> real value
};

// {"format":"volt-drumkit","version":1,"name":...,"category":...,"values":{"kick.model":0,...}}
inline bool readDrumKit(const std::string& path, DrumKitFile& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::stringstream ss;
  ss << in.rdbuf();
  const std::string s = ss.str();
  out = DrumKitFile{};
  out.file = std::filesystem::path(path).stem().string();
  size_t i = 0;
  std::string format;
  if (!detail::findKey(s, "format", i) || !detail::readString(s, i, format) || format != "volt-drumkit") return false;
  if (!detail::findKey(s, "name", i) || !detail::readString(s, i, out.name)) return false;
  if (detail::findKey(s, "category", i)) detail::readString(s, i, out.category);
  if (!detail::findKey(s, "values", i)) return false;
  detail::skipWs(s, i);
  if (i >= s.size() || s[i] != '{') return false;
  ++i;
  while (true) {
    detail::skipWs(s, i);
    if (i < s.size() && s[i] == '}') break;
    std::string key;
    if (!detail::readString(s, i, key)) return false;
    detail::skipWs(s, i);
    if (i >= s.size() || s[i] != ':') return false;
    ++i;
    detail::skipWs(s, i);
    char* end = nullptr;
    const double v = std::strtod(s.c_str() + i, &end);
    if (end == s.c_str() + i) return false;
    i = (size_t)(end - s.c_str());
    out.values.emplace_back(key, v);
    detail::skipWs(s, i);
    if (i < s.size() && s[i] == ',') { ++i; continue; }
  }
  return true;
}

// Every factory kit, sorted by file name (the order the app's library uses). Empty when the folder is missing.
inline std::vector<std::string> drumKitFiles(const std::string& dir) {
  std::vector<std::string> out;
  std::error_code ec;
  if (!std::filesystem::is_directory(dir, ec)) return out;
  for (auto& e : std::filesystem::directory_iterator(dir))
    if (e.path().extension() == ".json") out.push_back(e.path().string());
  std::sort(out.begin(), out.end());
  return out;
}

// The kit as normalized values for every drum parameter (missing = default).
// Returns the number of unknown names in the file.
inline int kitValues(const DrumKitFile& k, std::vector<float>& v) {
  using namespace volt::drums;
  v.assign(kNumDrumParams, 0.0f);
  for (int i = 0; i < kNumDrumParams; ++i) v[i] = drumNorm(i, drumParams()[i].def);
  int unknown = 0;
  for (auto& [name, val] : k.values) {
    const int id = drumParamIndex(name.c_str());
    if (id < 0) { ++unknown; continue; }
    v[id] = drumNorm(id, (float)val);
  }
  return unknown;
}

inline double kitValue(const DrumKitFile& k, const char* name) {
  for (auto& [n, v] : k.values) if (n == name) return v;
  const int id = volt::drums::drumParamIndex(name);
  return id >= 0 ? volt::drums::drumParams()[id].def : 0.0;
}

// Loads the kit as the app does (postKit). Returns false when the queue refused it.
inline bool applyKit(Engine& e, const DrumKitFile& k) {
  std::vector<float> v;
  kitValues(k, v);
  return e.postKit(v.data(), (int)v.size());
}

inline bool isAcousticKit(const DrumKitFile& k) { return k.category != "Eletr\xC3\xB4nica"; }
inline bool isJazzKit(const DrumKitFile& k) { return k.file.find("jazz") != std::string::npos; }

// The reference groove, 100 BPM. Rock/electronic: 2 bars of 16 steps (length 32): backbeat, hats with
// accents, an open hat, a ride on the second bar, a crash on 1, a tom fill ending in a ratchet roll,
// percussion here and there. Jazz: 2 bars of 12 triplet steps (length 24, 3 steps per beat): a swung
// ride pattern, feathered kick, hat pedal on 2 and 4, comping snare, a short tom fill.
inline drums::Pattern grooveFor(const DrumKitFile& k) {
  using namespace volt::drums;
  Pattern p;
  const bool jazz = isJazzKit(k);
  p.length = jazz ? 24 : 32;
  p.stepsPerBeat = jazz ? 3 : 4;
  p.swing = 50;
  p.trackCount = kTracks;
  for (int t = 0; t < kTracks; ++t) {
    p.tracks[t].voice = (uint8_t)t;
    p.tracks[t].length = p.length;
  }
  auto hit = [&](int track, int step, int vel, bool accent = false, int ratchet = 1) {
    Step& s = p.tracks[track].steps[step];
    s.on = 1;
    s.velocity = (uint8_t)vel;
    s.accent = accent ? 1 : 0;
    s.ratchet = (uint8_t)ratchet;
  };
  if (!jazz) {
    for (int s : {0, 10, 16, 22, 26}) hit(kTrKick, s, s == 0 || s == 16 ? 120 : 100);
    for (int s : {4, 12, 20}) hit(kTrSnare, s, 115, s == 12);
    hit(kTrSnare, 15, 45);  // ghost note
    hit(kTrSnare, 31, 55);
    hit(kTrClap, 12, 100);
    hit(kTrClap, 28, 90);
    for (int s = 0; s < 16; s += 2) {
      if (s == 14) continue;
      hit(kTrHatClosed, s, s % 4 == 0 ? 110 : 80, s % 4 == 0);
    }
    hit(kTrHatClosed, 15, 55);
    hit(kTrHatOpen, 14, 100);
    hit(kTrCrash, 0, 110);
    for (int s = 16; s < 26; s += 2) hit(kTrRide, s, s % 4 == 0 ? 105 : 80);
    hit(kTrTomHi, 26, 105);
    hit(kTrTomMid, 28, 105);
    hit(kTrTomLo, 30, 110, false, 4);  // the ratchet roll
    hit(kTrPerc1, 6, 90);
    hit(kTrPerc1, 22, 80);
    for (int s : {3, 11, 19, 27}) hit(kTrPerc2, s, 70);
  } else {
    for (int bar = 0; bar < 2; ++bar) {
      const int o = bar * 12;
      for (int s : {0, 3, 5, 6, 9, 11}) hit(kTrRide, o + s, s % 3 == 0 ? 95 : 70, s == 0 || s == 6);
      for (int b = 0; b < 4; ++b) hit(kTrKick, o + 3 * b, 38);  // feathered
      hit(kTrHatClosed, o + 3, 70);  // pedal on 2 and 4
      hit(kTrHatClosed, o + 9, 70);
    }
    hit(kTrKick, 0, 85);
    hit(kTrKick, 14, 75);
    hit(kTrSnare, 8, 80);
    hit(kTrSnare, 17, 70);
    hit(kTrSnare, 11, 45);
    hit(kTrCrash, 0, 100);
    hit(kTrHatOpen, 23, 60);
    hit(kTrTomHi, 19, 85);
    hit(kTrTomMid, 20, 85);
    hit(kTrTomLo, 22, 90, false, 3);  // a short roll
    hit(kTrClap, 5, 60);
    hit(kTrPerc1, 8, 60);
    hit(kTrPerc2, 4, 55);
    hit(kTrPerc2, 16, 55);
  }
  return p;
}

inline bool postGroove(Engine& e, const drums::Pattern& p) {
  std::vector<int32_t> v(drums::patternInts(p.trackCount));
  drums::encodePattern(p, v.data());
  return e.postPattern(v.data(), (int)v.size(), false);
}

// Plays the kit's groove at `bpm` for `seconds`, then stops the sequencer and lets it ring `tail` s.
// `maxDrumPeak` gets the largest drumPeak() seen.
inline Rendered renderGroove(Engine& e, const DrumKitFile& k, double bpm, double seconds, double tail, float* maxDrumPeak = nullptr) {
  constexpr int kChunk = 16;
  constexpr int kSettle = 14400;  // 0.3 s
  Rendered r;
  float buf[2 * kChunk];
  applyKit(e, k);
  postGroove(e, grooveFor(k));
  e.post({Event::DrumBpm, 0, (float)bpm});
  for (int i = 0; i < kSettle / kChunk; ++i) e.render(buf, kChunk);  // let the kit land (the mix gains smooth over ~10 ms)
  e.post({Event::DrumPlay, 1, 0.0f});
  const int frames = (int)((seconds + tail) * 48000.0), stopAt = (int)(seconds * 48000.0);
  float mx = 0.0f;
  for (int done = 0; done < frames; done += kChunk) {
    if (done >= stopAt && done - kChunk < stopAt) e.post({Event::DrumPlay, 0, 0.0f});
    e.render(buf, kChunk);
    mx = std::max(mx, e.drumPeak());
    for (int i = 0; i < kChunk; ++i) { r.left.push_back(buf[2 * i]); r.right.push_back(buf[2 * i + 1]); }
  }
  if (maxDrumPeak) *maxDrumPeak = mx;
  return r;
}

// One track alone: a pad hit at `velocity` (after 0.1 s of settling), rendered for `seconds`.
inline Rendered renderTrack(Engine& e, int track, double seconds, float velocity = 1.0f) {
  constexpr int kChunk = 16;
  constexpr int kSettle = 4800;  // 0.1 s: the level/pan/send gains smooth over ~10 ms after a kit load
  Rendered r;
  float buf[2 * kChunk];
  for (int i = 0; i < kSettle / kChunk; ++i) e.render(buf, kChunk);
  e.post({Event::DrumTrigger, track, velocity});
  const int frames = (int)(seconds * 48000.0);
  for (int done = 0; done < frames; done += kChunk) {
    e.render(buf, kChunk);
    for (int i = 0; i < kChunk; ++i) { r.left.push_back(buf[2 * i]); r.right.push_back(buf[2 * i + 1]); }
  }
  return r;
}

// Time of the last sample at or above `thr` (either channel), seconds; 0 when it never gets there.
inline double lastAbove(const Rendered& r, float thr) {
  for (size_t i = r.left.size(); i-- > 0;)
    if (std::fabs(r.left[i]) >= thr || std::fabs(r.right[i]) >= thr) return (double)(i + 1) / 48000.0;
  return 0.0;
}

inline double peakOf(const Rendered& r, size_t from = 0, size_t to = (size_t)-1) {
  double p = 0.0;
  to = std::min(to, r.left.size());
  for (size_t i = from; i < to; ++i) p = std::max({p, (double)std::fabs(r.left[i]), (double)std::fabs(r.right[i])});
  return p;
}

// RMS of both channels over [from, to) samples.
inline double rmsOf(const Rendered& r, size_t from = 0, size_t to = (size_t)-1) {
  to = std::min(to, r.left.size());
  if (to <= from) return 0.0;
  double s = 0.0;
  for (size_t i = from; i < to; ++i) s += 0.5 * ((double)r.left[i] * r.left[i] + (double)r.right[i] * r.right[i]);
  return std::sqrt(s / (double)(to - from));
}

// Strongest sinusoid between lo and hi Hz in the window [from, to) of the left channel (Goertzel scan, 1 Hz steps).
inline double dominantHz(const Rendered& r, size_t from, size_t to, double lo, double hi) {
  to = std::min(to, r.left.size());
  std::vector<float> w(r.left.begin() + (long)from, r.left.begin() + (long)to);
  const double sr = 48000.0;
  double bestHz = 0.0, best = -1.0;
  for (double hz = lo; hz <= hi; hz += 1.0) {
    const double wr = 2.0 * 3.14159265358979323846 * hz / sr, c = 2.0 * std::cos(wr);
    double s1 = 0, s2 = 0;
    for (float v : w) { double s0 = v + c * s1 - s2; s2 = s1; s1 = s0; }
    const double re = s1 - s2 * std::cos(wr), im = s2 * std::sin(wr);
    const double a = re * re + im * im;
    if (a > best) { best = a; bestHz = hz; }
  }
  return bestHz;
}

// ---- percussion recipes (assets/percussao.json) ----
// {"format":"volt-percussao","version":1,"sons":{"surdo":{"model":9,"level":..,"p1":..},..},"artic":{"surdo":["aberto",..],..}}
struct PercRecipe {
  std::string name;
  std::vector<std::pair<std::string, double>> values;  // "model","level","pan","tune","decay","send","era","p1".."p8" -> real value
  std::vector<std::string> artic;                      // 4 labels ("" = unused)
  double value(const char* key) const {
    for (auto& [n, v] : values) if (n == key) return v;
    return 0.0;
  }
};

inline bool readPercussion(const std::string& path, std::vector<PercRecipe>& out) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  std::stringstream ss;
  ss << in.rdbuf();
  const std::string s = ss.str();
  out.clear();
  size_t i = 0;
  std::string format;
  if (!detail::findKey(s, "format", i) || !detail::readString(s, i, format) || format != "volt-percussao") return false;
  if (!detail::findKey(s, "sons", i)) return false;
  detail::skipWs(s, i);
  if (i >= s.size() || s[i] != '{') return false;
  ++i;
  while (true) {
    detail::skipWs(s, i);
    if (i < s.size() && s[i] == '}') { ++i; break; }
    PercRecipe r;
    if (!detail::readString(s, i, r.name)) return false;
    detail::skipWs(s, i);
    if (i >= s.size() || s[i] != ':') return false;
    ++i;
    detail::skipWs(s, i);
    if (i >= s.size() || s[i] != '{') return false;
    ++i;
    while (true) {
      detail::skipWs(s, i);
      if (i < s.size() && s[i] == '}') { ++i; break; }
      std::string key;
      if (!detail::readString(s, i, key)) return false;
      detail::skipWs(s, i);
      if (i >= s.size() || s[i] != ':') return false;
      ++i;
      detail::skipWs(s, i);
      char* end = nullptr;
      const double v = std::strtod(s.c_str() + i, &end);
      if (end == s.c_str() + i) return false;
      i = (size_t)(end - s.c_str());
      r.values.emplace_back(key, v);
      detail::skipWs(s, i);
      if (i < s.size() && s[i] == ',') ++i;
    }
    out.push_back(r);
    detail::skipWs(s, i);
    if (i < s.size() && s[i] == ',') ++i;
  }
  // The "artic" map: name -> [4 strings], read after the "sons" object.
  size_t j = i;
  if (!detail::findKey(s, "artic", j)) return false;
  detail::skipWs(s, j);
  if (j >= s.size() || s[j] != '{') return false;
  ++j;
  while (true) {
    detail::skipWs(s, j);
    if (j >= s.size() || s[j] == '}') break;
    std::string name;
    if (!detail::readString(s, j, name)) return false;
    detail::skipWs(s, j);
    if (j >= s.size() || s[j] != ':') return false;
    ++j;
    detail::skipWs(s, j);
    if (j >= s.size() || s[j] != '[') return false;
    ++j;
    std::vector<std::string> labels;
    while (true) {
      detail::skipWs(s, j);
      if (j >= s.size()) return false;
      if (s[j] == ']') { ++j; break; }
      std::string l;
      if (!detail::readString(s, j, l)) return false;
      labels.push_back(l);
      detail::skipWs(s, j);
      if (j < s.size() && s[j] == ',') ++j;
    }
    for (auto& r : out) if (r.name == name) r.artic = labels;
    detail::skipWs(s, j);
    if (j < s.size() && s[j] == ',') ++j;
  }
  return true;
}

// Writes the recipe into the normalized kit vector `v` (size kNumDrumParams) on `track`.
inline void applyRecipe(std::vector<float>& v, int track, const PercRecipe& r) {
  using namespace volt::drums;
  for (auto& [key, val] : r.values) {
    const std::string name = std::string(kTrackKeys[track]) + "." + key;
    const int id = drumParamIndex(name.c_str());
    if (id >= 0) v[id] = drumNorm(id, (float)val);
  }
}

}  // namespace volt
