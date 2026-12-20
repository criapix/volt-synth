package com.criapix.volt.drums

import com.criapix.volt.Params
import java.io.File

/** The drum parameter table, read from the committed golden file (Gradle runs unit tests from app/). */
object TestDrumParams {
  val params: Params by lazy {
    val f = File("src/test/resources/drum_params.txt")
    check(f.exists()) { "drum_params.txt not found from ${File(".").absolutePath}" }
    Params.parse(f.readText().replace("\r", ""))
  }
}

/** Records every call; [full] makes loadKit and pattern fail like a full engine queue. */
class FakeDrumOut : DrumOut {
  var full = false
  val params = ArrayList<Pair<Int, Float>>()
  val kits = ArrayList<FloatArray>()
  val triggers = ArrayList<Pair<Int, Float>>()
  val plays = ArrayList<Boolean>()
  val bpms = ArrayList<Float>()
  val patterns = ArrayList<Pair<IntArray, Boolean>>()
  var scopeTrack = -1
  val engine = IntArray(40)

  override fun setParam(id: Int, normalized: Float) { params += id to normalized }
  override fun loadKit(values: FloatArray): Boolean { if (full) return false; kits += values.copyOf(); return true }
  override fun trigger(track: Int, velocity: Float) { triggers += track to velocity }
  override fun play(on: Boolean) { plays += on }
  override fun bpm(v: Float) { bpms += v }
  override fun pattern(data: IntArray, atBarEnd: Boolean): Boolean { if (full) return false; patterns += data.copyOf() to atBarEnd; return true }
  override fun state(out: IntArray) { engine.copyInto(out) }
  override fun scopeTrack(track: Int) { scopeTrack = track }
  override fun scope(out: FloatArray): Int = 0
  override fun peak() = 0f
}
