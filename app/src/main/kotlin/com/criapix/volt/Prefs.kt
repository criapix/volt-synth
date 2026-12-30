package com.criapix.volt

import android.content.Context
import com.criapix.volt.preset.FavoriteStore

class Prefs(context: Context) : FavoriteStore, com.criapix.volt.ui.DeckStore {
  private val p = context.getSharedPreferences("volt", Context.MODE_PRIVATE)

  var haptics: Boolean
    get() = p.getBoolean("haptics", true)
    set(v) = p.edit().putBoolean("haptics", v).apply()

  /** Polyphony cap chosen in the settings: 8, 12 or 16. */
  var maxVoices: Int
    get() = p.getInt("maxVoices", 16)
    set(v) = p.edit().putInt("maxVoices", v).apply()

  /** The learned MIDI map, MidiMap.encode() format. */
  var midiMap: String
    get() = p.getString("midiMap", "") ?: ""
    set(v) = p.edit().putString("midiMap", v).apply()

  /** -1 = Omni (every channel), else 0..15. */
  var midiChannel: Int
    get() = p.getInt("midiChannel", -1)
    set(v) = p.edit().putInt("midiChannel", v).apply()

  /** The drum machine's MIDI channel: -1 = off, else 0..15 (default 9 = channel 10). */
  var drumChannel: Int
    get() = p.getInt("drumChannel", 9)
    set(v) = p.edit().putInt("drumChannel", v).apply()

  var softTakeover: Boolean
    get() = p.getBoolean("softTakeover", true)
    set(v) = p.edit().putBoolean("softTakeover", v).apply()

  /** The deck height per module (ui-reorg design 7), DeckPrefs' keys. */
  override fun load(key: String): Int? = if (p.contains(key)) p.getInt(key, 0) else null
  override fun save(key: String, value: Int) = p.edit().putInt(key, value).apply()

  // getStringSet returns a set that must not be modified; copy it.
  override fun load(): Set<String> = p.getStringSet("favorites", emptySet())!!.toSet()
  override fun save(ids: Set<String>) = p.edit().putStringSet("favorites", HashSet(ids)).apply()
}
