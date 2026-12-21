package com.criapix.volt

/** The C++ engine. Every call is thread-safe and returns at once. */
object Native {
  init { System.loadLibrary("volt") }

  /** One line per parameter: `name|min|max|default|curve`. The line number is the parameter id. */
  external fun paramTable(): String

  external fun start(): Boolean
  external fun stop()
  /** `key=value` lines: running, sampleRate, burst, buffer, lowLatency, exclusive, api, xruns, latencyMs, load, restarts, voices, voiceLimit, maxVoices. */
  external fun audioInfo(): String
  external fun peak(): Float
  /** Voices new notes may use right now (16, or less while the phone is overloaded or capped). */
  external fun voiceLimit(): Int
  /** The user's polyphony cap: 8, 12 or 16. */
  external fun setMaxVoices(n: Int)

  external fun noteOn(note: Int, velocity: Float)   // velocity 0..1
  external fun noteOff(note: Int)
  external fun setParam(id: Int, normalized: Float) // 0..1
  external fun pitchBend(value: Float)              // -1..1
  external fun modWheel(value: Float)               // 0..1
  external fun aftertouch(value: Float)             // 0..1
  external fun breath(value: Float)                 // 0..1
  external fun sustain(on: Boolean)
  external fun allNotesOff()

  /** Every parameter at once, normalized, indexed by id. False when the engine queue is full (nothing applied). */
  external fun loadPatch(values: FloatArray): Boolean
  external fun activeVoices(): Int
  /** msfa's algorithm table: 32 algorithms x 6 operator flag values (index 0 of each = OP6). */
  external fun fmAlgorithms(): IntArray

  // ---- Drum machine (engine/src/drums) ----
  /** The drum machine's own parameter table, same line format as [paramTable] (parse it with Params.parse). */
  external fun drumParamTable(): String
  external fun drumSetParam(id: Int, normalized: Float)
  /** A whole kit, normalized, indexed by drum param id. All or nothing; false when the queue is full. */
  external fun drumLoadKit(values: FloatArray): Boolean
  /** Plays a drum track now (pads, MIDI). velocity 0..1. */
  external fun drumTrigger(track: Int, velocity: Float, artic: Int)
  external fun drumPlay(on: Boolean)
  external fun drumBpm(bpm: Float)
  /** Which track's last hit [drumScope] returns. */
  external fun drumScopeTrack(track: Int)
  /** A pattern in the flat encoding of drums/pattern.h (DrumPattern.toInts()). atBarEnd: switch at the bar line, else now. */
  external fun drumPattern(data: IntArray, atBarEnd: Boolean): Boolean
  /** A rhythm in the flat encoding of drums/style.h (Ritmo.toStyleInts()). atBarEnd: switch at the next bar line, else now. */
  external fun drumStyle(data: IntArray, atBarEnd: Boolean): Boolean
  /** An arranger command (ArrCmd). */
  external fun drumArranger(command: Int)
  /** Fills 40 ints: playing, globalStep, stepPhase*1000, bpm*10, 12 track steps, 12 hit counters, 12 levels*1000. */
  external fun drumState(out: IntArray)
  /** The last hit of the scope track (up to 512 points); returns how many were written. */
  external fun drumScope(out: FloatArray): Int
  external fun drumPeak(): Float

  // Accompaniment (acomp design 7; accomp/AccompOut).
  /** An accompaniment command ([com.criapix.volt.accomp.AccCmd]); [layer] only for the layer commands. */
  external fun accompCmd(cmd: Int, layer: Int, value: Float)
  /** A whole synth patch (normalized, synth param order) for layer 0 bass, 1 chord, 2 pad. False when the queue is full. */
  external fun layerPatch(layer: Int, values: FloatArray): Boolean
  /** Fills 12 ints, layout of engine accomp/accomp.h ([com.criapix.volt.accomp.AccompView]). */
  external fun accompState(out: IntArray)

  // Mixer (mix/MixOut).
  /** Mix gain (linear, 0..4, 1 = unity) of bus 0 synth, 1 drums, 2 accompaniment. False when the queue is full. */
  external fun mixLevel(bus: Int, gain: Float): Boolean
  /** Fills 3 ints: each bus's block peak after its mix gain, before the limiter, * 1000 (0..4000). */
  external fun mixState(out: IntArray)
}
