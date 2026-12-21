#pragma once
#include <atomic>
#include <cstdint>
#include "drums/pattern.h"
#include "drums/style.h"

// Hands whole patterns (or styles) from one producer thread to the audio thread without locks or allocation:
// a triple buffer. The writer fills its own slot and publishes it by swapping it with the middle
// one; the reader takes the middle one when it is fresh. The writer never touches the slot being
// read. Producers must be serialised by the caller (DrumMachine holds a mutex on its post side).
namespace volt::drums {

struct PatternMsg {
  Pattern pattern;
  bool atBarEnd = false;  // false: replace now, keep the position (an edit); true: switch at the bar line
};

struct StyleMsg {
  Style style;
  bool atBarEnd = false;  // false: replace now, keep part and position (an edit); true: switch at the next bar line
};

template <class Msg>
class Mailbox {
 public:
  // Producer: the slot to fill, then publish().
  Msg& back() { return slots_[back_]; }
  void publish() {
    const uint32_t prev = middle_.exchange((uint32_t)back_ | kFresh, std::memory_order_acq_rel);
    back_ = (int)(prev & kIndex);
  }
  // Audio thread: the newest published message, or nullptr when nothing new arrived since the last call.
  const Msg* take() {
    if (!(middle_.load(std::memory_order_acquire) & kFresh)) return nullptr;
    const uint32_t prev = middle_.exchange((uint32_t)front_, std::memory_order_acq_rel);
    front_ = (int)(prev & kIndex);
    return &slots_[front_];
  }

 private:
  static constexpr uint32_t kFresh = 4, kIndex = 3;
  Msg slots_[3];
  int back_ = 0;                    // producer's slot
  int front_ = 1;                   // reader's slot
  std::atomic<uint32_t> middle_{2}; // index of the middle slot, | kFresh when it holds an unread message
};

using PatternMailbox = Mailbox<PatternMsg>;
using StyleMailbox = Mailbox<StyleMsg>;  // about 3 x 66 KB: lives in DrumMachine::Impl (heap)

}  // namespace volt::drums
