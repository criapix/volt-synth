#include "drums/arranger.h"

// The arranger state machine (arranger design 5). The cursor (np_, ns_) is the step next() returns next;
// commands change it (a fill) or set flags that next() resolves at a bar line. Pure logic, no allocation.
namespace volt::drums {

int Arranger::barSteps() const {
  const int b = style_ ? style_->barSteps : 16;
  return b < 1 ? 1 : (b > kMaxSteps ? kMaxSteps : b);
}

int Arranger::partLen(int p) const {
  if (!style_ || p < 0 || p >= kParts) return 1;
  const int l = style_->parts[p].length;
  return l < 1 ? 1 : (l > kMaxSteps ? kMaxSteps : l);
}

int Arranger::pickVariation(int v) const {
  if (!style_) return kPartA;
  const int other = v == kPartA ? kPartB : kPartA;
  if (style_->has[v]) return v;
  if (style_->has[other]) return other;
  return kPartA;  // nothing to play: a blank loop, so the clock still runs
}

void Arranger::setStyle(const Style* s) {
  style_ = s;
  if (!running_ || !s || np_ < 0) return;
  const int len = partLen(np_);
  if (isLoop(np_)) { if (ns_ >= len) ns_ %= len; }
  else if (ns_ > len) ns_ = len;
}

void Arranger::swapStyle(const Style* s) {
  style_ = s;
  if (!running_ || !s) return;
  if (tgt_ >= 0) variation_ = tgt_;  // a fill in progress or a pending change counts as done
  tgt_ = -1;
  variation_ = pickVariation(variation_);
  enter(variation_, 0);
}

void Arranger::forceA() {
  variation_ = kPartA;
  tgt_ = -1;
  if (!running_ || np_ == kPartA) return;
  enter(kPartA, 0);
}

bool Arranger::atBarLine() const { return running_ && np_ >= 0 && (ns_ % barSteps()) == 0; }

void Arranger::start() {
  tgt_ = -1;
  reqIntro_ = reqFinal_ = false;
  part_ = -1;
  step_ = 0;
  if (!style_) { running_ = false; np_ = -1; return; }
  running_ = true;
  const bool intro = (armed_ & 1) != 0 && style_->has[kPartIntro];
  armed_ &= ~1;  // the arm is used up by the start
  if (intro) enter(kPartIntro, 0);
  else { variation_ = pickVariation(variation_); enter(variation_, 0); }
}

void Arranger::stop() {
  running_ = false;
  np_ = -1;
  part_ = -1;
  tgt_ = -1;
  reqIntro_ = reqFinal_ = false;
}

void Arranger::requestVariation(int target) {
  if (!style_ || !style_->has[target]) return;  // an empty part is skipped (an empty B ignores B requests)
  reqIntro_ = reqFinal_ = false;                // choosing a variation cancels a pending INTRO / FINAL
  if (isLoop(np_)) {
    const int fill = fillPart(variation_, target);
    if (style_->has[fill]) {
      // Immediate fill: enter it at the position the bar is at, so the fill sounds like the bar's own continuation.
      tgt_ = target;
      enter(fill, (ns_ % barSteps()) % partLen(fill));
    } else {
      tgt_ = target != variation_ ? target : -1;  // an empty fill: the change waits for the next bar line
    }
  } else {
    tgt_ = target;  // inside a fill only the target changes; in INTRO/FINAL it takes effect at the end (cancelling the ending)
  }
}

void Arranger::command(int cmd, bool playing) {
  if (!style_) return;
  playing = playing && running_;
  switch (cmd) {
    case kCmdIntro:
      if (!playing) {
        if (armed_ & 1) armed_ &= ~1;
        else if (style_->has[kPartIntro]) armed_ |= 1;
      } else if (style_->has[kPartIntro] && np_ != kPartIntro && np_ != kPartFinal) {
        reqIntro_ = true;
        reqFinal_ = false;
      }
      break;
    case kCmdA:
    case kCmdB: {
      const int target = cmd == kCmdA ? kPartA : kPartB;
      if (!playing) { if (style_->has[target]) variation_ = target; }
      else requestVariation(target);
      break;
    }
    case kCmdFill:
      if (playing) requestVariation(variation_);
      break;
    case kCmdFinal:
      if (playing && np_ != kPartFinal) {
        reqFinal_ = true;
        reqIntro_ = false;
      }
      break;
    case kCmdSync:
      if (!playing) armed_ ^= 2; else armed_ &= ~2;
      break;
    default:
      break;
  }
}

ArrStep Arranger::next() {
  if (!running_ || !style_ || np_ < 0) { part_ = -1; return {}; }

  // A once-only part has played out: choose what follows.
  if (!isLoop(np_) && ns_ >= partLen(np_)) {
    if (np_ == kPartFinal && tgt_ < 0) { stop(); return {}; }  // the ending finished (an A/B request would have cancelled it)
    if (tgt_ >= 0) variation_ = tgt_;
    tgt_ = -1;
    variation_ = pickVariation(variation_);
    enter(variation_, 0);
  }

  // A bar line: a pending variation change, then a requested FINAL or INTRO.
  if (ns_ % barSteps() == 0) {
    if (isLoop(np_) && tgt_ >= 0) {
      variation_ = tgt_;
      tgt_ = -1;
      enter(variation_, 0);
    }
    if (reqFinal_ || reqIntro_) {
      const bool fin = reqFinal_;
      reqFinal_ = reqIntro_ = false;
      if (tgt_ >= 0) { variation_ = tgt_; tgt_ = -1; }
      if (fin && !style_->has[kPartFinal]) { stop(); return {}; }  // no ending: stop at the bar line
      if (fin) enter(kPartFinal, 0);
      else if (style_->has[kPartIntro]) enter(kPartIntro, 0);
    }
  }

  ArrStep out{np_, ns_, run_};
  part_ = np_;
  step_ = ns_;
  ++ns_;
  ++run_;
  if (isLoop(np_) && ns_ >= partLen(np_)) ns_ = 0;
  return out;
}

int Arranger::part() const { return running_ ? part_ : -1; }

int Arranger::pending() const {
  if (!running_) return -1;
  if (reqFinal_) return kPartFinal;
  if (reqIntro_) return kPartIntro;
  return tgt_;
}

int Arranger::bar() const { return part_ >= 0 && step_ >= 0 ? step_ / barSteps() : 0; }
int Arranger::variation() const { return variation_; }
int Arranger::armed() const { return armed_; }

int Arranger::fillTarget() const {
  return running_ && (isFill(np_) || isLoop(np_)) ? tgt_ : -1;
}

void Arranger::disarmSync() { armed_ &= ~2; }

}  // namespace volt::drums
