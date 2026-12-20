# Bateria eletrônica e sequenciador: plano de implementação (plano 7)

> **Para o Claude:** executar com superpowers:subagent-driven-development. Cada frente é um agente (modelo Sonnet) com dono exclusivo dos seus arquivos.

**Objetivo:** implementar o design [2026-12-20-volt-drums-design.md](2026-12-20-volt-drums-design.md): motor de bateria por síntese (12 vozes), sequenciador de 12 trilhas, bus próprio, 8 kits de fábrica, tela BATERIA, pads, REC e MIDI no canal 10.

**Arquitetura:** `volt::drums::DrumMachine` dentro do `volt::Engine`, com tabela de parâmetros própria (`drums/drum_params.h`), padrões entregues por caixa de correio de buffer triplo (`drums/mailbox.h`) e mixagem depois do fade do synth, antes do limitador. No Kotlin, o pacote `com.criapix.volt.drums` tem o estado (`DrumState`), os codecs e as bibliotecas; a tela BATERIA fica em `ui/`.

**Tecnologia:** C++20 (MSVC no PC, clang do NDK no app), Kotlin + Compose, kotlinx.serialization, testes próprios do motor (`engine/tests/test.h`) e JUnit no JVM.

---

## 0. Base comum (feita, commit "drums spine")

Já estão no repositório e compilam (138 testes do motor passando). **Leia antes de começar qualquer frente:**

| Arquivo | O que define |
|---|---|
| `engine/src/drums/drum_params.h/.cpp` | Tabela da bateria: 12 trilhas × 15 parâmetros (`trackParam(t, k)`), mais 18 globais (era, sala, bus, volume). `drumParams()`, `drumDenorm`, `drumNorm`, `drumParamIndex`. Trilhas `kTrKick..kTrPerc2`, chaves `kTrackKeys` |
| `engine/src/drums/models.h` | Contrato dos modelos (`start`/`tick`/`done`), `HitParams`, enum `Model`, **a tabela de significado de p1..p8 por modelo e o tom base** |
| `engine/src/drums/models_analog.h`, `models_fm.h`, `models_modal.h` | Stubs dos modelos (silêncio) |
| `engine/src/drums/era.h` | Stub de `EraStage` |
| `engine/src/drums/bus.h`, `bus.cpp` | Stub de `DrumBus` e `BusSettings` |
| `engine/src/drums/pattern.h/.cpp` | `Pattern`/`PatternTrack`/`Step`, codificação em ints (`decodePattern`, `encodePattern`) |
| `engine/src/drums/mailbox.h` | `PatternMailbox` (buffer triplo) |
| `engine/src/drums/sequencer.h/.cpp` | Interface do `Sequencer` (stub) |
| `engine/src/drums/drum_voice.h` | `DrumVoice`: despacha para o modelo |
| `engine/src/drums/drum_machine.h/.cpp` | Interface do `DrumMachine`, layout do `readState` (40 ints); stub |
| `engine/src/engine.h/.cpp`, `event_queue.h` | Eventos `Drum*`, `postKit`, `postPattern`, mixagem, `arpBpm()` |
| `app/src/main/cpp/jni.cpp`, `Native.kt` | `drumParamTable`, `drumSetParam`, `drumLoadKit`, `drumTrigger`, `drumPlay`, `drumBpm`, `drumScopeTrack`, `drumPattern`, `drumState`, `drumScope`, `drumPeak` |
| `app/src/test/resources/drum_params.txt` | A tabela da bateria no formato de `Native.drumParamTable`, para os testes Kotlin (o teste `drum_params_golden_file_matches_the_table` a mantém em dia) |
| `engine/tests/test_drum_*.cpp` | Um arquivo de teste por frente, já registrado no `engine/CMakeLists.txt` |

Decisões da base, com motivo (vão para `docs/NOTES.md`):
- **Tabela própria, não o `params.def`.** No `params.def`, carregar um preset do synth (`postPatch`, `SynthState.load`, `PresetCodec`) sobrescreveria o kit; o `PanelTest` exigiria lugar no PAINEL para ~200 ids; e, no FM, todo knob da bateria dispararia `fm_->setPatch`. Custo: o MIDI Learn não alcança parâmetros da bateria nesta versão.
- **BPM:** com o sequenciador tocando, o arpejador segue o BPM da bateria; parado, usa o `arp.bpm` do preset (presets antigos não mudam).
- **Mixagem:** `tanh(synth·vol·fadeGain + drums)`. A troca de preset do synth não derruba a bateria.

## Regras para todas as frentes

1. **Só edite os arquivos que a sua frente possui** (tabela abaixo). Se precisar mudar algo de outra frente ou da base, pare e descreva o pedido no relatório final.
2. **Não faça commit.** O coordenador revisa e faz o commit.
3. Motor no PC (PowerShell, na raiz do repositório), **cada frente no próprio diretório de build**:
   ```powershell
   . .\tools\env.ps1
   cmake -S engine -B build\engine-<frente> -G Ninja -DCMAKE_BUILD_TYPE=Release -DVOLT_TESTS=ON
   cmake --build build\engine-<frente>
   .\build\engine-<frente>\volt_tests.exe drum      # filtro por substring do nome do teste
   ```
   Outras frentes editam arquivos ao mesmo tempo. Se o build falhar num arquivo que não é seu, espere um minuto e tente de novo; nunca o edite. Escreva cada arquivo seu sempre num estado que compila.
4. Kotlin: **só uma execução do Gradle por vez em toda a máquina**; só a frente E (onda 1) e a F (onda 2) rodam Gradle: `.\gradlew.bat :app:compileDebugKotlin :app:testDebugUnitTest --console=plain`.
5. Thread de áudio: nada de alocação, trava, E/S, exceção, `std::function` ou `std::vector` que cresça. O teste `alloc_*` vai fuzzar tudo.
6. Estilo: o do código existente (2 espaços, comentários em inglês no código, textos de UI em português). Testes primeiro (TDD), depois a implementação.
7. No relatório final: o que foi feito, o resultado dos testes (colado), desvios do plano com motivo, e o que ficou em aberto.

## Donos dos arquivos

| Frente | Onda | Arquivos (exclusivos) |
|---|---|---|
| A Sequenciador | 1 | `engine/src/drums/sequencer.h` (parte privada), `sequencer.cpp`, `engine/tests/test_drum_seq.cpp` |
| B Analógicos + era | 1 | `engine/src/drums/models_analog.h`, `era.h`, `engine/tests/test_drum_analog.cpp` |
| C FM + modal | 1 | `engine/src/drums/models_fm.h`, `models_modal.h`, `engine/tests/test_drum_fm_modal.cpp` |
| D Bus | 1 | `engine/src/drums/bus.h`, `bus.cpp`, `engine/tests/test_drum_bus.cpp` |
| E Dados Kotlin + MIDI | 1 | `app/src/main/kotlin/com/criapix/volt/drums/**`, `app/src/test/kotlin/com/criapix/volt/drums/**`, `midi/MidiDispatch.kt`, `Prefs.kt`, `MainActivity.kt`, testes de MIDI novos |
| G Integração do motor | 2 | `engine/src/drums/drum_machine.h` (parte privada), `drum_machine.cpp`, `engine/tests/test_drum_machine.cpp`, `test_alloc.cpp`, `bench.cpp`, `engine/src/engine.cpp` (só o pico do synth) |
| F Tela | 2 | `app/src/main/kotlin/com/criapix/volt/ui/**` (arquivos novos de bateria e as mudanças em `VoltScreen.kt`, `TopBar.kt`, `Dialogs.kt`, `PalcoScreen.kt`, `PainelScreen.kt`, `Hues.kt`), `MainActivity.kt` (só passar o `DrumState` para a tela) |
| H Kits de fábrica | 3 | `app/src/main/assets/drumkits/*.json`, `engine/tests/drumkit_file.h`, `test_drum_kits.cpp`, `engine/tests/render.cpp`, `tools/render-presets.ps1`, `app/src/test/kotlin/com/criapix/volt/drums/FactoryKitsTest.kt` |

## Frente A: sequenciador

Implementar `Sequencer` exatamente como a interface de `sequencer.h` descreve.

Comportamento:
- Passo: `samplesPerStep = 60·sr / bpm / stepsPerBeat` (passo de 16 avos com 4, tercina de colcheia com 3). Contagem em `double` para não acumular erro.
- `start()`: o passo 0 cai no offset 0 do próximo `advance()`. `stop()`: nenhum hit novo, `globalStep()` = -1.
- Swing (só com `stepsPerBeat == 4`): passos ímpares atrasados de `(2·swing/100 − 1)·samplesPerStep`.
- Microtiming: `micro/100·samplesPerStep`, negativo adianta. Faça um olhar adiante de meio passo (e 20 ms para o flam): os hits de um passo são agendados antes do início dele, numa fila fixa (ex.: 64 entradas), e emitidos no offset certo.
- Ratchet r: r hits em `início + i·samplesPerStep/r`, mesma velocity.
- Flam: hit extra 20 ms antes do principal, com metade da velocity (o principal fica no lugar).
- Probabilidade: um sorteio por passo com o `Rng` do membro (`setSeed`), `rng.unipolar()·100 < probability`.
- Comprimento por trilha: a trilha usa `globalStep % track.length`. O compasso do padrão é `pattern.length` passos; `queuePattern` troca no fim do compasso (com o sequenciador parado, troca na hora).
- `setPattern` substitui o padrão agora, sem mexer na posição.
- Mute/solo: com qualquer solo ligado, só as trilhas solo tocam; mute silencia.
- Trilhas com `kind != kDrumTrack` não tocam.
- `setBpm` no meio: o passo atual estica ou encolhe a partir de agora, sem salto.

Testes (`test_drum_seq.cpp`), todos com sr 48 kHz e `advance` em pedaços de 16 amostras (como o motor chama):
- `seq_steps_land_on_exact_samples_at_60_120_240_bpm`: 16 passos ligados; o hit k cai na amostra `round(k·samplesPerStep)` (tolerância 0).
- `seq_swing_delays_odd_steps`: swing 66 → passo 1 em `samplesPerStep·(1 + 0.32)`.
- `seq_micro_moves_steps_both_ways`: micro +25 e −25, incluindo −25 no passo 0 do segundo compasso.
- `seq_ratchet_and_flam_counts_and_times`.
- `seq_probability_half_is_about_half` (10 000 compassos, semente fixa, 45..55 %).
- `seq_polyrhythm_16_and_12_realign_at_48`.
- `seq_queue_pattern_switches_at_bar_end` e `seq_set_pattern_keeps_position`.
- `seq_mute_and_solo`.
- `seq_triplet_mode_step_length`.
- `seq_bpm_change_mid_step_has_no_jump`.

## Frente B: modelos analógicos e era digital

Implementar em `models_analog.h` os oito modelos (`Kick808`, `Kick909`, `SnareAnalog`, `TomAnalog`, `Clap`, `Metal`, `Cowbell`, `Rim`) seguindo o contrato e a tabela de `models.h`, e o `EraStage` em `era.h`.

Guia de síntese (inspirado nos circuitos, sem copiar código de terceiros):
- **Kick808:** senoide amortecida (ressonador de 2 polos excitado por um pulso, ou oscilador com envelope exponencial) em 55 Hz·2^(tune/12), queda de pitch curta (p2, até +1 oitava no início, ~10–40 ms), clique (p3: pulso curto filtrado), tom (p1: um pouco de 2º harmônico/saturação), drive (p4: `tanh`). Decay = `HitParams::decay`.
- **Kick909:** oscilador triangular/senoidal arredondado com envelope de pitch rápido (p2 quantidade, p3 tempo), clique de ruído filtrado + pulso (p1), ruído com passa-baixas (p4), drive (p5).
- **SnareAnalog:** duas senoides amortecidas (~180 e ~330 Hz, p1 equilíbrio), ruído passa-altas com envelope próprio (p2 nível, p3 decay como fração do decay principal, p4 cor: frequência do filtro), queda de pitch (p5).
- **TomAnalog:** senoide 100 Hz·2^(tune/12) com queda de pitch (p1), ruído (p2), tom (p3: brilho).
- **Clap:** ruído passa-faixas (p4 cor ≈ 700 Hz–2,5 kHz, p5 Q) em 2..5 rajadas (p2) espaçadas de ~6–15 ms (p1), mais cauda (p3) com o decay.
- **Metal (808):** seis osciladores quadrados nas frequências do 808 (≈ 205,3; 304,4; 369,6; 522,7; 540; 800 Hz, escalados por tune), dois passa-faixas (≈ 3,4 kHz e 7,1 kHz, p1 move), passa-altas (p4), p3 mistura com ruído, p5 ataque. Chimbal fechado = decay curto; aberto = longo (o kit escolhe).
- **Cowbell:** dois quadrados (~540 e ~800 Hz) por passa-faixas, envelope de dois estágios (ataque curto e cauda).
- **Rim:** ressonadores de alto Q (~1,7 kHz e ~500 Hz) excitados por um pulso; p3 vai do aro do 808 às claves.
- Aliasing: use osciladores quadrados com PolyBLEP (veja `engine/src/osc.h`).
- `accent`: +4 dB e um pouco mais de brilho; velocity escala o nível (curva ~v²) e, onde fizer sentido, o brilho.
- Retrigger sem clique: comece o novo hit somando ao valor atual com uma rampa de ~1 ms (ou um fade curto do anterior).
- **EraStage:** sample-and-hold na taxa `rateHz` (acumulador de fase; nada de filtro de reconstrução), companding opcional (μ-law com μ=255 antes do quantizador e a inversa depois), quantização para `bits` bits (`round(x·2^(bits−1))/2^(bits−1)`, com clamp), e passagem direta quando `rateHz ≥ sr` e `bits ≥ 16` e sem companding.

Testes (`test_drum_analog.cpp`), para cada modelo com p = 0, 0.5 e 1, tune −12/0/+12, velocity 0.3/1:
- soa (pico > 0.05 a velocity 1), é finito, pico ≤ 1.0;
- `done()` fica verdadeiro em no máximo `decay·2 + 0.2 s`, e o RMS dos últimos 10 ms antes disso é < 1e-3;
- a energia cai ao longo do tempo (RMS dos 50 ms finais < RMS dos 50 ms iniciais);
- `Kick808` com tune 0: a fundamental medida entre 200 e 400 ms fica em 55 Hz ± 4 (use `probe::zeroCrossHz` ou `probe::tone`); `TomAnalog` em 100 Hz ± 6;
- retrigger: dois `start` a 5 ms de distância não geram degrau maior que 0.3 entre amostras;
- velocity 0.3 soa mais baixo que 1.0;
- `EraStage`: passagem direta exata nos padrões; com 8 bits o sinal só tem ≤ 256 níveis distintos; com 12 kHz numa saída de 48 kHz cada valor se repete em blocos de 4 amostras; o companding preserva o sinal (erro menor com law ligado para sinais pequenos).

## Frente C: FM e modal

Implementar `FmPerc` (`models_fm.h`) e `ModalDrum`, `ModalSnare`, `Cymbal` (`models_modal.h`), seguindo `models.h`.

- **FmPerc:** dois pares portadora/moduladora em senoide (tabela própria ou `std::sin` aproximado barato), base 200 Hz·2^(tune/12). Par A: razão do modulador por p1 (0.5..8, valores contínuos), índice p2 (0..~8) com decay próprio p3 (fração do decay principal), feedback do modulador p4. Ruído p5. Queda de pitch p6. Par B com razão inarmônica p7 (ex.: 1.41..3.7) e mistura p8. Envelope de amplitude exponencial com o decay. Serve para sinos, cowbell metálico, tons de FM e pratos (índice alto + par B inarmônico).
- **ModalDrum:** banco de até 16 ressonadores de 2 polos (biquad passa-faixas ou ressonador de seno/cosseno amortecido) nas razões dos modos de membrana circular (1; 1,59; 2,14; 2,30; 2,65; 2,92; 3,16; 3,50; …), base 60 Hz·2^(tune/12). p1 material: mistura entre membrana ideal e razões mais harmônicas (pele afinada); p2 dureza: largura do pulso de excitação (macio = poucos modos altos); p3 posição: ganho de cada modo (centro excita os modos radiais); p4 casco: dois ressonadores baixos fixos de Q alto; p5 queda de pitch (pele frouxa do bumbo); p6 escovinha: excitação por ruído de 20..120 ms em vez de pulso; p7 abafamento: modos altos decaem mais rápido; p8 clique do batedor (pulso curto filtrado). Os modos decaem com tempos derivados do decay principal (modos altos mais curtos).
- **ModalSnare:** `ModalDrum` afinado (base 190 Hz) + esteira: ruído passa-faixas (2–8 kHz) com envelope que segue a energia da pele (p2 nível, p3 decay), p1 tensão (afinação fina dos modos), p4 dureza, p5 escovinha (excitação por ruído longo e ataque suave), p6 aro (rimshot: um modo agudo forte e um estalo), p7 abafamento.
- **Cymbal:** 24..48 modos inarmônicos densos (distribuição pseudoaleatória fixa entre ~300 Hz e ~12 kHz, semente fixa por instância, nada aleatório entre execuções) somados a ruído filtrado; p1 brilho (inclinação espectral), p2 densidade, p3 cúpula (alguns modos fortes e sustentados ~ condução), p4 ataque (a "lavagem" cresce em alguns ms), p5 escovinha, p6 vai do chimbal (modos curtos e agudos, passa-altas forte) ao prato (cauda longa). Para CPU, os modos podem ser ressonadores em ponto flutuante simples; meça no `volt_bench` depois (meta da bateria inteira < 5 % de um núcleo no PC).

Testes (`test_drum_fm_modal.cpp`), com as mesmas verificações gerais da frente B (soa, finito, pico ≤ 1, `done()` dentro de `decay·2 + 0.3 s`, decai, retrigger sem degrau > 0.3, velocity), mais:
- `ModalDrum` tune 0, p1 = 0: a fundamental (modo 1) em 60 Hz ± 5; existe energia em 60·1,59 ± 3 %;
- `Cymbal`: centróide espectral acima de 3 kHz (média de `probe::tone` em bandas, ou contagem de cruzamentos > 4000/s);
- `FmPerc` p2 = 0 (índice zero), p5 = 0, p8 = 0: senoide pura em 200 Hz ± 2;
- escovinha (p6 do ModalDrum, p5 do ModalSnare/Cymbal) = 1: o ataque (primeiros 5 ms) tem menos pico que com 0;
- custo: 12 instâncias do `Cymbal` por 1 s de áudio rodam em menos de 60 ms no PC (impresso; o teste falha só acima de 200 ms).

## Frente D: bus da bateria

Implementar `DrumBus` (`bus.h`/`bus.cpp`), com `BusSettings` como está (pode acrescentar campos com valor padrão).
- **Sala:** reverb de rede de atraso com realimentação (FDN de 4 ou 8 linhas, matriz de Hadamard ou Householder), linhas alocadas no construtor para até 96 kHz, pré-atraso até 0,1 s, `roomSize` escala os comprimentos das linhas (primos espalhados, 20..80 ms), `roomDecay` dá o ganho por linha para o RT60, `roomDamp` é um passa-baixas de 1 polo dentro da realimentação, saída estéreo descorrelacionada, `roomLevel` mistura o retorno. Entrada: o envio mono.
- **Gate:** com `gate` ligado, a saída da sala passa por um gate que abre em cada `hit()` e fecha depois de `gateTime` (com rampa de 5 ms), o som clássico de bateria gated dos anos 80.
- **Saturação:** `drive` 0 = passagem exata; acima, `tanh(x·(1+drive·4))/(…)` com compensação de nível.
- **Compressor:** detector de pico/RMS estéreo ligado, ataque e release em segundos, limiar e razão, ganho de compensação; `compOn` desligado = passagem exata.
- Nada de alocação em `process`; `reset()` zera tudo.

Testes (`test_drum_bus.cpp`):
- com tudo desligado (`roomLevel` 0, `drive` 0, `compOn` falso) a saída é idêntica à entrada;
- um impulso no envio gera uma cauda cujo nível cai 60 dB em `roomDecay` ± 25 %;
- com gate, a cauda some (< −60 dB) até `gateTime + 20 ms` após o `hit()`;
- o compressor com razão 4 e limiar −20 dB reduz um seno de 0 dBFS em ~15 dB ± 3 depois do ataque;
- tudo finito com entradas extremas (±4, ruído), e sem alocação em `process` (pode deixar para o teste `alloc` da frente G).

## Frente E: dados Kotlin, estado e MIDI

Pacote novo `com.criapix.volt.drums`. Sem tipos do Android fora do `MainActivity`/`Prefs`; tudo testável no JVM.

1. **`DrumOut`** (interface, o que o estado precisa do motor): `setParam(id, n)`, `loadKit(FloatArray): Boolean`, `trigger(track, velocity)`, `play(on)`, `bpm(v)`, `pattern(IntArray, atBarEnd): Boolean`, `state(IntArray)`, `scopeTrack(t)`, `scope(FloatArray): Int`, `peak(): Float`. Um `NativeDrums` em `MainActivity.kt` liga isso ao `Native`.
2. **`DrumTracks`**: `KEYS` (iguais a `kTrackKeys`), `LABELS` ("Bumbo", "Caixa", "Palmas", "Tom grave", "Tom médio", "Tom agudo", "Chimbal fechado", "Chimbal aberto", "Ataque", "Condução", "Perc 1", "Perc 2"), `SHORT` (rótulo de 2–4 letras para a grade: "BUM", "CX", "PLM", "TG", "TM", "TA", "CHF", "CHA", "ATQ", "CND", "P1", "P2"), `family(t)` → `DrumFamily { GRAVES, CAIXA, METAIS, PERC }` (bumbo e tons GRAVES; caixa e palmas CAIXA; chimbais e pratos METAIS; perc PERC), e o mapa GM do design 3.1: `trackForNote(note): Int?` e `noteForTrack(t): Int` (36, 38, 39, 41, 45, 48, 42, 46, 49, 51, 56, 54).
3. **`DrumModels`**: para cada modelo (ordem do enum de `models.h`), nome em português ("808 bumbo", "909 bumbo", "Caixa analógica", "Tom analógico", "Palmas", "Metal 808", "Cowbell", "Aro / clave", "FM", "Pele (modal)", "Caixa acústica", "Prato") e os rótulos de p1..p8 da tabela de `models.h` (lista com tamanho igual ao número de parâmetros usados).
4. **Padrão**: `Step`, `Track`, `Pattern` (`@Serializable`, com os mesmos campos e faixas de `pattern.h`; 12 trilhas de bateria, `voice` = índice), `Pattern.empty()`, `clamped()`, `toInts()` (mesma codificação de `pattern.h`, sempre 64 passos por trilha). O teste deve verificar o prefixo dourado de `drum_pattern_encode_decode_round_trip` em `engine/tests/test_drum_spine.cpp`. **Banco** de 16 padrões; `DefaultBank` com quatro grooves iniciais nas posições 1–4 ("Rock", "Four on the floor", "Jazz" em 12 passos com 3 por tempo e condução em tercina, "Boom bap" com swing 58) e o resto vazio.
5. **Kit**: `DrumKitFile(format = "volt-drumkit", version = 1, name, category, values: Map<String, Float>)` em JSON (valores reais, nomes da tabela). `DrumKitCodec`: decode/encode, `toValues(file, params)` (ausentes = padrão, desconhecidos ignorados com aviso no log), `fromValues(name, category, values, params)`. `DrumKitLibrary(factory: () -> List<Pair<String, String>> /* id, texto */, userDir: File)`: `all()` (fábrica primeiro, na ordem dos arquivos, depois os do usuário), `read(id)`, `create(file)`, `overwrite(id, file)`, `delete(id)` (só do usuário). Ids `factory:<arquivo>` e `user:<uuid>`. Um `AssetDrumKits(assets)` lê `assets/drumkits/*.json`.
6. **`DrumState`** (thread da UI, exceto `drumHit`, que é seguro em qualquer thread), com `StateFlow`s: `value(id)`/`set(id, n)`/`real(id)` (como o `SynthState`), `kit`, `kitDirty`, `selectKit(id)`, `saveKitAs(name)`, `bank`, `patternIndex`, `pattern` (o atual), `selectPattern(i)` (no fim do compasso se tocando), `toggleStep`, `setStep`, `setTrackLength`, `setMute`, `setSolo`, `setPatternLength`, `setStepsPerBeat`, `setSwing`, `clearPattern`, `bpm`/`setBpm` (40..240), `playing`/`setPlaying`, `rec`/`setRec`, `selectedTrack`/`selectTrack` (também chama `scopeTrack`), `pad(track, velocity)`, `drumHit(track, velocity)` (MIDI: só dispara), `poll()` (lê `state`, devolve e publica um `EngineView(playing, globalStep, phase, steps, hits, levels)`). Toda mudança de padrão chama `out.pattern(toInts(), atBarEnd = false)`; a troca de padrão usa `atBarEnd = true`. `restore()`/`persist()` gravam `drums-session.json` (kit atual com os valores, banco, índice, BPM); sem sessão, carrega o primeiro kit de fábrica (se houver) e o `DefaultBank`. Se `out.loadKit` ou `out.pattern` devolver falso (fila cheia), tenta de novo no próximo `poll()`.
7. **REC**: função pura `quantize(globalStep, phase, trackLength): Int` = passo mais próximo (fase ≥ 0,5 vai para o próximo, com volta no comprimento da trilha). `pad()` com REC e tocando grava o passo com a velocity do toque (1..127) e dispara a voz.
8. **MIDI**: `interface DrumSink { fun drumHit(track: Int, velocity: Float) }`. `MidiDispatch` ganha o parâmetro `drums: DrumSink? = null` e `@Volatile var drumChannel = 9` (−1 desliga). **Antes** do filtro de canal existente: mensagens de nota no `drumChannel` vão para a bateria (note on com velocity > 0 → `trackForNote` → `drumHit`; note off ignorado) e não seguem para o synth; as outras mensagens desse canal seguem o caminho normal. `MidiSettings` ganha `var drumChannel: Int`; `Prefs` guarda `drumChannel` (padrão 9).
9. **`MainActivity`**: cria `drumParams = Params.parse(Native.drumParamTable())`, `NativeDrums`, a `DrumKitLibrary` (`AssetDrumKits`, `filesDir/drumkits/user`), o `DrumState` (`restore()` no `onCreate`, `persist()` no `onStop`), passa o `DrumState` como `drums` ao `MidiDispatch` e implementa `drumChannel` no `MidiSettings`. Guarde-o num campo `drums` para a frente F passar à tela.

Testes (JUnit, `app/src/test/kotlin/com/criapix/volt/drums/`): `TestDrumParams` lê `app/src/test/resources/drum_params.txt` (Gradle roda de `app/`, então `File("src/test/resources/drum_params.txt")`); codec do padrão (prefixo dourado, ida e volta JSON, clamp); codec e biblioteca de kits (pasta temporária); `DrumState` com um `FakeDrumOut` (cada operação chama o motor certo; REC grava o passo certo; troca de padrão usa `atBarEnd`; repetição quando a fila está cheia; sessão salva e restaurada); `quantize`; roteamento MIDI (canal 10 vai para a bateria e não para o synth, com o canal do synth em omni e num canal fixo; `drumChannel = -1` deixa tudo no synth; nota fora do mapa é ignorada).

## Frente G: integração do motor (onda 2)

Implementar `DrumMachine` (`drum_machine.cpp` e a parte privada do header) com as frentes A–D prontas.

- `Impl`: valores reais (`value`), alvos suavizados para nível, pan, envio e volume, valores encenados do kit, 12 `DrumVoice`, 12 `EraStage`, `Sequencer`, `DrumBus`, `PatternMailbox`, pedidos de pad pendentes (12 posições, a última velocity vence), `std::atomic<int32_t> state[kStateInts]`, `std::atomic<float> scope[kScopeSamples]`, buffers de bloco (≤ 64 amostras) seco L/R e envio.
- `render(l, r, n)`: (1) pega o padrão da caixa de correio (`atBarEnd` → `queuePattern`, senão `setPattern`); (2) aplica os pads pendentes no offset 0; (3) `seq.advance(n)`; (4) laço por amostra: dispara os hits no offset (monta `HitParams` dos valores da trilha da voz; chimbal fechado corta o aberto com rampa de ~3 ms; contador de hits; captura do scope quando é a trilha escolhida; `bus.hit(offset)`), soma `voz → era (se a trilha tiver era) → nível (v²) → pan (potência constante)` no seco e `· envio` no envio; (5) `bus.process`; (6) volume `v·v·2`, pico, níveis por voz (seguidor de envelope) e o estado atômico.
- `kitCommit`: vozes soando fazem fade de ~5 ms e são cortadas; os valores novos valem para os próximos hits. O sequenciador continua.
- `trigger` vindo de pad: velocity é a do toque; `accent` falso.
- O pico do synth (`Engine::peak()`, que alimenta o `Live`) passa a medir só o synth (antes da soma); `drumPeak()` mede a bateria.
- Testes (`test_drum_machine.cpp`), pelo `Rig` (motor inteiro): pad soa e o contador de hits sobe; com o sequenciador tocando a 120 BPM e bumbo nos passos 0, 4, 8 e 12, os inícios detectados caem a cada 24 000 amostras (± 16); corte do chimbal; troca de kit no meio sem degrau > 0,3; troca de preset do synth no meio não derruba a bateria (o RMS da bateria não cai); `readState` coerente (passos, fase, BPM); arpejador segue o BPM da bateria quando ela toca e o `arp.bpm` quando parada; `drumScope` devolve a última batida. Em `test_alloc.cpp`: um teste novo que fuza eventos `Drum*` (parâmetros aleatórios inclusive os de modelo, kits, padrões aleatórios por `postPattern`, pads, play/stop, BPM) e confirma zero alocações no `render`. Em `bench.cpp`: um caso com as 12 vozes disparando a cada 16 avos a 120 BPM, sala e compressor ligados, imprimindo a % de um núcleo (meta < 5 %).

## Frente F: tela BATERIA (onda 2)

Com o `DrumState` da frente E pronto. Seguir o design, seção 4, e o estilo das telas existentes (`PalcoScreen.kt`, `PainelScreen.kt`, `Cards.kt`, `Knob.kt`, `Hues.kt`, `Theme.kt`).
- `TopBar`: seletor `PALCO · PAINEL · BATERIA`; transporte compacto (▶/■, BPM, número do padrão) visível nas três telas.
- `BateriaScreen.kt`: topo (kit com seletor e "salvar como", padrão 1..16, BPM com arraste e toque, swing, 16|12, ▶ ■, REC); grade de 12 linhas (rolagem vertical se precisar; rótulo, M, S; passos coloridos pela família, acento mais forte, velocity como opacidade, microtiming como deslocamento; passo atual aceso pelo `poll()` a cada quadro; toque liga/desliga, arrastar pinta; toque longo no passo abre o detalhe; toque longo no nome abre o editor da peça); pads 2 × 6 (velocity pela altura do toque, brilho pelo nível da voz, acendem a cada hit, selecionam a trilha).
- Editor da peça (diálogo ou painel lateral): modelo (lista com os nomes de `DrumModels`), nível, pan, afinação, decay, envio, era, e os p1..p8 com os rótulos do modelo; desenho da última batida (`DrumState` → `scope`). Um cartão do kit (era: taxa, bits, companding; sala; saturação; compressor; volume).
- Detalhe do passo: velocity, acento, ratchet 1–4, flam, probabilidade, microtiming.
- `Dialogs.kt` (ajustes ⋮): canal MIDI da bateria (Desligado, 1..16; padrão 10).
- `VoltScreen`/`ScreenIo`/`MainActivity`: a tela recebe o `DrumState`; o laço de quadros chama `drums.poll()`.
- Cores: famílias GRAVES âmbar, CAIXA vermelho, METAIS ciano, PERC violeta (acrescentar em `Hues.kt`).
- Testes JVM só para lógica pura que surgir (ex.: geometria da grade, mapeamento toque → passo/velocity).

## Frente H: kits de fábrica e audição (onda 3)

- Oito arquivos em `app/src/main/assets/drumkits/`: `01-ritmo-808.json`, `02-ritmo-909.json`, `03-linn.json`, `04-dmx.json`, `05-ritmo-707.json`, `06-rock.json`, `07-jazz-baqueta.json`, `08-jazz-escovinha.json`, com os modelos e a era/sala do design 3.3. Categorias "Eletrônica" e "Acústica".
- `engine/tests/drumkit_file.h`: leitor do JSON do kit (como o `preset_file.h`) e `applyKit(Engine&, kit)` via `postKit`; um groove de referência em C++ (2 compassos usando todas as trilhas, com acentos e um rufo de ratchet).
- `test_drum_kits.cpp`: todo nome é conhecido; cada kit tocando o groove: finito, `drumPeak()` entre 0,1 e 1,0; cada trilha sozinha soa (pico > 0,01) e silencia dentro de `decay·2 + room.decay + 0,5 s`; nos kits eletrônicos, a fundamental do bumbo entre 40 e 100 Hz.
- `volt_render --drums <dir>`: um WAV por kit tocando o groove a 100 BPM e um `index.html`; `tools/render-presets.ps1 -Drums` chama isso e abre o índice.
- `FactoryKitsTest.kt`: todos os kits de fábrica decodificam e só usam nomes da tabela (`TestDrumParams`).

## Fechamento (coordenador)

1. `.\tools\test-engine.ps1` (todos), `.\gradlew.bat :app:assembleDebug :app:testDebugUnitTest`.
2. `.\tools\render-presets.ps1 -Drums` gera os WAVs.
3. Emulador: tela BATERIA vista e operada (grade, pads, REC, troca de kit e de padrão, play/stop, transporte em PALCO), capturas em `docs/screenshots/`.
4. Revisão de código das ondas (agente revisor).
5. Documentos: `docs/NOTES.md` (plano 7: decisões, desvios, CPU), `docs/DEVICE-TEST.md` (o que conferir no aparelho), `README.md` (seção Bateria), versão 1.2.0.
6. Limite registrado: o timbre dos kits não foi julgado de ouvido por ninguém além do usuário; precisa da audição dele.
