#pragma once
#include <cstdint>

namespace volt::accomp {

// What the layers must do. Engine applies them in order at the start of the block.
struct LayerNote {
  enum Kind : uint8_t { kOn, kOff, kGlide, kAllOff };
  uint8_t kind = kOn;
  uint8_t layer = 0;     // drums::Layer
  uint8_t note = 60;     // kOn / kOff: the note; kGlide: the new pitch
  uint8_t from = 60;     // kGlide: the voice playing this note moves to `note` without a new attack (pad legato)
  float velocity = 0.8f; // kOn: 0..1
};

}  // namespace volt::accomp
