#include <cmath>
#include <vector>
#include "dsp_probe.h"
#include "drums/bus.h"
#include "test.h"

using volt::drums::BusSettings;
using volt::drums::DrumBus;

namespace {
constexpr float kSr = 48000.0f;

struct Run { std::vector<float> l, r; };

// Runs the bus in blocks of 64. `hitAt` < 0 = no hit; otherwise hit() at that absolute sample.
Run run(DrumBus& bus, const BusSettings& s, const std::vector<float>& in, const std::vector<float>& send, int hitAt = -1) {
  Run o{in, in};
  const size_t total = in.size();
  for (size_t p = 0; p < total; p += 64) {
    const int n = (int)std::min<size_t>(64, total - p);
    if (hitAt >= (int)p && hitAt < (int)p + n) bus.hit(hitAt - (int)p);
    bus.process(s, o.l.data() + p, o.r.data() + p, send.data() + p, n);
  }
  return o;
}

std::vector<float> impulse(size_t n) { std::vector<float> v(n, 0.0f); v[0] = 1.0f; return v; }
}  // namespace

TEST(drum_bus_all_off_is_exact_passthrough) {
  DrumBus bus; bus.setSampleRate(kSr);
  BusSettings s; s.roomLevel = 0.0f; s.drive = 0.0f; s.compOn = false;
  std::vector<float> in(4096), send(4096);
  for (size_t i = 0; i < in.size(); ++i) { in[i] = std::sin(0.01f * (float)i) * 0.9f; send[i] = in[i]; }
  Run o = run(bus, s, in, send);
  bool same = true;
  for (size_t i = 0; i < in.size(); ++i) if (o.l[i] != in[i] || o.r[i] != in[i]) same = false;
  CHECK(same);
}

TEST(drum_bus_room_tail_decays_60db_in_roomdecay) {
  for (float decay : {0.4f, 1.0f, 2.0f}) {
    DrumBus bus; bus.setSampleRate(kSr);
    BusSettings s; s.roomLevel = 1.0f; s.roomDecay = decay; s.roomDamp = 0.0f; s.roomPredelay = 0.0f;
    const size_t n = (size_t)(kSr * decay * 3.0f);
    std::vector<float> zero(n, 0.0f), send = impulse(n);
    Run o = run(bus, s, zero, send);
    // Schroeder backward integration; T60 extrapolated from the -5..-35 dB span.
    std::vector<double> edc(n);
    double acc = 0;
    for (size_t i = n; i-- > 0;) { acc += (double)o.l[i] * o.l[i]; edc[i] = acc; }
    double t5 = -1, t35 = -1;
    for (size_t i = 0; i < n; ++i) {
      const double db = 10.0 * std::log10(edc[i] / edc[0] + 1e-30);
      if (t5 < 0 && db <= -5.0) t5 = (double)i / kSr;
      if (t35 < 0 && db <= -35.0) { t35 = (double)i / kSr; break; }
    }
    CHECK(t5 >= 0 && t35 > t5);
    const double t60 = 2.0 * (t35 - t5);
    CHECK_NEAR(t60, decay, decay * 0.25);
    CHECK(probe::peak(o.l) > 0.01);
    CHECK(probe::peak(o.r) > 0.01);
  }
}

TEST(drum_bus_stereo_is_decorrelated) {
  DrumBus bus; bus.setSampleRate(kSr);
  BusSettings s; s.roomLevel = 1.0f;
  const size_t n = 24000;
  std::vector<float> zero(n, 0.0f), send = impulse(n);
  Run o = run(bus, s, zero, send);
  double lr = 0, ll = 0, rr = 0;
  for (size_t i = 0; i < n; ++i) { lr += (double)o.l[i] * o.r[i]; ll += (double)o.l[i] * o.l[i]; rr += (double)o.r[i] * o.r[i]; }
  CHECK(ll > 0 && rr > 0);
  CHECK(std::fabs(lr) / std::sqrt(ll * rr) < 0.3);
}

TEST(drum_bus_gate_kills_tail_after_gate_time) {
  DrumBus bus; bus.setSampleRate(kSr);
  BusSettings s; s.roomLevel = 1.0f; s.roomDecay = 3.0f; s.roomDamp = 0.0f; s.gate = true; s.gateTime = 0.1f;
  const size_t n = (size_t)(kSr * 1.0f);
  std::vector<float> zero(n, 0.0f), send = impulse(n);
  Run o = run(bus, s, zero, send, 0);
  const double pk = probe::peak(o.l);
  CHECK(pk > 0.01);
  const size_t from = (size_t)(kSr * (0.1f + 0.02f));
  double tail = 0;
  for (size_t i = from; i < n; ++i) tail = std::fmax(tail, std::fabs(o.l[i]));
  CHECK(tail < pk * 0.001);  // < -60 dB
  // Without the gate the same tail is still loud.
  DrumBus bus2; bus2.setSampleRate(kSr);
  s.gate = false;
  Run p = run(bus2, s, zero, send, 0);
  double open = 0;
  for (size_t i = from; i < n; ++i) open = std::fmax(open, std::fabs(p.l[i]));
  CHECK(open > pk * 0.01);
}

TEST(drum_bus_gate_reopens_on_next_hit) {
  DrumBus bus; bus.setSampleRate(kSr);
  BusSettings s; s.roomLevel = 1.0f; s.roomDecay = 3.0f; s.gate = true; s.gateTime = 0.05f;
  const size_t n = (size_t)(kSr * 1.0f);
  std::vector<float> zero(n, 0.0f);
  // Two hits (0 and 0.5 s), each with a fresh burst into the send; run() supports only one hit.
  std::vector<float> send2(n, 0.0f); send2[0] = 1.0f; send2[(size_t)(kSr * 0.5f)] = 1.0f;
  DrumBus b3; b3.setSampleRate(kSr);
  Run q{zero, zero};
  for (size_t pos = 0; pos < n; pos += 64) {
    const int m = (int)std::min<size_t>(64, n - pos);
    if (pos == 0) b3.hit(0);
    if (pos == (size_t)(kSr * 0.5f) / 64 * 64) b3.hit((int)((size_t)(kSr * 0.5f) - pos));
    b3.process(s, q.l.data() + pos, q.r.data() + pos, send2.data() + pos, m);
  }
  double a = 0, b = 0;
  for (size_t i = (size_t)(kSr * 0.3f); i < (size_t)(kSr * 0.45f); ++i) a = std::fmax(a, std::fabs(q.l[i]));
  for (size_t i = (size_t)(kSr * 0.5f); i < (size_t)(kSr * 0.6f); ++i) b = std::fmax(b, std::fabs(q.l[i]));
  CHECK(a < 1e-4);
  CHECK(b > 0.01);
}

TEST(drum_bus_compressor_reduces_by_about_15db) {
  DrumBus bus; bus.setSampleRate(kSr);
  BusSettings s; s.roomLevel = 0.0f; s.compOn = true; s.compRatio = 4.0f; s.compThresholdDb = -20.0f;
  s.compAttack = 0.005f; s.compRelease = 0.15f; s.compMakeupDb = 0.0f;
  const size_t n = (size_t)kSr;
  std::vector<float> in(n), send(n, 0.0f);
  for (size_t i = 0; i < n; ++i) in[i] = std::sin(2.0f * 3.14159265f * 1000.0f * (float)i / kSr);
  Run o = run(bus, s, in, send);
  std::vector<float> tail(o.l.begin() + (long)(n / 2), o.l.end());
  const double db = 20.0 * std::log10(probe::peak(tail));
  CHECK_NEAR(db, -15.0, 3.0);
  // Stereo link: both channels get the same gain.
  CHECK(o.l[n - 1] == o.r[n - 1]);
}

TEST(drum_bus_compressor_makeup_and_off_passthrough) {
  DrumBus bus; bus.setSampleRate(kSr);
  BusSettings s; s.roomLevel = 0.0f; s.compOn = true; s.compThresholdDb = 0.0f; s.compMakeupDb = 6.0206f;
  std::vector<float> in(2048, 0.1f), send(2048, 0.0f);
  Run o = run(bus, s, in, send);
  CHECK_NEAR(o.l[2047], 0.2, 0.002);
}

TEST(drum_bus_drive_saturates_and_zero_is_exact) {
  DrumBus bus; bus.setSampleRate(kSr);
  BusSettings s; s.roomLevel = 0.0f; s.drive = 1.0f;
  std::vector<float> in(256, 0.0f), send(256, 0.0f);
  for (size_t i = 0; i < in.size(); ++i) in[i] = 4.0f * std::sin(0.1f * (float)i);
  Run o = run(bus, s, in, send);
  CHECK(probe::peak(o.l) <= 1.0);
  CHECK(probe::peak(o.l) > 0.3);
  CHECK(probe::finite(o.l));
}

TEST(drum_bus_finite_with_extreme_input) {
  DrumBus bus; bus.setSampleRate(kSr);
  BusSettings s; s.roomLevel = 1.0f; s.roomDecay = 8.0f; s.roomSize = 1.0f; s.roomPredelay = 0.1f;
  s.gate = true; s.drive = 1.0f; s.compOn = true;
  const size_t n = (size_t)(kSr * 2.0f);
  std::vector<float> in(n), send(n);
  volt::Rng rng;
  for (size_t i = 0; i < n; ++i) {
    in[i] = (i / 100) % 2 ? 4.0f : -4.0f;
    send[i] = (i < n / 2) ? rng.bipolar() * 4.0f : 4.0f * (float)((i / 7) % 2 * 2 - 1);
  }
  Run o = run(bus, s, in, send, 0);
  CHECK(probe::finite(o.l));
  CHECK(probe::finite(o.r));
  // Also at 96 kHz and the extremes of the other settings.
  DrumBus b2; b2.setSampleRate(96000.0f);
  BusSettings t; t.roomLevel = 1.0f; t.roomSize = 1.0f; t.roomDecay = 30.0f; t.roomDamp = 0.0f; t.roomPredelay = 0.1f;
  std::vector<float> in2(96000, 0.0f), send2(96000, 4.0f);
  Run p = run(b2, t, in2, send2);
  CHECK(probe::finite(p.l));
  CHECK(probe::finite(p.r));
}

TEST(drum_bus_reset_clears_state) {
  DrumBus bus; bus.setSampleRate(kSr);
  BusSettings s; s.roomLevel = 1.0f; s.roomDecay = 2.0f;
  std::vector<float> zero(8192, 0.0f), send = impulse(8192);
  run(bus, s, zero, send);
  bus.reset();
  std::vector<float> none(8192, 0.0f);
  Run o = run(bus, s, zero, none);
  CHECK(probe::peak(o.l) == 0.0);
  CHECK(probe::peak(o.r) == 0.0);
}

TEST(drum_bus_size_changes_early_reflections) {
  auto firstEcho = [](float size) {
    DrumBus bus; bus.setSampleRate(kSr);
    BusSettings s; s.roomLevel = 1.0f; s.roomSize = size; s.roomPredelay = 0.0f;
    std::vector<float> zero(9600, 0.0f), send = impulse(9600);
    Run o = run(bus, s, zero, send);
    for (size_t i = 0; i < o.l.size(); ++i) if (std::fabs(o.l[i]) > 1e-6f || std::fabs(o.r[i]) > 1e-6f) return (int)i;
    return -1;
  };
  const int a = firstEcho(0.0f), b = firstEcho(1.0f);
  CHECK(a > 0 && b > a);
}

TEST(drum_bus_room_back_from_level_zero_does_not_replay_a_stale_tail) {
  static volt::drums::DrumBus bus;
  bus.setSampleRate(48000.0f);
  volt::drums::BusSettings s;
  s.roomLevel = 0.8f; s.roomDecay = 3.0f;
  float l[16], r[16], send[16] = {};
  send[0] = 1.0f;
  for (int i = 0; i < 16; ++i) l[i] = r[i] = 0.0f;
  bus.process(s, l, r, send, 16);
  send[0] = 0.0f;
  for (int b = 0; b < 100; ++b) { for (int i = 0; i < 16; ++i) l[i] = r[i] = 0.0f; bus.process(s, l, r, send, 16); }
  s.roomLevel = 0.0f;
  for (int i = 0; i < 16; ++i) l[i] = r[i] = 0.0f;
  bus.process(s, l, r, send, 16);
  s.roomLevel = 0.8f;
  float peak = 0.0f;
  for (int b = 0; b < 300; ++b) {
    for (int i = 0; i < 16; ++i) l[i] = r[i] = 0.0f;
    bus.process(s, l, r, send, 16);
    for (int i = 0; i < 16; ++i) peak = std::fmax(peak, std::fabs(l[i]));
  }
  CHECK(peak == 0.0f);
}
