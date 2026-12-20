#pragma once
#include "drums/style.h"

// The arranger state machine (arranger design 5). Pure logic, no audio, no allocation: the
// sequencer asks it, once per scheduled step, which part and which step of that part to play.
//
// SPINE: this header is the contract between DrumMachine, Sequencer and the arranger front, which
// owns the implementation (arranger.cpp) and may add private members, but must keep the public
// meaning below (it is what the UI shows through readState()).
namespace volt::drums {

struct ArrStep {
  int part = -1;  // Part to play; -1 = stop (the ending finished, or nothing to play)
  int step = 0;   // step index inside that part (0 .. part length - 1)
};

class Arranger {
 public:
  // The style to arrange (not owned; the caller keeps it alive and calls this again when it changes).
  void setStyle(const Style* s);

  // A command (ArrCommand), applied from the next scheduled step. `playing` says whether the
  // sequencer is running (stopped: INTRO and SYNC arm, A/B choose the starting variation).
  void command(int cmd, bool playing);

  // The run starts: the first part is the intro when armed and not empty, else the current variation.
  void start();
  // The run stopped (■ or the ending finished): pending changes clear; the variation and the arms stay.
  void stop();

  // The next step to schedule (call once per step, in order, while playing).
  ArrStep next();

  // State for readState() (arranger design 5.1). These describe the last step returned by next().
  int part() const;          // -1 when stopped
  int pending() const;       // the part that will start at the next bar line or after the fill, -1 none
  int bar() const;           // bar inside the part
  int variation() const;     // kPartA or kPartB
  int armed() const;         // bit 0 intro, bit 1 sync
  int fillTarget() const;    // kPartA / kPartB while a fill plays or is pending, else -1
  bool syncArmed() const { return (armed() & 2) != 0; }
  void disarmSync();

 private:
  const Style* style_ = nullptr;
  int part_ = -1, step_ = 0, variation_ = kPartA, pending_ = -1, fillTarget_ = -1, armed_ = 0;
};

}  // namespace volt::drums
