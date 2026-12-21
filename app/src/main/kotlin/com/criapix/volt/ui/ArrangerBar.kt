package com.criapix.volt.ui

import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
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
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.State
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.criapix.volt.drums.ArrCmd
import com.criapix.volt.drums.DrumState
import com.criapix.volt.drums.EngineView
import com.criapix.volt.drums.Parts
import com.criapix.volt.drums.Ritmo
import com.criapix.volt.midi.MidiAction
import com.criapix.volt.midi.Target

/** What each arranger button shows, decided from the loaded rhythm and the engine's view (pure, so it is tested). */
object ArrangerUi {
  enum class Btn(val label: String, val cmd: Int, val action: MidiAction, val weight: Float) {
    INTRO("INTRO", ArrCmd.INTRO, MidiAction.ARR_INTRO, 1f),
    A("A", ArrCmd.A, MidiAction.ARR_A, 0.7f),
    B("B", ArrCmd.B, MidiAction.ARR_B, 0.7f),
    FILL("VIRADA", ArrCmd.FILL, MidiAction.ARR_FILL, 1.1f),
    FINAL("FINAL", ArrCmd.FINAL, MidiAction.ARR_FINAL, 1f),
    SYNC("SYNC", ArrCmd.SYNC, MidiAction.ARR_SYNC, 1f),
  }

  /**
   * [enabled]: the part has notes (a dark button is disabled). [lit]: it sounds (or is the chosen variation).
   * [blink]: it is pending or the target of the fill. [armed]: INTRO or SYNC armed (a pulsing outline).
   */
  data class BtnState(val enabled: Boolean, val lit: Boolean, val blink: Boolean, val armed: Boolean)

  private val OFF = BtnState(enabled = false, lit = false, blink = false, armed = false)

  fun state(b: Btn, ritmo: Ritmo?, v: EngineView): BtnState {
    if (ritmo == null) return OFF
    val inIntroOrFinal = v.part == Parts.INTRO || v.part == Parts.FINAL
    return when (b) {
      Btn.INTRO -> BtnState(ritmo.has(Parts.INTRO), v.part == Parts.INTRO, v.pending == Parts.INTRO, v.introArmed)
      Btn.A -> variation(ritmo, v, Parts.A, inIntroOrFinal)
      Btn.B -> variation(ritmo, v, Parts.B, inIntroOrFinal)
      // During the ending VIRADA would cancel it (it asks for the current variation): disabled there.
      Btn.FILL -> BtnState((Parts.FILL_AA..Parts.FILL_BB).any { ritmo.has(it) } && v.part != Parts.FINAL, Parts.isFill(v.part), false, false)
      Btn.FINAL -> BtnState(ritmo.has(Parts.FINAL), v.part == Parts.FINAL, v.pending == Parts.FINAL, false)
      Btn.SYNC -> BtnState(true, false, false, v.syncArmed)
    }
  }

  private fun variation(ritmo: Ritmo, v: EngineView, p: Int, inIntroOrFinal: Boolean) = BtnState(
    enabled = ritmo.has(p), lit = v.variation == p && !inIntroOrFinal,
    blink = v.pending == p || v.fillTarget == p, armed = false,
  )

  private fun hue(b: Btn): Color = when (b) {
    Btn.INTRO, Btn.FINAL -> VoltColors.accent2
    Btn.A, Btn.B -> VoltColors.accent
    Btn.FILL -> Hues.drumPerc
    Btn.SYNC -> Hues.arp
  }

  internal fun hueOf(b: Btn) = hue(b)

  /** The part tab's role: the grid edits it ([selected]), the engine plays it ([sounding]) or it is empty ([dim]). */
  data class TabState(val selected: Boolean, val sounding: Boolean, val dim: Boolean)

  fun tab(p: Int, ritmo: Ritmo?, editPart: Int, v: EngineView): TabState =
    TabState(selected = editPart == p, sounding = v.playing && v.part == p, dim = ritmo?.has(p) != true)
}

private val DARK_BUTTON = Color(0xFF181A1F)

/** A 0.3..1 pulse for the blinking and armed buttons; read it only inside draw blocks so the bar does not recompose. */
@Composable
internal fun rememberPulse(): State<Float> =
  rememberInfiniteTransition(label = "arranger").animateFloat(0.3f, 1f, infiniteRepeatable(tween(380, easing = LinearEasing), RepeatMode.Reverse), label = "pulse")

/**
 * INTRO · A · B · VIRADA · FINAL · SYNC. Lit: it sounds. Blinking: pending or fill target. Pulsing outline: armed.
 * A part with no notes is dark and disabled; with no rhythm loaded the whole bar is dark. Every button is a MIDI Learn target.
 */
@Composable
fun ArrangerBar(drums: DrumState, onStep: () -> Unit, modifier: Modifier = Modifier, height: Dp = 34.dp, compact: Boolean = false) {
  val ritmo by drums.ritmo.collectAsStateWithLifecycle()
  val view by drums.view.collectAsStateWithLifecycle()
  val pulse = rememberPulse()
  Row(modifier.height(height), horizontalArrangement = Arrangement.spacedBy(if (compact) 4.dp else 6.dp)) {
    for (b in ArrangerUi.Btn.entries) {
      val st = ArrangerUi.state(b, ritmo, view)
      LearnTarget(Target.Action(b.action), Modifier.weight(b.weight).fillMaxHeight()) {
        ArrangerButton(b.label, st, ArrangerUi.hueOf(b), pulse, compact) { drums.command(b.cmd); onStep() }
      }
    }
  }
}

@Composable
private fun ArrangerButton(text: String, st: ArrangerUi.BtnState, hue: Color, pulse: State<Float>, compact: Boolean, onClick: () -> Unit) {
  val fg = when {
    !st.enabled -> VoltColors.dim.copy(alpha = 0.45f)
    st.lit && !st.blink -> Color.Black
    else -> VoltColors.text
  }
  Box(
    Modifier.fillMaxSize()
      .drawBehind {
        val r = CornerRadius(8.dp.toPx())
        val p = pulse.value
        val fill = when {
          !st.enabled -> DARK_BUTTON
          st.blink -> Hues.mix(VoltColors.raised, hue, p)
          st.lit -> hue
          else -> VoltColors.raised
        }
        drawRoundRect(fill, cornerRadius = r)
        if (st.armed) drawRoundRect(hue.copy(alpha = p), cornerRadius = r, style = Stroke(2.5.dp.toPx()))
      }
      .clickable(enabled = st.enabled, onClick = onClick),
    contentAlignment = Alignment.Center,
  ) {
    Text(text, fontSize = if (compact) 10.sp else 11.sp, lineHeight = 14.sp, fontWeight = FontWeight.Bold, letterSpacing = if (compact) 0.2.sp else 0.4.sp, color = fg, maxLines = 1, softWrap = false)
  }
}

/**
 * The part tabs (INTRO · A · B · A→A · A→B · B→A · B→B · FINAL) and "seguir". The grid edits the chosen tab; an empty part is
 * dimmed but still selectable, so the user can write into it. An outline marks the part that sounds.
 */
@Composable
fun PartTabs(drums: DrumState, onStep: () -> Unit, modifier: Modifier = Modifier, height: Dp = 30.dp) {
  val ritmo by drums.ritmo.collectAsStateWithLifecycle()
  val view by drums.view.collectAsStateWithLifecycle()
  val edit by drums.editPart.collectAsStateWithLifecycle()
  val follow by drums.follow.collectAsStateWithLifecycle()
  val playing by drums.playing.collectAsStateWithLifecycle()
  Row(modifier.height(height), horizontalArrangement = Arrangement.spacedBy(3.dp)) {
    for (p in 0 until Parts.COUNT) {
      val st = ArrangerUi.tab(p, ritmo, edit, view)
      val shape = RoundedCornerShape(7.dp)
      Box(
        Modifier.weight(if (p == Parts.INTRO || p == Parts.FINAL) 1.25f else if (p == Parts.A || p == Parts.B) 0.8f else 1f).fillMaxHeight()
          .background(if (st.selected) VoltColors.accent else VoltColors.raised, shape)
          .let { if (st.sounding) it.border(1.5.dp, VoltColors.accent2, shape) else it }
          .clickable {
            if (follow && playing) drums.setFollow(false)  // a manual pick must stay while the music plays
            drums.setEditPart(p); onStep()
          },
        contentAlignment = Alignment.Center,
      ) {
        Text(
          Parts.LABELS[p], fontSize = 10.sp, lineHeight = 13.sp, fontWeight = FontWeight.Bold, maxLines = 1, softWrap = false,
          color = if (st.selected) Color.Black else if (st.dim) VoltColors.dim.copy(alpha = 0.55f) else VoltColors.text,
        )
      }
    }
    Box(
      Modifier.width(58.dp).fillMaxHeight().background(if (follow) VoltColors.accent2 else VoltColors.raised, RoundedCornerShape(7.dp))
        .clickable { drums.setFollow(!follow); onStep() },
      contentAlignment = Alignment.Center,
    ) { Text("SEGUIR", fontSize = 10.sp, lineHeight = 13.sp, fontWeight = FontWeight.Bold, maxLines = 1, softWrap = false, color = if (follow) Color.Black else VoltColors.dim) }
  }
}

/**
 * A short segment, as high as the tabs row (the shared SegmentSwitch is 36 dp tall). [fill] gives every option the same
 * share of the width (for a segment inside a fixed-width box); [hue] colours the chosen option.
 */
@Composable
fun MiniSegment(
  options: List<String>, selected: Int, modifier: Modifier = Modifier, hue: Color = Hues.drumPerc, fill: Boolean = false,
  fontSize: androidx.compose.ui.unit.TextUnit = 10.sp, hPad: Dp = 8.dp, onSelect: (Int) -> Unit,
) {
  Row(modifier.fillMaxHeight().background(VoltColors.background, RoundedCornerShape(8.dp)).border(1.dp, VoltColors.raised, RoundedCornerShape(8.dp)).padding(2.dp), horizontalArrangement = Arrangement.spacedBy(2.dp)) {
    options.forEachIndexed { i, o ->
      val on = i == selected
      Box(
        Modifier.let { if (fill) it.weight(1f) else it }.fillMaxHeight().background(if (on) hue else Color.Transparent, RoundedCornerShape(6.dp)).clickable { if (!on) onSelect(i) }.padding(horizontal = hPad),
        contentAlignment = Alignment.Center,
      ) { Text(o, fontSize = fontSize, lineHeight = 13.sp, fontWeight = FontWeight.Bold, letterSpacing = 0.3.sp, color = if (on) Color(0xFF0B0C11) else VoltColors.dim, maxLines = 1, softWrap = false) }
    }
  }
}

/**
 * The one-row strip of the PALCO screen: the rhythm's name (opens the picker), the arranger buttons, the accompaniment's
 * mode and chord (when [accomp] is given) and play/stop. It must fit 832 dp: the buttons give up room first.
 */
@Composable
fun ArrangerStrip(
  drums: DrumState, ritmoName: String, onPicker: () -> Unit, onStep: () -> Unit, modifier: Modifier = Modifier,
  accomp: com.criapix.volt.accomp.AccompState? = null,
) {
  Row(modifier.fillMaxWidth().height(34.dp), horizontalArrangement = Arrangement.spacedBy(if (accomp != null) 4.dp else 6.dp), verticalAlignment = Alignment.CenterVertically) {
    Box(
      Modifier.width(if (accomp != null) 96.dp else 132.dp).fillMaxHeight().background(VoltColors.raised, RoundedCornerShape(8.dp)).clickable(onClick = onPicker).padding(horizontal = 8.dp),
      contentAlignment = Alignment.CenterStart,
    ) {
      Row(verticalAlignment = Alignment.CenterVertically) {
        Text(ritmoName, fontSize = 12.sp, lineHeight = 15.sp, fontWeight = FontWeight.Bold, maxLines = 1, overflow = androidx.compose.ui.text.style.TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false))
        Text(" ▾", fontSize = 11.sp, color = VoltColors.dim)
      }
    }
    ArrangerBar(drums, onStep, Modifier.weight(1f), height = 34.dp, compact = true)
    if (accomp != null) AccompBar(accomp, onStep, height = 34.dp, compact = true)
    PlayButton(drums, onStep, height = 34.dp)
  }
}
