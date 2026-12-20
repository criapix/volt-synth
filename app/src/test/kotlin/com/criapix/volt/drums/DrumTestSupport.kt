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
  val articTriggers = ArrayList<Triple<Int, Float, Int>>()
  val styles = ArrayList<Pair<IntArray, Boolean>>()
  val commands = ArrayList<Int>()
  val plays = ArrayList<Boolean>()
  val bpms = ArrayList<Float>()
  val patterns = ArrayList<Pair<IntArray, Boolean>>()
  var scopeTrack = -1
  val engine = IntArray(EngineView.STATE_INTS)

  override fun setParam(id: Int, normalized: Float) { params += id to normalized }
  override fun loadKit(values: FloatArray): Boolean { if (full) return false; kits += values.copyOf(); return true }
  override fun trigger(track: Int, velocity: Float, artic: Int) { triggers += track to velocity; articTriggers += Triple(track, velocity, artic) }
  override fun play(on: Boolean) { plays += on }
  override fun bpm(v: Float) { bpms += v }
  override fun pattern(data: IntArray, atBarEnd: Boolean): Boolean { if (full) return false; patterns += data.copyOf() to atBarEnd; return true }
  override fun style(data: IntArray, atBarEnd: Boolean): Boolean { if (full) return false; styles += data.copyOf() to atBarEnd; return true }
  override fun arranger(command: Int) { commands += command }
  override fun state(out: IntArray) { engine.copyInto(out) }
  override fun scopeTrack(track: Int) { scopeTrack = track }
  override fun scope(out: FloatArray): Int = 0
  override fun peak() = 0f
}
