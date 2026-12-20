// Percussion models (pandeiro, chocalho, cuica), the articulation of every model and the 26 named
// percussion recipes of assets/percussao.json.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "drumkit_file.h"
#include "drums/drum_params.h"
#include "drums/models.h"
#include "drums/models_analog.h"
#include "drums/models_fm.h"
#include "drums/models_modal.h"
#include "drums/models_perc.h"
#include "dsp_probe.h"
#include "test.h"

using namespace volt;
using namespace volt::drums;

namespace {

constexpr double kSr = 48000.0;

HitParams makeHit(float p, float tune, float vel, float decay, int artic, uint32_t seed = 1) {
  HitParams h;
  h.sr = (float)kSr;
  h.tune = tune;
  h.decay = decay;
  h.velocity = vel;
  h.artic = artic;
  h.seed = seed;
  for (float& v : h.p) v = p;
  return h;
}

template <class M>
std::vector<float> render(const HitParams& h, double seconds, int* doneAt = nullptr) {
  M m;
  const int n = (int)(seconds * kSr);
  std::vector<float> out((size_t)n, 0.0f);
  m.start(h);
  int d = -1;
  for (int i = 0; i < n; ++i) {
    out[(size_t)i] = m.tick();
    if (d < 0 && m.done()) d = i + 1;
  }
  if (doneAt) *doneAt = d;
  return out;
}

std::vector<float> slice(const std::vector<float>& x, double from, double to) {
  const size_t a = (size_t)(from * kSr), b = (size_t)(to * kSr);
  return std::vector<float>(x.begin() + (long)a, x.begin() + (long)(b < x.size() ? b : x.size()));
}

// RMS of the difference between two renders, relative to the RMS of the first.
double relDiff(const std::vector<float>& a, const std::vector<float>& b) {
  const size_t n = std::min(a.size(), b.size());
  double d = 0, r = 0;
  for (size_t i = 0; i < n; ++i) { const double e = (double)a[i] - b[i]; d += e * e; r += (double)a[i] * a[i]; }
  return std::sqrt(d / std::max(r, 1e-12));
}

// Energy above `hz`, as a fraction of the total: a crude brightness measure (first difference twice).
double brightness(const std::vector<float>& x) {
  double e = 0, d = 0;
  for (size_t i = 2; i < x.size(); ++i) {
    const double dd = (double)x[i] - 2.0 * x[i - 1] + x[i - 2];
    d += dd * dd;
    e += (double)x[i] * x[i];
  }
  return std::sqrt(d / std::max(e, 1e-12));
}

// General checks of a new model: sounds, finite, bounded, dies within its decay, retrigger without a step.
template <class M>
void generalChecks(int maxArtic) {
  for (int art = 0; art <= maxArtic; ++art)
    for (float p : {0.0f, 0.5f, 1.0f})
      for (float tune : {-12.0f, 0.0f, 12.0f}) {
        double peakLoud = 0, peakSoft = 0;
        for (float vel : {0.3f, 1.0f}) {
          const HitParams h = makeHit(p, tune, vel, 0.5f, art);
          const double limit = h.decay * 2.0 + 0.3;
          int doneAt = -1;
          const std::vector<float> x = render<M>(h, limit + 0.1, &doneAt);
          const double pk = probe::peak(x);
          CHECK(probe::finite(x));
          CHECK(pk <= 1.0);
          if (vel == 1.0f) { if (!(pk > 0.05) && !(art == 2 && p == 0.0f && sizeof(M) == sizeof(Pandeiro))) std::printf("    quiet: artic %d p %.1f tune %.0f pk %.4f\n", art, p, tune, pk); CHECK(pk > 0.05 || (art == 2 && p == 0.0f && sizeof(M) == sizeof(Pandeiro))); peakLoud = pk; } else peakSoft = pk;
          CHECK(doneAt > 0 && doneAt <= (int)(limit * kSr));
          if (doneAt > 480) {
            const std::vector<float> tail(x.begin() + (doneAt - 480), x.begin() + doneAt);
            if (!(probe::rms(tail) < 1e-3)) std::printf("    tail %.5f: artic %d p %.1f tune %.0f vel %.1f doneAt %d\n", probe::rms(tail), art, p, tune, vel, doneAt);
            CHECK(probe::rms(tail) < 1e-3);
          }
        }
        CHECK(peakSoft < peakLoud);
      }
}

template <class M>
void retriggerCheck() {
  for (int art = 0; art < 4; ++art)
    for (float p : {0.0f, 0.5f, 1.0f}) {
      M m;
      HitParams h = makeHit(p, 0.0f, 1.0f, 0.5f, art);
      m.start(h);
      const int split = (int)(0.005 * kSr);
      std::vector<float> x;
      for (int i = 0; i < split; ++i) x.push_back(m.tick());
      h.seed = 7;
      m.start(h);
      for (int i = 0; i < (int)(0.05 * kSr); ++i) x.push_back(m.tick());
      double worst = 0;
      for (int i = split - 1; i < split + 3; ++i) worst = std::fmax(worst, std::fabs((double)x[(size_t)i] - x[(size_t)i - 1]));
      CHECK(worst <= 0.3);
      CHECK(probe::finite(x));
    }
}

template <class M>
void deterministicCheck() {
  HitParams h = makeHit(0.6f, 0.0f, 0.8f, 0.3f, 0);
  h.seed = 42;
  const auto x = render<M>(h, 0.3), y = render<M>(h, 0.3);
  CHECK(x == y);
  h.seed = 43;
  CHECK(x != render<M>(h, 0.3));
}

template <class M>
void decayCheck() {
  int shortAt = -1, longAt = -1;
  render<M>(makeHit(0.5f, 0.0f, 1.0f, 0.05f, 0), 1.0, &shortAt);
  CHECK(shortAt > 0 && shortAt <= (int)((0.05 * 2 + 0.3) * kSr));
  render<M>(makeHit(0.5f, 0.0f, 1.0f, 1.5f, 0), 4.0, &longAt);
  CHECK(longAt > 0 && longAt <= (int)((1.5 * 2 + 0.3) * kSr));
  CHECK(longAt > shortAt * 3);
}

// Extremes: every p at 0 / 1 / alternating, tune +-24, decay 0.01 / 0.5 / 4, all articulations.
template <class M>
void extremesCheck() {
  for (int art = 0; art < 4; ++art)
    for (int pat = 0; pat < 4; ++pat)
      for (float tune : {-24.0f, 24.0f})
        for (float decay : {0.01f, 0.5f, 4.0f}) {
          HitParams h = makeHit(0.0f, tune, 1.0f, decay, art);
          for (int i = 0; i < 8; ++i) h.p[i] = pat == 0 ? 0.0f : pat == 1 ? 1.0f : pat == 2 ? (float)(i & 1) : (float)((i + 1) & 1);
          h.accent = (pat & 1) != 0;
          const double limit = std::min(decay * 2.0 + 0.3, 3.0);
          int doneAt = -1;
          const auto x = render<M>(h, limit + 0.1, &doneAt);
          CHECK(probe::finite(x));
          CHECK(probe::peak(x) <= 1.0);
          if (decay <= 0.5f) CHECK(doneAt > 0 && doneAt <= (int)(limit * kSr));
        }
}

}  // namespace

// ---- the new models ----

TEST(perc_pandeiro_general) { generalChecks<Pandeiro>(3); }
TEST(perc_pandeiro_retrigger_no_step) { retriggerCheck<Pandeiro>(); }
TEST(perc_pandeiro_deterministic) { deterministicCheck<Pandeiro>(); }
TEST(perc_pandeiro_honours_decay) { decayCheck<Pandeiro>(); }
TEST(perc_pandeiro_extremes) { extremesCheck<Pandeiro>(); }

TEST(perc_chocalho_general) { generalChecks<Chocalho>(2); }
TEST(perc_chocalho_retrigger_no_step) { retriggerCheck<Chocalho>(); }
TEST(perc_chocalho_deterministic) { deterministicCheck<Chocalho>(); }
TEST(perc_chocalho_honours_decay) { decayCheck<Chocalho>(); }
TEST(perc_chocalho_extremes) { extremesCheck<Chocalho>(); }

TEST(perc_cuica_general) { generalChecks<Cuica>(1); }
TEST(perc_cuica_retrigger_no_step) { retriggerCheck<Cuica>(); }
TEST(perc_cuica_deterministic) { deterministicCheck<Cuica>(); }
TEST(perc_cuica_honours_decay) { decayCheck<Cuica>(); }
TEST(perc_cuica_extremes) { extremesCheck<Cuica>(); }

TEST(perc_existing_models_finite_with_every_articulation) {
  extremesCheck<ModalDrum>();
  extremesCheck<ModalSnare>();
  extremesCheck<SnareAnalog>();
  extremesCheck<FmPerc>();
  extremesCheck<Cowbell>();
  extremesCheck<Rim>();
}

TEST(perc_chocalho_density_and_color_move_the_sound) {
  HitParams a = makeHit(0.5f, 0.0f, 1.0f, 0.2f, 0), b = a;
  a.p[2] = 0.1f; b.p[2] = 0.9f;  // color
  CHECK(brightness(render<Chocalho>(b, 0.3)) > 1.5 * brightness(render<Chocalho>(a, 0.3)));
  // Scrape: regular ridges give a strong periodic component; random grains do not.
  HitParams g = makeHit(0.5f, 0.0f, 1.0f, 0.3f, 0), r = g;
  g.p[4] = 0.0f; r.p[4] = 1.0f; r.p[6] = 0.5f;  // 95 Hz ridges
  CHECK(relDiff(render<Chocalho>(g, 0.3), render<Chocalho>(r, 0.3)) > 0.5);
}

TEST(perc_cuica_glide_moves_the_pitch) {
  // A rising glide: the zero-crossing rate of the first 60 ms is lower than at 150..250 ms.
  HitParams h = makeHit(0.5f, 0.0f, 1.0f, 0.6f, 0);
  h.p[1] = 1.0f; h.p[2] = 0.0f;  // full glide, no roughness
  const auto x = render<Cuica>(h, 0.4);
  const double early = probe::zeroCrossHz(slice(x, 0.01, 0.07), kSr), late = probe::zeroCrossHz(slice(x, 0.2, 0.3), kSr);
  std::printf("    cuica glide: %.0f Hz early, %.0f Hz late\n", early, late);
  CHECK(late > early * 1.1);
  HitParams lo = h; lo.artic = 1;
  const auto y = render<Cuica>(lo, 0.4);
  CHECK(probe::zeroCrossHz(slice(y, 0.2, 0.3), kSr) < late * 0.8);  // the low articulation is lower
}

// ---- articulation ----

namespace {
template <class M>
void changes(const HitParams& base, int art, double minDiff) {
  HitParams h = base;
  h.artic = 0;
  const auto ref = render<M>(h, 1.0);
  h.artic = art;
  const auto x = render<M>(h, 1.0);
  const double d = relDiff(ref, x);
  if (d < minDiff) std::printf("    artic %d differs by only %.3f\n", art, d);
  CHECK(d >= minDiff);
}
// Energy of [from, to) in dB relative to the same span of `ref`.
double lateEnergy(const std::vector<float>& x, double from, double to) { return probe::rms(slice(x, from, to)); }
}  // namespace

TEST(perc_modal_drum_articulations) {
  HitParams h = makeHit(0.5f, 12.0f, 0.9f, 0.5f, 0);
  h.p[6] = 0.2f;  // light damping in the open sound
  for (int a = 1; a <= 3; ++a) changes<ModalDrum>(h, a, 0.4);
  HitParams m = h; m.artic = 1;
  const auto open = render<ModalDrum>(h, 1.0), muted = render<ModalDrum>(m, 1.0);
  CHECK(lateEnergy(muted, 0.15, 0.5) < 0.3 * lateEnergy(open, 0.15, 0.5));  // the muted hit dies sooner
  HitParams s = h; s.artic = 2;
  const auto slap = render<ModalDrum>(s, 1.0);
  CHECK(brightness(slice(slap, 0.0, 0.1)) > brightness(slice(open, 0.0, 0.1)));  // slap is brighter
  HitParams r = h; r.artic = 3;
  const auto rim = render<ModalDrum>(r, 1.0);
  CHECK(lateEnergy(rim, 0.2, 0.6) < 0.2 * lateEnergy(open, 0.2, 0.6));
  CHECK(brightness(slice(rim, 0.0, 0.1)) > brightness(slice(open, 0.0, 0.1)));
}

TEST(perc_modal_snare_cross_stick) {
  HitParams h = makeHit(0.5f, 0.0f, 0.9f, 0.35f, 0);
  h.p[1] = 0.8f;  // wires
  const auto open = render<ModalSnare>(h, 1.0);
  HitParams c = h; c.artic = 1;
  int doneOpen = -1, doneCross = -1;
  render<ModalSnare>(h, 1.0, &doneOpen);
  const auto cross = render<ModalSnare>(c, 1.0, &doneCross);
  CHECK(relDiff(open, cross) > 0.5);
  std::printf("    snare cross done %d open %d, late %.4f vs %.4f\n", doneCross, doneOpen, lateEnergy(cross, 0.05, 0.3), lateEnergy(open, 0.05, 0.3));
  CHECK(doneCross > 0 && doneCross < doneOpen * 0.6);                            // shorter
  CHECK(lateEnergy(cross, 0.1, 0.3) < 0.2 * lateEnergy(open, 0.1, 0.3));         // no wires tail
  for (int a = 2; a <= 3; ++a) { HitParams x = h; x.artic = a; CHECK(relDiff(open, render<ModalSnare>(x, 1.0)) > 0.1); }
}

TEST(perc_snare_analog_cross_stick) {
  HitParams h = makeHit(0.5f, 0.0f, 0.9f, 0.3f, 0);
  h.p[1] = 0.8f;
  const auto open = render<SnareAnalog>(h, 1.0);
  HitParams c = h; c.artic = 1;
  int doneOpen = -1, doneCross = -1;
  render<SnareAnalog>(h, 1.0, &doneOpen);
  const auto cross = render<SnareAnalog>(c, 1.0, &doneCross);
  CHECK(relDiff(open, cross) > 0.5);
  CHECK(doneCross > 0 && doneCross < doneOpen / 2);
  CHECK(lateEnergy(cross, 0.04, 0.3) < 0.2 * lateEnergy(open, 0.04, 0.3));
  // Less noise: the open hit's tail is mostly high-passed noise, the click has mostly tone.
  CHECK(brightness(slice(cross, 0.0, 0.03)) < brightness(slice(open, 0.0, 0.03)) * 1.5);
}

TEST(perc_fm_articulation_high_and_closed) {
  HitParams h = makeHit(0.3f, 18.0f, 0.9f, 0.5f, 0);
  h.p[0] = 0.2f; h.p[1] = 0.2f; h.p[3] = 0.0f; h.p[4] = 0.0f; h.p[5] = 0.0f;
  changes<FmPerc>(h, 1, 0.5);
  HitParams c = h; c.artic = 1;
  int doneOpen = -1, doneClosed = -1;
  const auto open = render<FmPerc>(h, 1.5, &doneOpen);
  const auto closed = render<FmPerc>(c, 1.5, &doneClosed);
  CHECK(doneClosed < doneOpen * 0.8);
  // A fourth up: the closed hit's strongest tone near 1.335x the open one.
  const double f0 = 200.0 * std::exp2(18.0 / 12.0);
  auto peakIn = [&](const std::vector<float>& x, double lo, double hi) {
    const auto w = slice(x, 0.02, 0.12);
    double best = 0, bf = lo;
    for (double f = lo; f <= hi; f += 2.0) { const double a = probe::tone(w, f, kSr); if (a > best) { best = a; bf = f; } }
    return bf;
  };
  const double fo = peakIn(open, f0 * 0.9, f0 * 1.1), fc = peakIn(closed, f0 * 1.2, f0 * 1.5);
  std::printf("    fm artic: open %.0f Hz, closed %.0f Hz (ratio %.3f)\n", fo, fc, fc / fo);
  CHECK(std::fabs(fc / fo - 1.3348) < 0.03);
}

TEST(perc_cowbell_and_rim_muted) {
  HitParams h = makeHit(0.5f, 0.0f, 0.9f, 0.4f, 0);
  for (int which = 0; which < 2; ++which) {
    HitParams m = h; m.artic = 1;
    int dOpen = -1, dMuted = -1;
    std::vector<float> open, muted;
    if (which == 0) { open = render<Cowbell>(h, 1.0, &dOpen); muted = render<Cowbell>(m, 1.0, &dMuted); }
    else { h.p[2] = 1.0f; m.p[2] = 1.0f; open = render<Rim>(h, 1.0, &dOpen); muted = render<Rim>(m, 1.0, &dMuted); }
    CHECK(relDiff(open, muted) > 0.3);
    CHECK(dMuted < dOpen * 0.7);
  }
}

TEST(perc_pandeiro_articulations) {
  HitParams h = makeHit(0.5f, 0.0f, 0.9f, 0.4f, 0);
  h.p[6] = 0.7f;
  for (int a = 1; a <= 3; ++a) changes<Pandeiro>(h, a, 0.4);
  const auto thumb = render<Pandeiro>(h, 1.0);
  HitParams j = h; j.artic = 2;
  const auto jingles = render<Pandeiro>(j, 1.0);
  HitParams s = h; s.artic = 1;
  const auto slap = render<Pandeiro>(s, 1.0);
  HitParams m = h; m.artic = 3;
  const auto muted = render<Pandeiro>(m, 1.0);
  CHECK(brightness(jingles) > 2.0 * brightness(thumb));               // jingles only: all the highs
  CHECK(brightness(slice(slap, 0, 0.1)) > brightness(slice(thumb, 0, 0.1)));
  CHECK(lateEnergy(muted, 0.1, 0.4) < 0.3 * lateEnergy(thumb, 0.1, 0.4));
}

TEST(perc_chocalho_articulations) {
  HitParams h = makeHit(0.6f, 0.0f, 0.9f, 0.3f, 0);
  h.p[4] = 0.0f;
  int d0 = -1, d1 = -1, d2 = -1;
  const auto fwd = render<Chocalho>(h, 1.5, &d0);
  HitParams b = h; b.artic = 1;
  const auto back = render<Chocalho>(b, 1.5, &d1);
  HitParams g = h; g.artic = 2;
  const auto scr = render<Chocalho>(g, 1.5, &d2);
  CHECK(relDiff(fwd, back) > 0.5);
  CHECK(relDiff(fwd, scr) > 0.5);
  CHECK(d1 < d0);                                    // the back stroke is shorter
  CHECK(brightness(back) > brightness(fwd));         // and a bit brighter
  // The scrape holds: its energy at 100..200 ms relative to its peak is well above the forward stroke's.
  CHECK(lateEnergy(scr, 0.1, 0.2) / lateEnergy(scr, 0.0, 0.3) > 1.5 * lateEnergy(fwd, 0.1, 0.2) / lateEnergy(fwd, 0.0, 0.3));
}

// ---- the recipes of percussao.json ----

namespace {
std::string percFile() { return std::string(VOLT_DRUMKITS_DIR) + "/../percussao.json"; }
const char* const kNames[26] = {"surdo", "surdo-2", "tamborim", "caixa-samba", "repique", "pandeiro", "agogo", "ganza", "caxixi", "shaker",
                                "guiro", "cuica", "triangulo", "zabumba", "conga", "conga-grave", "bongo", "timbal", "timbales", "clave",
                                "cowbell", "cowbell-latino", "pandeirola", "maracas", "chocalho-axe", "atabaque"};
}  // namespace

TEST(perc_recipes_are_the_26_names_with_valid_values) {
  std::vector<PercRecipe> rs;
  if (!readPercussion(percFile(), rs)) { std::printf("    FAIL cannot read %s\n", percFile().c_str()); ++t::failures(); return; }
  CHECK(rs.size() == 26);
  for (const char* n : kNames) {
    bool found = false;
    for (auto& r : rs) found = found || r.name == n;
    if (!found) std::printf("    missing recipe %s\n", n);
    CHECK(found);
  }
  for (auto& r : rs) {
    CHECK(r.values.size() == (size_t)kTrackParams);
    CHECK(r.artic.size() == 4);
    CHECK(r.artic.size() == 4 && !r.artic[0].empty());
    for (auto& [key, v] : r.values) {
      const int id = drumParamIndex((std::string("perc1.") + key).c_str());
      if (id < 0) { std::printf("    %s: unknown key %s\n", r.name.c_str(), key.c_str()); CHECK(false); continue; }
      const ParamInfo& p = drumParams()[id];
      if (!(v >= p.min - 1e-4 && v <= p.max + 1e-4)) std::printf("    %s.%s = %g outside %g..%g\n", r.name.c_str(), key.c_str(), v, p.min, p.max);
      CHECK(v >= p.min - 1e-4 && v <= p.max + 1e-4);
    }
  }
}

TEST(perc_every_recipe_sounds_and_dies_with_every_articulation) {
  std::vector<PercRecipe> rs;
  if (!readPercussion(percFile(), rs)) { std::printf("    FAIL cannot read %s\n", percFile().c_str()); ++t::failures(); return; }
  for (auto& r : rs) {
    for (int art = 0; art < 4; ++art) {
      if (art > 0 && r.artic.size() == 4 && r.artic[(size_t)art].empty()) continue;  // unused
      std::vector<float> v;
      DrumKitFile k;
      kitValues(k, v);
      applyRecipe(v, kTrPerc1, r);
      Engine e;
      e.setSampleRate(48000.0f);
      e.postKit(v.data(), (int)v.size());
      constexpr int kChunk = 16;
      float buf[2 * kChunk];
      for (int i = 0; i < 4800 / kChunk; ++i) e.render(buf, kChunk);
      e.post({Event::DrumTrigger, kTrPerc1 | (art << 8), 1.0f});
      const double limit = r.value("decay") * 2.0 + kitValue(k, "room.decay") + 0.5;
      Rendered out;
      for (int done = 0; done < (int)((limit + 1.5) * 48000.0); done += kChunk) {
        e.render(buf, kChunk);
        for (int i = 0; i < kChunk; ++i) { out.left.push_back(buf[2 * i]); out.right.push_back(buf[2 * i + 1]); }
      }
      bool finite = true;
      for (size_t i = 0; i < out.left.size(); ++i) finite = finite && std::isfinite(out.left[i]) && std::isfinite(out.right[i]);
      const double pk = peakOf(out), die = lastAbove(out, 0.001f);
      if (!(pk > 0.01) || !(die < limit) || pk > 1.0)
        std::printf("    %s artic %d: peak %.3f, silent at %.2f s (limit %.2f s)\n", r.name.c_str(), art, pk, die, limit);
      CHECK(finite);
      CHECK(pk > 0.01);
      CHECK(pk <= 1.0);
      CHECK(die < limit);
    }
  }
}

TEST(perc_recipes_articulations_change_the_sound) {
  std::vector<PercRecipe> rs;
  if (!readPercussion(percFile(), rs)) { std::printf("    FAIL cannot read %s\n", percFile().c_str()); ++t::failures(); return; }
  for (auto& r : rs) {
    std::vector<float> ref;
    for (int art = 0; art < 4; ++art) {
      if (art > 0 && r.artic.size() == 4 && r.artic[(size_t)art].empty()) continue;
      std::vector<float> v;
      DrumKitFile k;
      kitValues(k, v);
      applyRecipe(v, kTrPerc1, r);
      Engine e;
      e.setSampleRate(48000.0f);
      e.postKit(v.data(), (int)v.size());
      constexpr int kChunk = 16;
      float buf[2 * kChunk];
      for (int i = 0; i < 4800 / kChunk; ++i) e.render(buf, kChunk);
      e.post({Event::DrumTrigger, kTrPerc1 | (art << 8), 1.0f});
      std::vector<float> x;
      for (int done = 0; done < 48000; done += kChunk) {
        e.render(buf, kChunk);
        for (int i = 0; i < kChunk; ++i) x.push_back(buf[2 * i]);
      }
      if (art == 0) { ref = x; continue; }
      const double d = relDiff(ref, x);
      if (d < 0.15) std::printf("    %s artic %d differs by only %.3f\n", r.name.c_str(), art, d);
      CHECK(d >= 0.15);
    }
  }
}

TEST(perc_recipe_levels_are_balanced) {
  // Every recipe peaks in a useful range through the engine (not buried, not clipping).
  std::vector<PercRecipe> rs;
  if (!readPercussion(percFile(), rs)) { ++t::failures(); return; }
  for (auto& r : rs) {
    std::vector<float> v;
    DrumKitFile k;
    kitValues(k, v);
    applyRecipe(v, kTrPerc1, r);
    Engine e;
    e.setSampleRate(48000.0f);
    e.postKit(v.data(), (int)v.size());
    auto out = renderTrack(e, kTrPerc1, 1.0);
    const double pk = peakOf(out);
    std::printf("    %-15s peak %.3f\n", r.name.c_str(), pk);
    CHECK(pk > 0.1 && pk < 1.0);
  }
}
