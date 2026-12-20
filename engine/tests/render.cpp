// Renders every factory preset to build/render/<file>.wav with the phrase its category is auditioned
// with, writes index.html (one player per preset) and loudness.csv, and prints a table.
// With --stress it instead holds 16 notes on every preset and prints the CPU cost, heaviest first.
// With --drums <outDir> it renders the factory drum kits instead (see renderDrums).
// With --ritmos <inDir> <outDir> it renders the rhythms exported by the app's RitmoExportTest (see renderRitmos).
// With --make-sample-ritmo <file> it writes a small hand-made *.ritmo.txt (a rock rhythm on the default kit) for trying --ritmos.
// With --harmonizer <outDir> [<inDir>] it renders mode AUTO: simple melodies over a rhythm, one WAV each (see renderHarmonizer).
// --ritmos also plays the plan-9 accompaniment: mode SPLIT, a left-hand progression, default layer patches.
// Usage: volt_render <outDir> [--stress]   |   volt_render --drums <outDir>   |   volt_render --ritmos <inDir> <outDir>
//        volt_render --harmonizer <outDir> [<inDir>]
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include "accomp/accomp.h"
#include "drums/style.h"
#include "drumkit_file.h"
#include "dx7_fixtures.h"
#include "melodies.h"
#include "preset_file.h"

using namespace volt;

static void writeWav(const std::string& path, const Rendered& r) {
  std::ofstream f(path, std::ios::binary);
  const uint32_t frames = (uint32_t)r.left.size(), sr = 48000, bytes = frames * 4;
  auto u32 = [&](uint32_t v) { f.write((const char*)&v, 4); };
  auto u16 = [&](uint16_t v) { f.write((const char*)&v, 2); };
  f.write("RIFF", 4); u32(36 + bytes); f.write("WAVE", 4);
  f.write("fmt ", 4); u32(16); u16(1); u16(2); u32(sr); u32(sr * 4); u16(4); u16(16);
  f.write("data", 4); u32(bytes);
  for (uint32_t i = 0; i < frames; ++i) {
    for (float x : {r.left[i], r.right[i]}) {
      float c = x < -1.0f ? -1.0f : (x > 1.0f ? 1.0f : x);
      u16((uint16_t)(int16_t)std::lround(c * 32767.0f));
    }
  }
}

static std::string html(const std::string& s) {
  std::string o;
  for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '&') o += "&amp;"; else o += c; }
  return o;
}

static int stress() {
  struct Row { std::string file; double pct; };
  std::vector<Row> rows;
  for (const auto& path : factoryFiles()) {
    PresetFile p;
    if (!readPreset(path, p)) continue;
    Engine e;
    e.setSampleRate(48000.0f);
    applyPreset(e, p);
    static float buf[2 * 96];
    e.render(buf, 96);
    for (int n = 0; n < 16; ++n) e.post({Event::NoteOn, 36 + 3 * n, 0.8f});
    e.render(buf, 96);
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 1500; ++i) e.render(buf, 96);  // 3 s
    const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    rows.push_back({p.file, 100.0 * sec / 3.0});
  }
  std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.pct > b.pct; });
  std::printf("16 notes held, %% of one PC core (heaviest first):\n");
  for (auto& r : rows) std::printf("  %5.1f %%  %s\n", r.pct, r.file.c_str());
  return 0;
}

// All 256 DX7 factory voices, same phrase and tail as the test, into <out>/dx7/<cartridge>-<NN>.wav.
// Appends a DX7 section to index.html (one sub-heading per cartridge) and rows to loudness.csv.
static void renderDx7(const std::string& out, std::ofstream& page, std::ofstream& csv) {
  namespace fs = std::filesystem;
  std::vector<fs::path> carts;
  for (auto& p : dx7fx::dx7Cartridges()) carts.emplace_back(p);
  if (carts.empty()) {
    std::printf("\nNo DX7 cartridges in app/src/main/assets/dx7: skipping the DX7 section.\n");
    return;
  }
  fs::create_directories(out + "/dx7");
  page << "<h1>DX7 - cartuchos de f&aacute;brica</h1><p class=d>Frase de teclas, motor FM do app. O n&iacute;vel n&atilde;o "
          "&eacute; nivelado por voz (s&atilde;o os n&iacute;veis originais dos cartuchos).</p>\n";
  std::printf("\nDX7 voice     name        loud dB  squash %%  release s\n");
  for (const auto& path : carts) {
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Dx7Bank bank;
    if (readDx7Bank(bytes, bank) != Dx7Status::Ok) { std::printf("cannot read %s\n", path.string().c_str()); continue; }
    const std::string cart = path.stem().string();
    page << "<h2>" << html(cart) << "</h2><table>\n";
    for (int i = 0; i < 32; ++i) {
      Engine e;
      e.setSampleRate(48000.0f);
      applyDx7Voice(e, bank.voices[i]);
      PresetFile p;
      p.category = "Keys";
      auto r = renderPhrase(e, phraseFor(p), 2.0, 20.0);
      const double loud = loudnessDb(r), squash = 100.0 * limitedShare(r);
      char id[32];
      std::snprintf(id, sizeof id, "%s-%02d", cart.c_str(), i + 1);
      const std::string name = dx7Name(bank.voices[i].data());
      writeWav(out + "/dx7/" + id + ".wav", r);
      std::printf("%-12s  %-10s  %7.1f  %8.2f  %9.2f\n", id, name.c_str(), loud, squash, r.releaseSeconds);
      csv << ",dx7:" << id << ",\"" << name << "\",DX7," << loud << ',' << squash << ',' << r.releaseSeconds << '\n';
      char db[16];
      std::snprintf(db, sizeof db, "%.1f", loud);
      page << "<tr><td>" << i + 1 << "<td>" << html(name) << "<td>" << db
           << "<td><audio controls preload=none src=\"dx7/" << id << ".wav\"></audio></tr>\n";
    }
    page << "</table>\n";
  }
}

// Every factory drum kit playing the reference groove at 100 BPM (8 s, then a short tail), followed by each
// track alone in order (pad hit at full velocity), into <out>/<kit>.wav. Writes index.html (one player per
// kit) and prints peak/RMS per kit and per track alone.
static int renderDrums(const std::string& out) {
  namespace fs = std::filesystem;
  const auto files = drumKitFiles(VOLT_DRUMKITS_DIR);
  if (files.empty()) { std::printf("no kits in %s\n", VOLT_DRUMKITS_DIR); return 1; }
  fs::create_directories(out);
  std::ofstream page(out + "/index.html", std::ios::binary);
  page << "<!doctype html><meta charset=utf-8><title>Volt - kits de bateria</title>"
          "<style>body{font:15px sans-serif;background:#121417;color:#e8e8e8;margin:16px}"
          "td{padding:4px 10px;border-bottom:1px solid #262a31}audio{height:32px;width:420px}.d{color:#8a9099}</style>"
          "<h1>Volt - kits de bateria</h1><p class=d>O mesmo groove a 100 BPM em cada kit (8 s), depois cada pe&ccedil;a "
          "sozinha na ordem: bumbo, caixa, palmas, tom grave, tom m&eacute;dio, tom agudo, chimbal fechado, chimbal aberto, "
          "prato de ataque, prato de condu&ccedil;&atilde;o, percuss&atilde;o 1 e 2. Para jazz o groove &eacute; em tercinas.</p><table>"
          "<tr><th>#<th>Kit<th>Categoria<th>Pico<th>RMS (dB)<th>Ouvir</tr>\n";
  std::printf("kit                 groove peak  groove rms dB\n");
  int pos = 0;
  for (const auto& path : files) {
    DrumKitFile k;
    ++pos;
    if (!readDrumKit(path, k)) { std::printf("cannot read %s\n", path.c_str()); continue; }
    Engine e;
    e.setSampleRate(48000.0f);
    float dpk = 0.0f;
    Rendered r = renderGroove(e, k, 100.0, 8.0, 1.5, &dpk);
    const double gPeak = peakOf(r), gRms = rmsOf(r, 0, 8 * 48000);
    for (int t = 0; t < drums::kTracks; ++t) {  // each track alone, in order
      auto one = renderTrack(e, t, (t >= drums::kTrHatOpen && t <= drums::kTrRide) ? 3.0 : 1.6);
      r.left.insert(r.left.end(), one.left.begin(), one.left.end());
      r.right.insert(r.right.end(), one.right.begin(), one.right.end());
    }
    writeWav(out + "/" + k.file + ".wav", r);
    std::printf("%-18s  %10.3f  %13.1f\n", k.file.c_str(), gPeak, 20.0 * std::log10(gRms + 1e-12));
    std::printf("   alone:");
    for (int t = 0; t < drums::kTracks; ++t) {
      Engine e2;
      e2.setSampleRate(48000.0f);
      applyKit(e2, k);
      auto one = renderTrack(e2, t, 1.0);
      std::printf(" %s %.2f/%.1f", drums::kTrackKeys[t], peakOf(one), 20.0 * std::log10(rmsOf(one, 0, 14400) + 1e-12));
    }
    std::printf("\n");
    char pk[16], db[16];
    std::snprintf(pk, sizeof pk, "%.2f", gPeak);
    std::snprintf(db, sizeof db, "%.1f", 20.0 * std::log10(gRms + 1e-12));
    page << "<tr><td>" << pos << "<td>" << html(k.name) << "<td class=d>" << html(k.category) << "<td>" << pk << "<td>" << db
         << "<td><audio controls preload=none src=\"" << k.file << ".wav\"></audio></tr>\n";
  }
  page << "</table>\n";
  std::printf("wrote %s/index.html\n", out.c_str());
  return 0;
}

// ---------------------------------------------------------------------------------------------------------
// Rhythms (arranger design): one *.ritmo.txt per rhythm, written by the app's RitmoExportTest:
//   bpm <float>            tempo
//   kit <258 floats>       the rhythm's kit plus its percussion, normalized 0..1 (Engine::postKit)
//   style <ints>           the flat style encoding of drums/style.h (Ritmo.toStyleInts(1))
// Each is played like a musician would: the intro armed, start, 2 bars of A, B (the A->B fill), 2 bars of B,
// A (the B->A fill), 1 bar of A, FINAL, until the engine stops itself; then a short tail. Capped at 90 s.

struct RitmoFile {
  std::string id;
  float bpm = 120.0f;
  std::vector<float> kit;
  std::vector<int32_t> style;
};

static bool readRitmo(const std::filesystem::path& path, RitmoFile& out) {
  std::ifstream in(path);
  if (!in) return false;
  std::string line;
  bool gotBpm = false, gotKit = false, gotStyle = false;
  while (std::getline(in, line)) {
    std::istringstream ss(line);
    std::string key;
    ss >> key;
    if (key == "bpm") { gotBpm = (bool)(ss >> out.bpm); }
    else if (key == "kit") { float f; while (ss >> f) out.kit.push_back(f); gotKit = !out.kit.empty(); }
    else if (key == "style") { long long v; while (ss >> v) out.style.push_back((int32_t)v); gotStyle = !out.style.empty(); }
  }
  std::string name = path.filename().string();
  const std::string suffix = ".ritmo.txt";
  out.id = name.size() > suffix.size() ? name.substr(0, name.size() - suffix.size()) : path.stem().string();
  return gotBpm && gotKit && gotStyle;
}

// ---------------------------------------------------------------------------------------------------------
// Accompaniment helpers (plan 9)

static void accCmd(Engine& e, int cmd, int layer, float value) { e.post({Event::AccompCmd, cmd | (layer << 8), value}); }

// Loads the default layer patches (bass, chord, pad) from the factory presets. Engine::postLayerPatch may still be a
// stub that returns false (before the layers land): that is logged once and the render goes on without layers.
static void loadLayerPatches(Engine& e) {
  static const char* stems[drums::kLayers] = {"011-baixo-redondo", "071-piano-eletrico", "050-cordas-suaves"};
  static bool warned = false;
  for (int l = 0; l < drums::kLayers; ++l) {
    PresetFile p;
    const std::string path = std::string(VOLT_PRESETS_DIR) + "/" + stems[l] + ".json";
    if (!readPreset(path, p)) { std::printf("cannot read layer preset %s\n", path.c_str()); continue; }
    std::vector<float> v(kNumParams);
    for (int i = 0; i < kNumParams; ++i) v[i] = norm(i, kParams[i].def);
    for (auto& [k, val] : p.params) {
      const int id = paramIndex(k.c_str());
      if (id >= 0) v[id] = norm(id, (float)val);
    }
    if (!e.postLayerPatch(l, v.data(), kNumParams) && !warned) {
      warned = true;
      std::printf("note: postLayerPatch returned false (layer %d, %s): rendering without layer patches\n", l, stems[l]);
    }
  }
}

// A left-hand chord (below the default split F#3 = 54), root position, held across a bar section.
struct LeftChord { const char* name; int notes[3]; };
static const LeftChord kLeftC = {"C", {36, 40, 43}}, kLeftAm = {"Am", {33, 36, 40}}, kLeftF = {"F", {41, 45, 48}}, kLeftG = {"G", {43, 47, 50}};

static void leftHand(Engine& e, const LeftChord* from, const LeftChord* to) {
  if (from) for (int n : from->notes) e.post({Event::NoteOff, n, 0.0f});
  if (to) for (int n : to->notes) e.post({Event::NoteOn, n, 0.8f});
}

static int renderRitmos(const std::string& inDir, const std::string& outDir) {
  namespace fs = std::filesystem;
  std::vector<fs::path> files;
  if (fs::is_directory(inDir))
    for (const auto& e : fs::directory_iterator(inDir))
      if (e.is_regular_file() && e.path().filename().string().size() > 10 &&
          e.path().filename().string().compare(e.path().filename().string().size() - 10, 10, ".ritmo.txt") == 0)
        files.push_back(e.path());
  std::sort(files.begin(), files.end());
  if (files.empty()) { std::printf("no *.ritmo.txt in %s\n", inDir.c_str()); return 1; }
  fs::create_directories(outDir);
  std::ofstream page(outDir + "/index.html", std::ios::binary);
  page << "<!doctype html><meta charset=utf-8><title>Volt - ritmos</title>"
          "<style>body{font:15px sans-serif;background:#121417;color:#e8e8e8;margin:16px}"
          "td{padding:4px 10px;border-bottom:1px solid #262a31}audio{height:32px;width:420px}.d{color:#8a9099}</style>"
          "<h1>Volt - ritmos</h1><p class=d>Cada ritmo: intro armada, &#9654;, 2 compassos de A, virada para B, 2 compassos de B, "
          "virada para A, 1 compasso, FINAL.</p><table><tr><th>#<th>Ritmo<th>BPM<th>Dura&ccedil;&atilde;o (s)<th>Pico<th>Ouvir</tr>\n";
  std::printf("rhythm                        bpm   seconds  peak\n");
  constexpr int kChunk = 64;
  constexpr double kCapSeconds = 90.0, kTailSeconds = 1.5;
  int pos = 0, bad = 0;
  for (const auto& path : files) {
    RitmoFile rf;
    ++pos;
    if (!readRitmo(path, rf)) { std::printf("cannot read %s\n", path.string().c_str()); ++bad; continue; }
    auto st = std::make_unique<drums::Style>();
    if (!drums::decodeStyle(rf.style.data(), (int)rf.style.size(), *st)) { std::printf("%s: the style does not decode\n", rf.id.c_str()); ++bad; continue; }
    Engine e;
    e.setSampleRate(48000.0f);
    const int kitCount = std::min<int>((int)rf.kit.size(), drums::kNumDrumParams);
    if (kitCount < drums::kNumDrumParams) std::printf("%s: the kit has %d values, expected %d\n", rf.id.c_str(), (int)rf.kit.size(), drums::kNumDrumParams);
    e.postKit(rf.kit.data(), kitCount);
    e.postStyle(rf.style.data(), (int)rf.style.size(), false);
    e.post({Event::DrumBpm, 0, rf.bpm});
    loadLayerPatches(e);
    accCmd(e, accomp::kAccMode, 0, (float)accomp::kSplit);
    float buf[2 * kChunk];
    for (int i = 0; i < 14400 / kChunk; ++i) e.render(buf, kChunk);  // 0.3 s: the kit and the layer patches land, the mix gains settle

    // The timeline, in bars from the start. A command goes in 1.5 steps before the bar line it is meant for, so the
    // arranger takes it at the bar line itself (the look-ahead has not scheduled that step yet).
    const int bar = st->barSteps;
    const int spb = st->parts[st->has[drums::kPartA] ? drums::kPartA : drums::kPartB].stepsPerBeat == 3 ? 3 : 4;
    const double sps = 48000.0 * 60.0 / std::max(40.0f, std::min(240.0f, rf.bpm)) / spb;
    const double barSamples = bar * sps;
    auto bars = [&](int part) { return st->has[part] ? (st->parts[part].length + bar - 1) / bar : 0; };
    const int tA = bars(drums::kPartIntro) + 2;  // B pressed so that the fill starts at this bar line
    const int tB = tA + 1 + 2;                   // after the fill (1 bar) and 2 bars of B
    const int tF = tB + 1 + 1;                   // after the fill (1 bar) and 1 bar of A
    struct Cmd { double at; int cmd; };
    const Cmd script[] = {{tA * barSamples - 1.5 * sps, drums::kCmdB}, {tB * barSamples - 1.5 * sps, drums::kCmdA},
                          {tF * barSamples - 1.5 * sps, drums::kCmdFinal}};
    int next = 0;
    // The left hand: INTRO C; A C, Am; the fill and B F, G; the fill back to A G, C; FINAL C (one chord a bar).
    const int introBars = bars(drums::kPartIntro);
    auto chordOfBar = [&](int b) -> const LeftChord* {
      if (b < introBars) return &kLeftC;
      if (b < tA) return ((b - introBars) & 1) ? &kLeftAm : &kLeftC;
      if (b < tA + 2) return &kLeftF;
      if (b < tB + 1) return &kLeftG;
      return &kLeftC;
    };
    const LeftChord* held = chordOfBar(0);
    e.post({Event::DrumArr, drums::kCmdIntro, 0.0f});
    e.post({Event::DrumPlay, 1, 0.0f});
    leftHand(e, nullptr, held);
    Rendered r;
    double runSamples = 0.0, tail = -1.0;
    const int maxFrames = (int)(kCapSeconds * 48000.0);
    float mx = 0.0f;
    int32_t state[drums::kStateInts];
    for (int done = 0; done < maxFrames; done += kChunk) {
      if (next < 3 && runSamples >= script[next].at) { e.post({Event::DrumArr, script[next].cmd, 0.0f}); ++next; }
      const LeftChord* want = chordOfBar((int)(runSamples / barSamples));
      if (want != held) { leftHand(e, held, want); held = want; }
      e.render(buf, kChunk);
      runSamples += kChunk;
      for (int i = 0; i < kChunk; ++i) { r.left.push_back(buf[2 * i]); r.right.push_back(buf[2 * i + 1]); mx = std::max(mx, std::fabs(buf[2 * i])); }
      e.drumState(state);
      if (tail < 0.0 && runSamples > 2 * kChunk && state[0] == 0) tail = 0.0;  // the engine stopped itself (end of FINAL)
      if (tail >= 0.0) { tail += kChunk; if (tail >= kTailSeconds * 48000.0) break; }
    }
    leftHand(e, held, nullptr);
    writeWav(outDir + "/" + rf.id + ".wav", r);
    const double secs = (double)r.left.size() / 48000.0;
    std::printf("%-28s  %5.1f  %7.1f  %.3f%s\n", rf.id.c_str(), rf.bpm, secs, mx, tail < 0.0 ? "  (hit the 90 s cap)" : "");
    char pk[16], sc[16], bp[16];
    std::snprintf(pk, sizeof pk, "%.2f", mx);
    std::snprintf(sc, sizeof sc, "%.1f", secs);
    std::snprintf(bp, sizeof bp, "%.0f", rf.bpm);
    page << "<tr><td>" << pos << "<td>" << html(rf.id) << "<td>" << bp << "<td>" << sc << "<td>" << pk
         << "<td><audio controls preload=none src=\"" << rf.id << ".wav\"></audio></tr>\n";
  }
  page << "</table>\n";
  std::printf("wrote %s/index.html\n", outDir.c_str());
  return bad ? 1 : 0;
}

// ---------------------------------------------------------------------------------------------------------
// --harmonizer: mode AUTO. Each melody (a few bars, right hand only) plays over a rhythm and the harmonizer picks the
// chords; one WAV per melody. The rhythm is the first *.ritmo.txt of <inDir> when given, else a plain 4/4 (or 3/4)
// style built here with bass, chord and pad tracks. The melodies below are built in: engine/tests/melodies.h (front
// E-ACC) is not used yet because its API was not fixed when this was written.

struct HNote { int note; double start, len; };  // start and length in beats
struct HMelody { const char* name; float bpm; int beats; std::vector<HNote> notes; int bars; bool sevenths; };

// The harmonizer test melodies of the engine tests (melodies.h), so what is heard is what the tests score.
static std::vector<HMelody> harmonizerMelodies() {
  std::vector<HMelody> m;
  for (int i = 0; i < melodies::kMelodyCount; ++i) {
    const melodies::Melody& src = melodies::kMelodies[i];
    HMelody h{src.name, src.beatsPerBar == 3 ? 132.0f : 104.0f, src.beatsPerBar, {},
              (int)std::ceil(src.lengthBeats / src.beatsPerBar), src.sevenths};
    for (int k = 0; k < src.nNotes; ++k) h.notes.push_back({src.notes[k].note, src.notes[k].start, src.notes[k].len});
    m.push_back(std::move(h));
  }
  return m;
}

// A plain style: kick, snare and closed hat, plus bass, chord and pad tracks in every part; `beats` of 4 steps a bar.
static std::unique_ptr<drums::Style> plainStyle(int beats) {
  using namespace drums;
  auto st = std::make_unique<Style>();
  const int len = beats * 4;
  st->barSteps = len;
  st->serial = 1;
  auto drum = [&](Pattern& p, int voice, int every, int offsetStep, int vel) {
    const int idx = p.trackCount++;
    p.tracks[idx].voice = (uint8_t)voice;
    p.tracks[idx].length = (uint8_t)len;
    for (int i = offsetStep; i < len; i += every) { p.tracks[idx].steps[i].on = 1; p.tracks[idx].steps[i].velocity = (uint8_t)vel; }
  };
  for (int part : {(int)kPartA, (int)kPartB}) {
    Pattern& p = st->parts[part];
    p.length = (uint8_t)len; p.stepsPerBeat = 4; p.swing = 50;
    drum(p, kTrKick, beats == 3 ? 12 : 8, 0, 110);
    drum(p, kTrSnare, 8, 4, 100);
    drum(p, kTrHatClosed, 2, 0, 90);
    st->has[part] = true;
    TonalTrack& b = st->tonal[part][kLayerBass];
    b.length = (uint8_t)len;
    for (int i = 0; i < len; i += 4) { b.steps[i].kind = kTonNote; b.steps[i].velocity = 100; b.steps[i].degree = (i / 4) % 2 ? 5 : 1; }
    TonalTrack& c = st->tonal[part][kLayerChord];
    c.length = (uint8_t)len;
    for (int i = 0; i < len; i += 2) { c.steps[i].kind = kTonNote; c.steps[i].velocity = 90; }
    TonalTrack& pad = st->tonal[part][kLayerPad];
    pad.length = (uint8_t)len;
    pad.steps[0].kind = kTonHold;
    pad.steps[0].velocity = 100;
  }
  return st;
}

static int renderHarmonizer(const std::string& outDir, const std::string& inDir) {
  namespace fs = std::filesystem;
  std::vector<int32_t> style;
  float styleBpm = 0.0f;
  std::vector<float> kit;
  if (!inDir.empty() && fs::is_directory(inDir)) {
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(inDir)) {
      const std::string n = e.path().filename().string();
      if (e.is_regular_file() && n.size() > 10 && n.compare(n.size() - 10, 10, ".ritmo.txt") == 0) files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    RitmoFile rf;
    if (!files.empty() && readRitmo(files[0], rf)) {
      style = rf.style;
      kit = rf.kit;
      styleBpm = rf.bpm;
      std::printf("rhythm: %s\n", rf.id.c_str());
    }
  }
  fs::create_directories(outDir);
  std::ofstream page(outDir + "/index.html", std::ios::binary);
  page << "<!doctype html><meta charset=utf-8><title>Volt - harmonizador</title>"
          "<style>body{font:15px sans-serif;background:#121417;color:#e8e8e8;margin:16px}"
          "td{padding:4px 10px;border-bottom:1px solid #262a31}audio{height:32px;width:420px}.d{color:#8a9099}</style>"
          "<h1>Volt - harmonizador (modo AUTO)</h1><p class=d>Melodia na m&atilde;o direita; baixo, acorde e pad seguem os "
          "acordes que o harmonizador escolhe.</p><table><tr><th>#<th>Melodia<th>BPM<th>Pico<th>Ouvir</tr>\n";
  std::printf("melody             bpm   seconds  peak\n");
  PresetFile lead;
  const bool haveLead = readPreset(std::string(VOLT_PRESETS_DIR) + "/021-lead-classico.json", lead);
  constexpr int kChunk = 16;
  int pos = 0;
  for (const HMelody& m : harmonizerMelodies()) {
    ++pos;
    Engine e;
    e.setSampleRate(48000.0f);
    if (haveLead) applyPreset(e, lead);
    // The rhythm of the input dir keeps its own meter; the built-in melodies are 4/4 or 3/4, so a plain style of that
    // meter is used when the file's bar is not the melody's.
    std::vector<int32_t> sty = style;
    float bpm = styleBpm > 0.0f ? styleBpm : m.bpm;
    drums::Style probe;
    if (sty.empty() || !drums::decodeStyle(sty.data(), (int)sty.size(), probe) || probe.barSteps != m.beats * 4) {
      auto ps = plainStyle(m.beats);
      ps->sevenths = m.sevenths;
      sty.assign(drums::styleInts(*ps), 0);
      drums::encodeStyle(*ps, sty.data());
      bpm = m.bpm;
    } else if (!kit.empty()) {
      e.postKit(kit.data(), std::min<int>((int)kit.size(), drums::kNumDrumParams));
    }
    e.postStyle(sty.data(), (int)sty.size(), false);
    e.post({Event::DrumBpm, 0, bpm});
    loadLayerPatches(e);
    accCmd(e, accomp::kAccMode, 0, (float)accomp::kAuto);
    float buf[2 * kChunk];
    for (int i = 0; i < 14400 / kChunk; ++i) e.render(buf, kChunk);  // the patches land
    e.post({Event::DrumPlay, 1, 0.0f});

    struct Ev { double t; int note; bool on; };
    std::vector<Ev> ev;
    const double beat = 60.0 / bpm;
    double end = 0.0;
    for (const HNote& n : m.notes) {
      ev.push_back({n.start * beat, n.note, true});
      ev.push_back({(n.start + n.len * 0.9) * beat, n.note, false});
      end = std::max(end, (n.start + n.len) * beat);
    }
    end = std::max(end, (double)m.bars * m.beats * beat);
    std::stable_sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });
    Rendered r;
    size_t next = 0;
    double t = 0.0;
    float mx = 0.0f;
    int32_t acc[accomp::kAccStateInts];
    int lastRoot = -2, lastType = -2;
    std::string log;
    while (t < end + 1.5) {
      while (next < ev.size() && ev[next].t <= t) {
        e.post(ev[next].on ? Event{Event::NoteOn, ev[next].note, 0.8f} : Event{Event::NoteOff, ev[next].note, 0.0f});
        ++next;
      }
      e.render(buf, kChunk);
      for (int i = 0; i < kChunk; ++i) { r.left.push_back(buf[2 * i]); r.right.push_back(buf[2 * i + 1]); mx = std::max(mx, std::fabs(buf[2 * i])); }
      e.accompState(acc);
      if (acc[accomp::kAsRoot] != lastRoot || acc[accomp::kAsType] != lastType) {
        lastRoot = acc[accomp::kAsRoot]; lastType = acc[accomp::kAsType];
        char s[48];
        std::snprintf(s, sizeof s, " %.2fs:%d/%d", t, lastRoot, lastType);
        log += s;
      }
      t += kChunk / 48000.0;
    }
    writeWav(outDir + "/" + m.name + ".wav", r);
    std::printf("%-18s %5.1f  %7.1f  %.3f  key %d  chords (root/type):%s\n", m.name, bpm, (double)r.left.size() / 48000.0, mx, acc[accomp::kAsKey], log.c_str());
    char pk[16], bp[16];
    std::snprintf(pk, sizeof pk, "%.2f", mx);
    std::snprintf(bp, sizeof bp, "%.0f", bpm);
    page << "<tr><td>" << pos << "<td>" << html(m.name) << "<td>" << bp << "<td>" << pk
         << "<td><audio controls preload=none src=\"" << m.name << ".wav\"></audio></tr>\n";
  }
  page << "</table>\n";
  std::printf("wrote %s/index.html\n", outDir.c_str());
  return 0;
}

// A hand-made rhythm for trying --ritmos without the Gradle export: rock, 8th hats, kick/snare, 2-bar B, fills,
// the factory defaults of the kit table.
static int makeSampleRitmo(const std::string& file) {
  using namespace drums;
  auto st = std::make_unique<Style>();
  st->barSteps = 16;
  st->serial = 1;
  auto track = [](Pattern& p, int voice, const char* steps, int vel = 110) {
    const int idx = p.trackCount++;
    p.tracks[idx].voice = (uint8_t)voice;
    p.tracks[idx].length = p.length;
    for (int i = 0; steps[i] && i < p.length; ++i) {
      if (steps[i] == 'x') { p.tracks[idx].steps[i].on = 1; p.tracks[idx].steps[i].velocity = (uint8_t)vel; }
    }
  };
  for (int part = 0; part < kParts; ++part) {
    Pattern& p = st->parts[part];
    p.length = (part == kPartIntro || part == kPartFinal || part == kPartA || part == kPartB) ? 32 : 16;
    if (part == kPartIntro || part == kPartFinal) p.length = 16;
    p.stepsPerBeat = 4;
    p.swing = 50;
    const bool b = part == kPartB, fill = part >= kPartFillAA && part <= kPartFillBB;
    if (part == kPartIntro) { track(p, kTrHatClosed, "x.x.x.x.x.x.x.x."); track(p, kTrSnare, "............x.x.", 100); }
    else if (fill) {
      track(p, kTrKick, "x.......x.......");
      track(p, kTrSnare, "........xxxxxxxx", 100);
      track(p, kTrTomHi, "............x...", 100);
      track(p, kTrCrash, part == kPartFillAB || part == kPartFillBB ? "x..............." : "................");
    } else if (part == kPartFinal) { track(p, kTrKick, "x......."); p.tracks[0].length = 16; track(p, kTrSnare, "............x..."); track(p, kTrCrash, "x..............."); }
    else {
      const char* kick = b ? "x.....x.x.x...x.x.....x.x.x....." : "x.......x.......x.......x.......";
      track(p, kTrKick, kick);
      track(p, kTrSnare, "....x.......x.......x.......x...", 105);
      track(p, kTrHatClosed, b ? "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx" : "x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.", 95);
      if (b) track(p, kTrCrash, "x...............................");
    }
    st->has[part] = patternHasSteps(p);
  }
  std::vector<int32_t> v(styleInts(*st));
  encodeStyle(*st, v.data());
  std::ofstream f(file);
  if (!f) { std::printf("cannot write %s\n", file.c_str()); return 1; }
  f << "bpm 110\nkit";
  const ParamInfo* pi = drumParams();
  for (int i = 0; i < kNumDrumParams; ++i) f << ' ' << drumNorm(i, pi[i].def);
  f << "\nstyle";
  for (int32_t x : v) f << ' ' << x;
  f << '\n';
  std::printf("wrote %s\n", file.c_str());
  return 0;
}

int main(int argc, char** argv) {
  if (argc < 2) { std::printf("usage: volt_render <outDir> [--stress]  |  volt_render --drums <outDir>  |  volt_render --ritmos <inDir> <outDir>\n"); return 2; }
  if (std::strcmp(argv[1], "--ritmos") == 0) {
    if (argc < 4) { std::printf("usage: volt_render --ritmos <inDir> <outDir>\n"); return 2; }
    return renderRitmos(argv[2], argv[3]);
  }
  if (std::strcmp(argv[1], "--harmonizer") == 0) {
    if (argc < 3) { std::printf("usage: volt_render --harmonizer <outDir> [<inDir>]\n"); return 2; }
    return renderHarmonizer(argv[2], argc > 3 ? argv[3] : "");
  }
  if (std::strcmp(argv[1], "--make-sample-ritmo") == 0) {
    if (argc < 3) { std::printf("usage: volt_render --make-sample-ritmo <file.ritmo.txt>\n"); return 2; }
    return makeSampleRitmo(argv[2]);
  }
  if (std::strcmp(argv[1], "--drums") == 0) {
    if (argc < 3) { std::printf("usage: volt_render --drums <outDir>\n"); return 2; }
    return renderDrums(argv[2]);
  }
  if (argc > 2 && std::strcmp(argv[2], "--stress") == 0) return stress();
  const std::string out = argv[1];
  std::filesystem::create_directories(out);
  std::ofstream page(out + "/index.html", std::ios::binary);
  std::ofstream csv(out + "/loudness.csv", std::ios::binary);
  csv << "position,file,name,category,loudness_db,squashed_pct,release_s\n";
  page << "<!doctype html><meta charset=utf-8><title>Volt - presets de fabrica</title>"
          "<style>body{font:15px sans-serif;background:#121417;color:#e8e8e8;margin:16px}"
          "td{padding:4px 10px;border-bottom:1px solid #262a31}audio{height:32px}.d{color:#8a9099}</style>"
          "<h1>Volt - presets de fábrica</h1><p class=d>Mesma frase por categoria, motor do app sem alteração. "
          "Anote o veredito em docs/PRESET-REVIEW.md.</p><table>"
          "<tr><th>#<th>Preset<th>Categoria<th>Nível (dB)<th>Ouvir</tr>\n";
  std::printf("  #  file                          loud dB  squash %%  release s\n");
  int pos = 0;
  for (const auto& path : factoryFiles()) {
    PresetFile p;
    ++pos;
    if (!readPreset(path, p)) { std::printf("cannot read %s\n", path.c_str()); continue; }
    Engine e;
    e.setSampleRate(48000.0f);
    applyPreset(e, p);
    auto r = renderPhrase(e, phraseFor(p));
    const double loud = loudnessDb(r), squash = 100.0 * limitedShare(r);
    writeWav(out + "/" + p.file + ".wav", r);
    char line[256];
    std::snprintf(line, sizeof line, "%3d  %-28s  %7.1f  %8.2f  %9.2f\n", pos, p.file.c_str(), loud, squash, r.releaseSeconds);
    std::printf("%s", line);
    csv << pos << ',' << p.file << ",\"" << p.name << "\"," << p.category << ',' << loud << ',' << squash << ',' << r.releaseSeconds << '\n';
    char db[16];
    std::snprintf(db, sizeof db, "%.1f", loud);
    page << "<tr><td>" << pos << "<td>" << html(p.name) << "<td class=d>" << html(p.category) << "<td>" << db
         << "<td><audio controls preload=none src=\"" << p.file << ".wav\"></audio></tr>\n";
  }
  page << "</table>\n";
  renderDx7(out, page, csv);
  std::printf("wrote %s/index.html\n", out.c_str());
  return 0;
}
