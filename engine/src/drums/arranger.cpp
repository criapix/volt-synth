#include "drums/arranger.h"

// SPINE STUB: plays part A in a loop. The arranger front replaces this file.
namespace volt::drums {

void Arranger::setStyle(const Style* s) { style_ = s; }
void Arranger::command(int, bool) {}
void Arranger::start() { part_ = kPartA; step_ = -1; }
void Arranger::stop() { part_ = -1; pending_ = -1; fillTarget_ = -1; }
ArrStep Arranger::next() {
  if (!style_ || !style_->has[kPartA]) return {};
  const int len = style_->parts[kPartA].length < 1 ? 1 : style_->parts[kPartA].length;
  step_ = (step_ + 1) % len;
  part_ = kPartA;
  return {kPartA, step_};
}
int Arranger::part() const { return part_; }
int Arranger::pending() const { return pending_; }
int Arranger::bar() const { return style_ && style_->barSteps > 0 && step_ >= 0 ? step_ / style_->barSteps : 0; }
int Arranger::variation() const { return variation_; }
int Arranger::armed() const { return armed_; }
int Arranger::fillTarget() const { return fillTarget_; }
void Arranger::disarmSync() { armed_ &= ~2; }

}  // namespace volt::drums
