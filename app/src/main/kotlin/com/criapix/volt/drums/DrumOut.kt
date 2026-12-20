package com.criapix.volt.drums

/** What [DrumState] needs from the engine. [com.criapix.volt.Native] satisfies it through an adapter in MainActivity. */
interface DrumOut {
  /** One drum parameter, normalized 0..1, indexed by the drum table's id. */
  fun setParam(id: Int, normalized: Float)

  /** A whole kit, normalized, indexed by drum param id. All or nothing: false when the engine queue is full. */
  fun loadKit(values: FloatArray): Boolean

  /** Plays a track now (pad or MIDI). [velocity] 0..1. Safe from any thread. */
  fun trigger(track: Int, velocity: Float)

  fun play(on: Boolean)
  fun bpm(v: Float)

  /** A pattern in the flat encoding of drums/pattern.h ([Pattern.toInts]). False when the queue is full. */
  fun pattern(data: IntArray, atBarEnd: Boolean): Boolean

  /** Fills the 40 ints of the engine state (see drums/drum_machine.h). */
  fun state(out: IntArray)

  /** Which track's last hit [scope] returns. */
  fun scopeTrack(track: Int)

  /** The last hit of the scope track (up to 512 points); returns how many were written. */
  fun scope(out: FloatArray): Int

  /** Peak of the drum output over the last block. */
  fun peak(): Float
}

/** What the MIDI layer needs from the drums: a note on the drum channel plays a track. Safe from any thread. */
interface DrumSink {
  fun drumHit(track: Int, velocity: Float)
}
