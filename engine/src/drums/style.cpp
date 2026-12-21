#include "drums/style.h"

namespace volt::drums {

bool patternHasSteps(const Pattern& p) {
  for (int t = 0; t < p.trackCount && t < kMaxPatternTracks; ++t) {
    const PatternTrack& tr = p.tracks[t];
    const int len = tr.length < 1 ? 1 : (tr.length > kMaxSteps ? kMaxSteps : tr.length);
    for (int s = 0; s < len; ++s)
      if (tr.steps[s].on) return true;
  }
  return false;
}

namespace {

int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void decodeTonal(const int32_t* d, TonalTrack& t) {
  t.length = (uint8_t)clampi(d[0], 0, kMaxSteps);
  for (int s = 0; s < kMaxSteps; ++s) {
    const int32_t* q = d + 1 + s * kTonalStepInts;
    TonalStep& st = t.steps[s];
    st.kind = (uint8_t)(q[0] >= kTonRest && q[0] <= kTonApproachDown ? q[0] : kTonRest);
    st.velocity = (uint8_t)clampi(q[1], 1, 127);
    st.degree = (uint8_t)clampi(q[2], 0, 9);
  }
}

}  // namespace

bool decodeStyle(const int32_t* d, int n, Style& out) {
  if (!d || n < kStyleHeaderInts || (d[0] != 1 && d[0] != 2) || d[2] != kParts) return false;
  const bool v2 = d[0] == 2;
  const int header = v2 ? kStyleHeaderIntsV2 : kStyleHeaderInts;
  if (n < header) return false;
  // Validate every part before touching `out`.
  int at = header;
  for (int p = 0; p < kParts; ++p) {
    if (at >= n) return false;
    const int len = d[at];
    if (len < 0 || at + 1 + len > n) return false;
    if (len > 0 && (len < kPatternHeaderInts || (d[at + 1] != 1 && d[at + 1] != 2))) return false;
    at += 1 + len;
    if (v2) {
      if (at >= n) return false;
      const int t = d[at];
      if ((t != 0 && t != kLayers * kTonalTrackInts) || at + 1 + t > n) return false;
      at += 1 + t;
    }
  }
  out.barSteps = clampi(d[1], 1, kMaxSteps);
  out.serial = d[3];
  out.changeMask = v2 ? (d[4] & 0xffff) : 0;
  out.sevenths = v2 ? (d[5] & 1) != 0 : false;
  at = header;
  for (int p = 0; p < kParts; ++p) {
    const int len = d[at];
    if (len > 0 && decodePattern(d + at + 1, len, out.parts[p])) {
      out.has[p] = patternHasSteps(out.parts[p]);
    } else {
      out.parts[p] = Pattern{};
      out.has[p] = false;
    }
    at += 1 + len;
    const int t = v2 ? d[at] : 0;
    for (int l = 0; l < kLayers; ++l) {
      if (t > 0) decodeTonal(d + at + 1 + l * kTonalTrackInts, out.tonal[p][l]);
      else out.tonal[p][l] = TonalTrack{};
    }
    if (v2) at += 1 + t;
  }
  return true;
}

namespace {
bool hasTonal(const Style& s, int p) {
  for (int l = 0; l < kLayers; ++l) if (s.tonal[p][l].length > 0) return true;
  return false;
}
}  // namespace

int styleInts(const Style& s) {
  int n = kStyleHeaderIntsV2;
  for (int p = 0; p < kParts; ++p) {
    n += 1 + (s.has[p] ? patternInts(s.parts[p].trackCount) : 0);
    n += 1 + (hasTonal(s, p) ? kLayers * kTonalTrackInts : 0);
  }
  return n;
}

int encodeStyle(const Style& s, int32_t* out) {
  out[0] = kStyleVersion; out[1] = s.barSteps; out[2] = kParts; out[3] = s.serial;
  out[4] = s.changeMask; out[5] = s.sevenths ? 1 : 0;
  int at = kStyleHeaderIntsV2;
  for (int p = 0; p < kParts; ++p) {
    if (!s.has[p]) out[at++] = 0;
    else {
      const int len = encodePattern(s.parts[p], out + at + 1);
      out[at] = len;
      at += 1 + len;
    }
    if (!hasTonal(s, p)) { out[at++] = 0; continue; }
    out[at++] = kLayers * kTonalTrackInts;
    for (int l = 0; l < kLayers; ++l) {
      const TonalTrack& t = s.tonal[p][l];
      out[at++] = t.length;
      for (int st = 0; st < kMaxSteps; ++st) {
        out[at++] = t.steps[st].kind; out[at++] = t.steps[st].velocity; out[at++] = t.steps[st].degree;
      }
    }
  }
  return at;
}

}  // namespace volt::drums
