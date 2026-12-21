package com.criapix.volt.drums

/** A drum voice model: its position in the engine's Model enum, its name and the labels of the p1..p8 it uses. */
data class DrumModel(val index: Int, val name: String, val labels: List<String>)

/** The 15 models in engine order (models.h). Labels come from the p1..p8 table there. */
object DrumModels {
  val ALL = listOf(
    DrumModel(0, "808 bumbo", listOf("Tom (brilho)", "Queda de pitch", "Clique", "Drive")),
    DrumModel(1, "909 bumbo", listOf("Ataque (clique)", "Queda de pitch", "Tempo da queda", "Tom do ruído", "Drive")),
    DrumModel(2, "Caixa analógica", listOf("Tom (osc 1 vs 2)", "Esteira (ruído)", "Decay do ruído", "Cor do ruído", "Queda de pitch")),
    DrumModel(3, "Tom analógico", listOf("Queda de pitch", "Ruído", "Tom")),
    DrumModel(4, "Palmas", listOf("Espaçamento", "Rajadas", "Cauda", "Cor", "Ressonância")),
    DrumModel(5, "Metal 808", listOf("Tom (filtro)", "Ressonância", "Osc/ruído", "Passa-altas", "Ataque")),
    DrumModel(6, "Cowbell", listOf("Tom (filtro)", "Ataque", "Corpo")),
    DrumModel(7, "Aro / clave", listOf("Tom", "Clique", "Aro ↔ clave")),
    DrumModel(
      8, "FM",
      listOf("Razão A", "Índice A", "Decay do índice", "Feedback", "Ruído", "Queda de pitch", "Razão B (inarmônica)", "Mistura do par B"),
    ),
    DrumModel(
      9, "Pele (modal)",
      listOf("Material", "Dureza da baqueta", "Posição", "Casco", "Queda de pitch", "Escovinha", "Abafamento", "Clique do batedor"),
    ),
    DrumModel(10, "Caixa acústica", listOf("Tensão", "Esteira", "Decay da esteira", "Dureza", "Escovinha", "Aro", "Abafamento")),
    DrumModel(11, "Prato", listOf("Brilho", "Densidade", "Cúpula", "Ataque", "Escovinha", "Chimbal ↔ prato")),
    // Arranger design 6.1; the meaning of p1..p8 is in models.h. Base pitches: pandeiro 200 Hz, cuíca 440 Hz.
    DrumModel(
      12, "Pandeiro",
      listOf("Tensão", "Platinela", "Abafamento", "Dedo ↔ palma", "Brilho da platinela", "Duração da platinela", "Nível da pele", "Rajada"),
    ),
    DrumModel(
      13, "Chocalho",
      listOf("Densidade", "Grão", "Cor", "Arrasto", "Raspado", "Ressonância", "Taxa do raspado"),
    ),
    DrumModel(14, "Cuíca", listOf("Altura", "Glissando", "Aspereza", "Formante", "Taxa do atrito", "Brilho")),
  )

  val NAMES: List<String> = ALL.map { it.name }

  /** The model for a value of the "<track>.model" parameter (clamped). */
  fun of(index: Int): DrumModel = ALL[index.coerceIn(0, ALL.lastIndex)]
}
