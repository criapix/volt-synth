#pragma once
#include "drums/models.h"
#include "util.h"

// STUB from the spine commit: the analog-models front replaces the bodies (and adds private state).
// Keep the struct names and the three-method contract of models.h.
namespace volt::drums {

// kKick808
struct Kick808 {
  void start(const HitParams& h) { (void)h; }
  float tick() { return 0.0f; }
  bool done() const { return true; }
};

// kKick909
struct Kick909 {
  void start(const HitParams& h) { (void)h; }
  float tick() { return 0.0f; }
  bool done() const { return true; }
};

// kSnareAnalog
struct SnareAnalog {
  void start(const HitParams& h) { (void)h; }
  float tick() { return 0.0f; }
  bool done() const { return true; }
};

// kTomAnalog
struct TomAnalog {
  void start(const HitParams& h) { (void)h; }
  float tick() { return 0.0f; }
  bool done() const { return true; }
};

// kClap
struct Clap {
  void start(const HitParams& h) { (void)h; }
  float tick() { return 0.0f; }
  bool done() const { return true; }
};

// kMetal
struct Metal {
  void start(const HitParams& h) { (void)h; }
  float tick() { return 0.0f; }
  bool done() const { return true; }
};

// kCowbell
struct Cowbell {
  void start(const HitParams& h) { (void)h; }
  float tick() { return 0.0f; }
  bool done() const { return true; }
};

// kRim
struct Rim {
  void start(const HitParams& h) { (void)h; }
  float tick() { return 0.0f; }
  bool done() const { return true; }
};

}  // namespace volt::drums
