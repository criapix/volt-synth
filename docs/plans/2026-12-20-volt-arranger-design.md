# Volt — arranjador de ritmos (design)

Data: 2026-12-20. Estado: design validado com o usuário; ainda sem código.

Este documento é autossuficiente. Ele complementa o design da bateria, [2026-12-20-volt-drums-design.md](2026-12-20-volt-drums-design.md), cujas regras continuam valendo: na thread de áudio não há alocação, trava nem E/S; o som vem só de síntese, sem samples; os testes do motor rodam no PC.

## 1. O que é

A bateria ganha um **arranjador no estilo dos teclados Yamaha**. Cada **ritmo** é formado por oito partes:

- INTRO;
- variações A e B;
- quatro viradas: A→A, A→B, B→A, B→B;
- FINAL.

O músico toca o arranjo ao vivo com seis botões: INTRO, A, B, VIRADA, FINAL e SYNC. Pode usar os botões da tela ou o MIDI Learn do controlador.

O app traz uma **biblioteca de cerca de 40 ritmos**, metade brasileira e metade do resto do mundo. A bateria passa de 12 para **16 trilhas**, das quais seis são de percussão (P1–P6). Para tocar a percussão brasileira e latina, entram três modelos de síntese novos: pandeiro, chocalho e cuíca. Entra também uma articulação por passo, como aberto/abafado/tapa, grave/agudo ou pele/bacalhau.

## 2. Decisões tomadas (não reabrir sem o usuário)

| Tema | Decisão |
|---|---|
| Estrutura | Arranjador com variações A e B. Cada ritmo tem INTRO, A, B, viradas A→A, A→B, B→A, B→B e FINAL |
| Biblioteca | Cerca de 40 ritmos, equilibrados entre Brasil e mundo (lista na seção 7) |
| Trilhas | 16: as 10 de bateria de antes mais P1–P6 de percussão. Antes eram P1 e P2 |
| Kit | Cada ritmo traz o seu kit e a sua percussão. Com a **trava de kit** fechada, só a percussão (P1–P6) muda |
| Controle | Como nos teclados Yamaha, com início sincronizado (seção 5) |
| Edição | A grade edita a parte do ritmo. A primeira edição de um ritmo de fábrica cria a cópia "Nome (meu)" em Meus ritmos |
| Onde vive | A máquina de estados do arranjador fica no motor C++, para ter precisão de amostra e não depender do relógio da UI |
| Som | Continua só síntese e FM. Os três modelos novos também são síntese |
| Versão | 1.3.0 |

## 3. Partes e o formato do estilo

| # | Parte | Tamanho | Uso |
|---|---|---|---|
| 0 | INTRO | 1–4 compassos | toca uma vez e segue para a variação atual |
| 1 | A | 1–4 compassos (a biblioteca usa 1–2) | repete |
| 2 | B | 1–4 compassos (a biblioteca usa 1–2) | repete |
| 3 | A→A | 1 compasso | virada que volta para A |
| 4 | A→B | 1 compasso | virada de A para B |
| 5 | B→A | 1 compasso | virada de B para A |
| 6 | B→B | 1 compasso | virada que volta para B |
| 7 | FINAL | 1–4 compassos | toca uma vez e para |

- Cada parte é um `Pattern` comum, com até 64 passos e o comprimento por trilha de antes (polirritmia).
- O tamanho da parte é `length`; o estilo diz quantos passos tem um compasso (`barSteps`). Os valores comuns são 16 (4/4 em semicolcheias), 12 (3/4, ou 6/8 e 12/8 com `stepsPerBeat` = 3) e 8 (2/4).
- Uma parte pode estar vazia (sem nenhum passo ligado). O botão dela fica apagado e os comandos que a usariam pulam a parte (seção 5).
- `stepsPerBeat` e `swing` valem por parte, mas a biblioteca usa os mesmos valores nas oito.

### 3.1 Codificação plana (motor ↔ Kotlin)

Os inteiros vão nesta ordem:

```
cabeçalho (4): versão do estilo (=1), barSteps (1..64), partCount (=8), reservado (0)
para cada parte (8 vezes): n (número de ints que seguem; 0 = parte vazia), depois n ints de um Pattern v2
```

### 3.2 Pattern v2: articulação por passo

- O passo ganha um oitavo campo, `artic`, de 0 a 3. No formato v2, `kStepInts` passa a 8.
- O motor ainda decodifica o v1 (7 ints por passo, com `artic` = 0). Os padrões antigos salvos em `drums-session.json` continuam carregando.
- `artic` vai do passo até o `SeqHit` e chega à voz pelo `HitParams.artic`.
- Cada modelo interpreta a articulação do seu jeito (tabela 6.2). Um modelo que não usa articulação a ignora.
- O pad e o MIDI tocam sempre com `artic` = 0. O MIDI tem exceções: as notas GM alternativas de uma trilha de percussão escolhem a articulação (seção 6.3).

## 4. Trilhas: 16

| # | Chave | Curto | Rótulo | GM principal (alternativas → articulação) |
|---|---|---|---|---|
| 1–10 | kick … ride | BUM … CND | como antes | como antes |
| 11 | perc1 | P1 | Perc 1 | 56 cowbell |
| 12 | perc2 | P2 | Perc 2 | 54 pandeirola (75 clave) |
| 13 | perc3 | P3 | Perc 3 | 63 conga aberta (62 → artic 1 abafada, 64 → grave) |
| 14 | perc4 | P4 | Perc 4 | 60 bongô agudo (61 → artic 1) |
| 15 | perc5 | P5 | Perc 5 | 70 maracas (69 cabasa, 82 shaker) |
| 16 | perc6 | P6 | Perc 6 | 67 agogô agudo (68 → artic 1 grave; 78/79 cuíca; 80/81 triângulo) |

- A tabela de parâmetros da bateria passa de 198 para **258** (16 × 15 + 18).
- Os ids globais (era, sala, bus, compressor, volume) mudam de lugar, porque vêm depois das trilhas. Os kits guardam valores reais por nome, então os arquivos não mudam. Um kit sem as chaves `perc3`–`perc6` recebe os valores padrão.
- Na grade, um seletor **BATERIA | PERCUSSÃO** mostra 10 ou 6 linhas. Os pads seguem o seletor.

## 5. Controle ao vivo (a máquina de estados, no motor)

Comandos (`Event::DrumArr`, com `a` = comando):

| Comando | Parado | Tocando |
|---|---|---|
| INTRO | Arma ou desarma a intro: ▶ começa por ela | Toca a INTRO a partir do próximo compasso e depois volta à variação atual |
| A / B | Escolhe a variação inicial | **Virada imediata**: entra no próximo passo a virada (variação atual)→(pedida), na mesma posição do compasso. Ao fim do compasso, segue na pedida. Pedir a variação atual toca a virada de volta para ela |
| VIRADA | — | Igual a pedir a variação atual |
| FINAL | — | A partir do próximo compasso toca o FINAL inteiro e para. Sem FINAL, para no próximo compasso |
| SYNC | Arma ou desarma o início sincronizado | Desarma |
| ▶ / ■ | ▶ começa (pela INTRO se armada) | ■ para na hora |

Regras:

- **Virada.**
  - A virada entra na posição `passo do compasso % tamanho da virada`.
  - Se a virada está vazia, a troca de variação fica pendente para o próximo compasso.
  - Pedir A ou B *durante* uma virada só muda o destino; a virada continua.
  - Na INTRO ou no FINAL, pedir A ou B não toca virada: a variação pedida vale ao fim da parte. No FINAL, isso cancela o final.
- **"Próximo compasso"** é o próximo múltiplo de `barSteps` dentro da parte atual.
- **SYNC.** Com o SYNC armado e a bateria parada, a primeira nota tocada no synth inicia a bateria no mesmo bloco de áudio. Vale para o teclado da tela e para o MIDI no canal do synth. O motor faz isso no `Engine::handle(NoteOn)`. O SYNC desarma ao começar.
- **Leitura de estado.** `readState` ganha:
  - a parte que soa;
  - a parte pendente;
  - o compasso dentro da parte;
  - a variação atual;
  - os bits de INTRO e SYNC armados.

  A UI acende o que soa, pisca o pendente e mostra um contorno pulsando no que está armado.
- **Troca de ritmo.** Com a bateria tocando, o ritmo novo entra no próximo compasso, na mesma variação. Uma edição da grade entra na hora, mantendo a posição.
- **Uma parte só.** Um ritmo com só a parte A (um padrão antigo migrado) funciona como o sequenciador de antes.

### 5.1 Layout de `readState` (`kStateInts` = 64)

```
[0] tocando 0/1   [1] passo dentro da parte (-1 parado)   [2] fase do passo * 1000   [3] bpm * 10
[4 .. 19]  passo atual de cada uma das 16 trilhas (-1 parado)
[20 .. 35] contador de batidas de cada trilha
[36 .. 51] nível de cada voz * 1000
[52] parte que soa (0..7, -1 parado)   [53] parte pendente (-1 nenhuma)   [54] compasso dentro da parte
[55] variação atual (1 = A, 2 = B)     [56] armados: bit 0 INTRO, bit 1 SYNC
[57] destino da virada (1/2, -1 nenhum) [58 .. 63] reservado
```

## 6. Som

### 6.1 Modelos novos

| Modelo | Síntese | p1..p8 (ideia) |
|---|---|---|
| Pandeiro | pele modal curta + platinelas (ruído metálico filtrado com rajadas) | tensão, platinela, abafamento, dedo↔palma, … |
| Chocalho | ruído granular (grãos com envelope por grão), com filtro passa-faixa | densidade, tamanho do grão, cor, duração do arrasto, raspado (guiro) |
| Cuíca | seno com glissando de pitch e formante, atrito na entrada | altura, glissando, aspereza, formante |

### 6.2 Articulação por modelo

| Modelo | 0 | 1 | 2 | 3 |
|---|---|---|---|---|
| Pele (modal): conga, bongô, timbal, surdo, zabumba, tamborim | aberta | abafada | tapa | aro / bacalhau (zabumba) |
| FM: agogô, triângulo | grave / aberto | agudo / fechado | — | — |
| Pandeiro | grave (polegar) | tapa | platinela | abafado |
| Chocalho | ida | volta (mais curta) | arrasto longo (guiro) | — |
| Cuíca | aguda | grave | — | — |
| Cowbell, aro/clave | normal | abafado | — | — |
| Demais | ignoram | | | |

### 6.3 Sons de percussão nomeados

A percussão dos ritmos vem de receitas nomeadas, em `app/src/main/assets/percussao.json`. Cada receita usa o mesmo objeto de trilha dos kits: `model`, `level`, `pan`, `tune`, `decay`, `send`, `era` e `p1`–`p8`, em valores reais. Os nomes válidos estão no plano 8. São eles:

- surdo, surdo-2, tamborim, caixa-samba, repique;
- pandeiro, agogo, ganza, caxixi, shaker, guiro;
- cuica, triangulo, zabumba;
- conga, conga-grave, bongo, timbal, timbales;
- clave, cowbell, cowbell-latino, pandeirola, maracas, chocalho-axe, atabaque.

### 6.4 Kits novos

São dois:

- **Estúdio**: um acústico seco, de estúdio pop.
- **Latino**: um acústico mais aberto, com a percussão latina nas P.

Os 8 kits de fábrica ganham as P3–P6, com sons neutros.

## 7. Biblioteca

São 40 ritmos, em texto, em `app/src/main/assets/ritmos/<categoria>/<id>.txt`:

| Categoria | Ritmos |
|---|---|
| Brasil (16) | samba, samba-enredo, pagode, bossa nova, samba-rock, baião, forró, xote, xaxado, axé, frevo, ijexá, maracatu, sertanejo, sertanejo universitário, MPB balada |
| Rock e Pop (10) | rock, rock pesado, hard rock, punk, pop, pop balada, power ballad, shuffle, rock 6/8, country |
| Groove (8) | funk, disco, soul/R&B, hip hop, reggae, house, funk carioca, gospel |
| Latino e Jazz (6) | salsa, bolero, cha-cha, tango, jazz swing, jazz valsa |

### 7.1 Notação

```
# comentário
nome = Samba
categoria = Brasil
bpm = 100
compasso = 2/4          # rótulo que o card mostra
passos = 16             # barSteps
batida = 4              # stepsPerBeat: 4 ou 3
swing = 54
kit = 06-rock           # id de um kit de fábrica (nome do arquivo sem .json)
P1 = surdo              # sons nomeados (6.3); uma P não declarada fica vazia
P2 = tamborim

[A]
BUM  X...x...|X...x...
P1   ....X...|....X...
[B]
…
```

- **Cabeçalho**: linhas `chave = valor` antes da primeira parte.
- **Partes**: `[INTRO]`, `[A]`, `[B]`, `[AA]`, `[AB]`, `[BA]`, `[BB]`, `[FINAL]`.
- **Trilhas**: cada linha é `CURTO passos`. Os nomes curtos vão de BUM a CND e de P1 a P6. Espaços e `|` são ignorados.
- **Tamanho**: todas as linhas de uma parte têm o mesmo tamanho, que é o tamanho da parte e deve ser múltiplo de `passos`. As viradas têm exatamente um compasso.

Símbolos de passo:

| Símbolo | Velocity | Outro efeito |
|---|---|---|
| `.` | — | pausa |
| `x` | 100 | — |
| `X` | 124 | acento |
| `g` | 45 | nota fantasma |
| `f` | 100 | flam |
| `2` / `3` / `4` | 96 | ratchet de 2, 3 ou 4 batidas |
| `m` / `M` | 100 / 124 (acento) | artic 1 |
| `s` / `S` | 100 / 124 (acento) | artic 2 |
| `t` / `T` | 100 / 124 (acento) | artic 3 |

`tools/check-ritmos.py` valida os arquivos sem o Gradle. Os testes JVM validam de novo: todo ritmo carrega, as partes têm os tamanhos certos e há A e pelo menos uma virada.

## 8. Interface

- **BATERIA, linha de cima**: `RITMO Samba ▾` · `KIT Rock 🔒` · BPM · SWING · PASSOS · ▶ · REC.
- **Barra do arranjador**:
  - Botões: INTRO · A · B · VIRADA · FINAL · SYNC.
  - Aceso: soa. Piscando: pendente. Contorno pulsando: armado.
  - O botão de uma parte vazia fica apagado.
- **Abas de parte**: INTRO · A · B · A→A · A→B · B→A · B→B · FINAL. A grade edita a aba escolhida. Com **seguir** ligado, a aba acompanha a parte que soa.
- **Seletor BATERIA | PERCUSSÃO**: a grade e os pads mostram 10 ou 6 trilhas.
- **Seletor de ritmos**:
  - Categorias como abas (Brasil, Rock e Pop, Groove, Latino e Jazz, Meus ritmos), com cards que mostram nome, BPM e compasso.
  - Segurar um card toca a parte A como prévia.
  - Em Meus ritmos dá para renomear, apagar, exportar e importar.
- **PALCO**: quando há um ritmo carregado, uma faixa compacta do arranjador aparece entre o retrato e o teclado.
- **MIDI Learn**: INTRO, A, B, VIRADA, FINAL, SYNC, ▶ e ■ viram alvos. Uma nota ou um CC acima de 63 dispara o comando.

## 9. Edição, cópia e migração

- **Cópia na primeira edição.** A primeira edição de um ritmo de fábrica cria a cópia "Nome (meu)" em Meus ritmos e passa a editar a cópia. Os ritmos do usuário ficam em `files/ritmos/user/*.json`, no mesmo modelo do Kotlin.
- **Trava de kit.**
  - Trava aberta: escolher um ritmo carrega o kit do ritmo nas trilhas 1–10 e a percussão nas P1–P6.
  - Trava fechada: só as P1–P6 mudam.
  - **AJUSTAR KIT** (o editor de peça) edita as 16 trilhas. Salvar um kit grava as 16.
- **Migração** (na primeira abertura da 1.3.0):
  - Cada padrão do banco antigo que tem algum passo e é diferente do padrão de fábrica do slot vira um ritmo do usuário, chamado "Padrão NN", só com a parte A.
  - O banco de 16 padrões sai da interface.
- **Sessão**: guarda o ritmo, a variação, o kit, a trava, o BPM e as edições ainda não salvas.

## 10. Testes

- **Motor**:
  - a máquina de estados: virada imediata, INTRO, FINAL, partes vazias, SYNC no mesmo bloco, troca de ritmo no compasso;
  - nenhuma alocação;
  - os modelos novos (som finito, decaimento, efeito da articulação);
  - ida e volta do Pattern v2 e leitura do v1;
  - CPU abaixo de 6 % no PC com 16 trilhas.
- **App**:
  - o parser da notação e os 40 ritmos;
  - a cópia na primeira edição, a trava de kit e a migração;
  - os alvos de MIDI Learn;
  - a ida e volta da sessão.
- **Render**: `render-presets.ps1 -Ritmos` gera um WAV por ritmo, tocando intro, A, virada, B, virada e final.
