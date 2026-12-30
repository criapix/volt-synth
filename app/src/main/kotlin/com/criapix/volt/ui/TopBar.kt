package com.criapix.volt.ui

import androidx.compose.foundation.background
import com.criapix.volt.drums.DrumState
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.criapix.volt.midi.MidiAction
import com.criapix.volt.midi.Target

/**
 * True when the bar is narrower than [COMPACT_BAR]: gaps, paddings and letter spacing shrink so the preset name keeps
 * some room (a Galaxy S25 Ultra in landscape gives the app about 800 dp, the emulator 914 dp).
 */
val LocalCompactBar = compositionLocalOf { false }
private val COMPACT_BAR = 900.dp

/** A small button of the top bar. */
@Composable
private fun BarButton(text: String, modifier: Modifier = Modifier, fill: Color = VoltColors.raised, color: Color = VoltColors.text, width: Dp? = null, onClick: () -> kotlin.Unit) {
  val compact = LocalCompactBar.current
  Box(
    modifier.height(34.dp).let { if (width != null) it.width(width) else it }
      .background(fill, RoundedCornerShape(8.dp)).clickable(onClick = onClick).padding(horizontal = if (compact) 7.dp else 9.dp),
    contentAlignment = Alignment.Center,
  ) { Text(text, fontSize = 11.sp, lineHeight = 14.sp, fontWeight = FontWeight.Bold, letterSpacing = if (compact) 0.2.sp else 0.4.sp, color = color, maxLines = 1, softWrap = false) }
}

/**
 * The bar across the top (ui-reorg design 3.1). [left] is what the open module puts there (the preset on PALCO, the module's
 * own controls elsewhere); the rest is global and always there: play/stop of the drums, PÂNICO, MIDI and the menu.
 */
@Composable
fun TopBar(
  height: Dp, drums: DrumState, onStep: () -> kotlin.Unit,
  midiDevices: Int, midiLit: Boolean, learnActive: Boolean, onMidi: () -> kotlin.Unit,
  onPanic: () -> kotlin.Unit, onMenu: () -> kotlin.Unit,
  left: @Composable RowScope.() -> kotlin.Unit,
) {
  BoxWithConstraints(Modifier.fillMaxWidth()) {
  val compact = maxWidth < COMPACT_BAR
  CompositionLocalProvider(LocalCompactBar provides compact) {
  Row(
    Modifier.fillMaxWidth().height(height).background(VoltColors.panel).padding(horizontal = if (compact) 6.dp else 8.dp),
    verticalAlignment = Alignment.CenterVertically,
    horizontalArrangement = Arrangement.spacedBy(if (compact) 4.dp else 6.dp),
  ) {
    left()
    PlayButton(drums, onStep, height = 34.dp)
    LearnTarget(Target.Action(MidiAction.PANIC)) { BarButton("PÂNICO", color = VoltColors.danger, onClick = onPanic) }
    Row(
      Modifier.height(34.dp)
        .background(if (learnActive) VoltColors.accent else VoltColors.raised, RoundedCornerShape(17.dp))
        .clickable(onClick = onMidi).padding(horizontal = 10.dp),
      verticalAlignment = Alignment.CenterVertically,
      horizontalArrangement = Arrangement.spacedBy(6.dp),
    ) {
      Box(Modifier.size(9.dp).background(if (midiLit) VoltColors.accent2 else if (midiDevices > 0) VoltColors.track else VoltColors.panel, CircleShape))
      Text(
        when { learnActive -> "APRENDER"; midiDevices > 0 || compact -> "MIDI"; else -> "sem MIDI" },
        fontSize = 11.sp, lineHeight = 14.sp, color = if (learnActive) Color.Black else VoltColors.text,
      )
    }
    BarButton("⋮", onClick = onMenu, width = 32.dp)
  }
  }
  }
}

/** The preset box of the bar: number, name, the unsaved dot and the category; a tap opens the browser. */
@Composable
fun RowScope.PresetBox(number: Int, name: String, category: String, dirty: Boolean, onPrev: () -> kotlin.Unit, onNext: () -> kotlin.Unit, onBrowse: () -> kotlin.Unit) {
  LearnTarget(Target.Action(MidiAction.PREV)) { BarButton("◀", onClick = onPrev, width = 34.dp) }
  Column(
    Modifier.weight(1f).height(36.dp).background(VoltColors.raised, RoundedCornerShape(8.dp)).clickable(onClick = onBrowse).padding(horizontal = 9.dp),
    verticalArrangement = Arrangement.Center,
  ) {
    Row(verticalAlignment = Alignment.CenterVertically) {
      Text(if (number > 0) "%03d ".format(number) else "--- ", fontSize = 11.sp, lineHeight = 14.sp, color = VoltColors.dim)
      Text(name, fontSize = 14.sp, lineHeight = 17.sp, fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false))
      if (dirty) Text("  •", fontSize = 12.sp, color = VoltColors.accent)
    }
    Text(categoryLabel(category), fontSize = 9.sp, lineHeight = 11.sp, color = VoltColors.dim, maxLines = 1)
  }
  LearnTarget(Target.Action(MidiAction.NEXT)) { BarButton("▶", onClick = onNext, width = 34.dp) }
}

/** ✕ (back to PALCO) and the module's name in its colour: the start of the bar of every module. */
@Composable
fun ModuleTitle(module: Module, onClose: () -> kotlin.Unit) {
  val hue = ModuleHues.of(module)
  BarButton("✕", color = hue, onClick = onClose, width = 34.dp)
  BarButton(module.label, fill = hue, color = Color.Black, onClick = onClose)
}

/** A small button of the top bar, for the modules' bar contents too. */
@Composable
fun BarAction(text: String, fill: Color = VoltColors.raised, color: Color = VoltColors.text, onClick: () -> kotlin.Unit) =
  BarButton(text, fill = fill, color = color, onClick = onClick)

/** A two-option switch in the top bar's style; [options] are the labels, [hues] the colour each one takes when chosen. */
@Composable
fun SegmentSwitch(options: List<String>, selected: Int, hues: List<Color>, modifier: Modifier = Modifier, onSelect: (Int) -> kotlin.Unit) {
  val compact = LocalCompactBar.current
  Row(modifier.height(36.dp).background(VoltColors.background, RoundedCornerShape(10.dp)).border(1.dp, VoltColors.raised, RoundedCornerShape(10.dp)).padding(2.dp), horizontalArrangement = Arrangement.spacedBy(2.dp)) {
    options.forEachIndexed { i, o ->
      val on = i == selected
      Box(
        Modifier.fillMaxHeight().background(if (on) hues[i] else Color.Transparent, RoundedCornerShape(8.dp)).clickable { if (!on) onSelect(i) }.padding(horizontal = if (compact) 7.dp else 10.dp),
        contentAlignment = Alignment.Center,
      ) { Text(o, fontSize = 10.sp, lineHeight = 13.sp, fontWeight = FontWeight.Bold, letterSpacing = if (compact) 0.3.sp else 0.8.sp, color = if (on) Color(0xFF0B0C11) else VoltColors.dim, maxLines = 1, softWrap = false) }
    }
  }
}

/** The output level as a bar that repaints every frame; it turns red at the top. */
@Composable
internal fun LevelMeter(modifier: Modifier) {
  val live = LocalLive.current
  val frame = LocalFrame.current
  androidx.compose.foundation.Canvas(modifier) {
    frame?.value
    val level = (live?.level ?: 0f).coerceIn(0f, 1f)
    drawRoundRect(VoltColors.raised, cornerRadius = androidx.compose.ui.geometry.CornerRadius(3.dp.toPx()))
    drawRoundRect(if (level > 0.95f) VoltColors.danger else VoltColors.accent2, size = androidx.compose.ui.geometry.Size(size.width * level, size.height), cornerRadius = androidx.compose.ui.geometry.CornerRadius(3.dp.toPx()))
  }
}
