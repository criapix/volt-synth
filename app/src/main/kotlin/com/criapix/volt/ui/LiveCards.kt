package com.criapix.volt.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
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
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.PointerInputChange
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.criapix.volt.accomp.AccMode
import com.criapix.volt.accomp.AccompState
import com.criapix.volt.drums.DrumState
import com.criapix.volt.drums.EngineView
import com.criapix.volt.drums.Parts
import com.criapix.volt.midi.Target
import com.criapix.volt.mix.MixBus
import com.criapix.volt.mix.MixScale
import com.criapix.volt.mix.MixState
import com.criapix.volt.mix.MixTargets
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.withTimeoutOrNull

/** What a live card shows, already decided (pure, so it is tested). */
data class CardText(val title: String, val value: String, val dim: Boolean = false, val warn: String? = null)

/** The texts of the live cards (ui-reorg design 3.3). Pure. */
object LiveCardsUi {
  fun som(presetName: String, dirty: Boolean, fm: Boolean): CardText =
    CardText(if (fm) "SOM · FM" else "SOM · ANALÓGICO", if (dirty) "$presetName •" else presetName)

  /**
   * RITMO while stopped; "RITMO · part · bar.beat" while playing. [view].bar is 0-based inside the part and [view].globalStep
   * the step inside it; [barSteps] (null = unknown) wraps the step to find the beat, so without it only the bar is shown.
   */
  fun ritmo(ritmoName: String?, view: EngineView, stepsPerBeat: Int, barSteps: Int?): CardText {
    val value = ritmoName ?: "—"
    val label = Parts.LABELS.getOrNull(view.part)
    if (!view.playing || label == null) return CardText("RITMO", value)
    val bar = view.bar.coerceAtLeast(0) + 1
    val pos = if (barSteps != null && barSteps > 0 && stepsPerBeat > 0 && view.globalStep >= 0)
      "$bar.${Math.floorMod(view.globalStep, barSteps) / stepsPerBeat + 1}" else "$bar"
    return CardText("RITMO · $label · $pos", value)
  }

  fun acomp(mode: Int, chordName: String): CardText {
    val m = when (mode) { AccMode.AUTO -> "AUTO"; AccMode.SPLIT -> "SPLIT"; else -> "MAN" }
    return CardText("ACOMP · $m", chordName, dim = AccompUi.chordDim(mode, chordName))
  }

  fun mix(voices: Int, limit: Int): CardText = CardText("MIX", "", warn = if (limit < 16) "$voices/$limit" else null)

  /** The mixer bus a module's card controls; null for MIX and PALCO. */
  fun busOf(m: Module): Int? = when (m) {
    Module.SOM -> MixBus.SYNTH
    Module.RITMO -> MixBus.DRUMS
    Module.ACOMP -> MixBus.ACCOMP
    else -> null
  }

  /** The card background: the hue mixed into the panel colour; [open] fills it much more. */
  fun background(hue: Color, open: Boolean): Color = Hues.mix(CARD_BASE, hue, if (open) 0.45f else 0.15f)

  val CARD_BASE = Color(0xFF15161D)
}

/**
 * The live cards column (ui-reorg design 3.3): SOM, RITMO, ACOMP and MIX, each with its state, a level bar and the
 * gestures of [CardGesture] (tap opens [open], vertical drag sets the bus volume, long press mutes it).
 * [narrow] is true while a module is open on a phone: the cards show only the title and the value.
 */
@Composable
fun LiveCards(
  open: Module, onOpen: (Module) -> Unit,
  presetName: String, presetDirty: Boolean, fm: Boolean,
  drums: DrumState, accomp: AccompState?, mix: MixState?,
  voices: Int, voiceLimit: Int, narrow: Boolean, tablet: Boolean,
  onStep: () -> Unit, modifier: Modifier = Modifier,
) {
  val ritmo by drums.ritmo.collectAsStateWithLifecycle()
  val view by drums.view.collectAsStateWithLifecycle()
  // Recomposes only when the text changes (each beat), not at every engine poll.
  val ritmoText by remember(drums) {
    derivedStateOf { LiveCardsUi.ritmo(ritmo?.name, view, ritmo?.stepsPerBeat ?: 4, ritmo?.barSteps) }
  }
  val chord by remember(accomp) { accomp?.view?.map { it.chord }?.distinctUntilChanged() ?: kotlinx.coroutines.flow.flowOf("—") }
    .collectAsStateWithLifecycle("—")
  val mode by (accomp?.mode ?: remember { kotlinx.coroutines.flow.MutableStateFlow(AccMode.MANUAL) }).collectAsStateWithLifecycle()

  Column(modifier, verticalArrangement = Arrangement.spacedBy(4.dp)) {
    val common = Modifier.fillMaxWidth()
    LiveCard(Module.SOM, open, LiveCardsUi.som(presetName, presetDirty, fm), mix, onOpen, narrow, tablet, onStep, common.weight(1f))
    LiveCard(Module.RITMO, open, ritmoText, mix, onOpen, narrow, tablet, onStep, common.weight(1f))
    if (accomp != null) {
      LiveCard(Module.ACOMP, open, LiveCardsUi.acomp(mode, chord), mix, onOpen, narrow, tablet, onStep, common.weight(1f))
    }
    LiveCard(Module.MIX, open, LiveCardsUi.mix(voices, voiceLimit), mix, onOpen, narrow, tablet, onStep, common.weight(0.8f))
  }
}

@Composable
private fun LiveCard(
  module: Module, open: Module, text: CardText, mix: MixState?, onOpen: (Module) -> Unit,
  narrow: Boolean, tablet: Boolean, onStep: () -> Unit, modifier: Modifier,
) {
  val bus = LiveCardsUi.busOf(module)
  val body: @Composable () -> Unit = {
    CardBody(module, open == module, text, if (bus != null) mix else null, bus, if (module == Module.MIX) mix else null, onOpen, narrow, tablet, onStep)
  }
  if (bus != null) LearnTarget(Target.Param(MixTargets.BUSES[bus]), modifier, body)
  else Box(modifier) { body() }
}

@Composable
private fun CardBody(
  module: Module, isOpen: Boolean, text: CardText, mix: MixState?, bus: Int?, peaksMix: MixState?,
  onOpen: (Module) -> Unit, narrow: Boolean, tablet: Boolean, onStep: () -> Unit,
) {
  val hue = ModuleHues.of(module)
  // Only the bus cards are LearnTargets; the MIX card keeps opening while learning.
  val learning = LocalLearn.current != null && bus != null
  val frame = LocalFrame.current
  val buses = mix?.buses?.collectAsStateWithLifecycle()
  val busState = if (bus != null) buses?.value?.getOrNull(bus) else null
  val muted = busState?.muted == true
  val shape = RoundedCornerShape(9.dp)
  val titleSp = if (tablet) 10f else 8.5f
  val valueSp = if (tablet) 15f else if (narrow) 11f else 13f
  val onOpenNow by rememberUpdatedState(onOpen)
  val onStepNow by rememberUpdatedState(onStep)
  val mixNow by rememberUpdatedState(mix)

  var m = Modifier.fillMaxSize().clip(shape).background(LiveCardsUi.background(hue, isOpen), shape)
  if (isOpen) m = m.border(1.5.dp, hue, shape)
  // While learning, the LearnTarget overlay owns the touches: no gesture here.
  if (!learning) m = m.pointerInput(module, bus) {
    val slop = viewConfiguration.touchSlop
    awaitEachGesture {
      val down = awaitFirstDown(requireUnconsumed = false)
      down.consume()
      val m0 = mixNow
      val startPos = if (bus != null && m0 != null) m0.position(bus) else 0f
      var kind = CardGesture.Kind.PENDING
      fun track(ev: List<PointerInputChange>) = ev.firstOrNull { it.id == down.id }
      val decided = withTimeoutOrNull(CardGesture.LONG_MS) {
        while (true) {
          val c = track(awaitPointerEvent().changes) ?: return@withTimeoutOrNull CardGesture.Kind.NONE
          val k = CardGesture.classify(
            c.position.x - down.position.x, c.position.y - down.position.y,
            c.uptimeMillis - down.uptimeMillis, !c.pressed, slop,
          )
          if (k != CardGesture.Kind.PENDING) { c.consume(); return@withTimeoutOrNull k }
          c.consume()
        }
        @Suppress("UNREACHABLE_CODE") CardGesture.Kind.NONE
      }
      kind = decided ?: CardGesture.Kind.LONG
      when (kind) {
        CardGesture.Kind.TAP -> onOpenNow(module)
        CardGesture.Kind.LONG -> if (bus != null) {
          val mm = mixNow
          if (mm != null) { mm.setMute(bus, !mm.buses.value[bus].muted); onStepNow() }
        }
        else -> {}
      }
      // Keep consuming until the finger lifts; a vertical drag moves the fader meanwhile.
      if (kind == CardGesture.Kind.LONG || kind == CardGesture.Kind.VDRAG || kind == CardGesture.Kind.NONE) {
        while (true) {
          val c = track(awaitPointerEvent().changes) ?: break
          c.consume()
          if (kind == CardGesture.Kind.VDRAG && bus != null) {
            mixNow?.setPosition(bus, CardGesture.dragPos(startPos, c.position.y - down.position.y, density))
          }
          if (!c.pressed) break
        }
      }
    }
  }

  Box(m) {
    Column(
      Modifier.fillMaxSize().padding(horizontal = if (tablet) 10.dp else 7.dp, vertical = if (tablet) 7.dp else 4.dp),
      verticalArrangement = Arrangement.Center,
    ) {
      Row(verticalAlignment = Alignment.CenterVertically) {
        Text(
          text.title, fontSize = titleSp.sp, lineHeight = (titleSp + 2).sp, fontWeight = FontWeight.Bold, letterSpacing = 0.6.sp,
          color = hue, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false),
        )
        if (muted) {
          Text(
            "MUDO", fontSize = 7.sp, lineHeight = 9.sp, fontWeight = FontWeight.Bold, color = Color.Black,
            modifier = Modifier.padding(start = 4.dp).background(VoltColors.danger, RoundedCornerShape(3.dp)).padding(horizontal = 3.dp),
          )
        }
      }
      if (text.value.isNotEmpty()) {
        Text(
          text.value, fontSize = valueSp.sp, lineHeight = (valueSp + 3).sp, fontWeight = FontWeight.Bold,
          color = if (text.dim || muted) VoltColors.text.copy(alpha = 0.4f) else VoltColors.text,
          maxLines = 1, overflow = TextOverflow.Ellipsis,
        )
      }
      if (!narrow && bus != null) {
        Box(
          Modifier.padding(top = 3.dp).fillMaxWidth().height(if (tablet) 6.dp else 4.dp)
            .drawBehind {
              val r = CornerRadius(size.height / 2)
              drawRoundRect(Color.Black.copy(alpha = 0.35f), cornerRadius = r)
              val pos = mixNow?.position(bus) ?: MixScale.UNITY_POS
              drawRoundRect(if (muted) hue.copy(alpha = 0.3f) else hue, size = Size(size.width * pos, size.height), cornerRadius = r)
            },
        )
      }
      if (module == Module.MIX && text.warn != null) {
        Text(text.warn, fontSize = 10.sp, lineHeight = 12.sp, fontWeight = FontWeight.Bold, color = VoltColors.danger, maxLines = 1)
      }
    }
    if (module == Module.MIX && !narrow && peaksMix != null) {
      // Three small peak meters, read in the draw block so they repaint per frame without recomposing.
      Box(
        Modifier.align(Alignment.CenterEnd).padding(end = 8.dp).width(if (tablet) 30.dp else 22.dp).fillMaxHeight(0.6f)
          .drawBehind {
            frame?.value
            val peaks = peaksMix.peaks.value
            val gap = 2.dp.toPx()
            val w = (size.width - gap * 2) / 3f
            for (i in 0 until 3) {
              val x = i * (w + gap)
              drawRect(Color.Black.copy(alpha = 0.35f), Offset(x, 0f), Size(w, size.height))
              val h = size.height * MixScale.peakToPos(peaks.getOrElse(i) { 0f })
              drawRect(hue, Offset(x, size.height - h), Size(w, h))
            }
          },
      )
    }
  }
}
