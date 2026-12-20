package com.criapix.volt.drums

import com.criapix.volt.Params
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.floatOrNull
import kotlinx.serialization.json.jsonObject

/**
 * The named percussion sounds of assets/percussao.json (arranger design 6.3): each is a track recipe
 * (the 15 per-track parameters, real values) that a rhythm applies to one of P1..P6 (tracks 10..15).
 */
class Percussion(private val sounds: Map<String, Map<String, Float>>, private val artic: Map<String, List<String>> = emptyMap()) {
  companion object {
    const val FORMAT = "volt-percussao"
    /** The parameter suffixes of a track, in table order. */
    val FIELDS = listOf("model", "level", "pan", "tune", "decay", "send", "era", "p1", "p2", "p3", "p4", "p5", "p6", "p7", "p8")
    /** The valid sound names (design 6.3). */
    val NAMES = setOf(
      "surdo", "surdo-2", "tamborim", "caixa-samba", "repique", "pandeiro", "agogo", "ganza", "caxixi", "shaker",
      "guiro", "cuica", "triangulo", "zabumba", "conga", "conga-grave", "bongo", "timbal", "timbales", "clave",
      "cowbell", "cowbell-latino", "pandeirola", "maracas", "chocalho-axe", "atabaque",
    )
    val EMPTY = Percussion(emptyMap())

    /** Reads the file's text; throws when it is not a percussion file. */
    fun parse(text: String): Percussion {
      val root = Json.parseToJsonElement(text.removePrefix("﻿")).jsonObject
      require((root["format"] as? JsonPrimitive)?.content == FORMAT) { "Não é um arquivo de percussão" }
      val sons = root["sons"] as? JsonObject ?: throw IllegalArgumentException("sem 'sons'")
      val sounds = sons.mapValues { (_, v) ->
        (v as? JsonObject).orEmpty().mapNotNull { (k, x) -> (x as? JsonPrimitive)?.floatOrNull?.let { k to it } }.toMap()
      }
      val artic = (root["artic"] as? JsonObject).orEmpty().mapValues { (_, v) ->
        (v as? JsonArray).orEmpty().map { (it as? JsonPrimitive)?.content ?: "" }
      }
      return Percussion(sounds, artic)
    }
  }

  fun has(name: String) = name in sounds
  fun names(): Set<String> = sounds.keys

  /** The articulation labels (0..3) of a sound, or null when the file has none for it. */
  fun articLabels(name: String): List<String>? = artic[name]

  /**
   * Writes the recipe [name] into [values] (normalized, indexed by drum param id) on perc slot [slot] (0..5 = P1..P6).
   * False when the sound is unknown. Parameters the recipe lacks keep their value.
   */
  fun apply(values: FloatArray, slot: Int, name: String, params: Params): Boolean {
    val r = sounds[name] ?: return false
    if (slot !in 0 until 6) return false
    val key = DrumTracks.KEYS[DrumTracks.PERC_FIRST + slot]
    for (f in FIELDS) {
      val v = r[f] ?: continue
      val p = params["$key.$f"] ?: continue
      if (v.isFinite()) values[p.id] = p.toNorm(v)
    }
    return true
  }
}
