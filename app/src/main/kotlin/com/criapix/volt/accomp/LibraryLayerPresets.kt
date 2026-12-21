package com.criapix.volt.accomp

import com.criapix.volt.preset.PresetCodec
import com.criapix.volt.preset.PresetLibrary
import com.criapix.volt.Params

/** [LayerPresets] over the synth preset library: the layers can use any preset of the bank. */
class LibraryLayerPresets(private val library: PresetLibrary, private val params: Params) : LayerPresets {
  companion object {
    /** Factory stems over 12 % of a core with 16 voices in the `-Stress` table of NOTES.md (acomp design 7.7). */
    val HEAVY = setOf("081-vento", "032-pad-escuro", "001-init", "041-metais-salto", "060-pluck-vidro", "104-trompas", "042-metais-lentos")
  }

  override fun heavy(id: String): Boolean = (resolve(id) ?: id).removePrefix(PresetLibrary.FACTORY) in HEAVY

  override fun all(): List<LayerPresetRef> = library.all().map { LayerPresetRef(it.id, it.name, it.category) }

  override fun resolve(id: String): String? {
    val refs = library.all()
    return refs.firstOrNull { it.id == id }?.id ?: refs.firstOrNull { it.id == PresetLibrary.FACTORY + id }?.id
  }

  override fun values(id: String): FloatArray? {
    val full = resolve(id) ?: return null
    return runCatching { PresetCodec.toValues(library.read(full), params) }.getOrNull()
  }
}
