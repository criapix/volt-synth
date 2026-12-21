# Teste no aparelho (plano 5: versão 1.0)

Antes de tudo: a versão assinada precisa existir. Rode `.\tools\make-keystore.ps1`, crie o `keystore.properties` (instruções no topo do script), guarde **uma cópia do `.jks` e das senhas** e rode `.\gradlew.bat :app:assembleRelease`. O APK sai em `app\build\outputs\apk\release\app-release.apk`.

| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 1 | No app instalado hoje (debug antigo): navegador de presets → **Exportar**. Anotar as associações do MIDI Learn (⋮ → Controle MIDI), porque não sobrevivem | Arquivo `volt-presets.json` salvo | |
| 2 | Desinstalar o Volt antigo; `adb install app\build\outputs\apk\release\app-release.apk` | Ícone novo (raio laranja) na gaveta de apps, nome "Volt" | |
| 3 | Abrir, **Importar** o arquivo do passo 1 | Os seus presets voltam | |
| 4 | ⋮ → Sobre o Volt | Mostra 1.0.0, licença e bibliotecas | |
| 5 | Ouvir os presets com o CK61, de 044 a 064 (os novos) e os marcados "ajustar" em `docs/PRESET-REVIEW.md` | Anotar na folha | |
| 6 | Trocar de preset com ◀ ▶ tocando sempre a mesma frase | Volume parecido entre presets (o banco foi nivelado por medição; Caixa, Laser e Ondas do Mar ficam mais baixos por serem ruído) | |
| 7 | Carregar `104 Trompas` (o mais pesado na última medição no PC) e segurar 16 notas (pedal) por 10 s | Anotar "Carga do motor" em ⋮; se passar de 80 %, a barra mostra "x/12 vozes" em vermelho e o som continua sem estalos | |
| 8 | ⋮ → Polifonia máxima 8 (rolar o diálogo); tocar um acorde de 10 notas | Só 8 soam; a barra mostra "8/8 vozes" em vermelho; voltar para 16 | |
| 9 | Plano 4: efeitos (PAINEL › Efeitos, ligar cada um com uma nota soando), arpejador (preset 041 e 064, Hold) e teclado na tela | Sem estalo ao ligar/desligar; arpejo no tempo; anotar como soam | |
| 10 | Plano 3: passos 3–5 da tabela do plano 3 (nomes dos controles do CK61, aprender um knob, aprender ▶) | Anotar CC de cada controle em NOTES | |
| 11 | ⋮ → Salvar log… | Arquivo salvo; mandar junto com o resultado | |
| 12 | Salvar preset com o teclado virtual aberto | O botão "Salvar como novo" fica alcançável (rolando ou depois do ✓ do teclado) | |

Posições: 044 = `093 Baixo Três Osciladores` (o primeiro novo), 041 = `090 Arpejo Clássico`, 064 = `113 Arpejo com Eco`.

---

# Teste no aparelho (plano 4: efeitos, arpejador, teclado)

| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 1 | PAINEL › Efeitos: ligar cada efeito sozinho com uma nota soando | Liga e desliga sem estalo; cada um soa como o nome diz | |
| 2 | Chorus: modos I, II e I+II num pad | I e II largos e lentos (II mais rápido); I+II um tremor rápido e sutil, como num Juno | |
| 3 | Delay: tempo 375 ms, repetições 50 % | Ecos regulares que somem aos poucos | |
| 4 | Reverb: duração 1 s e depois 8 s | Cauda curta e depois longa; "Abafar" escurece a cauda | |
| 5 | Distorção num baixo: drive de 0 a 100 % | De limpo a saturado; "Tom" escurece | |
| 6 | Todos os efeitos ligados, 16 notas (pedal) | Anotar "Carga do motor" (⋮ → Configurações) e se há estouros | |
| 7 | Knob do CK61 que manda CC 91 (reverb) num preset sem reverb | O reverb liga e o mix acompanha | |
| 8 | PAINEL › Arp (ou o botão ARP do PALCO): ligar, segurar um acorde | Arpejo no tempo; mudar modo, oitavas, divisão, tempo e duração enquanto toca | |
| 9 | Hold: tocar um acorde, soltar | Continua; um acorde novo substitui o anterior | |
| 10 | Ligar/desligar o arpejador com teclas apertadas | Nenhuma nota fica presa | |
| 11 | Preset "Arpejo Clássico" (041) | Arpejo com delay | |
| 12 | Botão "Teclas": tocar com vários dedos, deslizar entre teclas, trocar de oitava | Notas certas, sem notas presas; mais embaixo na tecla = mais forte | |
| 13 | Ouvir os presets com efeitos novos (pads, cordas, piano elétrico, órgão, leads) | Anotar por preset: melhorou / ajustar (o quê) | |

---

# Teste no aparelho (plano 3: MIDI Learn)

Com o CK61 ligado por USB. Depois do teste, rodar `tools\pull-log.ps1` (o log registra cada associação aprendida e cada ação).

| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 1 | No PAINEL › Filtro, sem aprender nada, girar o knob do CK61 que manda CC 74 | O Cutoff na tela gira junto (depois de passar pelo valor atual, pela captura suave) | |
| 2 | Girar os knobs que mandam CC 73 e CC 72 | Ataque e release do envelope de amplitude mudam (PAINEL › Amp · Voz) | |
| 3 | Mexer em cada controle do painel do CK61 e ler ⋮ → Controle MIDI → "Última mensagem" | **Anotar em NOTES.md o nome de cada controle físico e o CC que ele manda** | |
| 4 | Tocar em MIDI na barra, tocar no knob Drive (PAINEL › Fonte) e mexer num controle do CK61 | Aparece "Drive · MIXER ← CC xx"; o Drive passa a seguir esse controle na hora | |
| 5 | Aprender um botão do CK61 para ▶ (próximo preset) | Cada toque no botão avança um preset | |
| 6 | Se no passo 5 só um toque a cada dois funcionar | Em Controle MIDI, ligar "qualquer valor dispara" nessa associação; agora todo toque avança | |
| 7 | Aprender uma tecla para "Pânico" | A tecla para de tocar nota e corta o som | |
| 8 | Captura suave: com o Cutoff associado, trocar de preset e girar o knob do CK61 longe do valor | O som não pula; aparece "Cutoff: leve o controle até …"; ao passar pelo valor, assume | |
| 9 | Desligar a captura suave e repetir | O valor pula para a posição do knob | |
| 10 | Program Change pelo CK61 (se o teclado manda) | O preset da posição correspondente carrega | |
| 11 | Canal: escolher 2 em Controle MIDI | O CK61 (canal 1) para de tocar; voltar para Omni | |
| 12 | Fechar e abrir o app | As associações continuam lá | |
| 13 | Apagar uma associação e depois "Apagar todas" | Somem da lista; o mapa de fábrica continua funcionando | |

---

# Teste no aparelho (plano 2: tela e presets)

Instalar: `adb install -r app\build\outputs\apk\debug\app-debug.apk`. Depois do teste, rodar `tools\pull-log.ps1`.

| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 1 | Abrir o app | Tela cheia em paisagem; barra superior com preset, chave Analógico/FM e chave Palco/Painel; o PALCO abre com as oito macros e o teclado | |
| 2 | Girar knobs arrastando para cima/baixo | Responde ao dedo sem pular; o valor aparece grande acima do knob | |
| 3 | Arrastar para o lado depois de tocar | Ajuste fino (bem mais lento) | |
| 4 | Dois toques num knob | Volta ao valor padrão | |
| 5 | Dois knobs ao mesmo tempo com dois dedos | Os dois se movem | |
| 6 | Tamanho dos knobs e textos | Anotar: confortável / pequeno demais; algum cartão rola? (no emulador, nenhum rola) | |
| 7 | PAINEL › Filtro: mexer em cutoff e ressonância | A curva acompanha; o som acompanha | |
| 8 | PAINEL › Amp · Voz: arrastar os pontos do desenho | Os knobs abaixo acompanham | |
| 9 | ◀ ▶ com uma nota soando (pedal) | Troca de som sem estalo; a nota continua | |
| 10 | Ouvir os presets de fábrica com o CK61 (os 10 primeiros já foram vistos; os 30 novos de 012 a 086 são escritos por valores, sem audição) | Anotar por preset: bom / ajustar (o quê) / ruim | |
| 11 | Lead Sync: tocar e segurar | O timbre "varre" no ataque sem mudar a nota (sync com poly-mod) | |
| 12 | Trocar o modelo do filtro com o mesmo preset | Volume parecido entre os quatro modelos | |
| 13 | CK61: mexer no knob que manda CC 74 (cutoff) estando em PAINEL › Fonte | O bloco Filtro da faixa pisca; em Filtro, o knob Cutoff gira junto | |
| 14 | Salvar como novo, renomear, favoritar, apagar | Tudo funciona; o preset apagado some da lista | |
| 15 | Exportar e importar (navegador de presets) | Arquivo criado; importar de volta cria cópias "(2)" | |
| 16 | Fechar o app (botão home) com edição não salva e abrir de novo | Volta no mesmo preset, com a edição e o "• editado" | |
| 17 | Vibração | Tique nos seletores, famílias e knobs de passo; desligável em ⋮ | |
| 18 | Salvar preset com o teclado virtual aberto | Anotar se o botão "Salvar como novo" fica escondido atrás do teclado (visto no emulador) | |

---

# Teste no aparelho (plano 1)

Instalar: `adb install -r app\build\outputs\apk\debug\app-debug.apk`. Anotar os resultados em `docs/NOTES.md`.

## Som e latência pelo alto-falante do celular
| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 1 | Abrir o Volt e tocar em "Tocar Lá" | Soa um Lá contínuo; "Soltar" silencia em menos de 1 s | |
| 2 | Ler a linha de diagnóstico | Taxa 48000, "Baixa latência: sim"; anotar Bloco, Buffer, Latência de saída, Estouros | |
| 3 | Mover `filter.cutoff` e `filter.reso` com a nota soando | O timbre abre e fecha sem estalos nem "degraus" | |
| 4 | Trocar `filter.model` entre 0, 1, 2 e 3 | Os quatro soam; anotar se algum estala na troca | |

## Com o Yamaha CK61 (cabo USB-B → USB-C na porta USB TO HOST)
| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 5 | Plugar o CK61 | "MIDI: 1 conectado(s)" | |
| 6 | Tocar teclas, forte e fraco | Notas com dinâmica; acordes de até 16 notas | |
| 7 | Sensação de atraso entre tecla e som (som pelo celular) | Anotar: imperceptível / perceptível / incomoda | |
| 8 | Roda de pitch bend | Sobe e desce 2 semitons | |
| 9 | Pedal de sustain | Segura as notas | |
| 10 | Mexer em cada controle do painel do CK61 e ler "última mensagem" no topo | Anotar em NOTES.md o que cada controle envia (CC e canal) ou "nada" | |
| 11 | Desplugar o CK61 com notas soando | As notas param | |

## Com o CK61 também como saída de som
| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 12 | Som saindo pelo CK61; ler o diagnóstico | Anotar Baixa latência (sim/NÃO), Bloco, Buffer, Latência de saída, Reinícios | |
| 13 | Sensação de atraso | Anotar como no passo 7 | |

## Carga
| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 14 | `osc2.level` e `osc3.level` em 1, segurar 16 notas (pedal), para cada `filter.model` | Anotar "Carga do motor" e se há estouros; meta: abaixo de 30 % | |
| 15 | `voice.mode` em 1 (mono), 2 (legato) e 3 (unison) | Uma nota por vez; em unison o som engrossa | |

Observação: Ladder (0) e Prophet (3) saem ~6 dB mais baixos que os Roland (1 e 2) no mesmo preset; ao trocar `filter.model` o volume muda por isso.

## Plano 6: motor FM / DX7
Parecer geral já dado por você em 12/11/2026 ("Já está funcionando perfeitamente"). Os passos abaixo são o que ainda não foi medido ou conferido com detalhe.

| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 16 | Navegador: as prateleiras "DX7 ROM1A" … "ROM4B" (com os `.syx` em `app/src/main/assets/dx7/` ao compilar) | 32 vozes cada, nomes originais; ROM1A 1 é a posição 065 | |
| 17 | Carregar ROM1A 11 (E.PIANO 1) e tocar com velocity fraca e forte | O timbre muda com a velocity; sem estalo | |
| 18 | Uma voz com LFO e PMD (por exemplo TAKE OFF) com a roda de modulação do CK61 | A roda controla a profundidade do vibrato/efeito do LFO | |
| 19 | Aftertouch no CK61, se ele enviar (anotar se não envia) | Chega ao motor (pressão de canal); sem efeito se o patch não roteia para aftertouch | |
| 20 | Pedal de sustain | Segura as notas; ao soltar elas morrem no release do patch | |
| 21 | 16 notas FM seguradas (pedal), ler "Carga do motor" | Anotar o pico; meta abaixo de 30 %; sem estouros | |
| 22 | Trocar o seletor Motor (Analógico ↔ FM) com uma nota segurada | Sem travar nem estalar alto; a nota some e a próxima toca no motor novo | |
| 23 | Editar o nível do OP1 (PAINEL › Operadores) durante uma nota | O som muda sem pular; o preset passa a "editado" | |
| 24 | Importar um `.syx` pelo botão Importar (da pasta Downloads do celular) | Mensagem "N presets importados" dentro do navegador; nova prateleira "DX7 <nome do arquivo>" | |
| 25 | Exportar uma voz (segurar o cartão, Exportar .syx) e importar de volta | Arquivo de 163 bytes; volta como "DX7 Importados" com o sufixo "(2)" no nome | |
| 26 | Program Change 65 no CK61 | Carrega ROM1A 1 (BRASS 1) | |
| 27 | Reabrir o app depois de fechar | Volta o último preset (inclusive FM) e as famílias FM | |

## Plano 7: telas PALCO e PAINEL
As telas novas foram vistas no emulador (landscape 2400 x 1080). No aparelho ainda falta conferir o tamanho dos toques e o desempenho dos desenhos.

| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 28 | Abrir o app e tocar uma nota no teclado da tela | A tecla acende na cor da nota; o retrato mostra a onda; o medidor da barra sobe; "N vozes" bate com o motor | |
| 29 | PALCO: girar cada macro (Brilho, Corpo, Ataque, Cauda, Calor, Movimento, Ritmo, Espaço) com uma nota soando, no analógico e no FM | O som muda como o nome diz; no FM a macro repousa no meio e anda para os dois lados | |
| 30 | PALCO: SEGURAR, tocar um acorde, soltar as teclas | As notas continuam; ao desligar o SEGURAR elas soltam no release | |
| 31 | PALCO: pitch bend e roda de modulação (as faixas ao lado do teclado) | O bend volta ao meio ao soltar; a roda fica onde foi deixada; o som acompanha | |
| 32 | PAINEL: passar por todas as famílias, no analógico e no FM | Todos os controles à mão, sem rolar; nenhum texto cortado; toques confortáveis (anotar se algum knob é pequeno demais) | |
| 33 | PAINEL › Efeitos: ligar cada efeito com uma nota soando | O desenho do efeito acende e o som muda; desligado, o desenho apaga | |
| 34 | PAINEL › Algoritmo: tocar num operador | Abre PAINEL › Operadores já nesse operador | |
| 35 | Fazer o CK61 mandar um CC que mexe em parâmetro de outra família (por exemplo CC 74 estando em Efeitos) | O bloco da família na faixa pisca; o knob gira ao voltar para ela | |
| 36 | Tocar com 8 a 16 notas, ver "Carga do motor" (⋮) | Anotar se os desenhos pesam: o pico de CPU e se há estouros comparados com a versão anterior | |

## Bateria eletrônica (tela BATERIA, sequenciador e kits)
A bateria foi vista no emulador e medida no PC. No S25 Ultra (via adb, sem ouvir) foram conferidos a tela, a troca de kit e a carga do motor (passo 46); o resto da tabela ainda falta. **Ninguém ouviu os kits com atenção ainda**: o timbre de cada peça é a parte que mais precisa do seu ouvido.

| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 37 | BATERIA: tocar nos 12 pads, um por vez | Cada peça soa na hora, sem atraso perceptível; o pad acende | |
| 38 | Escolher cada um dos 8 kits (botão KIT) com o padrão tocando | A troca não estala; anotar para cada kit se lembra o original: 808, 909, LinnDrum, DMX, 707, Rock, Jazz baqueta, Jazz escovinha | |
| 39 | Segurar o nome de uma trilha na grade (editor da peça): mexer em afinação, decay e nos parâmetros do modelo, TOCAR | O som muda como o nome diz; a forma de onda aparece em ÚLTIMA BATIDA | |
| 40 | ▶ com o padrão Rock; mudar o BPM (arrastar e tocar no número) | Tempo firme; mudar o BPM não atrasa nem pula passos | |
| 41 | Detalhe do passo (segurar um passo): acento, flam, ratchet 2x–4x, probabilidade 50 %, microtiming ±50 % | Cada um se ouve; probabilidade falha mais ou menos metade das vezes | |
| 41b | PASSOS na barra: 32, depois 64; no editor do chimbal, PASSOS 12 (arrastar) | A grade mostra 32/64 colunas; o chimbal se desloca contra o bumbo (polirritmo); tocar no PASSOS do editor volta ao compasso | |
| 42 | Trocar de padrão tocando | A troca espera o fim do compasso | |
| 43 | REC ligado, tocar os pads no tempo | As batidas caem no passo mais próximo, sem atraso sistemático | |
| 44 | CK61 no canal 10 (ou o canal escolhido em ⋮ → Configurações): notas 36, 38, 42, 46, 49, 51 | Bumbo, caixa, chimbal fechado, aberto, prato, condução | |
| 45 | Synth e bateria juntos: o arpejador ligado com a bateria tocando | O arpejo segue o BPM da bateria; nada satura de forma estranha | |
| 46 | ⋮ → Carga do motor com o kit Rock (sala ligada) e o padrão tocando, mais um acorde de 8 notas | Anotar a carga; no PC a bateria sozinha usa 3,5 % de um núcleo | S25 Ultra, 2026-12-20, sem o acorde: 4 % com o 808 e com o Rock, 0 estouros, AAudio exclusivo, bloco 96, latência de saída 8,4–10 ms |
| 47 | Fechar o app e abrir de novo | O kit, os padrões e o BPM voltam como estavam | |

## Arranjador de ritmos (versão 1.3.0)
Visto no emulador com a geometria do S25 Ultra e no S25 Ultra via adb (passos 51, 52, 54, 55 e 60); **nada foi ouvido ainda**. O mais importante aqui é o seu ouvido: se cada levada soa como o estilo e se as viradas e finais caem no lugar.

| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 48 | RITMO: abrir o seletor, segurar um card | Toca a parte A como prévia; soltar para | |
| 49 | Ouvir os 16 ritmos do Brasil (samba, bossa, baião, xote, frevo, maracatu…) | Cada um lembra o estilo; anotar os que não lembram | |
| 50 | Ouvir os 24 do resto (rock, pop, funk, reggae, salsa, jazz…) | Idem | |
| 51 | INTRO armado, depois ▶ | A introdução toca uma vez e entra em A | S25 Ultra, 2026-12-20 (via adb, sem ouvir): Samba, ok |
| 52 | Tocando A, apertar B | A virada A→B no fim do compasso, depois B | S25 Ultra, 2026-12-20 (via adb, sem ouvir): a virada A→B tocou e entrou em B |
| 53 | VIRADA sozinha | Uma virada da variação atual, volta à mesma variação | |
| 54 | FINAL | O final toca e a bateria para sozinha | S25 Ultra, 2026-12-20 (via adb, sem ouvir): ok |
| 55 | SYNC armado, tocar uma nota no CK61 | A bateria começa junto com a nota | S25 Ultra, 2026-12-20 (via adb, sem ouvir): com uma tecla do PALCO (sem o CK61), ok |
| 56 | Cadeado do kit fechado, trocar de ritmo | O kit não muda | |
| 57 | Mudar um passo de um ritmo de fábrica | Aparece "Nome (meu)" em Meus ritmos; o de fábrica continua igual | |
| 58 | PERCUSSÃO: segurar um passo do pandeiro e trocar a articulação | Polegar, tapa, platinela e abafado soam diferentes | |
| 59 | Mapear INTRO/A/B/VIRADA/FINAL/SYNC no MIDI Learn a botões do CK61 | Os botões comandam o arranjador | |
| 60 | ⋮ → Carga do motor com um ritmo de 6 percussões tocando mais um acorde | Anotar a carga; no PC o pior caso usa 5,9 % de um núcleo | S25 Ultra, 2026-12-20 (via adb, sem ouvir): Samba na parte B, sem o acorde: 4 %, 0 estouros, AAudio exclusivo, bloco 96, latência de saída 9,3 ms |

## Acompanhamento harmônico (versão 1.4.0)
Visto no emulador com a geometria do S25 Ultra e no S25 Ultra via adb (passos 61, 63 e 72). **Nada foi ouvido.** O mais importante é o seu ouvido: se o baixo, o acorde e o pad seguem o acorde certo, na hora certa, e se o AUTO escolhe acordes que cabem na melodia.

| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 61 | Instalar por cima da 1.3.0 e abrir a BATERIA → HARMONIA | O ritmo da sessão já mostra as trilhas BAI/ACO/PAD | S25 Ultra, 2026-12-20 (via adb, sem ouvir): instalou por cima da 1.3.0; a sessão era "Funk carioca (meu)", cópia do usuário, que fica sem harmonia (só os de fábrica recebem); o Samba de fábrica mostra BAI/ACO |
| 62 | ACOMP em MANUAL, tocar no CK61 com a bateria tocando | Só a bateria acompanha; o teclado inteiro toca o synth | |
| 63 | SPLIT, SYNC armado, tocar Dó-Mi-Sol abaixo do F#3 | A bateria começa, o leitor mostra C, o baixo, o acorde e o pad entram em C | S25 Ultra, 2026-12-20 (via adb, sem ouvir): Samba, com uma tecla do PALCO abaixo do split (1 dedo, sem o CK61): o leitor mostrou D e a bateria partiu |
| 64 | SPLIT, 1 dedo: só o Dó; o Dó com uma tecla preta à esquerda; com uma branca à esquerda; com uma branca e uma preta | C, Cm, C7 e Cm7 (a tecla mais à direita é a raiz) | |
| 65 | SPLIT com MEMÓRIA ligada, soltar a mão esquerda | O acorde continua; com a MEMÓRIA desligada, o acompanhamento para | |
| 66 | Progressão C – Am – F – G na mão esquerda, melodia na direita | Os acordes trocam no tempo; a melodia sai pelo preset do synth | |
| 67 | APRENDER SPLIT e tocar uma tecla | O ponto de divisão vai para a tecla; o teclado do PALCO pinta a região | |
| 68 | AUTO, tocar uma melodia conhecida (Parabéns, Asa Branca, Garota de Ipanema) | Os acordes cabem na melodia e trocam nos tempos fortes | |
| 69 | AUTO: travar o tom (cadeado) e mudar de tom | Com o tom travado, os acordes ficam no tom travado | |
| 70 | ACOMP: trocar o som do acorde, mudar nível, MUDO e oitava | Cada camada muda sozinha; com a TRAVA DE TIMBRES, trocar de ritmo não muda os sons | |
| 71 | Mapear ACOMP, MEMÓRIA, trava do tom e APRENDER SPLIT no MIDI Learn | Os botões do CK61 comandam o acompanhamento | |
| 72 | ⋮ → Carga do motor com ritmo + acompanhamento + acorde no synth | Anotar a carga; no PC, as três camadas somam 12,2 % de um núcleo com 16 vozes do synth | S25 Ultra, 2026-12-20 (via adb, sem ouvir): Samba com as três camadas em D, sem acorde no synth: 4 %, 0 estouros, AAudio exclusivo, bloco 96, latência de saída 8,8 ms |
| 73 | MIX (cartão MIX desde a 1.5.0; antes, na barra de cima): tocar com bateria e acompanhamento e equilibrar INSTRUMENTO, BATERIA e ACOMP | Cada fader muda só o seu som, sem estalo; trocar de preset, kit ou ritmo não muda o equilíbrio; reabrir o app mantém | |
| 74 | MIDI Learn: aprender um slider do CK61 no fader BATERIA | O slider controla o volume da bateria | |

## Tela reorganizada (versão 1.5.0)
Vista só no emulador, com a geometria de um celular (914 × 411 dp e ~830 dp de largura) e de um tablet (1280 × 800 dp, por `adb shell wm size 2560x1600` e `wm density 320`). **Não foi vista num aparelho.** O mais importante: se no palco, com o CK61 e sem olhar muito, os cartões e o deck estão onde a mão espera, e se arrastar um cartão para mudar o volume não abre o módulo sem querer.

| # | Passo | Esperado | Resultado |
|---|---|---|---|
| 75 | Instalar por cima da 1.4.0 no S25 Ultra e abrir | Abre no PALCO, com a sessão, o ritmo e o mix de antes; o recorte da câmera não cobre a barra de cima | |
| 76 | Tocar em cada cartão (SOM, RITMO, ACOMP, MIX), depois ✕, o gesto de voltar e tocar no cartão aceso | Cada um abre o seu módulo; os três jeitos voltam ao PALCO | |
| 77 | Arrastar o cartão RITMO para baixo com a bateria tocando | O volume da bateria cai enquanto o dedo desce; não abre o módulo; o MIX mostra o mesmo valor | |
| 78 | Segurar o cartão ACOMP por meio segundo | Aparece MUDO no cartão e o acompanhamento cala; segurar de novo volta | |
| 79 | Tocar na alça do deck três vezes; depois arrastar a alça para cima e para baixo | CHEIO → COMPACTO → MÍNIMO → CHEIO; o arrasto anda uma altura a cada ~40 dp | |
| 80 | Abrir o RITMO, deixar o deck em MÍNIMO, voltar ao PALCO e fechar o app | O PALCO continua CHEIO; ao reabrir, o RITMO volta em MÍNIMO | |
| 81 | No deck COMPACTO, tocar o teclado da tela | Todas as notas com a mesma força (velocity fixa), sem depender da altura do toque | |
| 82 | RITMO num ritmo com poucas trilhas usadas: pintar uma célula, arrastar pintando várias, apagar a única nota de uma trilha | As linhas não pulam durante o gesto; a trilha esvaziada continua visível até trocar de parte ou de ritmo | |
| 83 | RITMO: "+ trilha" e escolher uma trilha vazia | A trilha entra na grade selecionada e dá para pintar nela | |
| 84 | SOM com o deck CHEIO: abrir cada família (analógico e FM) | Tudo alcançável; os cartões rolam quando não cabem; nada cortado sem rolagem | |
| 85 | MIDI Learn: aprender um slider no cartão SOM e um botão no PÂNICO | O slider controla o volume do synth; o botão para tudo | |
| 86 | Num tablet (se houver): PALCO, RITMO e MIX | Deck sempre CHEIO e sem alça; o RITMO mostra todas as trilhas; o MIX com faders em pé | |
