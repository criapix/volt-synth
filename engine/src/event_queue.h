#pragma once
#include <atomic>
#include <cstdint>

namespace volt {

struct Event {
  enum Type : int32_t { NoteOn, NoteOff, SetParam, PitchBend, ModWheel, Sustain, AllNotesOff, PatchParam, PatchCommit, Aftertouch, Breath,
                       // Drum machine (a = drum param id / track, b = normalized value / velocity 0..1 / bpm / on 0-1).
                       // DrumTrigger: a = track | (articulation << 8)
                       DrumParam, DrumKitParam, DrumKitCommit, DrumTrigger, DrumPlay, DrumBpm, DrumScope,
                       // Arranger (drums/style.h): a = ArrCommand
                       DrumArr,
                       // Accompaniment (accomp/accomp.h): AccompCmd a = AccCommand | (layer << 8), b = value.
                       // LayerParam a = (layer << 16) | param id, b = normalized (staged); LayerCommit a = layer
                       AccompCmd, LayerParam, LayerCommit,
                       // Mixer: a = bus (0 synth, 1 drums, 2 accompaniment), b = linear gain 0..4
                       MixLevel };
  Type type;
  int32_t a;  // note, or parameter id
  float b;    // velocity 0..1, normalized parameter value, bend -1..1, wheel 0..1, sustain 0/1, aftertouch 0..1, breath 0..1
};

// Single-producer / single-consumer ring. push() from one thread at a time, pop() from another.
class EventQueue {
 public:
  static constexpr int kCapacity = 4096;  // power of two: three layer patches (264 events each) plus a main patch must fit

  bool push(const Event& e) {
    uint32_t w = write_.load(std::memory_order_relaxed);
    uint32_t next = (w + 1) & (kCapacity - 1);
    if (next == read_.load(std::memory_order_acquire)) return false;  // full
    buf_[w] = e;
    write_.store(next, std::memory_order_release);
    return true;
  }

  // Producer side: how many more events push() would accept right now.
  int freeSpace() const {
    uint32_t w = write_.load(std::memory_order_relaxed);
    uint32_t r = read_.load(std::memory_order_acquire);
    return (int)((r - w - 1) & (kCapacity - 1));
  }

  bool pop(Event& e) {
    uint32_t r = read_.load(std::memory_order_relaxed);
    if (r == write_.load(std::memory_order_acquire)) return false;  // empty
    e = buf_[r];
    read_.store((r + 1) & (kCapacity - 1), std::memory_order_release);
    return true;
  }

 private:
  Event buf_[kCapacity];
  std::atomic<uint32_t> write_{0}, read_{0};
};

}  // namespace volt
