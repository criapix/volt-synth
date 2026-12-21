package com.criapix.volt.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.criapix.volt.accomp.AccompState
import com.criapix.volt.accomp.Layers
import com.criapix.volt.drums.DrumState
import com.criapix.volt.drums.TStep
import com.criapix.volt.midi.MidiAction
import com.criapix.volt.midi.Target
import com.criapix.volt.midi.noteName
import kotlin.math.min

private val HCELL = Color(0xFF1F2329)
private val HBEAT = Color(0xFF2A2F37)

// ---- ACOMP tab ----

/**
 * The layers of the ACOMP module: one row per layer (preset, level, mute, octave, level glow), then the timbre lock. The
 * learn split, the split note and MEMÓRIA live in the module's first row ([AccompBar] large).
 */
@Composable
fun AccompTab(accomp: AccompState, onStep: () -> Unit, modifier: Modifier = Modifier, tablet: Boolean = false) {
  val layers by accomp.layers.collectAsStateWithLifecycle()
  val timbreLock by accomp.timbreLock.collectAsStateWithLifecycle()
  val rowH = AccompUi.layerRowDp(tablet).dp
  var picker by remember { mutableStateOf(-1) }
  val shape = RoundedCornerShape(8.dp)
  Column(modifier.background(VoltColors.panel, RoundedCornerShape(10.dp)).padding(6.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
    for (l in 0 until Layers.COUNT) {
      val slot = layers.getOrNull(l) ?: continue
      val hue = AccompUi.layerHue(l)
      val heavy = slot.presetId?.let { accomp.isHeavy(it) } == true
      Row(Modifier.fillMaxWidth().height(rowH), horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(Layers.LABELS[l], fontSize = 11.sp, lineHeight = 14.sp, fontWeight = FontWeight.Bold, letterSpacing = 0.4.sp, color = hue, maxLines = 1, softWrap = false, modifier = Modifier.width(54.dp))
        Column(
          Modifier.weight(1f).fillMaxHeight().background(VoltColors.raised, shape).clickable { picker = l }.padding(horizontal = 9.dp),
          verticalArrangement = Arrangement.Center,
        ) {
          Text("SOM", fontSize = 8.sp, lineHeight = 10.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 0.4.sp, color = VoltColors.dim)
          Row(verticalAlignment = Alignment.CenterVertically) {
            Text(slot.presetName, fontSize = 13.sp, lineHeight = 16.sp, fontWeight = FontWeight.Bold, maxLines = 1, overflow = androidx.compose.ui.text.style.TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false))
            if (heavy) Text(" ⚠", fontSize = 12.sp, color = Hues.mixer)
            Text(" ▾", fontSize = 11.sp, color = VoltColors.dim)
          }
        }
        DragValueBox(
          "NÍVEL", AccompUi.levelText(slot.level), start = { accomp.layers.value[l].level * 100f }, min = 0f, max = 100f, dpPerUnit = 1.2f,
          onValue = { accomp.setLevel(l, it / 100f) }, onTap = { accomp.setLevel(l, 0.8f) }, width = 70.dp, dim = slot.muted,
        )
        DrumButton("MUDO", width = 56.dp, height = rowH, fill = if (slot.muted) VoltColors.danger else VoltColors.raised, color = if (slot.muted) Color.Black else VoltColors.dim) {
          accomp.setMute(l, !slot.muted); onStep()
        }
        Column(Modifier.width(108.dp).fillMaxHeight(), verticalArrangement = Arrangement.Center) {
          Text("OITAVA", fontSize = 8.sp, lineHeight = 10.sp, fontWeight = FontWeight.SemiBold, letterSpacing = 0.4.sp, color = VoltColors.dim)
          MiniSegment(
            AccompUi.OCTAVES.map { AccompUi.octaveLabel(it) }, AccompUi.OCTAVES.indexOf(slot.octave).coerceAtLeast(1), Modifier.height(26.dp).fillMaxWidth(),
            hue = hue, fill = true, hPad = 2.dp,
          ) { accomp.setOctave(l, AccompUi.OCTAVES[it]); onStep() }
        }
        LevelGlow(accomp, l, hue, Modifier.width(30.dp).height(26.dp))
      }
    }
    Row(Modifier.fillMaxWidth().height(36.dp), horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
      DrumButton(
        if (timbreLock) "🔒 TRAVA DE TIMBRES" else "🔓 TRAVA DE TIMBRES", fill = if (timbreLock) AccompUi.HUE else VoltColors.raised,
        color = if (timbreLock) Color.Black else VoltColors.text,
      ) { accomp.setTimbreLock(!timbreLock); onStep() }
      Text(
        if (timbreLock) "trocar de ritmo mantém os sons" else "trocar de ritmo troca os sons", fontSize = 10.sp, lineHeight = 13.sp,
        color = VoltColors.dim, maxLines = 2, modifier = Modifier.weight(1f),
      )
    }
  }
  if (picker >= 0) LayerPresetPicker(accomp, picker, onPicked = onStep, onClose = { picker = -1 })
}

/** A small light that glows with the sound of the layer. */
@Composable
private fun LevelGlow(accomp: AccompState, layer: Int, hue: Color, modifier: Modifier) {
  val frame = LocalFrame.current
  Canvas(modifier) {
    frame?.value
    val g = AccompUi.glow(accomp.view.value.levels.getOrElse(layer) { 0f })
    drawRoundRect(Hues.mix(VoltColors.raised, hue, g), cornerRadius = CornerRadius(6.dp.toPx()))
  }
}

// ---- HARMONIA ----

/**
 * The HARMONIA view: three rows, BAI, ACO and PAD, over the tonal tracks of the part being edited. A tap cycles a step,
 * a long press opens every symbol; the length label cycles the track's length and ✕ clears the track.
 */
@Composable
fun HarmoniaGrid(drums: DrumState, onStep: () -> Unit, modifier: Modifier = Modifier) {
  val harmony by drums.harmony.collectAsStateWithLifecycle()
  val pattern by drums.pattern.collectAsStateWithLifecycle()
  val editPart by drums.editPart.collectAsStateWithLifecycle()
  val frame = LocalFrame.current
  val measurer = rememberTextMeasurer(cacheSize = 96)
  var dialog by remember { mutableStateOf<Pair<Int, Int>?>(null) }
  val tracks = harmony.layers
  val lengths = tracks.map { it.length }
  val cols = HarmonyUi.columns(pattern.length, lengths)
  val currentLengths by rememberUpdatedState(lengths)
  val currentCols by rememberUpdatedState(cols)
  val currentStep by rememberUpdatedState(onStep)
  val rows = Layers.COUNT

  Row(modifier.background(VoltColors.panel, RoundedCornerShape(10.dp)).padding(4.dp), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
    Column(Modifier.width(92.dp).fillMaxHeight()) {
      for (l in 0 until rows) {
        val hue = AccompUi.layerHue(l)
        Row(Modifier.weight(1f).fillMaxWidth().padding(vertical = 0.75.dp), horizontalArrangement = Arrangement.spacedBy(2.dp), verticalAlignment = Alignment.CenterVertically) {
          Column(Modifier.weight(1f).fillMaxHeight().padding(start = 3.dp), verticalArrangement = Arrangement.Center) {
            Text(Layers.SHORT[l], fontSize = 12.sp, lineHeight = 14.sp, fontWeight = FontWeight.Bold, color = hue, maxLines = 1)
            Text(
              "${lengths[l]} passos", fontSize = 9.sp, lineHeight = 11.sp, color = VoltColors.dim, maxLines = 1, softWrap = false,
              modifier = Modifier.clickable { drums.setTonalLength(l, HarmonyUi.nextLength(lengths[l], pattern.length)); onStep() }.padding(vertical = 3.dp),
            )
          }
          Box(
            Modifier.width(22.dp).fillMaxHeight().padding(vertical = 4.dp).background(VoltColors.raised, RoundedCornerShape(4.dp)).clickable { drums.clearTonal(l); onStep() },
            contentAlignment = Alignment.Center,
          ) { Text("✕", fontSize = 10.sp, lineHeight = 12.sp, color = VoltColors.dim) }
        }
      }
    }
    Box(Modifier.weight(1f).fillMaxHeight()) {
      Canvas(
        Modifier.fillMaxSize().pointerInput(Unit) {
          detectTapGestures(
            onTap = { p ->
              HarmonyUi.cellAt(p.x, p.y, size.width.toFloat(), size.height.toFloat(), currentCols, rows, currentLengths)?.let { (r, s) ->
                drums.cycleTonalStep(r, s); currentStep()
              }
            },
            onLongPress = { p ->
              HarmonyUi.cellAt(p.x, p.y, size.width.toFloat(), size.height.toFloat(), currentCols, rows, currentLengths)?.let { dialog = it }
            },
          )
        },
      ) {
        val cellW = size.width / cols
        val rowH = size.height / rows
        val gap = 1.5.dp.toPx()
        val corner = CornerRadius(3.dp.toPx())
        val fs = min(15f, min(cellW, rowH) / density * 0.6f).coerceAtLeast(7f)
        val style = TextStyle(fontSize = fs.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace)
        for (r in 0 until rows) {
          val t = tracks[r]
          val hue = AccompUi.layerHue(r)
          val len = if (t.length <= 0) cols else min(t.length, cols)
          val y = r * rowH + gap / 2
          val ch = rowH - gap
          for (s in 0 until cols) {
            val x = s * cellW + gap / 2
            val cw = cellW - gap
            if (s >= len) { drawRoundRect(HCELL.copy(alpha = 0.35f), Offset(x, y), Size(cw, ch), corner); continue }
            drawRoundRect(if (s % pattern.stepsPerBeat == 0) HBEAT else HCELL, Offset(x, y), Size(cw, ch), corner)
            val st = t.steps.getOrNull(s) ?: TStep()
            if (st.kind == TStep.REST) continue
            // A tie or hold reaches into the next cell, so it reads as one long note.
            val sustained = st.kind == TStep.TIE || st.kind == TStep.HOLD
            val w = if (sustained && s < len - 1) cw + gap else cw
            val a = if (sustained) 0.5f else DrumUi.stepAlpha(st.velocity)
            drawRoundRect(hue.copy(alpha = a), Offset(x, y), Size(w, ch), corner)
            val text = HarmonyUi.symbol(r, st)
            val tl = measurer.measure(text, style, softWrap = false, maxLines = 1)
            drawText(tl, if (sustained) Color.White else Color.Black, Offset(x + (cw - tl.size.width) / 2f, y + (ch - tl.size.height) / 2f))
          }
        }
      }
      // The playhead is its own layer, so the cells only redraw when the harmony changes.
      Canvas(Modifier.fillMaxSize()) {
        frame?.value
        val v = drums.view.value
        val cellW = size.width / cols
        val rowH = size.height / rows
        val gap = 1.5.dp.toPx()
        for (r in 0 until rows) {
          val len = if (lengths[r] <= 0) pattern.length else lengths[r]
          val s = HarmonyUi.playhead(v.playing, v.part, editPart, v.globalStep, len)
          if (s < 0) continue
          drawRoundRect(Color.White, Offset(s * cellW + gap / 2, r * rowH + gap / 2), Size(cellW - gap, rowH - gap), CornerRadius(3.dp.toPx()), style = Stroke(1.5.dp.toPx()))
        }
      }
    }
  }
  dialog?.let { (l, s) -> HarmonyStepDialog(drums, l, s, onStep, onClose = { dialog = null }) }
}

/** The long-press dialog of a HARMONIA step: every symbol of the layer's notation. */
@Composable
private fun HarmonyStepDialog(drums: DrumState, layer: Int, step: Int, onStep: () -> Unit, onClose: () -> Unit) {
  val harmony by drums.harmony.collectAsStateWithLifecycle()
  val hue = AccompUi.layerHue(layer)
  val now = harmony.layers.getOrNull(layer)?.steps?.getOrNull(step) ?: TStep()
  val nowSymbol = HarmonyUi.symbol(layer, now)
  AlertDialog(
    onDismissRequest = onClose,
    title = { Text("${Layers.SHORT[layer]} · passo ${step + 1}", color = hue) },
    text = {
      Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        for (rowOptions in HarmonyUi.options(layer).chunked(7)) {
          Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            for ((sym, ts) in rowOptions) {
              val on = sym == nowSymbol
              Box(
                Modifier.width(44.dp).height(40.dp).background(if (on) hue else VoltColors.raised, RoundedCornerShape(8.dp))
                  .clickable { drums.setTonalStep(layer, step, ts); onStep(); onClose() },
                contentAlignment = Alignment.Center,
              ) { Text(sym, fontSize = 18.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace, color = if (on) Color.Black else VoltColors.text) }
            }
          }
        }
        Text(HarmonyUi.legend(layer), fontSize = 11.sp, lineHeight = 14.sp, color = VoltColors.dim)
      }
    },
    confirmButton = { TextButton(onClick = onClose) { Text("Fechar") } },
  )
}

/**
 * The ACOMP module (ui-reorg design 6.3). [page] 0 = CAMADAS (mode, big chord, key and lock or split, learn split, memory,
 * one row per layer, timbre lock; scrolls when it does not fit); 1 = HARMONIA (the part tabs, since it edits
 * drums.editPart, and the BAI/ACO/PAD grid).
 */
@Composable
fun AccompModule(accomp: AccompState, drums: DrumState, page: Int, onStep: () -> Unit, modifier: Modifier = Modifier) {
  val tablet = LocalConfiguration.current.let { ShellLayout.of(it.screenWidthDp.toFloat(), it.screenHeightDp.toFloat()).tablet }
  if (page == 0) {
    Column(modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(6.dp)) {
      AccompBar(
        accomp, onStep, Modifier.fillMaxWidth().background(VoltColors.panel, RoundedCornerShape(10.dp)).padding(horizontal = 6.dp),
        height = if (tablet) 44.dp else 38.dp, large = true,
      )
      AccompTab(accomp, onStep, Modifier.fillMaxWidth(), tablet = tablet)
    }
  } else {
    Column(modifier, verticalArrangement = Arrangement.spacedBy(4.dp)) {
      PartTabs(drums, onStep)
      HarmoniaGrid(drums, onStep, Modifier.fillMaxWidth().weight(1f))
    }
  }
}
