package com.criapix.volt.ui

import androidx.compose.ui.graphics.Color

/**
 * The shell of the reorganized screen (ui-reorg design 3): what is open in the upper area, the deck's height, the phone or
 * tablet geometry and the gestures of the live cards. Pure, so it is tested; the composables read it.
 */
enum class Module(val label: String) {
  PALCO("PALCO"), SOM("SOM"), RITMO("RITMO"), ACOMP("ACOMP"), MIX("MIX");

  companion object {
    /** The modules that have a live card, top to bottom. */
    val CARDS = listOf(SOM, RITMO, ACOMP, MIX)
  }
}

/** The fixed colour of each module: its card, its title in the top bar and its selected buttons. */
object ModuleHues {
  val SOM = Color(0xFFFF9A52)
  val RITMO = Color(0xFFF7D046)
  val ACOMP = Color(0xFF4FD1E8)
  val MIX = Color(0xFFB9A2FF)
  val PALCO = Color(0xFFE8E8EE)

  fun of(m: Module): Color = when (m) {
    Module.PALCO -> PALCO
    Module.SOM -> SOM
    Module.RITMO -> RITMO
    Module.ACOMP -> ACOMP
    Module.MIX -> MIX
  }
}

/** The three heights of the deck (ui-reorg design 3.4). */
enum class DeckHeight {
  CHEIO, COMPACTO, MINIMO;

  /** A tap on the grip: CHEIO → COMPACTO → MÍNIMO → CHEIO. */
  fun next(): DeckHeight = entries[(ordinal + 1) % entries.size]

  /** Dragging the grip by [steps] notches: up (negative) grows the deck, down shrinks it; clamped at the ends. */
  fun dragged(steps: Int): DeckHeight = entries[(ordinal + steps).coerceIn(0, entries.size - 1)]

  companion object {
    /** The height a module starts with before the user picks one. */
    fun defaultFor(m: Module): DeckHeight = if (m == Module.RITMO) COMPACTO else CHEIO
  }
}

/** Where the deck height of each module is kept (Prefs in the app, a map in tests): null when never chosen. */
interface DeckStore {
  fun load(key: String): Int?
  fun save(key: String, value: Int)
}

/** The deck height per module, with the defaults of [DeckHeight.defaultFor]. */
class DeckPrefs(private val store: DeckStore) {
  private fun key(m: Module) = "deck.${m.name.lowercase()}"

  fun get(m: Module): DeckHeight = store.load(key(m))?.let { DeckHeight.entries.getOrNull(it) } ?: DeckHeight.defaultFor(m)

  fun set(m: Module, h: DeckHeight) = store.save(key(m), h.ordinal)
}

/**
 * The sizes of the shell for an available area of [widthDp] x [heightDp] (ui-reorg design 3.5). A tablet keeps the deck
 * CHEIO and has no grip; a phone uses the module's chosen height.
 */
data class ShellLayout(
  val tablet: Boolean,
  /** Width of the live cards column with nothing open, and with a module open. */
  val cardsWidthDp: Float,
  val cardsWidthOpenDp: Float,
  /** Keyboard height of the CHEIO and COMPACTO decks. */
  val keysFullDp: Float,
  val keysCompactDp: Float,
  /** Height of one arranger row in the deck and of the top bar. */
  val rowDp: Float,
  val topBarDp: Float,
) {
  /** The height the deck will take with [h] (the grip included), for the upper area to know what is left. */
  fun deckDp(h: DeckHeight): Float {
    val grip = if (tablet) 0f else GRIP_DP
    val pad = 10f
    return grip + pad + when (if (tablet) DeckHeight.CHEIO else h) {
      DeckHeight.CHEIO -> rowDp + 4f + keysFullDp
      DeckHeight.COMPACTO -> rowDp + 4f + keysCompactDp
      DeckHeight.MINIMO -> rowDp
    }
  }

  /** The upper area's height for a total screen height of [heightDp]. */
  fun upperDp(heightDp: Float, h: DeckHeight): Float = heightDp - topBarDp - deckDp(h)

  /** The deck height actually used: always CHEIO on a tablet. */
  fun effective(h: DeckHeight): DeckHeight = if (tablet) DeckHeight.CHEIO else h

  companion object {
    const val GRIP_DP = 12f
    const val TABLET_MIN_WIDTH = 1000f
    const val TABLET_MIN_HEIGHT = 600f

    fun of(widthDp: Float, heightDp: Float): ShellLayout {
      val tablet = widthDp >= TABLET_MIN_WIDTH && heightDp >= TABLET_MIN_HEIGHT
      return if (tablet) ShellLayout(true, 190f, 190f, 150f, 150f, 40f, 52f)
      else ShellLayout(false, 140f, 110f, 84f, 46f, 26f, 42f)
    }
  }
}

/** How a touch on a live card is read (ui-reorg design 3.3). */
object CardGesture {
  enum class Kind {
    /** Still undecided: the finger is down, has not moved past the slop and the long press has not elapsed. */
    PENDING,
    /** Lifted early and still: open the module (or close it). */
    TAP,
    /** Held still for [LONG_MS]: toggle the bus mute. */
    LONG,
    /** Moved past the slop mostly up or down: drag the bus volume. */
    VDRAG,
    /** Moved past the slop mostly sideways: nothing. */
    NONE,
  }

  const val LONG_MS = 500L

  /** Dragging this many dp covers the whole fader scale (0..1). */
  const val FULL_SCALE_DP = 120f

  /**
   * The gesture after the finger moved ([dx], [dy] in px since it went down), for [elapsedMs], [released] or not.
   * [slop] is the platform touch slop in px. Once the result is not PENDING the caller keeps it for the rest of the touch.
   */
  fun classify(dx: Float, dy: Float, elapsedMs: Long, released: Boolean, slop: Float): Kind {
    val moved = dx * dx + dy * dy > slop * slop
    return when {
      moved && kotlin.math.abs(dy) > kotlin.math.abs(dx) -> Kind.VDRAG
      moved -> Kind.NONE
      elapsedMs >= LONG_MS -> Kind.LONG
      released -> Kind.TAP
      else -> Kind.PENDING
    }
  }

  /** The fader position after a vertical drag of [dyPx] (down is positive) from [startPos], with [pxPerDp] density. */
  fun dragPos(startPos: Float, dyPx: Float, pxPerDp: Float): Float =
    (startPos - dyPx / (FULL_SCALE_DP * pxPerDp)).coerceIn(0f, 1f)
}
