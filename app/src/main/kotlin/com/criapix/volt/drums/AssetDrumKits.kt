package com.criapix.volt.drums

import android.content.res.AssetManager

/** Factory kits from assets/drumkits, ordered by file name. */
class AssetDrumKits(private val assets: AssetManager, private val dir: String = "drumkits") : DrumKitSource {
  override fun list(): List<Pair<String, String>> =
    (assets.list(dir) ?: emptyArray()).filter { it.endsWith(".json") }.sorted()
      .map { name -> name.removeSuffix(".json") to assets.open("$dir/$name").bufferedReader().use { it.readText() } }
}
