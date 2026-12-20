package com.criapix.volt.drums

enum class DrumFamily { GRAVES, CAIXA, METAIS, PERC }

/** A drum hit target: a track and the articulation 0..3 (arranger design 6.2). */
data class DrumHit(val track: Int, val artic: Int = 0)

/** The 16 fixed drum tracks (drums design 3.1, arranger design 4): keys, labels, colour families and the General MIDI map. */
object DrumTracks {
  const val COUNT = 16
  /** Tracks 0..9 are the drum kit, 10..15 the percussion P1..P6. */
  const val DRUM_COUNT = 10
  const val PERC_FIRST = 10

  /** Same as the engine's kTrackKeys: the prefix of each track's parameters ("kick.tune"). */
  val KEYS = listOf("kick", "snare", "clap", "tomlo", "tommid", "tomhi", "hhc", "hho", "crash", "ride", "perc1", "perc2", "perc3", "perc4", "perc5", "perc6")
  val LABELS = listOf(
    "Bumbo", "Caixa", "Palmas", "Tom grave", "Tom médio", "Tom agudo",
    "Chimbal fechado", "Chimbal aberto", "Ataque", "Condução",
    "Perc 1", "Perc 2", "Perc 3", "Perc 4", "Perc 5", "Perc 6",
  )
  /** Short labels for the step grid. */
  val SHORT = listOf("BUM", "CX", "PLM", "TG", "TM", "TA", "CHF", "CHA", "ATQ", "CND", "P1", "P2", "P3", "P4", "P5", "P6")

  fun family(t: Int): DrumFamily = when (t) {
    0, 3, 4, 5 -> DrumFamily.GRAVES
    1, 2 -> DrumFamily.CAIXA
    6, 7, 8, 9 -> DrumFamily.METAIS
    else -> DrumFamily.PERC
  }

  private val MAIN_NOTES = intArrayOf(36, 38, 39, 41, 45, 48, 42, 46, 49, 51, 56, 54, 63, 60, 70, 67)

  // Alternates (drums design 3.1, arranger design 4): note to (track, articulation).
  private val ALIASES = mapOf(
    35 to DrumHit(0), 40 to DrumHit(1), 37 to DrumHit(2), 43 to DrumHit(3), 47 to DrumHit(4), 50 to DrumHit(5),
    44 to DrumHit(6), 57 to DrumHit(8), 53 to DrumHit(9), 59 to DrumHit(9), 75 to DrumHit(11),
    62 to DrumHit(12, 1), 64 to DrumHit(12), 61 to DrumHit(13, 1), 69 to DrumHit(14), 82 to DrumHit(14),
    68 to DrumHit(15, 1), 78 to DrumHit(15), 79 to DrumHit(15, 1), 80 to DrumHit(15, 1), 81 to DrumHit(15),
  )

  /** What a General MIDI drum note plays (track and articulation), or null when the note is not mapped. */
  fun hitForNote(note: Int): DrumHit? {
    val i = MAIN_NOTES.indexOf(note)
    return if (i >= 0) DrumHit(i) else ALIASES[note]
  }

  /** The track a General MIDI drum note plays, or null when the note is not mapped. */
  fun trackForNote(note: Int): Int? = hitForNote(note)?.track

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
