package com.criapix.volt.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.displayCutout
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.criapix.volt.accomp.AccompState
import com.criapix.volt.accomp.Layers
import com.criapix.volt.midi.Target
import com.criapix.volt.mix.MixBus
import com.criapix.volt.mix.MixScale
import com.criapix.volt.mix.MixState
import com.criapix.volt.mix.MixTargets

/** The mixer: INSTRUMENTO, BATERIA and ACOMP buses in dB, and the accompaniment's three layers (BAIXO, ACORDE, PAD) in %. */
@Composable
fun MixerDialog(mix: MixState, accomp: AccompState?, onClose: () -> kotlin.Unit) {
  val buses by mix.buses.collectAsStateWithLifecycle()
  val layers = accomp?.layers?.collectAsStateWithLifecycle()?.value
  val learn = LocalLearn.current
  Dialog(onDismissRequest = onClose, properties = DialogProperties(usePlatformDefaultWidth = false)) {
    Surface(Modifier.fillMaxSize(), color = VoltColors.background) {
      Column(Modifier.fillMaxSize().windowInsetsPadding(WindowInsets.displayCutout).padding(horizontal = 12.dp, vertical = 6.dp)) {
        Row(Modifier.fillMaxWidth().height(36.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
          Text("MIXER", fontSize = 15.sp, fontWeight = FontWeight.Bold, letterSpacing = 0.8.sp)
          Text(
            if (learn != null) (learn.armed?.let { "${targetLabel(it)}: mexa num controle do teclado…" } ?: "APRENDER: toque num fader e mexa num controle do teclado")
            else "arraste para ajustar · toque duas vezes para voltar a 0 dB",
            fontSize = 11.sp, lineHeight = 14.sp, color = if (learn != null) VoltColors.accent else VoltColors.dim,
            maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f),
          )
          TextButton(onClick = onClose) { Text("FECHAR", fontWeight = FontWeight.Bold) }
        }
        Row(Modifier.fillMaxWidth().weight(1f).padding(bottom = 4.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
          for (b in 0 until MixBus.COUNT) {
            val s = buses[b]
            MixStrip(
              name = MixBus.LABELS[b], target = Target.Param(MixTargets.BUSES[b]), hue = VoltColors.accent2,
              pos = MixScale.dbToPos(s.db), readout = MixScale.format(s.db), muted = s.muted,
              peakPos = { MixScale.peakToPos(mix.peaks.value[b]) },
              onPos = { mix.setPosition(b, it) }, onReset = { mix.reset(b) }, onMute = { mix.setMute(b, !s.muted) },
              unityMark = true,
            )
          }
          if (accomp != null && layers != null) {
            Row(
              Modifier.weight(3f).fillMaxHeight().border(1.dp, VoltColors.raised, RoundedCornerShape(10.dp)).padding(horizontal = 6.dp, vertical = 4.dp),
              horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
              for (l in 0 until Layers.COUNT) {
                val s = layers[l]
                MixStrip(
                  name = Layers.LABELS[l], target = Target.Param(MixTargets.LAYERS[l]), hue = AccompUi.layerHue(l),
                  pos = s.level, readout = AccompUi.levelText(s.level), muted = s.muted,
                  peakPos = { MixScale.peakToPos(accomp.view.value.levels.getOrElse(l) { 0f }) },
                  onPos = { accomp.setLevel(l, it) }, onReset = { accomp.setLevel(l, 0.8f) }, onMute = { accomp.setMute(l, !s.muted) },
                  unityMark = false,
                )
              }
            }
          }
        }
      }
    }
  }
}

/** One channel strip: name, value, meter + fader, MUDO. A MIDI Learn target as a whole. */
@Composable
private fun RowScope.MixStrip(
  name: String, target: Target, hue: Color, pos: Float, readout: String, muted: Boolean,
  peakPos: () -> Float, onPos: (Float) -> kotlin.Unit, onReset: () -> kotlin.Unit, onMute: () -> kotlin.Unit, unityMark: Boolean,
) {
  LearnTarget(target, Modifier.weight(1f).fillMaxHeight()) {
    Column(Modifier.fillMaxSize().padding(horizontal = 4.dp, vertical = 4.dp), horizontalAlignment = Alignment.CenterHorizontally) {
      Text(name, fontSize = 11.sp, lineHeight = 14.sp, fontWeight = FontWeight.Bold, letterSpacing = 0.4.sp, maxLines = 1, softWrap = false, color = if (muted) VoltColors.dim else VoltColors.text)
      Text(readout, fontSize = 12.sp, lineHeight = 15.sp, color = if (muted) VoltColors.dim else hue, maxLines = 1, softWrap = false, textAlign = TextAlign.Center)
      Spacer(Modifier.height(3.dp))
      Row(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        LevelBar(peakPos, hue, Modifier.width(8.dp).fillMaxHeight())
        Fader(pos, hue, muted, unityMark, onPos, onReset, Modifier.width(46.dp).fillMaxHeight())
      }
      Spacer(Modifier.height(4.dp))
      Box(
        Modifier.fillMaxWidth().height(30.dp)
          .background(if (muted) VoltColors.danger else VoltColors.raised, RoundedCornerShape(8.dp)).clickable(onClick = onMute),
        contentAlignment = Alignment.Center,
      ) { Text("MUDO", fontSize = 11.sp, lineHeight = 14.sp, fontWeight = FontWeight.Bold, color = if (muted) Color.Black else VoltColors.text, maxLines = 1, softWrap = false) }
    }
  }
}

/** The level meter beside a fader; [peak] is a fader-scale position (0..1) read every frame. */
@Composable
private fun LevelBar(peak: () -> Float, hue: Color, modifier: Modifier) {
  val frame = LocalFrame.current
  Canvas(modifier) {
    frame?.value
    val p = peak().coerceIn(0f, 1f)
    val r = CornerRadius(3.dp.toPx())
    drawRoundRect(VoltColors.raised, cornerRadius = r)
    val h = size.height * p
    // Past 0 dB the bar turns red.
    drawRoundRect(if (p > MixScale.UNITY_POS + 0.01f) VoltColors.danger else hue, topLeft = Offset(0f, size.height - h), size = Size(size.width, h), cornerRadius = r)
    val y = size.height * (1f - MixScale.UNITY_POS)
    drawLine(VoltColors.text.copy(alpha = 0.35f), Offset(0f, y), Offset(size.width, y), strokeWidth = 1.dp.toPx())
  }
}

/** A vertical fader: drag anywhere on it to set, double tap to reset. [pos] 0..1, bottom to top. */
@Composable
private fun Fader(pos: Float, hue: Color, muted: Boolean, unityMark: Boolean, onPos: (Float) -> kotlin.Unit, onReset: () -> kotlin.Unit, modifier: Modifier) {
  val setPos by rememberUpdatedState(onPos)
  val reset by rememberUpdatedState(onReset)
  Canvas(
    modifier
      .pointerInput(Unit) { detectTapGestures(onDoubleTap = { reset() }) }
      .pointerInput(Unit) {
        val pad = THUMB_H.dp.toPx() / 2
        fun at(y: Float) = (1f - (y - pad) / (size.height - 2 * pad).coerceAtLeast(1f)).coerceIn(0f, 1f)
        detectDragGestures(onDragStart = { setPos(at(it.y)) }) { change, _ -> change.consume(); setPos(at(change.position.y)) }
      },
  ) {
    val pad = THUMB_H.dp.toPx() / 2
    val usable = size.height - 2 * pad
    val cx = size.width / 2
    val y = pad + usable * (1f - pos.coerceIn(0f, 1f))
    val grooveW = 6.dp.toPx()
    drawRoundRect(VoltColors.raised, Offset(cx - grooveW / 2, pad), Size(grooveW, usable), CornerRadius(3.dp.toPx()))
    drawRoundRect(if (muted) VoltColors.dim else hue, Offset(cx - grooveW / 2, y), Size(grooveW, pad + usable - y), CornerRadius(3.dp.toPx()))
    if (unityMark) {
      val u = pad + usable * (1f - MixScale.UNITY_POS)
      drawLine(VoltColors.text.copy(alpha = 0.5f), Offset(cx - 14.dp.toPx(), u), Offset(cx + 14.dp.toPx(), u), strokeWidth = 1.dp.toPx())
    }
    val tw = 36.dp.toPx()
    drawRoundRect(if (muted) VoltColors.dim else VoltColors.text, Offset(cx - tw / 2, y - pad), Size(tw, THUMB_H.dp.toPx()), CornerRadius(5.dp.toPx()))
    drawLine(Color.Black.copy(alpha = 0.6f), Offset(cx - tw / 2 + 5.dp.toPx(), y), Offset(cx + tw / 2 - 5.dp.toPx(), y), strokeWidth = 2.dp.toPx())
  }
}

private const val THUMB_H = 18

/**
 * The MIX module (ui-reorg design 6.4): INSTRUMENTO, BATERIA and ACOMP in dB, BAIXO, ACORDE and PAD in %. On a phone the
 * faders lie down, one per row; on a [tablet] they stand as in the old dialog. MIDI Learn targets unchanged.
 * Contract owned by the spine; front F-ACOMP fills the body.
 */
@Composable
fun MixModule(mix: MixState, accomp: AccompState?, tablet: Boolean, modifier: Modifier = Modifier) {
  Box(modifier)
}
