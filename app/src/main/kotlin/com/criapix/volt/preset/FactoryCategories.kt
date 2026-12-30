package com.criapix.volt.preset

/**
 * The category of each voice of the DX7 cartridges shipped with the app, so FM voices share the shelves of the
 * analog presets. One letter per voice, in cartridge order (32 per bank), picked by hand from the voice names.
 */
object FactoryCategories {
  private val CODES = mapOf(
    'P' to "Piano", 'K' to "Keys", 'O' to "Organ", 'B' to "Bass", 'L' to "Lead", 'D' to "Pad", 'S' to "Strings",
    'R' to "Brass", 'W' to "Winds", 'G' to "Guitar", 'U' to "Pluck", 'M' to "Mallets", 'C' to "Perc", 'V' to "Voice",
    'X' to "FX",
  )

  val BANKS: Map<String, String> = mapOf(
    "rom1a" to "RRRSSSSPPPKGGLBBOOKKMMGWMMMCXVXX",
    "rom1b" to "PPKKKPKKKKKKOOOOOOOOOGGGGGGGGGBB",
    "rom2a" to "WWWWWWSSSSSRRRRRWWWVVMMMMCCMCCCC",
    "rom2b" to "LLLLKKKKRROOVSBBWMKMDCDDDXXXXXXX",
    "rom3a" to "WKSSRRMKPOOBKWGUWBGCLMLVKXXXXXRX",
    "rom3b" to "PPPPKKKKKKKKOOOOOOOKGGGGGGGGGBBB",
    "rom4a" to "WWWWWWRRRRRRSSSSSSSSMMWMVMCCCCMM",
    "rom4b" to "KRUKDWMDMSSLPRCKOKXXXXDDDXXXXXXX",
  )

  /** The category of voice [index] (0-based) of the cartridge [stem]; null for a cartridge not in the table. */
  fun of(stem: String, index: Int): String? =
    BANKS[stem.lowercase()]?.getOrNull(index)?.let { CODES.getValue(it) }
}
