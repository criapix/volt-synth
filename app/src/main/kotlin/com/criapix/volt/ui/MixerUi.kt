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
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.ui.unit.Dp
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
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.criapix.volt.accomp.AccompState
import com.criapix.volt.accomp.Layers
import com.criapix.volt.midi.Target
import com.criapix.volt.mix.MixBus
import com.criapix.volt.mix.MixScale
import com.criapix.volt.mix.MixState
import com.criapix.volt.mix.MixTargets

/** Pure geometry and row order of the MIX module; kept out of the composables so it is tested. */
object MixUi {
  /** The width (dp) of a horizontal fader's thumb; the groove is padded by half of it. */
  const val THUMB_W = 18f
  /** Double tap on a layer fader goes back to 80 %. */
  const val LAYER_RESET = 0.8f

  /** One row of the phone layout. */
  sealed class Row {
    data class Bus(val bus: Int) : Row()
    data class Layer(val layer: Int) : Row()
    data object Divider : Row()
  }

  /** INSTRUMENTO, BATERIA, ACOMP, a divider, then BAIXO, ACORDE, PAD when there is an accompaniment. */
  fun rows(hasAccomp: Boolean): List<Row> =
    List(MixBus.COUNT) { Row.Bus(it) as Row } + if (hasAccomp) listOf(Row.Divider) + List(Layers.COUNT) { Row.Layer(it) } else emptyList()

  /** The height (dp) of one phone strip. */
  fun stripDp(tablet: Boolean): Float = if (tablet) 40f else 36f

  /** A touch [x] on a groove [width] px wide, padded by [pad] on each side, as a position 0..1 (left to right). */
  fun posAt(x: Float, width: Float, pad: Float): Float = ((x - pad) / (width - 2 * pad).coerceAtLeast(1f)).coerceIn(0f, 1f)

  /** The inverse of [posAt]: where the thumb centre sits. */
  fun xOf(pos: Float, width: Float, pad: Float): Float = pad + (width - 2 * pad).coerceAtLeast(1f) * pos.coerceIn(0f, 1f)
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
 */
@Composable
fun MixModule(mix: MixState, accomp: AccompState?, tablet: Boolean, modifier: Modifier = Modifier) {
  val buses by mix.buses.collectAsStateWithLifecycle()
  val layers = accomp?.layers?.collectAsStateWithLifecycle()?.value
  val learn = LocalLearn.current
  Column(modifier, verticalArrangement = Arrangement.spacedBy(4.dp)) {
    // The "drag / double tap" hint is in the top bar; here only the learn prompt.
    if (learn != null) Text(
      learn.armed?.let { "${targetLabel(it)}: mexa num controle do teclado…" } ?: "APRENDER: toque num fader e mexa num controle do teclado",
      fontSize = 11.sp, lineHeight = 14.sp, color = VoltColors.accent, maxLines = 1, overflow = TextOverflow.Ellipsis,
    )
    if (tablet) {
      Row(Modifier.fillMaxWidth().weight(1f), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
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
                onPos = { accomp.setLevel(l, it) }, onReset = { accomp.setLevel(l, MixUi.LAYER_RESET) }, onMute = { accomp.setMute(l, !s.muted) },
                unityMark = false,
              )
            }
          }
        }
      }
    } else {
      Column(Modifier.fillMaxWidth().weight(1f).verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        for (row in MixUi.rows(accomp != null && layers != null)) when (row) {
          is MixUi.Row.Bus -> {
            val b = row.bus
            val s = buses[b]
            MixRow(
              name = MixBus.LABELS[b], target = Target.Param(MixTargets.BUSES[b]), hue = VoltColors.accent2,
              pos = MixScale.dbToPos(s.db), readout = MixScale.format(s.db), muted = s.muted,
              peakPos = { MixScale.peakToPos(mix.peaks.value[b]) },
              onPos = { mix.setPosition(b, it) }, onReset = { mix.reset(b) }, onMute = { mix.setMute(b, !s.muted) },
              unityMark = true, height = MixUi.stripDp(false).dp,
            )
          }
          MixUi.Row.Divider -> Box(Modifier.fillMaxWidth().height(1.dp).background(VoltColors.raised))
          is MixUi.Row.Layer -> if (accomp != null && layers != null) {
            val l = row.layer
            val s = layers[l]
            MixRow(
              name = Layers.LABELS[l], target = Target.Param(MixTargets.LAYERS[l]), hue = AccompUi.layerHue(l),
              pos = s.level, readout = AccompUi.levelText(s.level), muted = s.muted,
              peakPos = { MixScale.peakToPos(accomp.view.value.levels.getOrElse(l) { 0f }) },
              onPos = { accomp.setLevel(l, it) }, onReset = { accomp.setLevel(l, MixUi.LAYER_RESET) }, onMute = { accomp.setMute(l, !s.muted) },
              unityMark = false, height = MixUi.stripDp(false).dp,
            )
          }
        }
      }
    }
  }
}

/** One phone row: name · fader with its meter underneath · readout · MUDO. A MIDI Learn target as a whole. */
@Composable
private fun MixRow(
  name: String, target: Target, hue: Color, pos: Float, readout: String, muted: Boolean,
  peakPos: () -> Float, onPos: (Float) -> kotlin.Unit, onReset: () -> kotlin.Unit, onMute: () -> kotlin.Unit, unityMark: Boolean, height: Dp,
) {
  LearnTarget(target, Modifier.fillMaxWidth().height(height)) {
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
      Text(name, fontSize = 11.sp, lineHeight = 14.sp, fontWeight = FontWeight.Bold, letterSpacing = 0.4.sp, maxLines = 1, softWrap = false, color = if (muted) VoltColors.dim else hue, modifier = Modifier.width(90.dp))
      Column(Modifier.weight(1f).fillMaxHeight(), verticalArrangement = Arrangement.spacedBy(2.dp)) {
        HFader(pos, hue, muted, unityMark, onPos, onReset, Modifier.fillMaxWidth().weight(1f))
        HLevelBar(peakPos, hue, Modifier.fillMaxWidth().height(4.dp))
      }
      Text(readout, fontSize = 12.sp, lineHeight = 15.sp, color = if (muted) VoltColors.dim else hue, maxLines = 1, softWrap = false, textAlign = TextAlign.End, modifier = Modifier.width(56.dp))
      Box(
        Modifier.width(52.dp).fillMaxHeight().background(if (muted) VoltColors.danger else VoltColors.raised, RoundedCornerShape(8.dp)).clickable(onClick = onMute),
        contentAlignment = Alignment.Center,
      ) { Text("MUDO", fontSize = 11.sp, lineHeight = 14.sp, fontWeight = FontWeight.Bold, color = if (muted) Color.Black else VoltColors.text, maxLines = 1, softWrap = false) }
    }
  }
}

/** The meter under a horizontal fader; [peak] is a fader-scale position (0..1) read every frame. */
@Composable
private fun HLevelBar(peak: () -> Float, hue: Color, modifier: Modifier) {
  val frame = LocalFrame.current
  Canvas(modifier) {
    frame?.value
    val p = peak().coerceIn(0f, 1f)
    val r = CornerRadius(2.dp.toPx())
    drawRoundRect(VoltColors.raised, cornerRadius = r)
    drawRoundRect(if (p > MixScale.UNITY_POS + 0.01f) VoltColors.danger else hue, size = Size(size.width * p, size.height), cornerRadius = r)
  }
}

/** A horizontal fader: drag anywhere on it to set, double tap to reset. [pos] 0..1, left to right. */
@Composable
private fun HFader(pos: Float, hue: Color, muted: Boolean, unityMark: Boolean, onPos: (Float) -> kotlin.Unit, onReset: () -> kotlin.Unit, modifier: Modifier) {
  val setPos by rememberUpdatedState(onPos)
  val reset by rememberUpdatedState(onReset)
  Canvas(
    modifier
      .pointerInput(Unit) { detectTapGestures(onDoubleTap = { reset() }) }
      .pointerInput(Unit) {
        val pad = MixUi.THUMB_W.dp.toPx() / 2
        detectDragGestures(onDragStart = { setPos(MixUi.posAt(it.x, size.width.toFloat(), pad)) }) { change, _ -> change.consume(); setPos(MixUi.posAt(change.position.x, size.width.toFloat(), pad)) }
      },
  ) {
    val pad = MixUi.THUMB_W.dp.toPx() / 2
    val cy = size.height / 2
    val x = MixUi.xOf(pos, size.width, pad)
    val grooveH = 6.dp.toPx()
    drawRoundRect(VoltColors.raised, Offset(pad, cy - grooveH / 2), Size(size.width - 2 * pad, grooveH), CornerRadius(3.dp.toPx()))
    drawRoundRect(if (muted) VoltColors.dim else hue, Offset(pad, cy - grooveH / 2), Size((x - pad).coerceAtLeast(0f), grooveH), CornerRadius(3.dp.toPx()))
    if (unityMark) {
      val u = MixUi.xOf(MixScale.UNITY_POS, size.width, pad)
      drawLine(VoltColors.text.copy(alpha = 0.5f), Offset(u, cy - 10.dp.toPx()), Offset(u, cy + 10.dp.toPx()), strokeWidth = 1.dp.toPx())
    }
    val tw = MixUi.THUMB_W.dp.toPx()
    val th = (size.height - 2.dp.toPx()).coerceAtMost(26.dp.toPx())
    drawRoundRect(if (muted) VoltColors.dim else VoltColors.text, Offset(x - tw / 2, cy - th / 2), Size(tw, th), CornerRadius(5.dp.toPx()))
    drawLine(Color.Black.copy(alpha = 0.6f), Offset(x, cy - th / 2 + 4.dp.toPx()), Offset(x, cy + th / 2 - 4.dp.toPx()), strokeWidth = 2.dp.toPx())
  }
}
