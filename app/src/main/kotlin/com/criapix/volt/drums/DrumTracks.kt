package com.criapix.volt.drums

enum class DrumFamily { GRAVES, CAIXA, METAIS, PERC }

/** The 12 fixed drum tracks (design 3.1): keys, labels, colour families and the General MIDI map. */
object DrumTracks {
  const val COUNT = 12

  /** Same as the engine's kTrackKeys: the prefix of each track's parameters ("kick.tune"). */
  val KEYS = listOf("kick", "snare", "clap", "tomlo", "tommid", "tomhi", "hhc", "hho", "crash", "ride", "perc1", "perc2")
  val LABELS = listOf(
    "Bumbo", "Caixa", "Palmas", "Tom grave", "Tom médio", "Tom agudo",
    "Chimbal fechado", "Chimbal aberto", "Ataque", "Condução", "Perc 1", "Perc 2",
  )
  /** Short labels for the step grid. */
  val SHORT = listOf("BUM", "CX", "PLM", "TG", "TM", "TA", "CHF", "CHA", "ATQ", "CND", "P1", "P2")

  fun family(t: Int): DrumFamily = when (t) {
    0, 3, 4, 5 -> DrumFamily.GRAVES
    1, 2 -> DrumFamily.CAIXA
    6, 7, 8, 9 -> DrumFamily.METAIS
    else -> DrumFamily.PERC
  }

  private val MAIN_NOTES = intArrayOf(36, 38, 39, 41, 45, 48, 42, 46, 49, 51, 56, 54)

  // Design 3.1 also lists alternates for some tracks.
  private val ALIASES = mapOf(
    35 to 0, 40 to 1, 37 to 2, 43 to 3, 47 to 4, 50 to 5, 44 to 6, 57 to 8, 53 to 9, 59 to 9, 75 to 11,
  )

  /** The track a General MIDI drum note plays, or null when the note is not mapped. */
  fun trackForNote(note: Int): Int? {
    val i = MAIN_NOTES.indexOf(note)
    return if (i >= 0) i else ALIASES[note]
  }

  /** The main GM note of a track (what a pad would send). */
  fun noteForTrack(t: Int): Int = MAIN_NOTES[t]
}

/** Offsets of the per-track parameters in the drum table (engine drum_params.h, TrackParam). */
object DrumParam {
  const val MODEL = 0
  const val LEVEL = 1
  const val PAN = 2
  const val TUNE = 3
  const val DECAY = 4
  const val SEND = 5
  const val ERA = 6
  const val P1 = 7  // p1..p8 are P1 .. P1 + 7
  const val PER_TRACK = 15
  const val TRACK_PARAMS_TOTAL = DrumTracks.COUNT * PER_TRACK

  /** Id of parameter [k] (one of the offsets above) of [track]. */
  fun id(track: Int, k: Int): Int = track * PER_TRACK + k
}
