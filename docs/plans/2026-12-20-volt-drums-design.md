# Volt — bateria eletrônica e sequenciador (design)

Data: 2026-12-20. Estado: design validado com o usuário; ainda sem código.

Este documento é autossuficiente. Quem implementar não terá acesso à conversa que o gerou. Ele complementa o design original, [2026-11-11-volt-design.md](2026-11-11-volt-design.md), e o do FM, [2026-11-12-volt-dx7-design.md](2026-11-12-volt-dx7-design.md), cujas regras (thread de áudio sem alocação, trava ou E/S; tabela única de parâmetros em `params.def`; testes do motor no PC) continuam valendo.

## 1. O que é

O Volt ganha uma bateria eletrônica: um motor de percussão de 12 vozes **só por síntese (analógica, FM e modal), sem nenhum sample**, um sequenciador de passos de 12 trilhas e uma terceira tela, BATERIA. Há oito kits de fábrica: cinco no estilo das máquinas clássicas (808, 909, LinnDrum, Oberheim DMX, 707) e três acústicos (rock, jazz com baqueta, jazz com escovinha). A bateria toca junto com o synth, que continua tocável pelo teclado.

## 2. Decisões tomadas (não reabrir sem o usuário)

| Tema | Decisão |
|---|---|
| Fonte do som | Só síntese e FM. **Nenhum sample**, nenhum arquivo de áudio, nenhuma ROM. Os kits são receitas de parâmetros que vão no repositório |
| Máquinas de sample (Linn, DMX, 707) | Reconstruídas por síntese mais um estágio de "era digital" (bits, taxa de amostragem, companding). Soam "no estilo de", não idênticas |
| Acústicos | Síntese modal/física. Orgânicos e expressivos, sem a pretensão de enganar como gravação (limite combinado com o usuário) |
| Motor | `DrumMachine` próprio em C++, com vozes separadas das 16 do synth |
| Sequenciador | Só trilhas de bateria agora. O formato do padrão já prevê trilhas de notas (synth) numa próxima etapa |
| Recursos do sequenciador | Nível "B": passos, acento, swing, velocity, ratchet, flam, probabilidade, microtiming, comprimento por trilha |
| Tocar ao vivo | Pads na tela e MIDI no canal 10 (mapa GM), mais gravação pelos pads com REC e quantização |
| Fica para depois | Modo canção (encadear padrões), trilhas de synth, gravação pelo MIDI externo |
| Tela | Terceira tela BATERIA; 12 trilhas fixas por kit |
| Efeitos | Bus próprio da bateria: envio por trilha para um reverb de sala (com modo gated), saturação e compressor. Independe do preset do synth |
| Nomes dos kits | Descritivos, sem marcas registradas ("Ritmo 808", "Linn", "DMX"...) |

## 3. Arquitetura

```
 MIDI canal 10 / pads ──┐
 sequenciador (relógio) ─┴→ 12 vozes de bateria ─→ envio por trilha → sala (gated opcional)
        │                        │ seco                                    │
        │ BPM                    └──────────→ soma ←───────────────────────┘
        ▼                                       │
    arpejador                         saturação → compressor (bus bateria)
                                                │
 synth (16 vozes) → cadeia de efeitos do synth ─┴→ soma → limitador → saída
```

- `volt::DrumMachine` vive dentro do `volt::Engine` e renderiza no mesmo callback, no mesmo bloco (`kBlock`).
- **O sequenciador é o relógio mestre.** O arpejador passa a ler o BPM da bateria (um BPM só no app). O relógio é contado em amostras, com precisão de amostra dentro do bloco.
- **12 trilhas → 12 vozes**, uma voz por trilha (uma batida nova numa trilha reinicia a voz dela com um fade de ~1 ms para não estalar). A trilha 8 (chimbal aberto) é cortada pela 7 (fechado) em menos de 5 ms.
- O `LoadGovernor` continua cortando só vozes do synth. O custo da bateria é fixo e baixo.
- Nenhuma alocação no `render`. Tudo (vozes, buffers do reverb, padrões em buffer duplo) é alocado no construtor.

### 3.1 Trilhas fixas e mapa GM

| # | Trilha | Nota GM (canal 10) | Família de cor |
|---|---|---|---|
| 1 | Bumbo | 36 (e 35) | âmbar |
| 2 | Caixa | 38 (e 40) | vermelho |
| 3 | Palmas / aro | 39 (palmas), 37 (aro) | vermelho |
| 4 | Tom grave | 41 (e 43) | âmbar |
| 5 | Tom médio | 45 (e 47) | âmbar |
| 6 | Tom agudo | 48 (e 50) | âmbar |
| 7 | Chimbal fechado | 42 (e 44, pedal) | ciano |
| 8 | Chimbal aberto | 46 | ciano |
| 9 | Prato de ataque | 49 (e 57) | ciano |
| 10 | Prato de condução | 51 (e 53, cúpula; 59) | ciano |
| 11 | Percussão 1 | 56 (cowbell) | violeta |
| 12 | Percussão 2 | 54 (pandeirola), 75 (claves) | violeta |

O canal da bateria é configurável em ⋮ (padrão 10). Os outros canais continuam no synth.

### 3.2 Modelos de voz

Cada trilha usa um **modelo** e até 8 parâmetros normalizados (0..1) cujo significado depende do modelo. Mais os comuns a toda trilha: nível, pan, afinação (semitons), decay (escala), envio para a sala.

- **Analógicos**
  - `BD_808`: ressonador em ponte T (senoide amortecida com leve queda de pitch), decay longo, tom, clique.
  - `BD_909`: oscilador com envelope de pitch rápido mais clique de ruído filtrado; ataque, decay, tom.
  - `SD_ANALOG`: 2 osciladores (≈180 e 330 Hz) mais ruído passa-altas com envelope próprio; tom, *snappy*, decay.
  - `TOM_ANALOG`: senoide com queda de pitch e um pouco de ruído.
  - `CLAP`: ruído passa-faixas em 3 ou 4 rajadas rápidas mais uma cauda.
  - `METAL_808`: 6 osciladores quadrados em frequências inarmônicas, dois passa-faixas e VCA; usado em chimbais, pratos e cowbell (cowbell = 2 osciladores).
  - `RIM`/`CLAVE`: ressonadores curtos de alto Q.
- **FM**
  - `FM_PERC`: 2 a 4 operadores com envelopes exponenciais e razões ajustáveis; pratos, sinos, cowbell, tons metálicos, aro.
- **Modal**
  - `MODAL`: banco de até 16 ressonadores de 2 polos (frequências dos modos de uma membrana circular ou de uma placa) excitado por impulso (baqueta), ruído curto (escovinha) ou mistura. Parâmetros: material (razão dos modos), dureza da baqueta, amortecimento, ressonância do casco, posição da batida.
  - `SNARE_MODAL`: `MODAL` mais a esteira (ruído filtrado modulado pela energia da pele).
  - `CYMBAL`: ruído e FM inarmônico por um banco de modos densos, com decay longo; modo cúpula (condução).
  - Escovinha: excitação de ruído longo (varrida) e ataque suave, para o kit Jazz (escovinha).
- **Era digital** (por kit, aplicada à saída de cada voz antes do bus): taxa de amostragem (sample-and-hold, sem filtro de reconstrução, para o aliasing característico), bits (8, 6...) e companding (μ-law aproximado do Linn e do DMX). Desligada nos kits analógicos e acústicos.

A afinação exata de cada modelo é decisão de implementação, registrada em `docs/NOTES.md`, e vai ser refinada de ouvido com o usuário.

### 3.3 Kits de fábrica

| Kit | Modelos principais | Era digital | Sala |
|---|---|---|---|
| Ritmo 808 | BD_808, SD_ANALOG, CLAP, TOM_ANALOG, METAL_808 | não | pouca |
| Ritmo 909 | BD_909, SD_ANALOG (mais ruído), CLAP; pratos FM_PERC/CYMBAL | pratos com 6 bits | pouca |
| Linn | BD_909 suave, SNARE_MODAL curto, CLAP, TOM_ANALOG, CYMBAL | 8 bits, companding, ~28 kHz | gated |
| DMX | igual ao Linn com timbres mais duros | 8 bits, companding, ~24 kHz | gated |
| 707 | BD_909, SD_ANALOG, METAL_808 | 6 bits, ~25 kHz | pouca |
| Rock (sala ao vivo) | MODAL, SNARE_MODAL, CYMBAL | não | sala média |
| Jazz (baqueta) | MODAL afinado alto, SNARE_MODAL leve, CYMBAL com condução | não | sala pequena |
| Jazz (escovinha) | como o Jazz, com excitação de escovinha | não | sala pequena |

Um kit é um JSON em `app/src/main/assets/drumkits/` com os parâmetros das 12 trilhas e do bus. O usuário salva kits editados como seus (prateleira BATERIA no navegador que já existe).

### 3.4 Bus da bateria

- Envio por trilha → **reverb de sala** leve (rede de atraso com realimentação, 4 a 8 linhas, alocado no construtor; não o Reverb2 do sst). Parâmetros: tamanho, decay, amortecimento, pré-atraso, **gate** (liga, tempo de abertura) para o som dos anos 80.
- Depois da soma seco + sala: **saturação** (soft clip com drive) e **compressor** (limiar, razão, ataque, release, ganho).
- A saída do bus soma com a saída da cadeia do synth antes do limitador final.

### 3.5 Parâmetros

Bloco novo `drum.*` no `params.def`: os parâmetros de cada uma das 12 trilhas (modelo, comuns e os 8 do modelo), os da era digital, os do bus, BPM, swing e volume geral da bateria. Assim eles ganham de graça suavização, MIDI Learn e salvamento. O **padrão não** é parâmetro: vai por um canal próprio (3.6).

O BPM passa a ser um só: o `arp.bpm` existente é substituído por um BPM global (ou espelhado), com compatibilidade para presets antigos, que continuam carregando. A escolha exata fica registrada em `docs/NOTES.md`.

### 3.6 Padrão (formato)

```
Pattern { length 1..64 (padrão 16), stepsPerBeat 4 | 3, swing 50..75 %,
          tracks: [ Track { kind: DRUM, voice 0..11, note (reservado),
                            length 1..64, mute, solo,
                            steps: [ Step { on, velocity 1..127, accent,
                                            ratchet 1..4, flam,
                                            probability 0..100 %,
                                            microtiming -50..+50 % do passo } ] } ] }
```

- `kind` e `note` existem para as futuras trilhas de synth. Hoje só `DRUM` é aceito.
- Comprimento por trilha independente → polirritmo. A trilha volta ao início quando chega ao próprio comprimento.
- Banco de 16 padrões. A troca de padrão fica enfileirada e acontece no fim do compasso do padrão atual.
- Kit e padrão são **independentes**: trocar o kit mantém a batida.
- O banco, o BPM, o swing e o kit ativo são salvos em JSON e restaurados com a sessão.
- Um JSON inválido (faixa, campo faltando) é corrigido para o valor válido mais próximo, com aviso no log.

### 3.7 Fluxo de dados

- **Kotlin → motor:** `Native.postPattern(...)` manda o padrão inteiro, "tudo ou nada" como o `postPatch`. No motor ele fica em **buffer duplo**, e o áudio troca de buffer no início do bloco. Editar um passo reenvia só a trilha. Play, stop, troca de padrão e disparos dos pads vão como eventos na fila (`EventQueue`) que já existe. Se a fila estiver cheia, o envio é refeito no próximo quadro.
- **Motor → tela:** um estado publicado por atômicos: passo atual de cada trilha, um contador de disparos por trilha (a tela acende o pad quando ele muda), o nível de cada voz e, para o editor, a forma de onda da última batida da trilha selecionada. É **medido** no motor, não reconstruído (diferente do `Live.kt` do synth).
- **MIDI:** notas do canal da bateria vão para `DrumMachine::trigger(track, velocity)` pelo mapa GM. As outras vão para o synth como hoje.

## 4. Tela BATERIA

- A barra superior ganha **BATERIA** (PALCO · PAINEL · BATERIA). PALCO e PAINEL ganham um transporte compacto (▶/■, BPM, padrão).
- Topo: seletor de kit, padrão 1..16, BPM, swing, passos por tempo (16 | 12), ▶ ■, REC.
- Grade: 12 linhas (nome, M, S e os passos), rolando se não couberem, com cor por família e o passo atual aceso.
  - Toque liga ou desliga o passo. Arrastar pinta vários.
  - Toque longo no passo abre o detalhe: velocity, acento, ratchet, flam, probabilidade e microtiming (desenhado como deslocamento na grade).
  - Toque longo no nome da trilha abre o editor da peça em cartões no estilo do PAINEL: modelo, comuns, parâmetros do modelo e o desenho da última batida, vindo do motor.
- Pads (2 × 6): disparam com a velocity da altura do toque (como o teclado do PALCO) e selecionam a trilha. Com **REC** ligado e o sequenciador tocando, a batida grava no passo mais próximo (quantizada), com a velocity do toque.
- Trocar o kit não para a música; um crossfade curto evita estalo.
- Um editor de bus (sala, saturação, compressor) num cartão acessível pelo seletor de kit.

## 5. Testes e verificação

**Motor (C++, `tools\test-engine.ps1`):**
- Tempo: o passo cai na amostra certa a 60, 120 e 240 BPM. Swing e microtiming deslocam o esperado. Ratchet e flam geram o número certo de batidas. Probabilidade de 50 % dá ~50 % em 10 mil compassos (semente fixa).
- Polirritmo: trilhas de 16 e 12 passos voltam a se alinhar no passo 48.
- Corte do chimbal: o fechado silencia o aberto em menos de 5 ms, sem degrau.
- Cada peça de cada kit: soa, não passa de 0 dBFS, sem NaN/Inf, decai até o silêncio. Fundamental do bumbo 808 e dos tons conferida.
- Nenhuma alocação no `render`. Troca de padrão e de kit durante a música sem degrau na saída.
- Arpejador sincronizado ao BPM da bateria.
- CPU no `volt_bench`: 12 vozes disparando juntas com a sala ligada, meta abaixo de 5 % de um núcleo no PC.

**Kotlin (`gradlew :app:testDebugUnitTest`):** codec de kit e de padrão (ida e volta, correção de inválidos), roteamento do canal da bateria e do mapa GM, quantização do REC, `PanelTest` e `ParamsTest` cobrindo os parâmetros novos, kits de fábrica válidos.

**Ouvir no PC:** `tools\render-presets.ps1 -Drums` gera um WAV de cada kit tocando o mesmo groove, para comparar os kits lado a lado.

**Emulador:** a tela BATERIA vista e operada (grade, pads, REC, troca de kit e padrão). **No aparelho:** latência dos pads, CPU e timbre dos kits, anotados em `docs/DEVICE-TEST.md`.

## 6. Execução

Branch `feature/drums`. O plano de implementação divide o trabalho em frentes independentes, executadas por vários agentes em paralelo (modelo Sonnet): sequenciador e relógio; modelos analógicos e era digital; modelos FM e modal; bus; parâmetros, JNI e codecs; tela. As interfaces entre as frentes (seções 3.5 a 3.7) são fixadas no plano antes de começar.
