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

/** A tiny rhythm in the text notation: A, B, a fill and a final; [name] and [perc] vary. */
fun sampleRitmoText(name: String = "Teste", kit: String = "01-a", p1: String? = "surdo", bpm: Int = 90): String = """
  nome = $name
  categoria = Rock e Pop
  bpm = $bpm
  compasso = 4/4
  passos = 16
  kit = $kit
  ${if (p1 != null) "P1 = $p1" else ""}

  [A]
  BUM  X...x...X...x...
  PLM  ....x.......x...
  ${if (p1 != null) "P1   x.x.x.x.x.x.x.x." else ""}
  [B]
  BUM  X...x...X...x...
  CX   ....X.......X...
  [AB]
  BUM  X...............
  CX   ............xxxx
  [FINAL]
  BUM  X...............
""".trimIndent()

/** A percussao.json with two sounds, for tests (the real file belongs to the models front). */
const val SAMPLE_PERCUSSAO = """{"format":"volt-percussao","version":1,"sons":{
  "surdo":{"model":10,"level":0.9,"pan":-0.2,"tune":-5,"decay":0.6,"send":0.1,"era":0,"p1":0.1,"p2":0.2,"p3":0.3,"p4":0.4,"p5":0.5,"p6":0.6,"p7":0.7,"p8":0.8},
  "pandeiro":{"model":11,"level":0.7,"pan":0.3,"tune":2,"decay":0.3,"send":0.2,"era":1,"p1":0.8,"p2":0.7,"p3":0.6,"p4":0.5,"p5":0.4,"p6":0.3,"p7":0.2,"p8":0.1}},
  "artic":{"pandeiro":["polegar","tapa","platinela","abafado"]}}"""

/** The real assets read from disk (Gradle runs unit tests from app/). */
object TestAssets {
  val ritmos = RitmoSource {
    val root = File("src/main/assets/ritmos")
    root.walkTopDown().filter { it.isFile && it.name.endsWith(".txt") }.sortedBy { it.path }
      .map { "${it.parentFile.name}/${it.name.removeSuffix(".txt")}" to it.readText() }.toList()
  }
  val kits = DrumKitSource {
    File("src/main/assets/drumkits").listFiles().orEmpty().filter { it.name.endsWith(".json") }.sortedBy { it.name }
      .map { it.name.removeSuffix(".json") to it.readText() }
  }
  fun percussion(): Percussion = File("src/main/assets/percussao.json").takeIf { it.exists() }?.let { Percussion.parse(it.readText()) } ?: Percussion.EMPTY
}
