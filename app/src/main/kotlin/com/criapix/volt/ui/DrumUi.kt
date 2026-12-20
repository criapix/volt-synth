package com.criapix.volt.ui

import com.criapix.volt.Curve
import com.criapix.volt.Param
import com.criapix.volt.drums.Step
import java.util.Locale
import kotlin.math.abs
import kotlin.math.roundToInt

/** Pure geometry and formatting of the BATERIA screen (kept out of the composables so it can be tested). */
object DrumUi {
  const val PAD_COLS = 6
  const val PAD_ROWS = 2
  private val BR = Locale("pt", "BR")

  /** The step under [x] in a row of [length] cells of [cellW] pixels, or null outside. */
  fun stepAt(x: Float, cellW: Float, length: Int): Int? {
    if (x < 0f || cellW <= 0f) return null
    val i = (x / cellW).toInt()
    return if (i in 0 until length) i else null
  }

  /** The track row under [y] when 12 rows of [rowH] pixels are stacked, or null outside. */
  fun rowAt(y: Float, rowH: Float, rows: Int = 12): Int? {
    if (y < 0f || rowH <= 0f) return null
    val r = (y / rowH).toInt()
    return if (r in 0 until rows) r else null
  }

  /** The track a pad at ([x], [y]) in a [w] x [h] area plays: 2 rows of 6, track = row * 6 + column. */
  fun padAt(x: Float, y: Float, w: Float, h: Float): Int? {
    if (x < 0f || y < 0f || x >= w || y >= h) return null
    val col = (x / (w / PAD_COLS)).toInt().coerceAtMost(PAD_COLS - 1)
    val row = (y / (h / PAD_ROWS)).toInt().coerceAtMost(PAD_ROWS - 1)
    return row * PAD_COLS + col
  }

  /** Pad velocity from the touch height, like the keyboard: higher on the pad plays softer. */
  fun padVelocity(y: Float, h: Float): Float = KeyboardLayout.velocity(y, h)

  /** Opacity of an active step: 0.35 (softest) to 1 (velocity 127). */
  fun stepAlpha(velocity: Int): Float = 0.35f + 0.65f * (velocity.coerceIn(1, 127) / 127f)

  /** Horizontal shift of a step's drawing: [Step.micro] is a percentage of one step. */
  fun microShift(micro: Int, cellW: Float): Float = micro.coerceIn(-50, 50) / 100f * cellW

  /** A value after dragging [dx] pixels from [start]; [pxPerBpm] pixels move one unit (BPM, swing %). Whole numbers in [min]..[max]. */
  fun dragValue(start: Float, dx: Float, pxPerBpm: Float, min: Float = 40f, max: Float = 240f): Float =
    (start + dx / pxPerBpm).roundToInt().toFloat().coerceIn(min, max)

  /** The state of a pad's flash one frame later: it decays; a new hit sets it to 1. */
  fun flashNext(flash: Float, hitChanged: Boolean): Float = if (hitChanged) 1f else (flash * 0.86f).let { if (it < 0.02f) 0f else it }

  /** Pattern slot 0..15 shown as 1..16. */
  fun patternLabel(index: Int): String = "%02d".format(index + 1)

  /** Is any step of the pattern on? (the pattern chooser marks non-empty slots) */
  fun hasContent(p: com.criapix.volt.drums.Pattern): Boolean = p.tracks.any { t -> t.steps.any { it.on } }

  /** A step as a short text for the detail dialog title. */
  fun describe(s: Step): String = if (!s.on) "vazio" else "vel ${s.velocity}" + (if (s.accent) " · acento" else "") +
    (if (s.ratchet > 1) " · ${s.ratchet}x" else "")

  /** Is this parameter a toggle (0/1 step) or a plain choice? */
  fun isToggle(p: Param): Boolean = p.curve == Curve.STEP && p.min == 0f && p.max == 1f

  private fun fmt(pattern: String, v: Float) = String.format(BR, pattern, v)
  private fun signed(v: Int, unit: String) = when {
    v > 0 -> "+$v$unit"
    v < 0 -> "-${abs(v)}$unit"
    else -> "0$unit"
  }
  private fun seconds(s: Float) = when {
    s >= 1f -> fmt("%.2f s", s)
    s >= 0.01f -> fmt("%.0f ms", s * 1000f)
    else -> fmt("%.1f ms", s * 1000f)
  }

  /** The real value of a drum-table parameter as shown on a knob ("-3 st", "120 ms", "8 bits"). */
  fun format(p: Param, real: Float): String {
    val n = p.name
    return when {
      n.endsWith(".pan") -> signed((real * 100).roundToInt(), " %")
      n.endsWith(".tune") -> signed(real.roundToInt(), " st")
      n.endsWith(".model") -> real.roundToInt().toString()
      n == "era.rate" -> if (real >= 1000f) fmt("%.1f kHz", real / 1000f) else fmt("%.0f Hz", real)
      n == "era.bits" -> "${real.roundToInt()} bits"
      n == "comp.threshold" -> "${real.roundToInt()} dB"
      n == "comp.makeup" -> "+${real.roundToInt()} dB"
      n == "comp.ratio" -> fmt("%.1f:1", real)
      n == "room.predelay" -> fmt("%.0f ms", real * 1000f)
      isToggle(p) -> if (real >= 0.5f) "lig." else "desl."
      p.curve == Curve.EXP || n.endsWith(".decay") || n.endsWith(".attack") || n.endsWith(".release") || n.endsWith("gatetime") -> seconds(real)
      else -> "${(real * 100).roundToInt()} %"
    }
  }
}
