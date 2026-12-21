#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "drumkit_file.h"
#include "drums/drum_params.h"
#include "test.h"

using namespace volt;
using namespace volt::drums;

namespace {

std::vector<DrumKitFile> loadKits() {
  std::vector<DrumKitFile> kits;
  for (const auto& path : drumKitFiles(VOLT_DRUMKITS_DIR)) {
    DrumKitFile k;
    if (readDrumKit(path, k)) kits.push_back(k);
    else { std::printf("    FAIL cannot read %s\n", path.c_str()); ++t::failures(); }
  }
  return kits;
}

}  // namespace

TEST(drum_kits_files_present) {
  const auto files = drumKitFiles(VOLT_DRUMKITS_DIR);
  if (files.empty()) { std::printf("    (no kits in %s: skipped)\n", VOLT_DRUMKITS_DIR); return; }
  CHECK(files.size() == 10);
  const auto kits = loadKits();
  CHECK(kits.size() == files.size());
  const char* names[] = {"Ritmo 808", "Ritmo 909", "Linn", "DMX", "Ritmo 707", "Rock", "Jazz (baqueta)", "Jazz (escovinha)",
                         "Est\xC3\xBA" "dio", "Latino"};
  for (size_t i = 0; i < kits.size() && i < 10; ++i) CHECK(kits[i].name == names[i]);
}

TEST(drum_kits_names_known_values_in_range_and_complete) {
  for (const auto& k : loadKits()) {
    int unknown = 0, outOfRange = 0;
    std::vector<bool> seen(kNumDrumParams, false);
    for (auto& [name, v] : k.values) {
      const int id = drumParamIndex(name.c_str());
      if (id < 0) { std::printf("    unknown name %s in %s\n", name.c_str(), k.file.c_str()); ++unknown; continue; }
      const ParamInfo& p = drumParams()[id];
      if (!(v >= p.min - 1e-4 && v <= p.max + 1e-4)) {
        std::printf("    %s: %s = %g outside %g..%g\n", k.file.c_str(), name.c_str(), v, p.min, p.max);
        ++outOfRange;
      }
      seen[id] = true;
    }
    int missing = 0;
    for (int i = 0; i < kNumDrumParams; ++i)
      if (!seen[i]) { std::printf("    %s: %s not set explicitly\n", k.file.c_str(), drumParams()[i].name); ++missing; }
    CHECK(unknown == 0);
    CHECK(outOfRange == 0);
    CHECK(missing == 0);
    CHECK(k.values.size() == (size_t)kNumDrumParams);
    CHECK(k.category == "Eletr\xC3\xB4nica" || k.category == "Ac\xC3\xBAstica");
  }
}

TEST(drum_kits_groove_is_finite_and_in_range) {
  for (const auto& k : loadKits()) {
    Engine e;
    e.setSampleRate(48000.0f);
    float pk = 0.0f;
    auto r = renderGroove(e, k, 100.0, 5.0, 1.0, &pk);
    bool finite = true;
    for (size_t i = 0; i < r.left.size(); ++i) finite = finite && std::isfinite(r.left[i]) && std::isfinite(r.right[i]);
    std::printf("    %-18s drumPeak %.3f  out peak %.3f\n", k.file.c_str(), pk, peakOf(r));
    CHECK(finite);
    CHECK(pk >= 0.1f);
    CHECK(pk <= 1.0f);
  }
}

TEST(drum_kits_every_track_sounds_and_dies) {
  for (const auto& k : loadKits()) {
    for (int t = 0; t < kTracks; ++t) {
      Engine e;
      e.setSampleRate(48000.0f);
      applyKit(e, k);
      char dn[32];
      std::snprintf(dn, sizeof dn, "%s.decay", kTrackKeys[t]);
      const double decay = kitValue(k, dn);
      const double limit = decay * 2.0 + kitValue(k, "room.decay") + 0.5;
      auto r = renderTrack(e, t, limit + 1.5);
      const double pk = peakOf(r);
      const double die = lastAbove(r, 0.001f);
      if (!(pk > 0.01) || !(die < limit)) std::printf("    %s/%s: peak %.3f  silent at %.2f s (limit %.2f s)\n", k.file.c_str(), kTrackKeys[t], pk, die, limit);
      CHECK(pk > 0.01);
      CHECK(die < limit);
    }
  }
}

TEST(drum_kits_electronic_kick_fundamental) {
  for (const auto& k : loadKits()) {
    if (isAcousticKit(k)) continue;
    Engine e;
    e.setSampleRate(48000.0f);
    applyKit(e, k);
    auto r = renderTrack(e, kTrKick, 0.6);
    const double hz = dominantHz(r, 2400, 19200, 30.0, 160.0);  // 50..400 ms
    std::printf("    %-18s kick fundamental %.0f Hz\n", k.file.c_str(), hz);
    CHECK(hz >= 40.0 && hz <= 100.0);
  }
}

TEST(drum_kits_toms_are_ordered_by_pitch) {
  for (const auto& k : loadKits()) {
    double hz[3];
    for (int i = 0; i < 3; ++i) {
      Engine e;
      e.setSampleRate(48000.0f);
      applyKit(e, k);
      auto r = renderTrack(e, kTrTomLo + i, 0.5);
      hz[i] = dominantHz(r, 960, 14400, 40.0, 600.0);  // 20..300 ms
    }
    std::printf("    %-18s toms %.0f / %.0f / %.0f Hz\n", k.file.c_str(), hz[0], hz[1], hz[2]);
    CHECK(hz[0] < hz[1]);
    CHECK(hz[1] < hz[2]);
  }
}
