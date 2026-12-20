#pragma once
#include <cstdint>
#include "accomp/chord.h"
#include "drums/style.h"

// The harmonic accompaniment (acomp design): mode MANUAL / AUTO / SPLIT, the chord recognizer (SPLIT),
// the harmonizer and key finder (AUTO), and the players that turn the tonal tracks of the style into
// notes for the three layers (bass, chord, pad). Pure logic: no audio, no allocation, audio thread only.
// Engine owns one, routes the keyboard through noteOn/noteOff, feeds it the drum ticks once per block
// and plays the LayerNote events it returns on the three layer synths.
namespace volt::accomp {

enum Mode : int { kManual = 0, kAuto = 1, kSplit = 2 };

// Event::AccompCmd: a = command | (layer << 8), b = value.
enum AccCommand : int {
  kAccMode = 0,         // b = Mode
  kAccSplit = 1,        // b = note 0..127: keys below it read chords in SPLIT
  kAccLearnSplit = 2,   // the next key pressed becomes the split (it does not sound); again cancels
  kAccMemory = 3,       // b = 0/1: SPLIT keeps the chord after the keys are released (default 1)
  kAccKey = 4,          // b = -1: detect the key (AUTO); 0..11 major, 12..23 minor: locked to that key
  kAccLayerLevel = 5,   // layer, b = 0..1 (engine side: the layer's output gain; default 0.8)
  kAccLayerMute = 6,    // layer, b = 0/1 (engine side)
  kAccLayerOctave = 7,  // layer, b = -1, 0, +1: shifts the layer's range by an octave
  kAccCommands
};

// What the layers must do. Engine applies them in order at the start of the block.
struct LayerNote {
  enum Kind : uint8_t { kOn, kOff, kGlide, kAllOff };
  uint8_t kind = kOn;
  uint8_t layer = 0;     // drums::Layer
  uint8_t note = 60;     // kOn / kOff: the note; kGlide: the new pitch
  uint8_t from = 60;     // kGlide: the voice playing this note moves to `note` without a new attack (pad legato)
  float velocity = 0.8f; // kOn: 0..1
};

// Layout of Engine::accompState() (Kotlin AccompView; acomp design 7.6, plan 9):
//   [0] chord root (0..11, -1 none)   [1] chord type (ChordType)
//   [2] key (0..11 major, 12..23 minor, -1 undefined)   [3] flags: bit 0 key locked, bit 1 learning split, bit 2 memory on
//   [4] mode (Mode)   [5] split note   [6 .. 8] level of each layer * 1000 (engine)   [9 .. 11] reserved (0)
constexpr int kAccStateInts = 12;
constexpr int kAsRoot = 0, kAsType = 1, kAsKey = 2, kAsFlags = 3, kAsMode = 4, kAsSplit = 5, kAsLevels = 6;
constexpr int kDefaultSplit = 54;  // F#3

class Accompaniment {
 public:
  static constexpr int kMaxEvents = 64;  // LayerNote events per process() call

  Accompaniment();
  void setSampleRate(float sr);

  // An AccCommand (layer only for the layer commands). Level and mute are the engine's business; they are
  // accepted and ignored here.
  void command(int cmd, int layer, float value);

  // The keyboard (screen or MIDI, synth channel). Returns true when the key is consumed: it must not play the
  // synth (SPLIT below the split, or the key that sets the split while learning).
  bool noteOn(int note, float velocity);
  bool noteOff(int note);

  // True once after something that must start the drums when sync is armed: in SPLIT, the first chord
  // recognized (after the debounce). Engine calls DrumMachine::noteStart() then. (In AUTO and MANUAL the synth
  // note already does it.)
  bool takeStart();

  // Once per engine block, after the drums rendered `frames` samples: `ticks` are the steps that started in it
  // (DrumMachine::ticks), `playing` whether the drums run. Advances the clock (debounce, durations), decides the
  // chord (AUTO change points), and writes the layer events for this block. Returns the count (<= max).
  // When the drums stop, or the mode turns MANUAL, every layer gets kAllOff once.
  int process(const drums::StepTick* ticks, int nTicks, bool playing, int frames, LayerNote* out, int max);

  Chord chord() const;
  int mode() const;
  // Fills [0..5] of the layout above; [6..11] are left alone.
  void readState(int32_t* out) const;

 private:
  // Front E-ACC owns everything below.
  float sr_ = 48000.0f;
  int mode_ = kManual;
  int split_ = kDefaultSplit;
  bool memory_ = true;
  int lockedKey_ = -1;
};

}  // namespace volt::accomp
