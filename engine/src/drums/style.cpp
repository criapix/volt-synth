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

bool decodeStyle(const int32_t* d, int n, Style& out) {
  if (!d || n < kStyleHeaderInts || d[0] != kStyleVersion || d[2] != kParts) return false;
  // Validate every part before touching `out`.
  int at = kStyleHeaderInts;
  for (int p = 0; p < kParts; ++p) {
    if (at >= n) return false;
    const int len = d[at];
    if (len < 0 || at + 1 + len > n) return false;
    if (len > 0 && (len < kPatternHeaderInts || (d[at + 1] != 1 && d[at + 1] != 2))) return false;
    at += 1 + len;
  }
  out.barSteps = d[1] < 1 ? 1 : (d[1] > kMaxSteps ? kMaxSteps : d[1]);
  out.serial = d[3];
  at = kStyleHeaderInts;
  for (int p = 0; p < kParts; ++p) {
    const int len = d[at];
    if (len > 0 && decodePattern(d + at + 1, len, out.parts[p])) {
      out.has[p] = patternHasSteps(out.parts[p]);
    } else {
      out.parts[p] = Pattern{};
      out.has[p] = false;
    }
    at += 1 + len;
  }
  return true;
}

int styleInts(const Style& s) {
  int n = kStyleHeaderInts;
  for (int p = 0; p < kParts; ++p) n += 1 + (s.has[p] ? patternInts(s.parts[p].trackCount) : 0);
  return n;
}

int encodeStyle(const Style& s, int32_t* out) {
  out[0] = kStyleVersion; out[1] = s.barSteps; out[2] = kParts; out[3] = s.serial;
  int at = kStyleHeaderInts;
  for (int p = 0; p < kParts; ++p) {
    if (!s.has[p]) { out[at++] = 0; continue; }
    const int len = encodePattern(s.parts[p], out + at + 1);
    out[at] = len;
    at += 1 + len;
  }
  return at;
}

}  // namespace volt::drums
