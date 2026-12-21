#pragma once
#include <cstdint>

// The contract every drum model follows. A model is a small struct with exactly:
//
//   void start(const HitParams& h);  // a new hit; may be called while still sounding (retrigger, no click: ramp from the current output)
//   float tick();                    // next mono sample, roughly -1..1 (peak about 0.5..0.9 at velocity 1, decay 1 s)
//   bool done() const;               // true once silent (below about -80 dBFS) and nothing pending
//
// Rules: no allocation, no locks, no I/O, no std::function; all state lives in the struct.
// Deterministic: noise comes from a member volt::Rng seeded in start() from HitParams::seed.
// HitParams::decay is the main amplitude decay, in seconds to about -60 dB: honour it so kits can
// set a closed hat (0.05 s) and a crash (2 s) with the same model.
namespace volt::drums {

enum Model : int {
  kKick808,     // analog: bridged-T style damped sine with a small pitch drop
  kKick909,     // analog: oscillator with a fast pitch envelope plus a filtered noise click
  kSnareAnalog, // analog: two damped oscillators (about 180 and 330 Hz) plus high-passed noise
  kTomAnalog,   // analog: sine with a pitch drop and a little noise
  kClap,        // analog: band-passed noise in 2..5 quick bursts and a tail
  kMetal,       // analog: six detuned square oscillators through two band-passes (808 hats, cymbals)
  kCowbell,     // analog: two square oscillators (about 540 and 800 Hz) through a band-pass
  kRim,         // analog: short high-Q resonators (rimshot to claves)
  kFm,          // FM: two operator pairs with exponential envelopes (bells, metallic toms, cymbals)
  kModalDrum,   // modal: membrane modes plus shell, excited by stick, mallet or brush (acoustic kick and toms)
  kModalSnare,  // modal: membrane plus snare wires (acoustic snare, brushes)
  kCymbal,      // noise-excited wide bands + few ping/bell modes (acoustic hats, crash, ride with bell)
  kPandeiro,    // modal skin + jingles (platinelas): arranger design 6.1
  kChocalho,    // granular noise shaker: ganzá, caxixi, shaker, guiro
  kCuica,       // friction drum: sine with pitch glide and a formant
  kModelCount
};

// What the model reads at the start of a hit. p[0..7] are p1..p8 of the track (0..1).
//
// Base pitch (tune = 0) and the meaning of p1..p8 per model (the UI labels come from this table):
//   kKick808     55 Hz   p1 tom (brilho)        p2 queda de pitch   p3 clique         p4 drive
//   kKick909     50 Hz   p1 ataque (clique)     p2 queda de pitch   p3 tempo da queda p4 tom do ruído  p5 drive
//   kSnareAnalog 180 Hz  p1 tom (osc 1 vs 2)    p2 esteira (ruído)  p3 decay do ruído p4 cor do ruído  p5 queda de pitch
//   kTomAnalog   100 Hz  p1 queda de pitch      p2 ruído            p3 tom
//   kClap        1 kHz   p1 espaçamento         p2 rajadas (2..5)   p3 cauda          p4 cor           p5 ressonância
//   kMetal       ~400 Hz p1 tom (filtro)        p2 ressonância      p3 osc/ruído      p4 passa-altas   p5 ataque
//   kCowbell     540 Hz  p1 tom (filtro)        p2 ataque           p3 corpo
//   kRim         1.7 kHz p1 tom                 p2 clique           p3 aro<->clave
//   kFm          200 Hz  p1 razão A             p2 índice A         p3 decay do índice p4 feedback      p5 ruído
//                        p6 queda de pitch      p7 razão B (inarmônica) p8 mistura do par B
//   kModalDrum   60 Hz   p1 material            p2 dureza da baqueta p3 posição       p4 casco         p5 queda de pitch
//                        p6 escovinha           p7 abafamento       p8 clique do batedor
//   kModalSnare  190 Hz  p1 tensão              p2 esteira          p3 decay da esteira p4 dureza       p5 escovinha
//                        p6 aro                 p7 abafamento
//   kCymbal      ~3 kHz  p1 brilho              p2 densidade        p3 cúpula         p4 ataque        p5 escovinha
//                        p6 chimbal<->prato
//   kPandeiro    200 Hz  p1 tensão (pitch)      p2 platinela        p3 abafamento     p4 dedo<->palma  p5 brilho da platinela
//                        p6 duração da platinela p7 nível da pele p8 rajada (impactos das platinelas)
//   kChocalho    2.5-10k p1 densidade (150..3000 grãos/s) p2 grão (1..12 ms) p3 cor (centro do filtro, tune a move)
//                        p4 arrasto (tempo de subida) p5 raspado (0 grãos .. 1 sulcos regulares) p6 ressonância
//                        p7 taxa do raspado (50..140 sulcos/s)
//   kCuica       440 Hz  p1 altura (+-6 st)     p2 glissando (0..7 st) p3 aspereza     p4 formante      p5 taxa do atrito
//                        p6 brilho (harmônicos)
//
// Articulation (HitParams::artic, design 6.2; 0 always sounds as the model always did):
//   kModalDrum   0 aberta   1 abafada   2 tapa   3 aro / bacalhau (uma oitava e pouco acima, seco)
//   kModalSnare  0 normal   1 cross-stick (clique de madeira curto, sem esteira)   2 tapa na pele   3 rimshot
//   kSnareAnalog 0 normal   1 cross-stick (clique curto e agudo, quase sem ruído)
//   kFm          0 grave / aberto   1 agudo / fechado (uma quarta acima, decay x0.55)
//   kPandeiro    0 polegar  1 tapa  2 platinela (só as platinelas)  3 abafado
//   kChocalho    0 ida      1 volta (mais curta, mais aguda)  2 arrasto longo (guiro)
//   kCuica       0 aguda (sobe)  1 grave (cerca de uma sexta abaixo, desce)
//   kCowbell, kRim  0 normal   1 abafado (decay e ressonância curtos)
//   the others ignore it
struct HitParams {
  float sr = 48000.0f;
  float tune = 0.0f;      // semitones from the model's base pitch, -24..24
  float decay = 0.5f;     // seconds, 0.01..8
  float p[8] = {0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f};
  float velocity = 1.0f;  // 0..1: level and, where it makes sense, brightness
  bool accent = false;    // a little louder and brighter
  int artic = 0;          // 0..3 articulation of the step (arranger design 6.2); pads and MIDI send 0 unless mapped
  uint32_t seed = 1;      // for the model's noise
};

}  // namespace volt::drums
