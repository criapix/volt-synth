#include "drums/pattern.h"
#include "drums/drum_params.h"

namespace volt::drums {

namespace {
int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
}  // namespace

bool decodePattern(const int32_t* d, int n, Pattern& out) {
  if (!d || n < kPatternHeaderInts || (d[0] != 1 && d[0] != 2)) return false;
  const int stepInts = d[0] == 1 ? kStepIntsV1 : kStepInts;
  const int trackInts = kTrackHeaderInts + kMaxSteps * stepInts;
  const int tracks = clampi(d[4], 0, kMaxPatternTracks);
  if (n < kPatternHeaderInts + tracks * trackInts) return false;
  out.length = (uint8_t)clampi(d[1], 1, kMaxSteps);
  out.stepsPerBeat = d[2] == 3 ? 3 : 4;
  out.swing = (uint8_t)clampi(d[3], 50, 75);
  out.trackCount = (uint8_t)tracks;
  for (int t = 0; t < tracks; ++t) {
    const int32_t* h = d + kPatternHeaderInts + t * trackInts;
    PatternTrack& tr = out.tracks[t];
    const bool known = h[0] == kDrumTrack;
    tr.kind = kDrumTrack;
    tr.voice = (uint8_t)clampi(h[1], 0, kTracks - 1);
    tr.note = (uint8_t)clampi(h[2], 0, 127);
    tr.length = (uint8_t)clampi(h[3], 1, kMaxSteps);
    tr.mute = h[4] != 0;
    tr.solo = h[5] != 0;
    for (int s = 0; s < kMaxSteps; ++s) {
      const int32_t* v = h + kTrackHeaderInts + s * stepInts;
      Step& st = tr.steps[s];
      st.on = known && v[0] != 0;
      st.velocity = (uint8_t)clampi(v[1], 1, 127);
      st.accent = v[2] != 0;
      st.ratchet = (uint8_t)clampi(v[3], 1, 4);
      st.flam = v[4] != 0;
      st.probability = (uint8_t)clampi(v[5], 0, 100);
      st.micro = (int8_t)clampi(v[6], -50, 50);
      st.artic = stepInts > 7 ? (uint8_t)clampi(v[7], 0, 3) : 0;
    }
  }
  return true;
}

int encodePattern(const Pattern& p, int32_t* out) {
  out[0] = kPatternVersion; out[1] = p.length; out[2] = p.stepsPerBeat; out[3] = p.swing; out[4] = p.trackCount;
  for (int t = 0; t < p.trackCount; ++t) {
    int32_t* h = out + kPatternHeaderInts + t * kTrackInts;
    const PatternTrack& tr = p.tracks[t];
    h[0] = tr.kind; h[1] = tr.voice; h[2] = tr.note; h[3] = tr.length; h[4] = tr.mute; h[5] = tr.solo;
    for (int s = 0; s < kMaxSteps; ++s) {
      int32_t* v = h + kTrackHeaderInts + s * kStepInts;
      const Step& st = tr.steps[s];
      v[0] = st.on; v[1] = st.velocity; v[2] = st.accent; v[3] = st.ratchet; v[4] = st.flam; v[5] = st.probability; v[6] = st.micro; v[7] = st.artic;
    }
  }
  return patternInts(p.trackCount);
}

}  // namespace volt::drums
