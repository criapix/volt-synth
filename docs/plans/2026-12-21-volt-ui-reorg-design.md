# Volt — reorganização da interface: palco fixo, cartões vivos e deck recolhível (design)

Data: 2026-12-21. Estado: design validado com o usuário (proposta B2 + B3 do canvas "Volt — 4 propostas de organização"); ainda sem código.

Este documento é autossuficiente. Ele substitui a navegação PALCO / PAINEL / BATERIA de hoje. O comportamento do motor, dos ritmos, do acompanhamento e do mixer não muda: só muda **onde** cada controle fica.

## 1. O problema

O app cresceu em camadas: sintetizador (1.0), bateria (1.2), arranjador (1.3), acompanhamento e mixer (1.4). Cada recurso novo foi encaixado numa das três telas que já existiam:

- a barra de cima tem 12 controles de 4 módulos diferentes;
- ACOMP e HARMONIA ficam escondidos dentro da BATERIA;
- o seletor de preset do sintetizador aparece na tela da bateria;
- o mixer, o MIDI Learn e os ajustes só existem como janelas por cima;
- os tamanhos foram fixados para o celular deitado (~800 × 360 dp); no tablet tudo só estica.

## 2. Decisões tomadas (não reabrir sem o usuário)

| Tema | Decisão |
|---|---|
| Organização | **B2 + B3**: palco fixo, com módulos que tomam a área de cima, **cartões vivos** na direita e **deck recolhível** embaixo |
| Módulos | **PALCO**, **SOM** (sintetizador + PAINEL), **RITMO** (bateria + arranjador), **ACOMP** (camadas + HARMONIA), **MIX**. MIDI e ajustes ficam no ⋮ |
| Deck | Três alturas: **CHEIO**, **COMPACTO** e **MÍNIMO**. Ele lembra a altura escolhida por módulo. Padrão: CHEIO em PALCO, SOM, ACOMP e MIX; COMPACTO em RITMO |
| Tablet | O deck fica sempre CHEIO (a alça some) e os cartões crescem |
| Grade do RITMO | Quando as 10 (ou 6) linhas não cabem, a grade mostra **só as linhas com notas** (regras na seção 6.2) |
| Orientação | Continua só deitado (`sensorLandscape`). Em pé (B4) fica para depois |
| Versão | 1.5.0, na branch `feat/ui-reorg`, criada a partir de `main` |

## 3. A tela

```
┌───────────────────────────────────────────────────────────────┐
│ BARRA DE CIMA (muda conforme o módulo aberto)                  │
├──────────────────────────────────────────────┬────────────────┤
│                                              │ SOM  Lead Sync │
│  ÁREA DE CIMA                                │ RITMO A · 3.2  │
│  PALCO: macros 2×2 · retrato · macros 2×2    │ ACOMP  C7M     │
│  ou o módulo aberto                          │ MIX  ▮▮▮       │
├──────────────────────────────────────────────┴────────────────┤
│ ═══ alça ═══                                                   │
│ DECK: ritmo ▾ · INTRO A B VIRADA FINAL SYNC · acorde           │
│       ARP SEGURAR OIT− OIT+ · bend · mod · teclado             │
└───────────────────────────────────────────────────────────────┘
```

### 3.1 Barra de cima

O que é global fica **sempre** na barra: **▶/■ (play da bateria)**, **PÂNICO**, a pílula **MIDI** (luz de atividade; toque liga o APRENDER, como hoje) e o **⋮** (Configurações, Mapa MIDI, Sobre).

O resto depende do que está aberto:

| Aberto | Esquerda da barra |
|---|---|
| PALCO | ◀ · preset do synth (abre o navegador) · ▶ |
| SOM | ✕ · **SOM** · ◀ preset ▶ · ANALÓGICO \| FM · **SALVAR** |
| RITMO | ✕ · **RITMO** · ritmo ▾ · KIT ▾ 🔒 · AJUSTAR · BPM · SWING · PASSOS · 16\|12 · REC |
| ACOMP | ✕ · **ACOMP** · CAMADAS \| HARMONIA |
| MIX | ✕ · **MIX** · "arraste para ajustar · toque duas vezes para voltar a 0 dB" |

O ✕ (ou tocar de novo no cartão do módulo aberto) volta ao PALCO. O botão voltar do Android também fecha o módulo.

Saem da barra: o seletor PALCO/PAINEL/BATERIA, TECLAS (o deck substitui a gaveta de teclado do PAINEL) e o MIX/contador de vozes. O aviso de polifonia reduzida (`vozes/limite` em vermelho) passa para o cartão MIX.

### 3.2 Área de cima

- **PALCO**: igual ao de hoje, **sem** a faixa do arranjador (ela foi para o deck): 4 macros à esquerda (2×2), o retrato do som e 4 macros à direita (2×2). O tamanho dos knobs vem da altura, entre 40 e 66 dp, como hoje.
- Um **módulo aberto** ocupa a área toda (seção 6).

### 3.3 Cartões vivos (B3)

Ficam numa coluna na direita, com um cartão por módulo, na ordem SOM, RITMO, ACOMP, MIX. Cada cartão mostra:

| Cartão | Título | Valor | Barra |
|---|---|---|---|
| SOM | `SOM · ANALÓGICO` ou `SOM · FM` | nome do preset (com • se alterado) | nível INSTRUMENTO |
| RITMO | `RITMO · <parte> · <compasso>.<tempo>` quando toca; `RITMO` parado | nome do ritmo, ou "—" | nível BATERIA |
| ACOMP | `ACOMP · MAN/AUTO/SPLIT` | acorde atual, com a mesma regra de esmaecer do `AccompBar` | nível ACOMP |
| MIX | `MIX` (+ `vozes/limite` em vermelho se a polifonia estiver reduzida) | — | os 3 medidores de pico |

Gestos (função pura `CardGesture.classify`, testada):

- **toque** (soltar antes de 500 ms e sem mover mais que o *touch slop*): abre o módulo, ou volta ao PALCO se ele já estiver aberto;
- **arrastar na vertical** (passou do slop com |dy| > |dx|): muda o volume do barramento do cartão (SOM → INSTRUMENTO, RITMO → BATERIA, ACOMP → ACOMP), na mesma escala do mixer (`MixScale`); 120 dp de arrasto cobrem a escala toda. O MIX não tem volume;
- **toque longo** (500 ms parado): alterna o MUDO do barramento, com vibração;
- arrastar na horizontal não faz nada.

Cada cartão é um alvo de MIDI Learn com o **mesmo** `Target.Param` do fader do mixer (`MixTargets.SYNTH`, `DRUMS` e `ACCOMP`). Um mapa salvo continua funcionando.

O módulo aberto tem o cartão destacado (fundo cheio na cor do módulo e borda). Quando um módulo está aberto no celular, os cartões estreitam (140 → 110 dp) e mostram só o título e o valor.

### 3.4 Deck recolhível (B2)

O deck tem uma alça no topo: arrastar para cima ou para baixo passa entre as alturas, e um toque na alça avança CHEIO → COMPACTO → MÍNIMO → CHEIO.

| Altura | Conteúdo | Celular |
|---|---|---|
| **CHEIO** | linha de arranjo (ritmo ▾ · INTRO A B VIRADA FINAL SYNC · MAN/AUTO/SPLIT + acorde · ▶/■) + ARP / SEGURAR / OIT− / OIT+ + bend + mod + teclado | ~135 dp, teclado 84 dp |
| **COMPACTO** | linha de arranjo + OIT− / OIT+ + teclado fino | ~95 dp, teclado 46 dp |
| **MÍNIMO** | só a linha de arranjo (sem o nome do ritmo) e um botão ⌨ que volta ao CHEIO | ~40 dp |

- Sem ritmo carregado, a linha de arranjo mostra só "escolha um ritmo ▾" e o ▶/■.
- No modo SPLIT, as teclas abaixo do split ficam com a cor do acomp, como hoje.
- O teclado do deck é o `PerformanceKeyboard` de hoje (15 teclas brancas, velocidade pela altura do toque). No COMPACTO a velocidade é fixa (0,8), porque a tecla é baixa demais para medir a altura do toque.
- Todos os botões continuam alvos de MIDI Learn com as mesmas `MidiAction` (ARR_*, ACC_MODE).

### 3.5 Celular ou tablet

`ShellLayout.of(larguraDp, alturaDp)` é uma função pura e testada:

- **tablet** = largura ≥ 1000 dp **e** altura ≥ 600 dp. O deck fica sempre CHEIO, a alça some, o deck ganha mais altura (teclado de 150 dp) e os cartões têm 190 dp;
- **celular** = o resto. A altura do deck vem da preferência do módulo.

Geometrias de teste: 800 × 360 (S25 Ultra com barras), 914 × 411 (emulador) e 1280 × 800 (tablet).

## 4. Onde foi parar cada controle

| Hoje | Depois |
|---|---|
| Barra: ◀ preset ▶ | Barra no PALCO e no SOM |
| Barra: ANALÓGICO \| FM, SALVAR | Barra do SOM |
| Barra: PALCO \| PAINEL \| BATERIA | Cartões (a navegação) |
| Barra: TECLAS | Some (o deck está sempre lá) |
| Barra: ▶ da bateria, PÂNICO, MIDI, ⋮ | Continuam na barra |
| Barra: MIX + contador de vozes | Cartão MIX |
| PALCO: faixa do arranjador | Deck |
| PALCO: ARP, SEGURAR, OITAVA, bend, mod, teclado | Deck |
| PAINEL inteiro | Módulo SOM |
| BATERIA: linha de cima (ritmo, kit, ajustar, BPM, swing, passos, 16\|12, play, REC) | Barra do RITMO (o play fica só na parte global) |
| BATERIA: barra de arranjo | Deck (sai do módulo) |
| BATERIA: barra ACOMP | Deck (modo + acorde) e módulo ACOMP (tom/travar, split, memória) |
| BATERIA: abas de parte + SEGUIR | Módulo RITMO, e também ACOMP › HARMONIA |
| BATERIA: BATERIA \| PERCUSSÃO \| HARMONIA \| ACOMP | RITMO: PADRÕES \| PERCUSSÃO; ACOMP: CAMADAS \| HARMONIA |
| Janela MIXER | Módulo MIX |

## 5. Ajustes e MIDI

O ⋮ continua abrindo as Configurações (áudio, vibração, polifonia, canal da bateria, mapa MIDI, todos os parâmetros, log, sobre). O banner do APRENDER continua aparecendo logo abaixo da barra.

## 6. Os módulos

### 6.1 SOM

É o PAINEL de hoje (faixa de famílias + cartões), com dois ajustes de altura:

- a faixa de famílias passa de 58 para 40 dp quando a área tem menos de 260 dp;
- os cartões numa fila só, com rolagem para o lado. Isso já acontece no `CardRow` quando eles não cabem; agora vale também para a página EFEITOS, que hoje usa 2 linhas de 3 e passa a ser uma fila quando a área tem menos de 260 dp.

Os knobs dos cartões continuam com o tamanho mínimo de hoje. Se o cartão não couber na altura, ele rola na vertical.

### 6.2 RITMO

Os sub-modos ficam num seletor **PADRÕES | PERCUSSÃO** no topo da área, junto com as abas de parte (INTRO · A · B · A→A · A→B · B→A · B→B · FINAL) e SEGUIR. Embaixo ficam a grade e os pads (5 × 2 ou 3 × 2, como hoje).

**Só as linhas com notas.** Uma linha precisa de pelo menos 22 dp. Quando todas cabem, a grade mostra todas, como hoje. Quando não cabem, as linhas visíveis vêm de `DrumUi.visibleRows(...)`, uma função pura:

1. as trilhas do intervalo (bateria 0..9 ou percussão 10..15) que têm **pelo menos uma nota** na parte em edição;
2. mais a **trilha selecionada** (tocar num pad seleciona a trilha, então ela aparece);
3. mais as trilhas **fixadas** nesta sessão: as que o usuário adicionou com "+" e as que receberam nota por REC ou pela grade. Trocar de parte ou de ritmo limpa as fixações;
4. sempre na ordem das trilhas, e nunca mais linhas do que cabem. Se passar do limite, as que têm notas e a selecionada têm prioridade.

Durante um gesto na grade (tocar, pintar, toque longo), o conjunto visível **congela**: uma linha esvaziada no meio da pintura não some debaixo do dedo. Ele é recalculado quando o dedo sai.

A última linha da grade é **"+ trilha"**. Um toque abre a lista das trilhas escondidas; escolher uma a fixa e a seleciona. Com um padrão vazio, a grade mostra a trilha selecionada (BUM, a primeira) e o "+".

A HARMONIA tem só 3 linhas e sempre mostra todas.

### 6.3 ACOMP

O topo tem **CAMADAS | HARMONIA** (na barra).

- **CAMADAS**: MAN | AUTO | SPLIT; o acorde grande; o tom e a trava (AUTO) ou o split, APRENDER SPLIT e MEMÓRIA (SPLIT); uma linha por camada (preset ▾, nível, mudo, oitava, brilho); e a trava de timbres. O conteúdo é o do `AccompTab` + o `AccompBar` completo de hoje, reorganizado. No celular, as linhas das camadas ficam com 34 dp, e a área rola na vertical se não couber.
- **HARMONIA**: as abas de parte (as mesmas do RITMO, porque a HARMONIA edita `drums.editPart`) e a grade BAI/ACO/PAD de hoje, sem os pads.

### 6.4 MIX

O conteúdo da janela MIXER vira um módulo: INSTRUMENTO, BATERIA e ACOMP em dB, e BAIXO, ACORDE e PAD em %.

- No **celular**, os faders ficam **deitados**, um por linha (nome · medidor + fader · valor · MUDO).
- No **tablet**, ficam em pé, como hoje.

Os alvos de MIDI Learn não mudam (`MixTargets.BUSES` e `LAYERS`).

## 7. O que persiste

- A altura do deck por módulo (`Prefs`: `deck.<modulo>` = 0, 1 ou 2).
- O módulo aberto **não** persiste: o app sempre abre no PALCO.
- O resto continua como hoje.

## 8. Fora do escopo

- Aparelho em pé (B4).
- Palco montável (D) e tela dividida.
- Mudar o motor ou o formato de ritmos e presets.

## 9. Testes

- **JVM**, para as funções puras:
  - `ShellLayout.of` nas três geometrias;
  - `CardGesture.classify`;
  - `DrumUi.visibleRows` (vazio, selecionada, fixadas, limite, prioridade, percussão);
  - as preferências do deck (padrão por módulo, ida e volta);
  - os textos dos cartões (`LiveCardsUi`).
- **`PanelTest`** continua verde (o `Panel.kt` não muda).
- **Emulador**, na geometria do celular (914 × 411) e na do tablet (`adb shell wm size 2560x1600` + `wm density 320`): cada módulo, cada altura de deck, os gestos dos cartões, as linhas com notas e o MIDI Learn de um cartão.
- **DEVICE-TEST.md**: passos para o S25 e para um tablet.
