#include "governor.h"
#include "test.h"

using namespace volt;

namespace {
// Feeds the same load for `seconds` in 2 ms callbacks; returns the last limit.
int feed(LoadGovernor& g, float load, float seconds, int xruns = 0) {
  int limit = g.limit();
  for (float t = 0; t < seconds; t += 0.002f) limit = g.update(load, xruns, 0.002f);
  return limit;
}
}  // namespace

TEST(governor_keeps_sixteen_voices_under_normal_load) {
  LoadGovernor g;
  CHECK(feed(g, 0.3f, 5.0f) == 16);
}

TEST(governor_drops_four_voices_after_a_quarter_second_of_overload) {
  LoadGovernor g;
  CHECK(feed(g, 0.9f, 0.2f) == 16);
  CHECK(feed(g, 0.9f, 0.1f) == 12);
}

TEST(governor_waits_two_seconds_between_drops_and_stops_at_eight) {
  LoadGovernor g;
  feed(g, 0.9f, 0.3f);
  CHECK(feed(g, 0.9f, 1.5f) == 12);
  CHECK(feed(g, 0.9f, 1.0f) == 8);
  CHECK(feed(g, 0.9f, 10.0f) == 8);
}

TEST(governor_drops_on_an_xrun_only_when_the_load_is_already_high) {
  LoadGovernor g;
  feed(g, 0.2f, 0.1f, 0);
  CHECK(g.update(0.2f, 1, 0.002f) == 16);  // low load: a scheduling hiccup, the buffer tuner's job
  CHECK(g.update(0.6f, 2, 0.002f) == 12);
}

TEST(governor_ignores_an_xrun_counter_that_restarted) {
  LoadGovernor g;
  feed(g, 0.6f, 0.1f, 40);
  CHECK(feed(g, 0.6f, 0.1f, 0) == 16);  // a reopened stream counts from zero again
}

TEST(governor_raises_the_limit_after_ten_quiet_seconds) {
  LoadGovernor g;
  feed(g, 0.9f, 0.3f);
  CHECK(g.limit() == 12);
  CHECK(feed(g, 0.3f, 9.0f) == 12);
  CHECK(feed(g, 0.3f, 1.5f) == 16);
}

TEST(governor_sheds_the_pad_then_the_chord_layer_before_the_synth) {
  LoadGovernor g;
  g.setLayersActive(true);
  CHECK(g.padCap() == 6 && g.chordCap() == 6);
  CHECK(feed(g, 0.9f, 0.3f) == 16);  // first drop: the pad gives way, the synth keeps 16
  CHECK(g.padCap() == 3 && g.chordCap() == 6);
  CHECK(feed(g, 0.9f, 2.3f) == 16);  // second: the chord layer
  CHECK(g.padCap() == 3 && g.chordCap() == 4);
  CHECK(feed(g, 0.9f, 2.3f) == 12);  // only then the main synth
  CHECK(g.padCap() == 3 && g.chordCap() == 4);
}

TEST(governor_restores_the_synth_first_then_the_layers) {
  LoadGovernor g;
  g.setLayersActive(true);
  feed(g, 0.9f, 0.3f); feed(g, 0.9f, 2.3f); feed(g, 0.9f, 2.3f);
  CHECK(g.limit() == 12);
  CHECK(feed(g, 0.3f, 10.5f) == 16);
  CHECK(g.padCap() == 3 && g.chordCap() == 4);
  feed(g, 0.3f, 10.5f);
  CHECK(g.chordCap() == 6 && g.padCap() == 3);
  feed(g, 0.3f, 10.5f);
  CHECK(g.padCap() == 6);
}

TEST(governor_leaves_the_layers_alone_when_none_is_sounding) {
  LoadGovernor g;
  CHECK(feed(g, 0.9f, 0.3f) == 12);  // layers inactive: the synth drops at once, as always
  CHECK(g.padCap() == 6 && g.chordCap() == 6);
}
