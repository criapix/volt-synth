package com.criapix.volt.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.criapix.volt.accomp.AccMode
import com.criapix.volt.accomp.AccompState
import com.criapix.volt.accomp.LayerPresetRef
import com.criapix.volt.accomp.Layers
import com.criapix.volt.accomp.keyName
import com.criapix.volt.drums.Pattern
import com.criapix.volt.drums.TStep
import com.criapix.volt.midi.MidiAction
import com.criapix.volt.midi.Target
import com.criapix.volt.midi.noteName
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.map
import kotlin.math.max
import kotlin.math.min

/** Pure labels and rules of the accompaniment UI (acomp design 8); kept out of the composables so they are tested. */
object AccompUi {
  /** The accent of the accompaniment: the arranger bar's mode segment and the split keys of the screen keyboard. */
  val HUE = Color(0xFF5ED6A8)

  /** The hue of one layer (BAIXO, ACORDE, PAD). */
  fun layerHue(layer: Int): Color = when (layer) { Layers.BASS -> Hues.osc1; Layers.CHORD -> Hues.delay; else -> Hues.reverb }

  /** What the bar needs from the engine's view; a small data class so the bar does not recompose with every level update. */
  data class BarView(val chord: String = "—", val key: Int = -1, val learning: Boolean = false)

  /** The chord readout dims in MANUAL (no chord plays) and while there is no chord yet. */
  fun chordDim(mode: Int, chord: String): Boolean = mode == AccMode.MANUAL || chord == "—"

  /** Font size (sp) of the chord readout: short names are big, "F#m7b5" shrinks to fit. */
  fun chordFontSp(chord: String, compact: Boolean, large: Boolean = false): Float {
    val big = if (large) 26f else if (compact) 18f else 24f
    return when {
      chord.length <= 3 -> big
      chord.length <= 5 -> big * 0.82f
      else -> big * 0.66f
    }
  }

  /** Height (dp) of a layer row in the ACOMP module. */
  fun layerRowDp(tablet: Boolean): Float = if (tablet) 38f else 34f

  /** What the module's first row says in MANUAL, where only the drums play. */
  const val MANUAL_HINT = "só a bateria toca; o teclado é todo seu"

  /** "TOM Sol maior (auto)" while detecting, "TOM Sol maior" when locked, "TOM —" while there is no key yet. */
  fun keyLabel(detectedKey: Int, lockedKey: Int): String {
    if (lockedKey >= 0) return "TOM ${keyName(lockedKey) ?: "—"}"
    val n = keyName(detectedKey) ?: return "TOM — (auto)"
    return "TOM $n (auto)"
  }

  /** "SPLIT F#3"; while learning the label asks for the key. */
  fun splitLabel(note: Int, learning: Boolean): String = if (learning) "SPLIT: toque a tecla…" else "SPLIT ${noteName(note.coerceIn(0, 127))}"

  /** A key of the screen keyboard is on the chord side (left hand) only in SPLIT, below the split note. */
  fun isSplitKey(note: Int, mode: Int, split: Int): Boolean = mode == AccMode.SPLIT && note < split

  /** The split to colour the keyboard with, or null when the keyboard is not divided. */
  fun keyboardSplit(mode: Int, split: Int): Int? = if (mode == AccMode.SPLIT) split else null

  fun octaveLabel(o: Int): String = when { o > 0 -> "+$o"; o < 0 -> "−${-o}"; else -> "0" }
  val OCTAVES = listOf(-1, 0, 1)

  /** Brightness (0..1) of a layer's level glow, from the engine's block peak. */
  fun glow(level: Float): Float = (level * 1.5f).coerceIn(0f, 1f)

  /** The level knob shows a whole percentage. */
  fun levelText(level: Float): String = "${(level.coerceIn(0f, 1f) * 100).toInt()} %"

  /**
   * The preset picker's groups: by category label, the categories that suit the [layer] first (BAIXO: baixo; ACORDE: piano,
   * teclas, órgão, dedilhados, pluck; PAD: pad, cordas), then the rest in order of appearance. Presets keep their order inside a group.
   */
  fun presetGroups(list: List<LayerPresetRef>, layer: Int): List<Pair<String, List<LayerPresetRef>>> {
    val preferred = when (layer) {
      Layers.BASS -> listOf("Baixo")
      Layers.CHORD -> listOf("Piano", "Teclas", "Órgão", "Dedilhados", "Pluck")
      else -> listOf("Pad", "Cordas")
    }
    val groups = list.groupBy { categoryLabel(it.category) }
    val first = preferred.filter { it in groups }
    return (first + groups.keys.filter { it !in first }).map { it to groups.getValue(it) }
  }
}

/** Pure rules of the HARMONIA grid (acomp design 8): the symbols of the BAI/ACO/PAD steps and the choices the dialog offers. */
object HarmonyUi {
  /** Velocity below which a NOTE is a ghost ('g'); at or above [ACCENT_VELOCITY] it is accented ('X'). */
  const val GHOST_VELOCITY = 60
  const val ACCENT_VELOCITY = 120
  private const val NORMAL = 100
  private const val APPROACH = 90

  /** The one character the notation uses for [s] on [layer] (RitmoText): `. 1..9 ^ v g -` for BAI, `. x X g - w` for ACO/PAD. */
  fun symbol(layer: Int, s: TStep): String = when (s.kind) {
    TStep.REST -> "."
    TStep.TIE -> "-"
    TStep.HOLD -> "w"
    TStep.APPROACH_UP -> "^"
    TStep.APPROACH_DOWN -> "v"
    TStep.NOTE -> when {
      s.velocity < GHOST_VELOCITY -> "g"
      layer == Layers.BASS -> s.degree.coerceIn(1, 9).toString()
      s.velocity >= ACCENT_VELOCITY -> "X"
      else -> "x"
    }
    else -> "?"
  }

  /** What the long-press dialog offers for [layer]: (symbol, step). The first entry clears the step. */
  fun options(layer: Int): List<Pair<String, TStep>> {
    val rest = "." to TStep()
    val tie = "-" to TStep(TStep.TIE, NORMAL, 0)
    return if (layer == Layers.BASS) {
      listOf(rest) + (1..9).map { it.toString() to TStep(TStep.NOTE, NORMAL, it) } + listOf(
        "^" to TStep(TStep.APPROACH_UP, APPROACH, 0), "v" to TStep(TStep.APPROACH_DOWN, APPROACH, 0),
        "g" to TStep(TStep.NOTE, 45, 1), tie,
      )
    } else {
      listOf(rest, "x" to TStep(TStep.NOTE, NORMAL, 0), "X" to TStep(TStep.NOTE, 124, 0), "g" to TStep(TStep.NOTE, 45, 0), tie) +
        (if (layer == Layers.PAD) listOf("w" to TStep(TStep.HOLD, NORMAL, 0)) else emptyList())
    }
  }

  /** The legend under the dialog's chips. */
  fun legend(layer: Int): String = if (layer == Layers.BASS)
    "1..9 grau do acorde · ^ e v aproximação de meio tom · g nota fantasma · - ligadura"
  else "x toque · X acento · g fantasma · - ligadura" + (if (layer == Layers.PAD) " · w segura o acorde" else "")

  /** The lengths a track can take in a part of [patternLen] steps: the part's, half of it, double (max 64). Never empty. */
  fun lengthChoices(patternLen: Int): List<Int> {
    val p = patternLen.coerceIn(1, Pattern.MAX_STEPS)
    return listOfNotNull(p, (p / 2).takeIf { p % 2 == 0 && it >= 2 }, (p * 2).takeIf { it <= Pattern.MAX_STEPS }).distinct()
  }

  /** The next length when the length label is tapped: it cycles through [lengthChoices]; anything else starts at the part's length. */
  fun nextLength(current: Int, patternLen: Int): Int {
    val c = lengthChoices(patternLen)
    val i = c.indexOf(current)
    return if (i < 0) c.first() else c[(i + 1) % c.size]
  }

  /** How many columns the grid draws: the part's steps, or more when a track is longer. */
  fun columns(patternLen: Int, trackLengths: List<Int>): Int = max(patternLen, trackLengths.maxOrNull() ?: 0).coerceIn(1, Pattern.MAX_STEPS)

  /** The step a tonal track of [length] is on: the part's step counter wraps at the track's own length. -1 when not playing this part. */
  fun playhead(playing: Boolean, playingPart: Int, editPart: Int, globalStep: Int, length: Int): Int =
    if (!playing || playingPart != editPart || length <= 0 || globalStep < 0) -1 else globalStep % length

  /** The (row, step) under ([x], [y]) in a grid of [rows] rows and [cols] columns; a track of length 0 accepts every column. */
  fun cellAt(x: Float, y: Float, w: Float, h: Float, cols: Int, rows: Int, lengths: List<Int>): Pair<Int, Int>? {
    if (w <= 0f || h <= 0f || cols < 1) return null
    val r = DrumUi.rowAt(y, h / rows, rows) ?: return null
    val len = lengths.getOrElse(r) { 0 }.let { if (it <= 0) cols else min(it, cols) }
    val s = DrumUi.stepAt(x, w / cols, len) ?: return null
    return r to s
  }
}

/**
 * ACOMP · MANUAL | AUTO | SPLIT, the chord readout, and by mode: the key and its lock (AUTO) or the split note and
 * MEMÓRIA (SPLIT). [compact] (the PALCO strip) keeps only the mode and the chord. Every control is a MIDI Learn target.
 */
@Composable
fun AccompBar(accomp: AccompState, onStep: () -> Unit, modifier: Modifier = Modifier, height: Dp = 34.dp, compact: Boolean = false, large: Boolean = false) {
  val mode by accomp.mode.collectAsStateWithLifecycle()
  val locked by accomp.lockedKey.collectAsStateWithLifecycle()
  val memory by accomp.memory.collectAsStateWithLifecycle()
  val split by accomp.split.collectAsStateWithLifecycle()
  val bar by remember(accomp) { accomp.view.map { AccompUi.BarView(it.chord, it.key, it.learningSplit) }.distinctUntilChanged() }
    .collectAsStateWithLifecycle(AccompUi.BarView())
  val pulse = rememberPulse()
  val shape = RoundedCornerShape(8.dp)
  Row(modifier.height(height), horizontalArrangement = Arrangement.spacedBy(if (compact) 4.dp else 6.dp), verticalAlignment = Alignment.CenterVertically) {
    if (!compact && !large) Text("ACOMP", fontSize = 9.sp, lineHeight = 11.sp, fontWeight = FontWeight.Bold, letterSpacing = 0.5.sp, color = AccompUi.HUE)
    LearnTarget(Target.Action(MidiAction.ACC_MODE), Modifier.width(if (compact) 120.dp else 190.dp).fillMaxHeight()) {
      MiniSegment(if (compact) listOf("MAN", "AUTO", "SPLIT") else AccMode.LABELS, mode, Modifier.fillMaxSize(), hue = AccompUi.HUE, fill = true, fontSize = if (compact) 9.sp else 10.sp, hPad = if (compact) 2.dp else 6.dp) {
        accomp.setMode(it); onStep()
      }
    }
    // The chord: big letters, dim until a chord sounds.
    val dim = AccompUi.chordDim(mode, bar.chord)
    Box(
      Modifier.width(if (compact) 66.dp else if (large) 150.dp else 112.dp).fillMaxHeight().background(VoltColors.background, shape).border(1.dp, if (dim) VoltColors.raised else AccompUi.HUE.copy(alpha = 0.5f), shape),
      contentAlignment = Alignment.Center,
    ) {
      Text(
        bar.chord, fontSize = AccompUi.chordFontSp(bar.chord, compact, large).sp, lineHeight = (AccompUi.chordFontSp(bar.chord, compact, large) + 3f).sp,
        fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace, maxLines = 1, softWrap = false, overflow = TextOverflow.Clip,
        color = if (dim) VoltColors.dim.copy(alpha = 0.55f) else AccompUi.HUE,
      )
    }
    if (!compact) when (mode) {
      AccMode.AUTO -> {
        val isLocked = locked >= 0
        Row(Modifier.weight(1f).fillMaxHeight().background(VoltColors.raised, shape), verticalAlignment = Alignment.CenterVertically) {
          Text(
            AccompUi.keyLabel(bar.key, locked), fontSize = 12.sp, lineHeight = 15.sp, fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis,
            color = if (isLocked) AccompUi.HUE else VoltColors.text, modifier = Modifier.weight(1f).padding(start = 10.dp),
          )
          LearnTarget(Target.Action(MidiAction.ACC_KEYLOCK), Modifier.width(38.dp).fillMaxHeight()) {
            Box(Modifier.fillMaxSize().clickable { accomp.toggleKeyLock(); onStep() }, contentAlignment = Alignment.Center) {
              Text(if (isLocked) "🔒" else "🔓", fontSize = 15.sp, color = if (isLocked) AccompUi.HUE else VoltColors.dim)
            }
          }
        }
      }
      AccMode.SPLIT -> {
        LearnTarget(Target.Action(MidiAction.ACC_LEARN_SPLIT), Modifier.weight(1f).fillMaxHeight()) {
          Box(Modifier.fillMaxSize().background(VoltColors.raised, shape).clickable { accomp.learnSplit(); onStep() }.padding(horizontal = 10.dp), contentAlignment = Alignment.CenterStart) {
            Text(
              AccompUi.splitLabel(split, bar.learning), fontSize = 12.sp, lineHeight = 15.sp, fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis,
              color = if (bar.learning) AccompUi.HUE else VoltColors.text,
              modifier = Modifier.graphicsLayer { alpha = if (bar.learning) pulse.value else 1f },
            )
          }
        }
        if (large) DragValueBox(
          "SPLIT", noteName(split), start = { accomp.split.value.toFloat() }, min = 24f, max = 96f, dpPerUnit = 6f,
          onValue = { accomp.setSplit(it.toInt()) }, onTap = { accomp.setSplit(com.criapix.volt.accomp.AccompView.DEFAULT_SPLIT) }, width = 62.dp,
        )
        LearnTarget(Target.Action(MidiAction.ACC_MEMORY), Modifier.width(92.dp).fillMaxHeight()) {
          Box(
            Modifier.fillMaxSize().background(if (memory) AccompUi.HUE else VoltColors.raised, shape).clickable { accomp.toggleMemory(); onStep() },
            contentAlignment = Alignment.Center,
          ) { Text("MEMÓRIA", fontSize = 11.sp, lineHeight = 14.sp, fontWeight = FontWeight.Bold, letterSpacing = 0.3.sp, color = if (memory) Color.Black else VoltColors.dim, maxLines = 1, softWrap = false) }
        }
      }
      else -> Text(
        if (large) AccompUi.MANUAL_HINT else "sem acompanhamento: você toca tudo", fontSize = 11.sp, lineHeight = 14.sp, color = VoltColors.dim, maxLines = 1, overflow = TextOverflow.Ellipsis,
        modifier = Modifier.weight(1f).padding(start = 4.dp),
      )
    }
  }
}

/** The preset picker of one layer: the library grouped by category, ⚠ on the presets heavy on CPU. */
@Composable
fun LayerPresetPicker(accomp: AccompState, layer: Int, onPicked: () -> Unit, onClose: () -> Unit) {
  val layers by accomp.layers.collectAsStateWithLifecycle()
  val current = layers.getOrNull(layer)?.presetId
  val groups = remember(layer) { AccompUi.presetGroups(accomp.presetList(), layer) }
  AlertDialog(
    onDismissRequest = onClose,
    title = { Text("Som do ${Layers.LABELS[layer].lowercase()}") },
    text = {
      LazyColumn(Modifier.fillMaxWidth().height(250.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        for ((title, list) in groups) {
          item(key = "h-$title") { Text(title.uppercase(), fontSize = 10.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 0.5.sp, color = VoltColors.dim, modifier = Modifier.padding(top = 6.dp)) }
          items(list, key = { it.id }) { p ->
            val on = p.id == current
            val heavy = accomp.isHeavy(p.id)
            Row(
              Modifier.fillMaxWidth().background(if (on) AccompUi.layerHue(layer) else VoltColors.raised, RoundedCornerShape(8.dp))
                .clickable { accomp.setLayerPreset(layer, p.id); onPicked(); onClose() }.padding(horizontal = 12.dp, vertical = 9.dp),
              verticalAlignment = Alignment.CenterVertically,
            ) {
              Text(p.name, fontSize = 14.sp, color = if (on) Color.Black else VoltColors.text, modifier = Modifier.weight(1f))
              if (heavy) Text("⚠ pesado", fontSize = 11.sp, color = if (on) Color.Black else Hues.mixer)
            }
          }
        }
      }
    },
    confirmButton = { TextButton(onClick = onClose) { Text("Fechar") } },
  )
}
