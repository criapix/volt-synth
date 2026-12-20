package com.criapix.volt.accomp

import com.criapix.volt.preset.PresetCodec
import com.criapix.volt.preset.PresetLibrary
import com.criapix.volt.Params

/** [LayerPresets] over the synth preset library: the layers can use any preset of the bank. */
class LibraryLayerPresets(private val library: PresetLibrary, private val params: Params) : LayerPresets {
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
