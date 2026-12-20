# Volt — acompanhamento harmônico (design)

Data: 2026-12-20. Estado: design validado com o usuário; ainda sem código.

Este documento é autossuficiente. Ele complementa o design do arranjador de ritmos, [2026-12-20-volt-arranger-design.md](2026-12-20-volt-arranger-design.md), e o da bateria, [2026-12-20-volt-drums-design.md](2026-12-20-volt-drums-design.md). As regras deles continuam valendo: a thread de áudio não aloca, não trava e não faz E/S; o som vem só de síntese; os testes do motor rodam no PC.

## 1. O que é

O arranjador de ritmos ganha **acompanhamento harmônico**. São três partes novas, **BAIXO**, **ACORDE** e **PAD**, que tocam junto com a bateria e a percussão e seguem um **acorde atual**.

Cada parte do ritmo (INTRO, A, B, viradas, FINAL) traz também as frases dessas três partes. As frases são escritas sobre um acorde de referência (CM7, como nos teclados Yamaha). O motor transpõe e adapta as frases ao acorde atual.

Um seletor **ACOMP** tem três modos:

| Modo | Nome | Teclado | De onde vem o acorde |
|---|---|---|---|
| 1 | **MANUAL** | Inteiro para o synth | Nenhum. BAIXO, ACORDE e PAD ficam mudos; só a bateria e a percussão tocam. O músico toca tudo |
| 2 | **AUTO** | Inteiro para o synth | Do **harmonizador** (seção 6): tom detectado ou travado, acorde decidido nos pontos de troca do ritmo |
| 3 | **SPLIT** | Abaixo do split (padrão F#3, nota 54): lê acordes. Acima: toca o synth | Do **reconhecedor** (seção 5): acorde dedilhado ou de 1 dedo, com memória |

## 2. Decisões tomadas (não reabrir sem o usuário)

| Tema | Decisão |
|---|---|
| Modos | MANUAL (eu toco tudo), AUTO (harmonizador pela melodia), SPLIT (acordes na região grave) |
| Partes | BAIXO + ACORDE (instrumento rítmico de acordes) + PAD (sustentado) |
| Som | Presets do banco do Volt (analógico ou FM) em 3 camadas extras no motor. Cada ritmo sugere presets; o usuário pode trocar; há trava de timbres |
| Leitura no SPLIT | Dedilhado + atalhos de 1 dedo, com memória do acorde |
| Split | Ajustável, padrão F#3 (54). Muda-se na tela ou com "aprender split" |
| AUTO | Harmonizador tonal com pontuação em pontos de troca (abordagem A). Não há "aprender e repetir" |
| Tom no AUTO | Detectado (perfis de Krumhansl) e mostrado. O usuário pode travar |
| Onde vive | Reconhecedor, harmonizador, transposição, voicing e camadas ficam no motor C++ |
| Versão | 1.4.0, na branch `feat/accomp`, criada a partir de `feat/arranger` |

## 3. Notação: as frases no arquivo do ritmo

As frases entram no mesmo `.txt` do ritmo (`app/src/main/assets/ritmos/<categoria>/<id>.txt`). Elas são linhas novas em cada parte, sempre sobre CM7 (C E G B). Exemplo:

```
[A]
BUM  X...x...|X...x...
BAI  1...5.1.|1...7.5.
ACO  ..x...x.|..x...x.
PAD  w.......|........
```

Cabeçalho novo:

```
BAIXO  = 011-baixo-redondo     # id do preset de fábrica sugerido (nome do arquivo sem .json)
ACORDE = 071-piano-eletrico
PAD    = 050-cordas-suaves
troca  = 1,3                   # pontos de troca do AUTO, em tempos do compasso (padrão: 1,3 em 4/4; 1 em 2/4 e 3/4)
setima = sim                   # o harmonizador prefere acordes com sétima (padrão: não)
```

### 3.1 BAI: graus

Cada passo é **um caractere**, como nas linhas de bateria, para que as linhas fiquem alinhadas. (Revisão de 2026-12-20, no plano 9: os tokens de vários caracteres, como `b7`, saíram.)

| Símbolo | Sentido |
|---|---|
| `.` | pausa |
| `1` … `9` | grau do acorde (seção 4.1): 1 raiz, 2 nona ou 2ª maior, 3 terça do tipo, 4 quarta justa, 5 quinta do tipo, 6 sexta maior, 7 sétima do tipo, 8 oitava acima da última raiz, 9 nona acima da última raiz |
| `^` | aproximação cromática por baixo: meio tom abaixo do próximo baixo com nota |
| `v` | aproximação cromática por cima: meio tom acima do próximo baixo com nota |
| `-` | liga: a nota anterior continua |
| `g` | nota fantasma na raiz (velocity 45) |

As notas do baixo têm velocity 100.

### 3.2 ACO e PAD: só ritmo

As notas saem do gerador de voicing (seção 4.2).

| Símbolo | Sentido |
|---|---|
| `.` | pausa (no ACO, solta o acorde anterior) |
| `x` / `X` | toca o voicing (100 / 124) |
| `g` | fantasma (45) |
| `-` | liga: o acorde continua soando |
| `w` | segura até o próximo símbolo diferente de `-` e `.` ou até o fim da parte (próprio do PAD) |

### 3.3 Regras

- Uma parte pode ter as três linhas, algumas ou nenhuma. Uma camada sem linha naquela parte fica muda.
- As linhas tonais têm o mesmo tamanho das linhas de bateria da parte.
- O FINAL resolve no acorde atual.
- `tools/check-ritmos.py` e os testes JVM validam também BAI, ACO e PAD.

## 4. Transposição e voicing

O acorde atual é `raiz` (0..11) + `tipo`. A tabela de tipos (≈20) é esta:

maior, m, 7, m7, M7, mM7, 6, m6, 9, m9, M9, add9, sus4, 7sus4, sus2, dim, dim7, m7b5, aum, 7#5, 7b9.

### 4.1 Graus do BAI

- O `1` é a raiz.
- O `3` é a terça do tipo (maior ou menor). No sus4 é a 4ª; no sus2, a 2ª.
- O `5` é a quinta do tipo: justa, diminuta (dim, m7b5) ou aumentada (aum, 7#5).
- O `7` é a sétima do tipo. Num tipo sem sétima vira a 6ª, se o tipo tem 6ª, e a oitava nos outros.
- O `9` é a nona do tipo, se o tipo tem nona, e a 2ª maior nos outros.
- **Faixa do baixo: E1–E3 (28–52).** Cada nota vai para a oitava mais próxima da nota anterior do baixo, dentro da faixa. A oitava da camada (±1) desloca a faixa.

### 4.2 Gerador de voicing

- **ACO**: 3 ou 4 notas em posição fechada, na faixa C3–C5 (48–72). Escolhe entre as inversões aquela de menor movimento total (soma das distâncias) em relação ao voicing anterior. Nos acordes de 5 notas ou mais, tira a quinta justa.
- **PAD**: 3 notas em posição aberta, na faixa G3–G5 (55–79), com a mesma regra de movimento mínimo. As notas são: fundamental, terça e sétima, ou a quinta quando não há sétima.
- O primeiro voicing de uma sessão fica centrado na faixa.

### 4.3 Troca de acorde

- **BAIXO e ACORDE**: as notas que estão soando são soltas. A harmonia nova entra no próximo passo com nota. Se o passo atual for uma ligadura (`-`), o motor re-ataca na harmonia nova no próprio passo da troca.
- **PAD**: faz *legato*. Cada voz vai para a nota nova mais próxima sem re-ataque do envelope, por glide curto de 30 ms.

## 5. Reconhecedor (SPLIT)

O reconhecedor lê o conjunto de teclas seguradas abaixo do split.

**Atalhos de 1 dedo:**

| O que se toca | Acorde |
|---|---|
| 1 tecla | maior da tecla |
| tecla + qualquer preta à esquerda | menor |
| tecla + qualquer branca à esquerda | 7 |
| tecla + uma branca e uma preta à esquerda | m7 |

Nos atalhos, a tecla mais à direita é a raiz.

**Dedilhado:**
- O conjunto de classes de altura é comparado com a tabela de tipos, em qualquer inversão.
- Quando dois tipos combinam (ex.: C6 = Am7), vale a nota mais grave como raiz. Se ela não for raiz de nenhum dos dois, vale a ordem de preferência da tabela.
- Um conjunto de 2 notas é lido como atalho de 1 dedo. Uma quinta justa vira o acorde maior.

**Regras gerais:**
- **Debounce de 30 ms**: o reconhecedor só troca quando o conjunto fica estável por 30 ms.
- Um conjunto não reconhecido mantém o acorde anterior.
- **Memória** (ligada por padrão): soltar as teclas mantém o acorde. Com a memória desligada, soltar tudo silencia BAIXO, ACORDE e PAD; a bateria continua.
- **Aprender split**: o próximo NoteOn define o split e não toca nada.
- As notas abaixo do split **não** tocam o synth.

## 6. Harmonizador (AUTO)

### 6.1 Tom

- **Janela**: as notas dos últimos ≈8 compassos, num histograma de 12 classes, cada nota ponderada pela duração.
- **Detecção**: correlação com os 24 perfis de Krumhansl–Kessler.
- **Troca de tom**: só quando o novo tom vence o atual com folga (diferença de correlação acima de um limiar) durante 2 compassos seguidos.
- **Antes de haver notas suficientes** (menos de ≈1 compasso de material): o tom provisório vem da primeira nota tocada, como tônica maior.
- **Trava**: o usuário fixa o tom (ou escolhe um tom manualmente). Com a trava, não há detecção.

### 6.2 Candidatos

São os 7 acordes diatônicos do tom (no menor, o menor harmônico para o V), mais o V7/V, o V7/ii e o iv de empréstimo (no maior). Com `setima = sim`, os candidatos são tétrades.

### 6.3 Decisão

Ela acontece em cada **ponto de troca** do ritmo (cabeçalho `troca`). A pontuação de cada candidato `c` soma cinco termos:

```
+ wPertence · Σ duração das notas desde o último ponto que estão em c  (×2 em tempo forte)
− wFora     · Σ duração das notas que não estão em c
+ wSoando   · [a nota da melodia soando agora está em c]
+ wTransição · T[acorde atual][c]        (I→IV, IV→V, V→I, ii→V, vi→ii, …)
+ wInércia  · [c == acorde atual]
```

- Vence o candidato com maior pontuação.
- Os pesos são constantes ajustadas nos testes (seção 10).
- Sem notas desde o último ponto, o acorde se mantém.
- **Acorde cheio**: se a mão direita segura 3 ou mais notas no ponto de troca, o reconhecedor da seção 5 decide (acorde tocado vence o harmonizador).
- Antes do primeiro ponto de troca, o acorde inicial é a tônica.

## 7. Motor

### 7.1 Camadas

- **`AccompLayer` ×3** (BAIXO, ACORDE, PAD). Cada camada tem:
  - uma tabela própria de parâmetros (`target`/`value`) e as vozes `Voice`;
  - um `FmBlock` próprio para patches FM;
  - os filtros.

  Não tem arpejador, LFO global compartilhado nem cadeia de efeitos própria.
- **Limite de vozes**: BAIXO 2, ACORDE 6, PAD 6.
- **Saída**: cada camada tem volume próprio e soma, antes da cadeia de efeitos geral, na mesma entrada que o synth.
- **Memória**: toda alocada no construtor.

### 7.2 Eventos novos

| Evento | Uso |
|---|---|
| `AccompMode(modo)` | MANUAL / AUTO / SPLIT |
| `AccompSplit(nota)`, `AccompLearnSplit` | ponto de split |
| `AccompMemory(0/1)` | memória do SPLIT |
| `AccompKey(tom, travado)` | tom travado ou -1 para automático |
| `LayerPatch(camada, vetor)` | segue a regra do `postPatch`: vai inteiro ou não vai; as vozes da camada fazem fade |
| `LayerLevel(camada, nível)`, `LayerOctave(camada, ±1)`, `LayerMute(camada, 0/1)` | mix |

### 7.3 Roteamento das notas (`Engine::handle(NoteOn/Off)`)

- **MANUAL**: como hoje.
- **SPLIT**: uma nota abaixo do split vai para o reconhecedor; uma nota acima vai para o synth.
- **AUTO**: a nota vai para o synth *e* para o histograma e o estado do harmonizador.
- **SYNC**: com a bateria parada e o SYNC armado:
  - no SPLIT, o primeiro acorde reconhecido dá a partida, no mesmo bloco (depois do debounce);
  - no AUTO e no MANUAL, a primeira nota dá a partida.

### 7.4 Estilo v2 (`style.h`)

- A versão do estilo passa de 1 para 2.
- Cada parte carrega, depois do Pattern da bateria, 3 trilhas tonais. Cada trilha é `n` seguido de `n` ints, em passos `{tipo, vel, grau, acento/ligadura}`.
- O v1 continua sendo lido, com camadas vazias.
- O cabeçalho ganha `troca` (bitmask de tempos) e `setima`.

### 7.5 Sequenciador

- As trilhas tonais andam no mesmo relógio de passo que a bateria.
- Em cada passo, a camada calcula as notas com o acorde atual (seção 4) e gera noteOn/noteOff nas suas vozes.
- As viradas, a INTRO e o FINAL seguem a máquina de estados do arranjador sem mudança.
- No MANUAL as camadas não tocam. Elas continuam processando o release das notas que estavam soando.

### 7.6 `accompState`

(Revisão de 2026-12-20, no plano 9: o `readState` da bateria já usa o int 58 para o serial do estilo, então o acompanhamento tem uma leitura própria, `Engine::accompState`, com 12 ints.)

```
[0] raiz do acorde atual (0..11, -1 nenhum)   [1] tipo do acorde
[2] tom (0..23: 0–11 maior, 12–23 menor; -1 indefinido)   [3] bit 0 tom travado, bit 1 aprendendo split, bit 2 memória
[4] modo ACOMP (0 MANUAL, 1 AUTO, 2 SPLIT)    [5] split (nota)
[6 .. 8] nível de cada camada × 1000           [9 .. 11] reservado
```

### 7.7 CPU

- **Orçamento no PC** (`volt_bench`): synth com 16 vozes + bateria tocando o Samba + camadas cheias (BAIXO baixo-redondo, ACORDE piano-eletrico, PAD cordas-suaves) abaixo de **25 %** de um núcleo.
- **`LoadGovernor`**: sob carga, corta primeiro as vozes do PAD (6 → 3), depois as do ACORDE (6 → 4), e só então as do synth.
- O seletor de presets da camada mostra ⚠ nos presets pesados, os que a tabela `-Stress` mede acima de 12 % com 16 vozes.

## 8. Interface

- **Barra do arranjador** (BATERIA e PALCO):
  - o seletor `ACOMP MANUAL | AUTO | SPLIT`;
  - o **visor do acorde** em letras grandes (ex.: **Am7**);
  - no AUTO, `TOM Sol maior (auto)` com um cadeado;
  - no SPLIT, o ponto de split (ex.: `SPLIT F#3`) e o botão MEMÓRIA.
- **Aba ACOMP** (na BATERIA):
  - três linhas, BAIXO, ACORDE e PAD, cada uma com preset (abre o seletor do banco), volume, mudo e oitava ±1;
  - a **trava de timbres**: com ela fechada, trocar de ritmo não troca os presets das camadas;
  - o botão **aprender split**.
- **Teclado da tela** (PALCO): no SPLIT, as teclas abaixo do split ganham outra cor.
- **Grade**:
  - o seletor `BATERIA | PERCUSSÃO` ganha **HARMONIA**, que mostra BAI, ACO e PAD;
  - no passo do BAI, o diálogo escolhe grau, acento e ligadura;
  - a cópia "(meu)" na primeira edição vale igual.
- **MIDI Learn**: MODO ACOMP (cicla entre os modos), MEMÓRIA, TRAVA TOM e APRENDER SPLIT viram alvos.

## 9. Persistência

- **Sessão**: guarda o modo, o split, a memória, o tom travado, os três presets, os volumes, a oitava e o mudo de cada camada, e a trava de timbres.
- **Ritmos do usuário** (`files/ritmos/user/*.json`): ganham as trilhas tonais. Um arquivo sem elas carrega com as camadas vazias.
- **Biblioteca**: os 40 ritmos ganham BAI, ACO e PAD em todas as partes não vazias, e os três presets sugeridos no cabeçalho.

## 10. Testes

**Motor (no PC):**
- **reconhecedor**:
  - os tipos da tabela em todas as inversões;
  - os atalhos de 1 dedo;
  - o debounce (notas chegando com 0–25 ms de diferença dão um acorde só);
  - a memória ligada e desligada;
- **transposição**: cada grau contra cada tipo; o baixo dentro da faixa; nenhum salto acima de uma sexta;
- **voicing**: movimento mínimo; faixa;
- **harmonizador**: melodias de teste com a progressão esperada, ≥ 80 % dos pontos de troca certos em cada uma:
  - Asa Branca;
  - um I–V–vi–IV pop;
  - um ii–V–I;
  - uma valsa em 3/4;
- **detecção de tom**: escalas e arpejos nos 24 tons; histerese de troca;
- **SYNC** pelo acorde no mesmo bloco; roteamento de notas por modo;
- **estilo v2**: ida e volta; leitura do v1;
- nenhuma alocação na thread de áudio;
- bench de CPU (seção 7.7).

**App:**
- o parser com BAI, ACO e PAD (tokens de grau, `^`, `-`, `w`);
- os 40 ritmos com as três linhas;
- a trava de timbres;
- a ida e volta da sessão;
- os alvos de MIDI Learn.

**Render:**
- `render-presets.ps1 -Ritmos` passa a tocar, em cada ritmo, INTRO, A (C, Am), virada, B (F, G) e FINAL (C), com o acompanhamento, para dar para ouvir.
- Um render novo, `-Harmonizador`, toca as melodias de teste no modo AUTO.
