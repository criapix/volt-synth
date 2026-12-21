package com.criapix.volt.drums

import kotlinx.serialization.Serializable

/** The eight parts of a rhythm, in engine order (drums/style.h Part; arranger design 3). */
object Parts {
  const val INTRO = 0
  const val A = 1
  const val B = 2
  const val FILL_AA = 3
  const val FILL_AB = 4
  const val FILL_BA = 5
  const val FILL_BB = 6
  const val FINAL = 7
  const val COUNT = 8

  /** Tab labels. */
  val LABELS = listOf("INTRO", "A", "B", "A→A", "A→B", "B→A", "B→B", "FINAL")
  /** Section names of the text notation ([INTRO], [A], ... [FINAL]). */
  val KEYS = listOf("INTRO", "A", "B", "AA", "AB", "BA", "BB", "FINAL")

  fun isFill(p: Int) = p in FILL_AA..FILL_BB
  fun fill(from: Int, to: Int): Int =
    if (from == A) (if (to == A) FILL_AA else FILL_AB) else (if (to == A) FILL_BA else FILL_BB)
}

/** Arranger commands (engine drums/style.h ArrCommand; arranger design 5). Sent with [DrumOut.arranger]. */
object ArrCmd {
  const val INTRO = 0
  const val A = 1
  const val B = 2
  const val FILL = 3
  const val FINAL = 4
  const val SYNC = 5
}

/**
 * A rhythm ("ritmo"): eight parts (null = empty part), the bar size, its kit and its percussion sounds.
 * Factory rhythms come from the text notation in assets/ritmos (arranger design 7.1); user rhythms are
 * this class as JSON in files/ritmos/user.
 *
 * [perc] holds the six P1..P6 sound names (keys of assets/percussao.json), null = keep the kit's sound.
 * [kitId] is a factory kit id (the drumkits file name without .json), or a user kit id, or null.
 *
 * Accompaniment (acomp design 3): [harmony] holds the bass/chord/pad tracks of each part (null = silent);
 * [presets] the suggested synth preset ids of the bass, chord and pad layers (factory stems like
 * "011-baixo-redondo", or full preset ids), null = keep the layer's sound; [changeBeats] the AUTO chord change
 * points as 1-based beats of the bar (empty = the meter's default); [sevenths] whether AUTO prefers seventh chords.
 */
@Serializable
data class Ritmo(
  val name: String,
  val category: String,
  val bpm: Float = 100f,
  val meter: String = "4/4",
  val barSteps: Int = 16,
  val stepsPerBeat: Int = 4,
  val swing: Int = 50,
  val kitId: String? = null,
  val perc: List<String?> = List(6) { null },
  val parts: List<Pattern?> = List(Parts.COUNT) { null },
  val harmony: List<Harmony?> = List(Parts.COUNT) { null },
  val presets: List<String?> = List(3) { null },
  val changeBeats: List<Int> = emptyList(),
  val sevenths: Boolean = false,
) {
  companion object {
    const val STYLE_VERSION = 2
  }

  /** The tonal tracks of part [p], or null when every layer is silent there. */
  fun harmonyOf(p: Int): Harmony? = harmony.getOrNull(p)?.takeIf { !it.isEmpty() }

  /** A copy with the tonal tracks of part [p] replaced. */
  fun withHarmony(p: Int, h: Harmony?): Ritmo =
    copy(harmony = List(Parts.COUNT) { if (it == p) h else harmony.getOrNull(it) })

  /** [changeBeats] as the engine's bit mask (bit b = beat b, 0-based); 0 = default. */
  fun changeMask(): Int = changeBeats.filter { it in 1..16 }.fold(0) { m, b -> m or (1 shl (b - 1)) }

  /** The pattern of part [p], or null when the part is empty. */
  fun part(p: Int): Pattern? = parts.getOrNull(p)?.takeIf { it.hasSteps() }

  /** True when part [p] has some step on (its button lights; the engine plays it). */
  fun has(p: Int): Boolean = part(p) != null

  /** A copy with part [p] replaced ([pattern] null empties it). */
  fun withPart(p: Int, pattern: Pattern?): Ritmo =
    copy(parts = List(Parts.COUNT) { if (it == p) pattern else parts.getOrNull(it) })

  /**
   * The flat encoding of drums/style.h v2: header (version 2, barSteps, 8, [serial], changeMask, flags), then per
   * part: n + n pattern ints, then t (0 or 3 * [TonalTrack.INTS]) + t tonal ints (bass, chord, pad).
   */
  fun toStyleInts(serial: Int): IntArray {
    val encoded = List(Parts.COUNT) { part(it)?.toInts() }
    val tonal = List(Parts.COUNT) { harmonyOf(it) }
    val out = IntArray(6 + 2 * Parts.COUNT + encoded.sumOf { it?.size ?: 0 } + tonal.count { it != null } * 3 * TonalTrack.INTS)
    out[0] = STYLE_VERSION
    out[1] = barSteps.coerceIn(1, Pattern.MAX_STEPS)
    out[2] = Parts.COUNT
    out[3] = serial
    out[4] = changeMask()
    out[5] = if (sevenths) 1 else 0
    var i = 6
    for (p in 0 until Parts.COUNT) {
      val e = encoded[p]
      out[i++] = e?.size ?: 0
      if (e != null) { e.copyInto(out, i); i += e.size }
      val h = tonal[p]
      if (h == null) { out[i++] = 0; continue }
      out[i++] = 3 * TonalTrack.INTS
      for (t in h.layers) i = t.toInts(out, i)
    }
    return out
  }
}

/** True when some step inside a track's length is on. */
fun Pattern.hasSteps(): Boolean = tracks.any { t -> t.steps.take(t.length.coerceIn(1, Pattern.MAX_STEPS)).any { it.on } }

/** A rhythm in the picker: [id] is "factory:<category>/<file>" or "user:<file>". */
data class RitmoRef(
  val id: String,
  val name: String,
  val category: String,
  val bpm: Float,
  val meter: String,
  val isUser: Boolean,
)

/** The picker's categories, in tab order (arranger design 7). User rhythms are listed under [MINE]. */
object RitmoCategories {
  const val BRASIL = "Brasil"
  const val ROCK_POP = "Rock e Pop"
  const val GROOVE = "Groove"
  const val LATINO_JAZZ = "Latino e Jazz"
  const val MINE = "Meus ritmos"
  val ALL = listOf(BRASIL, ROCK_POP, GROOVE, LATINO_JAZZ, MINE)
  /** Asset folder of each factory category (assets/ritmos/<folder>). */
  val FOLDERS = mapOf(BRASIL to "brasil", ROCK_POP to "rock-pop", GROOVE to "groove", LATINO_JAZZ to "latino-jazz")
}
