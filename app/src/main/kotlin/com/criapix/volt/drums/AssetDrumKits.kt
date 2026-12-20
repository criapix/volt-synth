package com.criapix.volt.drums

import android.content.res.AssetManager

/** Factory kits from assets/drumkits, ordered by file name. */
class AssetDrumKits(private val assets: AssetManager, private val dir: String = "drumkits") : DrumKitSource {
  override fun list(): List<Pair<String, String>> =
    (assets.list(dir) ?: emptyArray()).filter { it.endsWith(".json") }.sorted()
      .map { name -> name.removeSuffix(".json") to assets.open("$dir/$name").bufferedReader().use { it.readText() } }
}

/** Factory rhythms from the .txt files of assets/ritmos/<folder>; the stem is "<folder>/<file>". */
class AssetRitmos(private val assets: AssetManager, private val dir: String = "ritmos") : RitmoSource {
  override fun list(): List<Pair<String, String>> =
    (assets.list(dir) ?: emptyArray()).sorted().flatMap { folder ->
      (assets.list("$dir/$folder") ?: emptyArray()).filter { it.endsWith(".txt") }.sorted()
        .map { name -> "$folder/${name.removeSuffix(".txt")}" to assets.open("$dir/$folder/$name").bufferedReader().use { it.readText() } }
    }
}

/** assets/percussao.json, or [Percussion.EMPTY] while the file is missing or unreadable. */
fun loadPercussion(assets: AssetManager, log: (String) -> Unit = {}): Percussion =
  try { Percussion.parse(assets.open("percussao.json").bufferedReader().use { it.readText() }) }
  catch (e: java.io.FileNotFoundException) { Percussion.EMPTY }
  catch (e: Exception) { log("PERCUSSÃO percussao.json ilegível: ${e.message}"); Percussion.EMPTY }
