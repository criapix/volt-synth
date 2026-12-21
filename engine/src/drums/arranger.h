#pragma once
#include "drums/style.h"

// The arranger state machine (arranger design 5). Pure logic, no audio, no allocation: the
// sequencer asks it, once per scheduled step, which part and which step of that part to play.
//
// This header is the contract between DrumMachine, Sequencer and the UI (what the buttons show comes
// from readState()). Rules in arranger.cpp follow arranger design 5.
namespace volt::drums {

struct ArrStep {
  int part = -1;  // Part to play; -1 = stop (the ending finished, or nothing to play)
  int step = 0;   // step index inside that part (0 .. part length - 1)
  int run = 0;    // steps since the part was entered (+ the entry step): grows across loops; tracks wrap it at their own
                  // length, so polyrhythm keeps working inside a looping part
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

  // ---- the sequencer's side (arranger front) ----
  // The style's content changed in place (an edit): keep part and position; clamps the position to the new lengths.
  // (setStyle() above does the same when the pointer is new.)
  // A rhythm switch at a bar line: the new style plays the variation chosen so far from its step 0 (a fill in
  // progress counts as completed; a pending FINAL/INTRO request survives).
  void swapStyle(const Style* s);
  // Legacy single-pattern mode: everything is part A.
  void forceA();
  // True when the next step to schedule starts a bar (the next multiple of barSteps inside its part).
  bool atBarLine() const;
  // The part the next step comes from, -1 when not running.
  int cursorPart() const { return running_ ? np_ : -1; }
  bool running() const { return running_; }

 private:
  static bool isLoop(int p) { return p == kPartA || p == kPartB; }
  static bool isFill(int p) { return p >= kPartFillAA && p <= kPartFillBB; }
  int barSteps() const;
  int partLen(int p) const;
  int pickVariation(int v) const;  // v when it has steps, else the other one, else A (a blank loop)
  void enter(int p, int step) { np_ = p; ns_ = step; run_ = step; }
  void requestVariation(int target);

  const Style* style_ = nullptr;
  bool running_ = false;
  int np_ = -1, ns_ = 0, run_ = 0;  // the step next() returns next: part, step inside it, run counter
  int part_ = -1, step_ = 0;        // the last step returned
  int variation_ = kPartA;          // the current variation (kPartA / kPartB); changes when a fill or part completes
  int tgt_ = -1;                    // variation that follows: fill target, pending change (empty fill), or the one after INTRO/FINAL
  bool reqIntro_ = false, reqFinal_ = false;  // from the next bar line
  int armed_ = 0;                   // bit 0 intro, bit 1 sync
};

}  // namespace volt::drums
